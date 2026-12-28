#include "dogfield_backend.hpp"
#include "http_client.hpp"
#include <chrono>
#include <thread>

namespace gf {

static void sleepMs(int ms) {
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

std::string DogfieldBackend::normalizeUrl(std::string url) {
    while (!url.empty() && url.back() == '/') url.pop_back();
    return url;
}

DogfieldBackend::DogfieldBackend(std::string baseUrl, AccountStore& accounts)
    : baseUrl_(normalizeUrl(std::move(baseUrl))), accounts_(accounts)
{
    if (const auto* saved = accounts_.get(baseUrl_)) {
        uid_ = saved->uid;
        token_ = saved->token;
    }
}

bool DogfieldBackend::signIn(std::string& outError) {
    // Validate existing token if present
    if (!uid_.empty() && !token_.empty()) {
        auto resp = HttpClient::request(
            "GET",
            baseUrl_ + "/api/doc?path=status%2Fuser_count",
            {{"Authorization", "Bearer " + token_}});
        if (resp.ok()) return true;
        if (resp.statusCode != 403 && resp.statusCode != 401) {
            outError = resp.error.empty() ? ("HTTP " + std::to_string(resp.statusCode)) : resp.error;
            return false;
        }
        uid_.clear();
        token_.clear();
        accounts_.remove(baseUrl_);
        accounts_.save();
    }

    auto resp = HttpClient::request("POST", baseUrl_ + "/api/auth", {});
    if (!resp.ok()) {
        outError = resp.error.empty() ? ("Auth failed HTTP " + std::to_string(resp.statusCode)) : resp.error;
        return false;
    }
    try {
        auto j = nlohmann::json::parse(resp.body);
        uid_ = j.value("uid", "");
        token_ = j.value("token", "");
        if (uid_.empty() || token_.empty()) {
            outError = "Invalid auth response";
            return false;
        }
        accounts_.set(baseUrl_, SavedAccount{uid_, token_, ""});
        accounts_.save();
        return true;
    } catch (...) {
        outError = "Invalid JSON from /api/auth";
        return false;
    }
}

bool DogfieldBackend::deleteAccount(std::string& outError) {
    if (!token_.empty()) {
        auto resp = HttpClient::request(
            "DELETE",
            baseUrl_ + "/api/auth",
            {{"Authorization", "Bearer " + token_}});
        if (!resp.ok() && resp.statusCode != 403 && resp.statusCode != 401) {
            outError = resp.error.empty() ? ("Delete failed HTTP " + std::to_string(resp.statusCode)) : resp.error;
            return false;
        }
    }
    uid_.clear();
    token_.clear();
    accounts_.remove(baseUrl_);
    accounts_.save();
    return true;
}

bool DogfieldBackend::callFunction(
    const std::string& action,
    const nlohmann::json& payload,
    nlohmann::json& outResult,
    long& outStatus,
    std::string& outError)
{
    if (!isSignedIn() && !signIn(outError)) return false;

    std::string body = payload.is_null() ? "{}" : payload.dump();
    auto resp = HttpClient::request(
        "POST",
        baseUrl_ + "/api/functions/" + action,
        {{"Authorization", "Bearer " + token_}, {"Content-Type", "application/json"}},
        body);
    outStatus = resp.statusCode;
    if (!resp.ok()) {
        outError = resp.error.empty() ? ("HTTP " + std::to_string(resp.statusCode)) : resp.error;
        return false;
    }
    if (resp.body.empty()) {
        outResult = nlohmann::json::object();
        return true;
    }
    try {
        outResult = nlohmann::json::parse(resp.body);
        return true;
    } catch (...) {
        outError = "Invalid JSON response";
        return false;
    }
}

bool DogfieldBackend::readDoc(
    const std::string& path,
    nlohmann::json& outDoc,
    long& outStatus,
    std::string& outError)
{
    if (!isSignedIn() && !signIn(outError)) return false;

    auto resp = HttpClient::request(
        "GET",
        baseUrl_ + "/api/doc?path=" + HttpClient::urlEncode(path),
        {{"Authorization", "Bearer " + token_}});
    outStatus = resp.statusCode;
    if (!resp.ok()) {
        outError = resp.error.empty() ? ("HTTP " + std::to_string(resp.statusCode)) : resp.error;
        return false;
    }
    try {
        outDoc = resp.body.empty() ? nlohmann::json::object() : nlohmann::json::parse(resp.body);
        return true;
    } catch (...) {
        outError = "Invalid JSON doc";
        return false;
    }
}

bool DogfieldBackend::readMods(std::string& outText, long& outStatus, std::string& outError) {
    // It can be 200 KB, over a bad connection.
    auto resp = HttpClient::request("GET", baseUrl_ + "/mods.json", {}, "", 60000);
    outStatus = resp.statusCode;
    if (!resp.ok()) {
        outError = resp.error.empty() ? ("HTTP " + std::to_string(resp.statusCode)) : resp.error;
        // Older servers do not know the question.
        return resp.error.empty() && resp.statusCode >= 400 && resp.statusCode < 500;
    }
    outText = std::move(resp.body);
    return true;
}

bool DogfieldBackend::readReplay(const std::string& id, std::string& outText, std::string& outError) {
    // Megabytes, which come compressed
    auto resp = HttpClient::request("GET", baseUrl_ + "/api/replays/" + HttpClient::urlEncode(id), {{"Authorization", "Bearer " + token_}}, "", 90000);
    if (!resp.ok()) {
        outError = resp.error.empty() ? ("HTTP " + std::to_string(resp.statusCode)) : resp.error;
        return false;
    }
    outText = std::move(resp.body);
    return true;
}

void DogfieldBackend::watchDoc(
    const std::string& path,
    const std::atomic<bool>* stopFlag,
    const std::function<void(const nlohmann::json& doc)>& onSnapshot,
    const std::function<void()>& onReconnected)
{
    std::string lastPayload;
    bool wasInterrupted = false;
    int backoffMs = 500;

    while (!stopFlag->load()) {
        if (!isSignedIn()) {
            std::string err;
            if (!signIn(err)) {
                for (int t = 0; t < backoffMs && !stopFlag->load(); t += 50) sleepMs(50);
                backoffMs = std::min(4000, backoffMs * 2);
                continue;
            }
        }

        bool gotReopen = false;
        std::string url = baseUrl_ + "/api/watch?path=" + HttpClient::urlEncode(path) + "&token=" + HttpClient::urlEncode(token_);
        long status = 0;
        bool ok = HttpClient::streamSse(url, {}, stopFlag, [&](const std::string& ev, const std::string& data) {
            if (ev == "reopen") {
                gotReopen = true;
                return;
            }
            if (ev == "message") {
                backoffMs = 500;
                if (wasInterrupted) {
                    wasInterrupted = false;
                    if (onReconnected) onReconnected();
                }
                if (data != lastPayload) {
                    lastPayload = data;
                    try {
                        auto j = nlohmann::json::parse(data);
                        onSnapshot(j);
                    } catch (...) {}
                }
            }
        }, &status);

        if (stopFlag->load()) break;
        if (gotReopen && ok) {
            // Reconnect immediately as required by Dogfield SSE presence protocol
            continue;
        }
        wasInterrupted = true;
        for (int t = 0; t < backoffMs && !stopFlag->load(); t += 50) sleepMs(50);
        backoffMs = std::min(4000, backoffMs * 2);
    }
}

} // namespace gf

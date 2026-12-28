#include "official_backend.hpp"
#include "http_client.hpp"
#include "../game/decode.hpp"
#include <chrono>
#include <thread>

namespace gf {

static constexpr const char* FB_API_KEY         = "AIzaSyCBvMvZkHymK04BfEaERtbmELhyL8-mtAg";
static constexpr const char* FB_PROJECT_ID      = "godfield";
static constexpr const char* FB_IDENTITY_URL    = "https://identitytoolkit.googleapis.com/v1";
static constexpr const char* FB_SECURE_TOKEN    = "https://securetoken.googleapis.com/v1";
static constexpr const char* FB_CLOUD_FUNCTIONS = "https://asia-northeast1-godfield.cloudfunctions.net";
static constexpr const char* DEFAULT_VALIDATION = "boAeyUjOFfkgf0XnDp141HVmZkM=";
static constexpr const char* DEFAULT_UA         = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/153.0.0.0 Safari/537.36";
static constexpr const char* DEFAULT_FB_CLIENT  = "eyJ2ZXJzaW9uIjoyLCJoZWFydGJlYXRzIjpbeyJhZ2VudCI6ImZpcmUtY29yZS8wLjE2LjQgZmlyZS1jb3JlLWVzbTIwMjAvMC4xNi40IGZpcmUtanMvIGZpcmUtanMtYWxsLWNkbi8xMy4xLjAgZmlyZS1hdXRoLzEuMTMuOCBmaXJlLWF1dGgtZXNtMjAyMC8xLjEzLjggZmlyZS1mc3QvNC4xOS4wIGZpcmUtZnN0LWVzbTIwMjAvNC4xOS4wIiwiZGF0ZXMiOlsiMjAyNi0xMS0wNSJdfV19";

static uint64_t nowMs() {
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}

static void sleepSliceMs(int ms) {
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

OfficialBackend::OfficialBackend(const AppConfig& config, AccountStore& accounts)
    : config_(config), accounts_(accounts)
{
    if (const auto* saved = accounts_.get("official")) {
        uid_ = saved->uid;
        refreshToken_ = saved->refreshToken;
    }
}

std::vector<std::pair<std::string, std::string>> OfficialBackend::browserHeaders() const {
    const std::string& val = config_.browserValidationOverride.empty()
        ? std::string(DEFAULT_VALIDATION)
        : config_.browserValidationOverride;
    return {
        {"Accept", "*/*"},
        {"Origin", "https://godfield.net"},
        {"Referer", "https://godfield.net/"},
        {"User-Agent", DEFAULT_UA},
        {"X-Browser-Channel", "stable"},
        {"X-Browser-Copyright", "Copyright 2026 Google LLC. All Rights Reserved."},
        {"X-Browser-Validation", val},
        {"X-Browser-Year", "2026"},
        {"X-Client-Version", "Chrome/JsCore/13.1.0/FirebaseCore-web"},
        {"X-Firebase-Client", DEFAULT_FB_CLIENT},
    };
}

void OfficialBackend::applyAuthResponse(const nlohmann::json& body) {
    if (body.contains("idToken") && body["idToken"].is_string()) idToken_ = body["idToken"];
    else if (body.contains("id_token") && body["id_token"].is_string()) idToken_ = body["id_token"];

    if (body.contains("refreshToken") && body["refreshToken"].is_string()) refreshToken_ = body["refreshToken"];
    else if (body.contains("refresh_token") && body["refresh_token"].is_string()) refreshToken_ = body["refresh_token"];

    std::string uid;
    if (body.contains("localId") && body["localId"].is_string()) uid = body["localId"];
    else if (body.contains("user_id") && body["user_id"].is_string()) uid = body["user_id"];
    // The screens read it without waiting, so it stays untouched when it stays the same.
    if (!uid.empty() && uid != uid_) uid_ = uid;

    uint64_t lifetimeSec = 3600;
    if (body.contains("expiresIn")) {
        if (body["expiresIn"].is_string()) lifetimeSec = std::stoull(body["expiresIn"].get<std::string>());
        else if (body["expiresIn"].is_number_integer()) lifetimeSec = body["expiresIn"].get<uint64_t>();
    } else if (body.contains("expires_in")) {
        if (body["expires_in"].is_string()) lifetimeSec = std::stoull(body["expires_in"].get<std::string>());
        else if (body["expires_in"].is_number_integer()) lifetimeSec = body["expires_in"].get<uint64_t>();
    }
    expiresAtMs_ = nowMs() + lifetimeSec * 1000ULL;

    if (!uid_.empty() && !refreshToken_.empty()) {
        accounts_.set("official", SavedAccount{uid_, "", refreshToken_});
        accounts_.save();
    }
}

bool OfficialBackend::refreshAuth(std::string& outError) {
    if (refreshToken_.empty()) {
        outError = "No refresh token";
        return false;
    }
    std::string url = std::string(FB_SECURE_TOKEN) + "/token?key=" + FB_API_KEY;
    std::string body = "grant_type=refresh_token&refresh_token=" + HttpClient::urlEncode(refreshToken_);
    auto resp = HttpClient::request(
        "POST",
        url,
        {{"Content-Type", "application/x-www-form-urlencoded"}},
        body);
    isRefreshRefused_ = resp.error.empty() && resp.statusCode >= 400 && resp.statusCode < 404;
    if (!resp.ok()) {
        outError = resp.error.empty() ? ("Refresh HTTP " + std::to_string(resp.statusCode)) : resp.error;
        return false;
    }
    try {
        applyAuthResponse(nlohmann::json::parse(resp.body));
        return !idToken_.empty();
    } catch (...) {
        outError = "Invalid refresh JSON";
        return false;
    }
}

bool OfficialBackend::ensureToken(std::string& outError) {
    if (idToken_.empty()) return signIn(outError);
    return nowMs() + 60000ULL <= expiresAtMs_ || refreshAuth(outError);
}

std::string OfficialBackend::validToken(std::string& outError) {
    const std::lock_guard guard(lock_);
    return ensureToken(outError) ? idToken_ : "";
}

/** Another thread may have got a new one meanwhile. */
std::string OfficialBackend::tokenAfter(const std::string& refused, std::string& outError) {
    const std::lock_guard guard(lock_);
    return idToken_ != refused || refreshAuth(outError) ? idToken_ : "";
}

bool OfficialBackend::signIn(std::string& outError) {
    const std::lock_guard guard(lock_);
    if (!refreshToken_.empty()) {
        if (refreshAuth(outError)) return true;
        // Only a refused account is replaced by a new one. Without a connection the player keeps it.
        if (!isRefreshRefused_) return false;
        refreshToken_.clear();
    }
    std::string url = std::string(FB_IDENTITY_URL) + "/accounts:signUp?key=" + FB_API_KEY;
    auto hdrs = browserHeaders();
    hdrs.push_back({"Content-Type", "application/json"});
    auto resp = HttpClient::request("POST", url, hdrs, "{\"returnSecureToken\":true}");
    if (!resp.ok()) {
        outError = resp.error.empty() ? ("SignUp HTTP " + std::to_string(resp.statusCode)) : resp.error;
        return false;
    }
    try {
        applyAuthResponse(nlohmann::json::parse(resp.body));
        return !idToken_.empty() && !uid_.empty();
    } catch (...) {
        outError = "Invalid signUp JSON";
        return false;
    }
}

bool OfficialBackend::deleteAccount(std::string& outError) {
    const std::lock_guard guard(lock_);
    if (!idToken_.empty()) {
        std::string url = std::string(FB_IDENTITY_URL) + "/accounts:delete?key=" + FB_API_KEY;
        auto hdrs = browserHeaders();
        hdrs.push_back({"Content-Type", "application/json"});
        nlohmann::json body = {{"idToken", idToken_}};
        auto resp = HttpClient::request("POST", url, hdrs, body.dump());
        if (!resp.ok() && resp.statusCode != 400) {
            outError = resp.error.empty() ? ("Delete HTTP " + std::to_string(resp.statusCode)) : resp.error;
            return false;
        }
    }
    uid_.clear();
    idToken_.clear();
    refreshToken_.clear();
    expiresAtMs_ = 0;
    accounts_.remove("official");
    accounts_.save();
    return true;
}

bool OfficialBackend::callFunction(
    const std::string& action,
    const nlohmann::json& payload,
    nlohmann::json& outResult,
    long& outStatus,
    std::string& outError)
{
    std::string token = validToken(outError);
    if (token.empty()) return false;

    std::string url = std::string(FB_CLOUD_FUNCTIONS) + "/" + action;
    std::string body = payload.is_null() ? "{}" : payload.dump();

    auto doReq = [&]() {
        return HttpClient::request(
            "POST", url,
            {{"Authorization", "Bearer " + token}, {"Content-Type", "application/json"}},
            body, 20000L);
    };

    auto resp = doReq();
    if (resp.statusCode == 401) {
        if (const std::string next = tokenAfter(token, outError); !next.empty()) {
            token = next;
            resp = doReq();
        }
    }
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
        outError = "Invalid Cloud Function JSON";
        return false;
    }
}

std::string OfficialBackend::firestoreDocUrl(const std::string& path) {
    std::string encoded;
    size_t start = 0;
    while (start <= path.size()) {
        size_t slash = path.find('/', start);
        std::string seg = (slash == std::string::npos) ? path.substr(start) : path.substr(start, slash - start);
        if (!encoded.empty()) encoded += "/";
        encoded += HttpClient::urlEncode(seg);
        if (slash == std::string::npos) break;
        start = slash + 1;
    }
    return std::string("https://firestore.googleapis.com/v1/projects/") + FB_PROJECT_ID + "/databases/(default)/documents/" + encoded;
}

bool OfficialBackend::readDoc(
    const std::string& path,
    nlohmann::json& outDoc,
    long& outStatus,
    std::string& outError)
{
    std::string token = validToken(outError);
    if (token.empty()) return false;
    std::string url = firestoreDocUrl(path);

    auto doReq = [&]() {
        return HttpClient::request("GET", url, {{"Authorization", "Bearer " + token}}, "", 15000L);
    };

    auto resp = doReq();
    if (resp.statusCode == 401) {
        if (const std::string next = tokenAfter(token, outError); !next.empty()) {
            token = next;
            resp = doReq();
        }
    }
    outStatus = resp.statusCode;
    if (resp.statusCode == 404) {
        outDoc = nlohmann::json::object();
        return true;
    }
    if (!resp.ok()) {
        outError = resp.error.empty() ? ("Firestore HTTP " + std::to_string(resp.statusCode)) : resp.error;
        return false;
    }
    try {
        outDoc = decodeFirestoreDocument(nlohmann::json::parse(resp.body));
        return true;
    } catch (...) {
        outError = "Invalid Firestore JSON";
        return false;
    }
}

void OfficialBackend::watchDoc(
    const std::string& path,
    const std::atomic<bool>* stopFlag,
    const std::function<void(const nlohmann::json& doc)>& onSnapshot,
    const std::function<void()>&)
{
    int intervalMs = 1500;
    if (path.find("/messages/") != std::string::npos) intervalMs = 1500;
    else if (path.find("/rooms/") != std::string::npos) intervalMs = 350;
    else if (path == "status/user_count") intervalMs = 5000;

    std::string lastSig;
    while (!stopFlag->load()) {
        nlohmann::json doc;
        long status = 0;
        std::string err;
        if (readDoc(path, doc, status, err)) {
            if (status == 404) {
                if (lastSig != "404") {
                    lastSig = "404";
                    onSnapshot(nlohmann::json::object());
                }
            } else {
                std::string sig;
                if (doc.contains("__documentUpdateTime") && doc["__documentUpdateTime"].is_string()) {
                    sig = doc["__documentUpdateTime"].get<std::string>();
                } else {
                    sig = doc.dump();
                }
                if (sig != lastSig) {
                    lastSig = sig;
                    onSnapshot(doc);
                }
            }
        }
        for (int t = 0; t < intervalMs && !stopFlag->load(); t += 50) {
            sleepSliceMs(50);
        }
    }
}

} // namespace gf

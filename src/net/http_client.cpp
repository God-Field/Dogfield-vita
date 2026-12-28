#include "http_client.hpp"
#include <atomic>
#include <mutex>
#include <sys/select.h>
#include <curl/curl.h>
#include "platform/paths.hpp"

namespace gf {

thread_local bool HttpClient::wasUnsent = false;
#ifdef GODFIELD_LOG
thread_local std::string HttpClient::lastTiming;
#endif

void HttpClient::initGlobal() {
    curl_global_init(CURL_GLOBAL_ALL);
}

// Handles keep their connections, so that a card does not wait for a new one with its TLS handshake.
struct IdleHandle {
    CURL* curl;
    int generation;
};
static std::mutex idleLock;
static std::vector<IdleHandle> idleHandles;
static std::atomic<int> generation{0};

static CURL* takeHandle() {
    IdleHandle handle{nullptr, 0};
    {
        std::lock_guard<std::mutex> lock(idleLock);
        if (!idleHandles.empty()) {
            handle = idleHandles.back();
            idleHandles.pop_back();
        }
    }
    if (!handle.curl) return curl_easy_init();
    curl_easy_reset(handle.curl);
    if (handle.generation != generation) curl_easy_setopt(handle.curl, CURLOPT_FRESH_CONNECT, 1L);
    return handle.curl;
}

/** After an error its connection may be dead. */
static void giveBack(CURL* curl, int takenAt, bool isGood) {
    if (isGood) {
        std::lock_guard<std::mutex> lock(idleLock);
        if (idleHandles.size() < 4) {
            idleHandles.push_back({curl, takenAt});
            return;
        }
    }
    curl_easy_cleanup(curl);
}

void HttpClient::forgetConnections() {
    ++generation;
}

void HttpClient::cleanupGlobal() {
    for (auto& handle : idleHandles) curl_easy_cleanup(handle.curl);
    idleHandles.clear();
    curl_global_cleanup();
}

std::string HttpClient::urlEncode(const std::string& value) {
    CURL* curl = curl_easy_init();
    if (!curl) return value;
    char* esc = curl_easy_escape(curl, value.c_str(), static_cast<int>(value.size()));
    std::string out = esc ? esc : value;
    if (esc) curl_free(esc);
    curl_easy_cleanup(curl);
    return out;
}

static size_t writeToString(void* ptr, size_t size, size_t nmemb, void* userdata) {
    auto* str = static_cast<std::string*>(userdata);
    size_t bytes = size * nmemb;
    str->append(static_cast<const char*>(ptr), bytes);
    return bytes;
}

static void configureTls(CURL* curl, const std::string& url) {
    if (url.rfind("https://", 0) == 0) {
        curl_easy_setopt(curl, CURLOPT_CAINFO, GODFIELD_ASSETS "cacert.pem");
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
    }
}

HttpResponse HttpClient::request(
    const std::string& method,
    const std::string& url,
    const std::vector<std::pair<std::string, std::string>>& headers,
    const std::string& body,
    long timeoutMs)
{
    HttpResponse resp;
    const int takenAt = generation;
    CURL* curl = takeHandle();
    if (!curl) {
        resp.error = "curl_easy_init failed";
        return resp;
    }

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 5000L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, timeoutMs);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");
    configureTls(curl, url);
    // Dogfield's server closes a connection after 5 quiet seconds.
    curl_easy_setopt(curl, CURLOPT_MAXAGE_CONN, url.rfind("https://", 0) == 0 ? 100L : 4L);

    if (method == "POST") {
        curl_easy_setopt(curl, CURLOPT_POST, 1L);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.data());
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, static_cast<long>(body.size()));
    } else if (method == "DELETE") {
        curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, "DELETE");
        if (!body.empty()) {
            curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.data());
            curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, static_cast<long>(body.size()));
        }
    } else if (method != "GET") {
        curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, method.c_str());
    }

    struct curl_slist* slist = nullptr;
    for (const auto& [k, v] : headers) {
        std::string line = k + ": " + v;
        slist = curl_slist_append(slist, line.c_str());
    }
    // curl labels every POST as form data; Dogfield answers 415 to that on requests without a body.
    if (method == "POST" && body.empty()) slist = curl_slist_append(slist, "Content-Type:");
    if (slist) curl_easy_setopt(curl, CURLOPT_HTTPHEADER, slist);

    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeToString);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &resp.body);

    char reason[CURL_ERROR_SIZE] = "";
    curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, reason);
    CURLcode res = curl_easy_perform(curl);
    long connects = 1;
    curl_easy_getinfo(curl, CURLINFO_NUM_CONNECTS, &connects);
    if (connects == 0 && (res == CURLE_SEND_ERROR || res == CURLE_BAD_FUNCTION_ARGUMENT)) {
        // The server had closed the old connection, so the request never left.
        resp.body.clear();
        curl_easy_setopt(curl, CURLOPT_FRESH_CONNECT, 1L);
        res = curl_easy_perform(curl);
    }
    if (res != CURLE_OK) {
        resp.error = reason[0] ? reason : curl_easy_strerror(res);
    }
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &resp.statusCode);
    long sentBytes = 0;
    curl_easy_getinfo(curl, CURLINFO_REQUEST_SIZE, &sentBytes);
    wasUnsent = res != CURLE_OK && sentBytes == 0;
#ifdef GODFIELD_LOG
    double lookup = 0, connect = 0, tls = 0, total = 0;
    curl_easy_getinfo(curl, CURLINFO_NAMELOOKUP_TIME, &lookup);
    curl_easy_getinfo(curl, CURLINFO_CONNECT_TIME, &connect);
    curl_easy_getinfo(curl, CURLINFO_APPCONNECT_TIME, &tls);
    curl_easy_getinfo(curl, CURLINFO_TOTAL_TIME, &total);
    char timing[96];
    snprintf(timing, sizeof(timing), "lookup=%.0f connect=%.0f tls=%.0f total=%.0f", lookup * 1000, connect * 1000, tls * 1000, total * 1000);
    lastTiming = timing;
#endif

    curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, nullptr); // the handle lives longer
    if (slist) {
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, nullptr);
        curl_slist_free_all(slist);
    }
    giveBack(curl, takenAt, res == CURLE_OK);
    return resp;
}

struct SseContext {
    const std::atomic<bool>* stopFlag = nullptr;
    std::string buffer;
    std::string curEvent;
    std::string curData;
    std::function<void(const std::string&, const std::string&)> onEvent;
};

static size_t sseWriteCallback(void* ptr, size_t size, size_t nmemb, void* userdata) {
    auto* ctx = static_cast<SseContext*>(userdata);
    if (ctx->stopFlag && ctx->stopFlag->load()) return 0;
    size_t bytes = size * nmemb;
    ctx->buffer.append(static_cast<const char*>(ptr), bytes);

    size_t pos = 0;
    while (true) {
        size_t nl = ctx->buffer.find('\n', pos);
        if (nl == std::string::npos) break;
        std::string line = ctx->buffer.substr(pos, nl - pos);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        pos = nl + 1;

        if (line.empty()) {
            if (!ctx->curData.empty() || !ctx->curEvent.empty()) {
                if (!ctx->curData.empty() && ctx->curData.back() == '\n') ctx->curData.pop_back();
                ctx->onEvent(ctx->curEvent.empty() ? "message" : ctx->curEvent, ctx->curData);
                ctx->curEvent.clear();
                ctx->curData.clear();
            }
        } else if (line[0] == ':') {
            // comment / heartbeat
        } else if (line.rfind("event:", 0) == 0) {
            ctx->curEvent = line.substr(6);
            if (!ctx->curEvent.empty() && ctx->curEvent[0] == ' ') ctx->curEvent.erase(0, 1);
        } else if (line.rfind("data:", 0) == 0) {
            std::string d = line.substr(5);
            if (!d.empty() && d[0] == ' ') d.erase(0, 1);
            ctx->curData += d + "\n";
        }
    }
    if (pos > 0) ctx->buffer.erase(0, pos);
    return bytes;
}

static int sseProgressCallback(void* clientp, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
    auto* ctx = static_cast<SseContext*>(clientp);
    if (ctx->stopFlag && ctx->stopFlag->load()) return 1;
    return 0;
}

bool HttpClient::streamSse(
    const std::string& url,
    const std::vector<std::pair<std::string, std::string>>& headers,
    const std::atomic<bool>* stopFlag,
    const std::function<void(const std::string& eventName, const std::string& data)>& onEvent,
    long* outStatus)
{
    const int takenAt = generation;
    CURL* curl = takeHandle();
    if (!curl) return false;

    SseContext ctx;
    ctx.stopFlag = stopFlag;
    ctx.onEvent = onEvent;

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 5000L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 35L);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1L);
    configureTls(curl, url);

    struct curl_slist* slist = nullptr;
    slist = curl_slist_append(slist, "Accept: text/event-stream");
    for (const auto& [k, v] : headers) {
        std::string line = k + ": " + v;
        slist = curl_slist_append(slist, line.c_str());
    }
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, slist);

    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, sseWriteCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &ctx);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, sseProgressCallback);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &ctx);

    CURLcode res = curl_easy_perform(curl);
    long status = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    if (outStatus) *outStatus = status;

    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, nullptr);
    curl_slist_free_all(slist);
    // Ended by the callbacks: the connection is closed, but the address and the TLS session are still good.
    giveBack(curl, takenAt, res == CURLE_OK || res == CURLE_ABORTED_BY_CALLBACK || res == CURLE_WRITE_ERROR);

    if (stopFlag && stopFlag->load()) return true;
    return (res == CURLE_OK) && (status >= 200 && status < 300);
}

} // namespace gf

#include "http_client.hpp"
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <mutex>
#include <sys/select.h>
#include <curl/curl.h>
#include <openssl/err.h>
#include <openssl/pem.h>
#include <openssl/rand.h>
#include <openssl/ssl.h>
#ifdef __vita__
#include <algorithm>
#include <psp2/kernel/rng.h>
#include "platform/kernel_objects.hpp"
#include "platform/log.hpp"
#endif
#include "net/read_file.hpp"
#include "platform/paths.hpp"

namespace gf {

thread_local bool HttpClient::wasUnsent = false;
#ifdef GODFIELD_LOG
thread_local std::string HttpClient::lastTiming;
#endif

#ifdef __vita__
/**
 * The numbers of the console itself. OpenSSL's build for the Vita asks for them too, but forgets to take them, and then looks for
 * /dev/urandom.
 */
static int randomBytes(unsigned char* to, int count) {
    for (int done = 0; done < count;) {
        const int part = std::min(count - done, 64); // more is refused
        if (const int result = sceKernelGetRandomNumber(to + done, static_cast<SceSize>(part)); result < 0) {
            logLine("sceKernelGetRandomNumber failed: 0x%08x", result);
            return 0;
        }
        done += part;
    }
    return 1;
}

static void useOwnRandom() {
    static const RAND_METHOD method{
        [](const void*, int) { return 1; }, randomBytes, [] {}, [](const void*, int, double) { return 1; }, randomBytes, [] { return 1; }};
    if (!RAND_set_rand_method(&method)) logLine("OpenSSL refuses the random numbers");
}
#endif

void HttpClient::initGlobal() {
#ifdef __vita__
    useOwnRandom();
#endif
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

static int64_t ownTimeMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}
static std::atomic<int64_t> serverAheadMs{0};
static std::atomic<bool> isServerTimeKnown{false};

int64_t HttpClient::serverTimeMs() {
    return isServerTimeKnown ? ownTimeMs() + serverAheadMs : 0;
}

static size_t readHeader(char* text, size_t size, size_t count, void*) {
    const std::string line(text, size * count);
    if (line.size() < 6 || (line[0] != 'D' && line[0] != 'd') || line.compare(1, 4, "ate:") != 0) return line.size();
    const time_t date = curl_getdate(line.c_str() + 5, nullptr);
    if (date <= 0) return line.size();
    // It has whole seconds. The estimate stays unless it is wrong, so that countdowns do not jump.
    const int64_t ahead = static_cast<int64_t>(date) * 1000 + 500 - ownTimeMs(), known = serverAheadMs;
    if (!isServerTimeKnown || std::llabs(ahead - known) > 1500) serverAheadMs = ahead;
    isServerTimeKnown = true;
    return line.size();
}

/** More than this would not leave enough memory for the game. */
static constexpr size_t MOST_BYTES = 24 * 1024 * 1024;

static size_t writeToString(void* ptr, size_t size, size_t nmemb, void* userdata) {
    auto* str = static_cast<std::string*>(userdata);
    size_t bytes = size * nmemb;
    if (str->size() + bytes > MOST_BYTES) return 0;
    str->append(static_cast<const char*>(ptr), bytes);
    return bytes;
}

/**
 * Whom to trust, for all connections together. OpenSSL reading the file by itself for each of them took long. See
 * platform/openssl_locks.cpp for what so many certificates did to a real console.
 */
struct Trust {
    X509_STORE* store = X509_STORE_new();
    int count = 0;
    std::string problem;

    Trust() {
        const std::string text = readFile(GODFIELD_ASSETS "cacert.pem");
        if (text.empty()) problem = "cacert.pem cannot be read";
        BIO* all = BIO_new_mem_buf(text.data(), static_cast<int>(text.size()));
        if (!store || !all) problem = "no memory for the certificates";
        else while (X509* one = PEM_read_bio_X509(all, nullptr, nullptr, nullptr)) {
            count += X509_STORE_add_cert(store, one);
            X509_free(one);
        }
        if (!count && problem.empty()) {
            char reason[160];
            ERR_error_string_n(ERR_peek_last_error(), reason, sizeof reason);
            problem = "cacert.pem: " + std::string(reason);
        }
        ERR_clear_error(); // the end of the file counts as one
        BIO_free(all);
    }
    static const Trust& get() {
        static const Trust all;
        return all;
    }
};

static CURLcode useTrust(CURL*, void* context, void*) {
    X509_STORE* store = Trust::get().store;
    X509_STORE_up_ref(store);
    SSL_CTX_set_cert_store(static_cast<SSL_CTX*>(context), store);
    return CURLE_OK;
}

/** Returns what is wrong, or nothing. */
static std::string configureTls(CURL* curl, const std::string& url) {
    if (url.rfind("https://", 0) != 0) return "";
    curl_easy_setopt(curl, CURLOPT_CAINFO, nullptr);
    curl_easy_setopt(curl, CURLOPT_CAPATH, nullptr);
    curl_easy_setopt(curl, CURLOPT_SSL_CTX_FUNCTION, useTrust);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
    return Trust::get().problem;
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
    const std::string distrust = configureTls(curl, url);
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
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, readHeader);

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
        resp.error = !distrust.empty() ? distrust : reason[0] ? reason : curl_easy_strerror(res);
#ifdef __vita__
        const auto locks = kernelObjects();
        logLine("%s %s: %s (curl %d, %d locks, %d refused)", method.c_str(), url.substr(0, url.find('?')).c_str(), resp.error.c_str(), res, locks.alive, locks.refused);
#endif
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

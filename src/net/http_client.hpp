#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace gf {

struct HttpResponse {
    long statusCode = 0;
    std::string body;
    std::string error;
    bool ok() const { return error.empty() && statusCode >= 200 && statusCode < 300; }
};

class HttpClient {
public:
    static void initGlobal();
    static void cleanupGlobal();
    /** The next requests connect anew, for example after the console slept. */
    static void forgetConnections();
    static thread_local bool wasUnsent; // the last request of this thread failed before anything left the console
#ifdef GODFIELD_LOG
    static thread_local std::string lastTiming; // of the last request of this thread
#endif

    /** What the clock of the server shows now, in milliseconds since 1970, or 0 before its first answer. */
    static int64_t serverTimeMs();

    static std::string urlEncode(const std::string& value);

    static HttpResponse request(
        const std::string& method,
        const std::string& url,
        const std::vector<std::pair<std::string, std::string>>& headers,
        const std::string& body = "",
        long timeoutMs = 15000);

    // Blocking SSE stream until EOF, error, or *stopFlag becomes true.
    // Returns true if ended cleanly/stopped, false on connection/HTTP error.
    static bool streamSse(
        const std::string& url,
        const std::vector<std::pair<std::string, std::string>>& headers,
        const std::atomic<bool>* stopFlag,
        const std::function<void(const std::string& eventName, const std::string& data)>& onEvent,
        long* outStatus = nullptr);
};

} // namespace gf

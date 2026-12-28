#include <arpa/inet.h>
#include <sys/socket.h>

extern "C" {

int __real_inet_pton(int family, const char* text, void* address);

/**
 * Replaces inet_pton() for the whole app, curl included (see CMakeLists.txt). The one of the Vita can answer -1 for a name, where
 * the standard says 0. curl then takes the name for an address and leaves it out of the TLS greeting, which most servers refuse.
 */
int __wrap_inet_pton(int family, const char* text, void* address) {
    const int result = __real_inet_pton(family, text, address);
    return result < 0 && (family == AF_INET || family == AF_INET6) ? 0 : result;
}

}

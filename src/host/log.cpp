#include "platform/log.hpp"
#include <cstdarg>
#include <cstdio>

namespace gf {

void logLine(const char* format, ...) {
    va_list arguments;
    va_start(arguments, format);
    fputs("[godfield] ", stderr);
    vfprintf(stderr, format, arguments);
    fputc('\n', stderr);
    va_end(arguments);
}

} // namespace gf

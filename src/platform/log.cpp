#include "log.hpp"
#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <psp2/io/stat.h>
#include <psp2/kernel/clib.h>
#include "paths.hpp"

namespace gf {

void logLine(const char* format, ...) {
    static std::mutex lock;
    static FILE* file = nullptr;
    std::lock_guard<std::mutex> guard(lock);
    if (!file) {
        sceIoMkdir("ux0:data", 0777);
        sceIoMkdir("ux0:data/godfield-vita", 0777);
        file = fopen(GODFIELD_DATA "log.txt", "w");
    }
    char line[512];
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(line, sizeof(line), format, arguments);
    va_end(arguments);
    sceClibPrintf("[godfield] %s\n", line);
    if (!file) return;
    const auto write = [&] { return fprintf(file, "%s\n", line) >= 0 && fflush(file) == 0; }; // the last line before a crash is the one that matters
    if (write()) return;
    // The console closes files while it sleeps.
    fclose(file);
    file = fopen(GODFIELD_DATA "log.txt", "a");
    if (file) write();
}

} // namespace gf

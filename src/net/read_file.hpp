#pragma once

#include <fcntl.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

namespace gf {

/** A whole file in one go. Streams ask the SD card for a kilobyte at a time, which takes seconds for a font. */
inline std::string readFile(const std::string& path) {
    std::string data;
    const int file = open(path.c_str(), O_RDONLY);
    if (file < 0) return data;
    struct stat info {};
    if (fstat(file, &info) == 0 && info.st_size > 0) {
        data.resize(static_cast<size_t>(info.st_size));
        size_t at = 0;
        while (at < data.size()) {
            const ssize_t count = read(file, data.data() + at, data.size() - at);
            if (count <= 0) break;
            at += static_cast<size_t>(count);
        }
        data.resize(at);
    }
    close(file);
    return data;
}

} // namespace gf

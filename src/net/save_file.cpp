#include "save_file.hpp"
#include <algorithm>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include "read_file.hpp"

namespace gf {

std::atomic<int> longestSaveMs{0};

static constexpr size_t BLOCK = 4096;

static void makeParents(const std::string& path) {
    for (size_t at = path.find('/', 1); at != std::string::npos; at = path.find('/', at + 1)) {
        const std::string folder = path.substr(0, at);
        if (folder.back() != ':') mkdir(folder.c_str(), 0777);
    }
}

static void writeFile(const std::string& path, std::string text) {
    const std::string old = readFile(path);
    text.resize((std::max(old.size(), text.size()) + BLOCK - 1) / BLOCK * BLOCK, ' ');
    if (text == old) return;
    int file = open(path.c_str(), O_WRONLY);
    if (file < 0) {
        makeParents(path);
        file = open(path.c_str(), O_WRONLY | O_CREAT, 0666);
        if (file < 0) return;
    }
    for (size_t at = 0; at < text.size();) {
        const ssize_t count = write(file, text.data() + at, text.size() - at);
        if (count <= 0) break;
        at += static_cast<size_t>(count);
    }
    close(file);
}

void saveFile(const std::string& path, const std::string& text) {
    writeFile(path, text);
}

void finishSaves() {}

} // namespace gf

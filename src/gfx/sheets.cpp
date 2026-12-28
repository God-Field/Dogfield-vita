#include "gfx/sheets.hpp"
#include <chrono>
#include <fcntl.h>
#include <png.h>
#include <thread>
#include <unistd.h>
#include "net/read_file.hpp"
#include "platform/log.hpp"

namespace gf {

const Sheets::Sheet* Sheets::add(const std::string& path) {
    // Its size is at the same place in every PNG file.
    uint8_t head[24]{};
    const int file = open(path.c_str(), O_RDONLY);
    const bool isRead = file >= 0 && read(file, head, sizeof head) == static_cast<ssize_t>(sizeof head);
    if (file >= 0) close(file);
    const auto number = [&](int at) { return head[at] << 24 | head[at + 1] << 16 | head[at + 2] << 8 | head[at + 3]; };
    Sheet& sheet = sheets_.emplace_back();
    sheet.path = path;
    if (isRead) sheet.width = number(16), sheet.height = number(20);
    if (sheet.width > 0 && sheet.width <= 4096 && sheet.height > 0 && sheet.height <= 4096) sheet.texture = gpu::create(sheet.width, sheet.height, false);
    if (!sheet.texture) {
        logLine("Cannot load %s", path.c_str());
        sheet.isOver = true;
    }
    return &sheet;
}

void Sheets::start() {
    // Reading and unpacking take turns, so two of them are nearly twice as fast.
    for (auto& worker : workers_) worker.start([this] { run(); });
}

void Sheets::run() {
    while (!isStopped_) {
        const size_t at = next_++;
        if (at >= sheets_.size()) return;
        Sheet& sheet = sheets_[at];
        if (!sheet.texture) continue;
        const std::string data = readFile(sheet.path);
        png_image image{};
        image.version = PNG_IMAGE_VERSION;
        bool isGood = png_image_begin_read_from_memory(&image, data.data(), data.size()) && static_cast<int>(image.width) == sheet.width && static_cast<int>(image.height) == sheet.height;
        if (isGood) {
            image.format = PNG_FORMAT_RGBA;
            int stride = 0;
            uint8_t* pixels = gpu::pixels(sheet.texture, stride);
            isGood = png_image_finish_read(&image, nullptr, pixels, stride, nullptr);
        }
        if (!isGood) logLine("Cannot read %s: %s", sheet.path.c_str(), image.message);
        png_image_free(&image);
        sheet.isReady = isGood;
        sheet.isOver = true;
    }
}

void Sheets::waitFor(const Sheet* sheet) const {
    while (sheet && !sheet->isOver) std::this_thread::sleep_for(std::chrono::milliseconds(2));
}

void Sheets::shutdown() {
    isStopped_ = true;
    for (auto& worker : workers_) worker.join();
    for (auto& sheet : sheets_) gpu::destroy(sheet.texture);
    sheets_.clear();
}

} // namespace gf

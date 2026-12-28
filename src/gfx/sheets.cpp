#include "gfx/sheets.hpp"
#include <chrono>
#include <csetjmp>
#include <fcntl.h>
#include <cstdio>
#include <cstring>
#include <jpeglib.h>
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

static bool readAlpha(const std::string& path, int width, int height, std::vector<uint8_t>& alpha) {
    const std::string data = readFile(path);
    png_image image{};
    image.version = PNG_IMAGE_VERSION;
    bool isGood = png_image_begin_read_from_memory(&image, data.data(), data.size()) && static_cast<int>(image.width) == width && static_cast<int>(image.height) == height;
    if (isGood) {
        image.format = PNG_FORMAT_GRAY;
        alpha.resize(static_cast<size_t>(width) * height);
        isGood = png_image_finish_read(&image, nullptr, alpha.data(), width, nullptr);
    }
    png_image_free(&image);
    return isGood;
}

struct JpegProblem { jpeg_error_mgr manager; jmp_buf back; };

/** Nothing in here may need a destructor, because an error jumps out of it. */
static bool readColors(const std::string& data, const std::vector<uint8_t>& alpha, std::vector<uint8_t>& row, uint8_t* pixels, int stride, int width, int height) {
    jpeg_decompress_struct jpeg;
    JpegProblem problem;
    jpeg.err = jpeg_std_error(&problem.manager);
    problem.manager.error_exit = [](j_common_ptr info) { longjmp(reinterpret_cast<JpegProblem*>(info->err)->back, 1); };
    problem.manager.output_message = [](j_common_ptr) {};
    if (setjmp(problem.back)) {
        jpeg_destroy_decompress(&jpeg);
        return false;
    }
    jpeg_create_decompress(&jpeg);
    jpeg_mem_src(&jpeg, reinterpret_cast<const unsigned char*>(data.data()), static_cast<unsigned long>(data.size()));
    jpeg_read_header(&jpeg, TRUE);
    jpeg.out_color_space = JCS_EXT_RGBA;
    jpeg_start_decompress(&jpeg);
    const bool isGood = static_cast<int>(jpeg.output_width) == width && static_cast<int>(jpeg.output_height) == height;
    while (isGood && jpeg.output_scanline < jpeg.output_height) {
        const size_t y = jpeg.output_scanline;
        JSAMPROW line = row.data();
        jpeg_read_scanlines(&jpeg, &line, 1);
        const uint8_t* cover = alpha.data() + y * static_cast<size_t>(width);
        for (int x = 0; x < width; ++x) line[x * 4 + 3] = cover[x];
        std::memcpy(pixels + y * static_cast<size_t>(stride), line, static_cast<size_t>(width) * 4); // the memory of the GPU is slow to read
    }
    if (isGood) jpeg_finish_decompress(&jpeg);
    jpeg_destroy_decompress(&jpeg);
    return isGood;
}

/** The colours are in a JPEG file, and how much each pixel covers in a PNG file beside it. Together they take a third of one PNG. */
static bool load(const Sheets::Sheet& sheet) {
    std::vector<uint8_t> alpha, row(static_cast<size_t>(sheet.width) * 4);
    if (!readAlpha(sheet.path, sheet.width, sheet.height, alpha)) return false;
    const std::string colors = readFile(sheet.path.substr(0, sheet.path.size() - 3) + "jpg");
    int stride = 0;
    uint8_t* pixels = gpu::pixels(sheet.texture, stride);
    return !colors.empty() && readColors(colors, alpha, row, pixels, stride, sheet.width, sheet.height);
}

void Sheets::run() {
    while (!isStopped_) {
        const size_t at = next_++;
        if (at >= sheets_.size()) return;
        Sheet& sheet = sheets_[at];
        if (!sheet.texture) continue;
        const bool isGood = load(sheet);
        if (!isGood) logLine("Cannot read %s", sheet.path.c_str());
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

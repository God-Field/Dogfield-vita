#include "image_decode.hpp"
#include <algorithm>
#include <cmath>
#include <memory>

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#define SIMPLEWEBP_IMPLEMENTATION
#define SIMPLEWEBP_DISABLE_STDIO
#include "simplewebp.h"
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_NO_STDIO
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#include "stb_image.h"
#pragma GCC diagnostic pop

namespace gf {

static constexpr size_t LARGEST_SIDE = 1024; // the memory of the console is small

static std::optional<Pixels> decodeWebp(const std::string& data) {
    simplewebp* picture = nullptr;
    if (simplewebp_load_from_memory(const_cast<char*>(data.data()), data.size(), nullptr, &picture) != SIMPLEWEBP_NO_ERROR) return std::nullopt;
    const std::unique_ptr<simplewebp, decltype(&simplewebp_unload)> owner(picture, simplewebp_unload);
    size_t width = 0, height = 0;
    simplewebp_get_dimensions(picture, &width, &height);
    if (!width || !height || width > LARGEST_SIDE || height > LARGEST_SIDE) return std::nullopt;
    Pixels pixels{static_cast<int>(width), static_cast<int>(height), std::vector<uint8_t>(width * height * 4)};
    if (simplewebp_decode(picture, pixels.bytes.data(), nullptr) != SIMPLEWEBP_NO_ERROR) return std::nullopt;
    return pixels;
}

static std::optional<Pixels> decodeOther(const std::string& data) {
    const auto* bytes = reinterpret_cast<const stbi_uc*>(data.data());
    int width = 0, height = 0, channels = 0;
    if (!stbi_info_from_memory(bytes, static_cast<int>(data.size()), &width, &height, &channels)) return std::nullopt;
    if (width <= 0 || height <= 0 || width > static_cast<int>(LARGEST_SIDE) || height > static_cast<int>(LARGEST_SIDE)) return std::nullopt;
    const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> loaded(stbi_load_from_memory(bytes, static_cast<int>(data.size()), &width, &height, &channels, 4), stbi_image_free);
    if (!loaded) return std::nullopt;
    return Pixels{width, height, std::vector<uint8_t>(loaded.get(), loaded.get() + width * height * 4)};
}

/** Every new pixel is the mean of the old ones under it, and those that are clear do not colour it. */
static Pixels fit(const Pixels& from, int width, int height) {
    Pixels to{width, height, std::vector<uint8_t>(static_cast<size_t>(width) * height * 4)};
    const float scale = std::max({static_cast<float>(from.width) / width, static_cast<float>(from.height) / height});
    const int innerWidth = std::clamp(static_cast<int>(std::lround(from.width / scale)), 1, width), innerHeight = std::clamp(static_cast<int>(std::lround(from.height / scale)), 1, height);
    const int left = (width - innerWidth) / 2, top = (height - innerHeight) / 2;
    const float stepX = static_cast<float>(from.width) / innerWidth, stepY = static_cast<float>(from.height) / innerHeight;
    for (int y = 0; y < innerHeight; ++y) {
        const float y0 = y * stepY, y1 = y0 + stepY;
        for (int x = 0; x < innerWidth; ++x) {
            const float x0 = x * stepX, x1 = x0 + stepX;
            float sums[4] = {}, area = 0;
            for (int row = static_cast<int>(y0); row < from.height && row < y1; ++row) {
                const float high = std::min(y1, row + 1.0f) - std::max(y0, static_cast<float>(row));
                for (int column = static_cast<int>(x0); column < from.width && column < x1; ++column) {
                    const float weight = high * (std::min(x1, column + 1.0f) - std::max(x0, static_cast<float>(column)));
                    if (weight <= 0) continue;
                    const uint8_t* pixel = &from.bytes[(static_cast<size_t>(row) * from.width + column) * 4];
                    for (int i = 0; i < 3; ++i) sums[i] += weight * pixel[3] * pixel[i];
                    sums[3] += weight * pixel[3];
                    area += weight;
                }
            }
            uint8_t* pixel = &to.bytes[(static_cast<size_t>(y + top) * width + x + left) * 4];
            if (sums[3] > 0) for (int i = 0; i < 3; ++i) pixel[i] = static_cast<uint8_t>(std::lround(std::min(255.0f, sums[i] / sums[3])));
            if (area > 0) pixel[3] = static_cast<uint8_t>(std::lround(std::min(255.0f, sums[3] / area)));
        }
    }
    return to;
}

std::optional<Pixels> decodeImage(const std::string& data, int width, int height) {
    const bool isWebp = data.size() > 12 && data.compare(0, 4, "RIFF") == 0 && data.compare(8, 4, "WEBP") == 0;
    const auto pixels = isWebp ? decodeWebp(data) : decodeOther(data);
    if (!pixels) return std::nullopt;
    return fit(*pixels, width, height);
}

} // namespace gf

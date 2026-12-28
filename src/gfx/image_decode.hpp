#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace gf {

/** Pixels from left to right and top to bottom, as red, green, blue and alpha bytes. */
struct Pixels {
    int width = 0, height = 0;
    std::vector<uint8_t> bytes;
};

/** Reads a WebP, PNG or JPEG picture and fits it into the middle of this size. Nothing for anything else, or a broken one. */
std::optional<Pixels> decodeImage(const std::string& data, int width, int height);

} // namespace gf

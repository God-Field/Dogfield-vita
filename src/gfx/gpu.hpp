#pragma once

#include <cstdint>
#include <string>

namespace gf {

inline constexpr int SCREEN_W = 960, SCREEN_H = 544;

/** 0xRRGGBB to 0xAABBGGRR, which is how both the Vita and this app keep colours. */
constexpr uint32_t rgb(uint32_t c, uint8_t alpha = 255) {
    return (static_cast<uint32_t>(alpha) << 24) | ((c & 0xFF) << 16) | (c & 0xFF00) | ((c >> 16) & 0xFF);
}
constexpr uint32_t faded(uint32_t color, float alpha) {
    const float a = static_cast<float>(color >> 24) * (alpha < 0 ? 0 : alpha > 1 ? 1 : alpha);
    return (color & 0xFFFFFF) | (static_cast<uint32_t>(a + 0.5f) << 24);
}

struct Texture;

/**
 * What draws triangles: the Vita's GPU (src/platform/gpu.cpp), or on the PC a program that fills an image
 * (src/host/gpu.cpp). Everything above it is the same on both, so a screenshot of the PC shows what the Vita draws.
 */
namespace gpu {

struct ColorVertex { float x, y; uint32_t color; };
struct TextureVertex { float x, y, u, v; }; // u and v from 0 to 1

bool init();
void shutdown();
void begin(uint32_t clearColor);
void end();
/** Waits for what was drawn before a texture goes away or changes. */
void finish();

Texture* create(int width, int height, bool isAlphaOnly);
/** Rows of 4 bytes per pixel, red first, or of 1 with only the alpha. */
void write(Texture* texture, int x, int y, int width, int height, const uint8_t* pixels, int stride);
void destroy(Texture* texture);
/** Where its rows are, for a thread that fills it before anything draws it. */
uint8_t* pixels(Texture* texture, int& stride);
/** How long the last frame waited for the GPU and the screen. */
float waitedMs();
int widthOf(const Texture* texture);
int heightOf(const Texture* texture);

/** Three vertices for each triangle. */
void draw(const ColorVertex* vertices, int count);
void draw(const Texture* texture, const TextureVertex* vertices, int count, uint32_t tint);

} // namespace gpu
} // namespace gf

#include "host/gpu.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>
#include <png.h>
#include "gfx/gpu.hpp"

namespace gf {

struct Texture {
    int width = 0, height = 0;
    std::vector<uint8_t> pixels; // 4 bytes each; those with only the alpha are white
    bool isAlphaOnly = false;
};

namespace gpu {

static std::vector<uint8_t> frame;
bool isPainting = true;

bool init() {
    frame.assign(static_cast<size_t>(SCREEN_W) * SCREEN_H * 4, 0);
    return true;
}
void shutdown() {}
void begin(uint32_t clearColor) {
    for (size_t i = 0; i < frame.size(); i += 4) std::memcpy(&frame[i], &clearColor, 4);
}
void end() {}
void finish() {}

Texture* create(int width, int height, bool isAlphaOnly) {
    return new Texture{width, height, std::vector<uint8_t>(static_cast<size_t>(width) * height * 4), isAlphaOnly};
}

void write(Texture* texture, int x, int y, int width, int height, const uint8_t* pixels, int stride) {
    for (int row = 0; row < height; ++row) {
        uint8_t* to = &texture->pixels[(static_cast<size_t>(y + row) * texture->width + x) * 4];
        const uint8_t* from = pixels + row * stride;
        if (!texture->isAlphaOnly) std::memcpy(to, from, static_cast<size_t>(width) * 4);
        else for (int i = 0; i < width; ++i) {
            to[i * 4] = to[i * 4 + 1] = to[i * 4 + 2] = 255;
            to[i * 4 + 3] = from[i];
        }
    }
}

void destroy(Texture* texture) { delete texture; }

uint8_t* pixels(Texture* texture, int& stride) {
    stride = texture->width * 4;
    return reinterpret_cast<uint8_t*>(texture->pixels.data());
}
float waitedMs() { return 0; }

int widthOf(const Texture* texture) { return texture->width; }
int heightOf(const Texture* texture) { return texture->height; }

bool saveFrame(const std::string& path) {
    png_image image{};
    image.version = PNG_IMAGE_VERSION;
    image.width = SCREEN_W;
    image.height = SCREEN_H;
    image.format = PNG_FORMAT_RGBA;
    return png_image_write_to_file(&image, path.c_str(), 0, frame.data(), 0, nullptr) != 0;
}

/** Calls `shade(x, y, weights)` for the pixels whose middle is in the triangle. Shared edges belong to one of both. */
template <typename Vertex, typename Shade>
static void fill(const Vertex& a, const Vertex& b0, const Vertex& c0, const Shade& shade) {
    const Vertex *b = &b0, *c = &c0;
    float area = (b->x - a.x) * (c->y - a.y) - (b->y - a.y) * (c->x - a.x);
    const bool isSwapped = area < 0;
    if (isSwapped) {
        std::swap(b, c);
        area = -area;
    }
    if (!(area > 1e-6f)) return;
    const int left = std::max(0, static_cast<int>(std::floor(std::min({a.x, b->x, c->x})))), right = std::min(SCREEN_W - 1, static_cast<int>(std::ceil(std::max({a.x, b->x, c->x}))));
    const int top = std::max(0, static_cast<int>(std::floor(std::min({a.y, b->y, c->y})))), bottom = std::min(SCREEN_H - 1, static_cast<int>(std::ceil(std::max({a.y, b->y, c->y}))));
    const auto edge = [](const Vertex& p, const Vertex& q, float x, float y) { return (q.x - p.x) * (y - p.y) - (q.y - p.y) * (x - p.x); };
    const auto owns = [](const Vertex& p, const Vertex& q) { return (p.y == q.y && q.x > p.x) || q.y < p.y; };
    const bool o0 = owns(*b, *c), o1 = owns(*c, a), o2 = owns(a, *b);
    for (int y = top; y <= bottom; ++y) for (int x = left; x <= right; ++x) {
        const float px = static_cast<float>(x) + 0.5f, py = static_cast<float>(y) + 0.5f;
        const float w0 = edge(*b, *c, px, py), w1 = edge(*c, a, px, py), w2 = edge(a, *b, px, py);
        if (w0 < 0 || w1 < 0 || w2 < 0 || (w0 == 0 && !o0) || (w1 == 0 && !o1) || (w2 == 0 && !o2)) continue;
        const float wb = w1 / area, wc = w2 / area;
        shade(x, y, w0 / area, isSwapped ? wc : wb, isSwapped ? wb : wc);
    }
}

static void blend(int x, int y, const float* color) {
    uint8_t* to = &frame[(static_cast<size_t>(y) * SCREEN_W + x) * 4];
    const float alpha = std::clamp(color[3] / 255.0f, 0.0f, 1.0f);
    for (int i = 0; i < 3; ++i) to[i] = static_cast<uint8_t>(std::clamp(color[i] * alpha + to[i] * (1 - alpha), 0.0f, 255.0f) + 0.5f);
}

void draw(const ColorVertex* v, int count) {
    if (!isPainting) return;
    for (int at = 0; at + 2 < count; at += 3, v += 3) {
        fill(v[0], v[1], v[2], [&](int x, int y, float a, float b, float c) {
            float color[4];
            for (int i = 0; i < 4; ++i) color[i] = a * static_cast<float>(v[0].color >> (8 * i) & 255) + b * static_cast<float>(v[1].color >> (8 * i) & 255) + c * static_cast<float>(v[2].color >> (8 * i) & 255);
            blend(x, y, color);
        });
    }
}

void draw(const Texture* texture, const TextureVertex* v, int count, uint32_t tint) {
    if (!texture || !isPainting) return;
    const auto texel = [texture](int x, int y) {
        return &texture->pixels[(static_cast<size_t>(std::clamp(y, 0, texture->height - 1)) * texture->width + std::clamp(x, 0, texture->width - 1)) * 4];
    };
    for (int at = 0; at + 2 < count; at += 3, v += 3) {
        fill(v[0], v[1], v[2], [&](int x, int y, float a, float b, float c) {
            const float u = (a * v[0].u + b * v[1].u + c * v[2].u) * static_cast<float>(texture->width) - 0.5f;
            const float w = (a * v[0].v + b * v[1].v + c * v[2].v) * static_cast<float>(texture->height) - 0.5f;
            const int left = static_cast<int>(std::floor(u)), top = static_cast<int>(std::floor(w));
            const float fx = u - static_cast<float>(left), fy = w - static_cast<float>(top);
            const uint8_t *p = texel(left, top), *q = texel(left + 1, top), *r = texel(left, top + 1), *s = texel(left + 1, top + 1);
            float color[4];
            for (int i = 0; i < 4; ++i) color[i] = ((p[i] * (1 - fx) + q[i] * fx) * (1 - fy) + (r[i] * (1 - fx) + s[i] * fx) * fy) * static_cast<float>(tint >> (8 * i) & 255) / 255.0f;
            blend(x, y, color);
        });
    }
}

} // namespace gpu
} // namespace gf

#include "gfx/gpu.hpp"
#include <cstring>
#include <psp2/kernel/processmgr.h>
#include <vita2d.h>
#include "platform/log.hpp"

namespace gf {

struct Texture {
    vita2d_texture* data = nullptr;
    int width = 0, height = 0, bytes = 4;
};

namespace gpu {

static float waited = 0;

/**
 * The vertices of a frame. vita2d has one place for them, and starts at its beginning in every frame, although the GPU can still be
 * drawing the two frames before. So each of three frames in turn gets a part of its own.
 */
static constexpr unsigned FRAME_BYTES = 3 * 1024 * 1024, FRAMES = 3;
static unsigned frameNumber = 0, usedBytes = 0;

bool init() {
    return vita2d_init_advanced(FRAMES * FRAME_BYTES + 4096) >= 0;
}

void shutdown() {
    vita2d_wait_rendering_done();
    vita2d_fini();
}

void begin(uint32_t clearColor) {
    vita2d_set_clear_color(clearColor);
    vita2d_start_drawing();
    frameNumber = (frameNumber + 1) % FRAMES;
    usedBytes = 0;
    if (frameNumber) vita2d_pool_malloc(frameNumber * FRAME_BYTES); // the parts of the others
    vita2d_clear_screen();
}

void end() {
    const uint64_t since = sceKernelGetProcessTimeWide();
    vita2d_end_drawing();
    vita2d_common_dialog_update(); // the keyboard
    vita2d_swap_buffers();
    waited = static_cast<float>(sceKernelGetProcessTimeWide() - since) / 1000;
}

float waitedMs() { return waited; }

void finish() { vita2d_wait_rendering_done(); }

static Texture* wrap(vita2d_texture* data, int bytes) {
    if (!data) return nullptr;
    vita2d_texture_set_filters(data, SCE_GXM_TEXTURE_FILTER_LINEAR, SCE_GXM_TEXTURE_FILTER_LINEAR);
    return new Texture{data, static_cast<int>(vita2d_texture_get_width(data)), static_cast<int>(vita2d_texture_get_height(data)), bytes};
}

Texture* create(int width, int height, bool isAlphaOnly) {
    auto* data = vita2d_create_empty_texture_format(static_cast<unsigned>(width), static_cast<unsigned>(height),
        isAlphaOnly ? SCE_GXM_TEXTURE_FORMAT_U8_R111 : SCE_GXM_TEXTURE_FORMAT_A8B8G8R8);
    if (!data) {
        logLine("No memory for a texture of %d x %d", width, height);
        return nullptr;
    }
    std::memset(vita2d_texture_get_datap(data), 0, vita2d_texture_get_stride(data) * static_cast<unsigned>(height));
    return wrap(data, isAlphaOnly ? 1 : 4);
}

void write(Texture* texture, int x, int y, int width, int height, const uint8_t* pixels, int stride) {
    const auto rowBytes = vita2d_texture_get_stride(texture->data);
    auto* to = static_cast<uint8_t*>(vita2d_texture_get_datap(texture->data)) + static_cast<unsigned>(y) * rowBytes + x * texture->bytes;
    for (int row = 0; row < height; ++row) std::memcpy(to + static_cast<unsigned>(row) * rowBytes, pixels + row * stride, static_cast<size_t>(width * texture->bytes));
}

void destroy(Texture* texture) {
    if (!texture) return;
    vita2d_free_texture(texture->data);
    delete texture;
}

uint8_t* pixels(Texture* texture, int& stride) {
    stride = static_cast<int>(vita2d_texture_get_stride(texture->data));
    return static_cast<uint8_t*>(vita2d_texture_get_datap(texture->data));
}
int widthOf(const Texture* texture) { return texture->width; }
int heightOf(const Texture* texture) { return texture->height; }

template <typename Vertex>
static Vertex* room(int count) {
    const unsigned bytes = static_cast<unsigned>(count) * sizeof(Vertex);
    if (usedBytes + bytes > FRAME_BYTES) return nullptr;
    usedBytes += bytes;
    return static_cast<Vertex*>(vita2d_pool_memalign(bytes, sizeof(float)));
}

void draw(const ColorVertex* vertices, int count) {
    auto* to = count > 0 ? room<vita2d_color_vertex>(count) : nullptr;
    if (!to) return;
    for (int i = 0; i < count; ++i) to[i] = {vertices[i].x, vertices[i].y, 0.5f, vertices[i].color};
    vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLES, to, static_cast<size_t>(count));
}

void draw(const Texture* texture, const TextureVertex* vertices, int count, uint32_t tint) {
    auto* to = texture && count > 0 ? room<vita2d_texture_vertex>(count) : nullptr;
    if (!to) return;
    for (int i = 0; i < count; ++i) to[i] = {vertices[i].x, vertices[i].y, 0.5f, vertices[i].u, vertices[i].v};
    vita2d_draw_array_textured(texture->data, SCE_GXM_PRIMITIVE_TRIANGLES, to, static_cast<size_t>(count), tint);
}

} // namespace gpu
} // namespace gf

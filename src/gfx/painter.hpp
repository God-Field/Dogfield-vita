#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vita2d.h>

namespace gf {

inline constexpr int SCREEN_W = 960, SCREEN_H = 544;

/** 0xRRGGBB to the 0xAABBGGRR of vita2d. */
constexpr uint32_t rgb(uint32_t c, uint8_t alpha = 255) {
    return (static_cast<uint32_t>(alpha) << 24) | ((c & 0xFF) << 16) | (c & 0xFF00) | ((c >> 16) & 0xFF);
}

enum class Align { Left, Center, Right };

struct TextStyle {
    int size = 20; // in pixels
    uint32_t color = rgb(0x4f4f4f);
    bool bold = false;
    Align align = Align::Left;
};

/** Draws the sprites of assets/gfx/manifest.json, text and shapes. Later parts cover earlier ones. */
class Painter {
public:
    bool init();
    void shutdown();

    /** Chooses the shapes of the Chinese letters, which differ between the languages. */
    void setLanguage(const std::string& language);

    void beginFrame();
    void endFrame();

    void rect(float x, float y, float w, float h, uint32_t color) const;
    void round(float x, float y, float w, float h, float radius, uint32_t color) const;

    bool hasSprite(const std::string& key) const { return sprites_.contains(key); }
    void sprite(const std::string& key, float x, float y, float w, float h, uint32_t tint = 0xFFFFFFFF) const;
    /** Turned around the point x, y in its middle, in degrees. */
    void turned(const std::string& key, float x, float y, float w, float h, float degrees, uint32_t tint = 0xFFFFFFFF) const;

    /** One line in a box: in the middle of its height, and smaller when it would be too wide. */
    void text(const std::string& text, float x, float y, float w, float h, TextStyle style) const;
    int width(const std::string& text, int size, bool bold) const;

private:
    struct Sprite {
        vita2d_texture* sheet = nullptr;
        float x = 0, y = 0, w = 0, h = 0;
    };
    std::unordered_map<std::string, vita2d_texture*> sheets_;
    std::unordered_map<std::string, Sprite> sprites_;
    vita2d_font* fonts_[2]{};      // Roboto, regular and bold
    vita2d_pvf* asian_ = nullptr;  // the firmware's, for what Roboto does not have
    std::string asianName_;
};

} // namespace gf

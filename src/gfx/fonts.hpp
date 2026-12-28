#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include "gfx/gpu.hpp"

namespace gf {

/** The next letter of a UTF-8 text, or 0 at its end. */
char32_t nextLetter(std::string_view text, size_t& at);
bool isWide(char32_t letter);

/**
 * DejaVu Sans, whose letters are as wide as those of Meiryo, the font that the web client asks for. Noto Sans fills in
 * what it does not have. The letters are drawn once and kept on sheets.
 */
class Fonts {
public:
    static constexpr int SUBPIXELS = 4;
    struct Glyph {
        const Texture* sheet = nullptr; // nothing for a space
        int x = 0, y = 0, width = 0, height = 0; // on the sheet
        int left = 0, top = 0;                   // from the pen and the baseline
    };
    /** A letter with its place, for a size of 1. */
    struct Placed { int face; uint32_t index; float x; }; // a face beyond the files is made bold
    struct Line {
        std::vector<Placed> letters;
        float width = 0.0f;
    };
    static constexpr float ASCENT = 0.928f, DESCENT = 0.236f;

    Fonts();
    ~Fonts();
    bool init();
    void shutdown();
    /** Chooses the shapes of the Chinese letters, which differ between the languages. */
    void setLanguage(const std::string& language);

    const Line& layout(std::string_view text, bool isBold);
    float width(std::string_view text, bool isBold) { return layout(text, isBold).width; }
    /** `subpixel` counts quarters of a pixel to the right. */
    const Glyph& glyph(int face, uint32_t index, float size, int subpixel);
    /** Call it between two frames. */
    void trim();
    static constexpr int SHEET = 1024;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace gf

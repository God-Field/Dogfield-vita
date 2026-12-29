#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include "gfx/fonts.hpp"
#include "gfx/gpu.hpp"
#include "gfx/pictures.hpp"
#include "gfx/sheets.hpp"

namespace gf {

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    float right() const { return x + w; }
    float bottom() const { return y + h; }
    float cx() const { return x + w / 2; }
    float cy() const { return y + h / 2; }
    bool contains(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
    Rect inset(float by) const { return {x + by, y + by, w - 2 * by, h - 2 * by}; }
    Rect inset(float across, float down) const { return {x + across, y + down, w - 2 * across, h - 2 * down}; }
    Rect moved(float dx, float dy) const { return {x + dx, y + dy, w, h}; }
};

enum class Align { Left, Center, Right };

struct Type {
    float size = 20;
    uint32_t color = rgb(0x4f4f4f);
    bool isBold = false;
    Align align = Align::Center;
};

/** Part of a text with its own look. */
struct Span {
    std::string text;
    uint32_t color = 0; // 0 for that of the whole text
    bool isBold = false;
};
using RichLine = std::vector<Span>;

/**
 * Draws in the pixels of the web client's design, which `begin` scales to the screen. Later parts cover earlier ones.
 * Shapes have smooth edges, and boxes and text stand on whole pixels of the screen unless they are moving.
 */
class Canvas {
public:
    struct Matrix { float a = 1, b = 0, c = 0, d = 1, e = 0, f = 0; };
    /** Puts back everything that was moved, turned, faded or clipped since. */
    class Saved {
    public:
        explicit Saved(Canvas& canvas) : canvas_(canvas), state_(canvas.state_) {}
        ~Saved() { canvas_.state_ = state_; }
        Saved(const Saved&) = delete;
        Saved& operator=(const Saved&) = delete;
    private:
        friend class Canvas;
        Canvas& canvas_;
        struct State { Matrix matrix; Rect clip; float alpha = 1; float textScale = 1; bool isMoving = false; } state_;
    };

    bool init();
    void shutdown();
    void setLanguage(const std::string& language) { fonts_.setLanguage(language); }
    Pictures& pictures() { return pictures_; }

    void begin(uint32_t clearColor);
    void end();

    void translate(float x, float y);
    /** Text is drawn anew for this size. For something that grows, use zoomAt. */
    void resize(float scale);
    void zoomAt(float x, float y, float scaleX, float scaleY);
    void zoomAt(float x, float y, float scale) { zoomAt(x, y, scale, scale); }
    void turnAt(float x, float y, float degrees);
    /** Moves without snapping to whole pixels. */
    void slide(float x, float y);
    void fade(float alpha) { state_.alpha *= alpha; }
    float alpha() const { return state_.alpha; }
    void clip(const Rect& area);
    /** Where something is on the screen, in its pixels. */
    Rect onScreen(const Rect& area) const;
    /** The part of the screen that is not clipped. */
    Rect clipped() const { return state_.clip; }

    void rect(const Rect& box, uint32_t color);
    void rectDown(const Rect& box, uint32_t top, uint32_t bottom);
    void round(const Rect& box, float radius, uint32_t color);
    void round(const Rect& box, const std::array<float, 4>& radii, uint32_t color); // from the upper left, clockwise
    /** A line along the inside of the edge. */
    void border(const Rect& box, float radius, float width, uint32_t color);
    void circle(float x, float y, float radius, uint32_t color) { round({x - radius, y - radius, 2 * radius, 2 * radius}, radius, color); }
    /** Part of a ring, from the top and clockwise in degrees. */
    void arc(float x, float y, float radius, float width, float from, float to, uint32_t color);
    /** A shape without dents, clockwise. */
    void shape(const std::vector<std::pair<float, float>>& points, uint32_t color);
    void line(float x0, float y0, float x1, float y1, float width, uint32_t color);
    /** Becomes clear over `blur` pixels outside of the box. */
    void glow(const Rect& box, float radius, float blur, uint32_t color);

    /** Until everything is loaded, for the tests. */
    void waitForSheets() const { for (const auto* sheet : all_) sheets_.waitFor(sheet); }
    bool hasSprite(const std::string& key);
    /** False when it is not there, or not yet. */
    bool sprite(const std::string& key, const Rect& box, uint32_t tint = 0xFFFFFFFF);
    /** Cuts off what does not have the shape of the box. */
    bool cover(const std::string& key, const Rect& box, uint32_t tint = 0xFFFFFFFF);

    float width(std::string_view text, float size, bool isBold) { return fonts_.width(text, isBold) * size; }
    /** The largest whole size at which a text is narrower than this, but not less than 11, as in the web client. */
    float fitted(std::string_view text, float size, bool isBold, float width);
    /** One line in the middle of the height of a box. */
    void text(std::string_view text, const Rect& box, const Type& type);
    void fit(std::string_view text, const Rect& box, Type type);
    /** With lines around the letters. */
    void outlined(std::string_view text, const Rect& box, Type type, uint32_t outline, float width);

    /** Reads <br>, <b> and <span style="color: ...">. */
    static std::vector<RichLine> parse(std::string_view markup);
    std::vector<RichLine> wrap(const std::vector<RichLine>& lines, float width, float size, bool isBold);
    float width(const RichLine& line, float size, bool isBold);
    void rich(const RichLine& line, const Rect& box, const Type& type);
    /** All lines from the top of the box. Returns their height. */
    float paragraph(const std::vector<RichLine>& lines, const Rect& box, const Type& type, float lineHeight);
    /** Lines that become smaller together until the longest is narrower than the box, in the middle of its height. */
    void fitRich(std::string_view markup, const Rect& box, Type type, float lineHeight = 0);

private:
    friend class Saved;
    struct Sprite { const Sheets::Sheet* sheet = nullptr; float x = 0, y = 0, w = 0, h = 0; };
    Saved::State state_;
    float base_ = 1;
    Fonts fonts_;
    Pictures pictures_;
    Sheets sheets_;
    std::unordered_map<std::string, std::vector<Sprite>> sprites_; // in all sizes, the largest first

    std::vector<const Sheets::Sheet*> all_;

    std::vector<gpu::ColorVertex> colored_;
    std::vector<gpu::TextureVertex> textured_;
    const Texture* texture_ = nullptr;
    uint32_t tint_ = 0;

    void flush();
    void emit(const gpu::ColorVertex& a, const gpu::ColorVertex& b, const gpu::ColorVertex& c);
    void quad(const Texture* texture, uint32_t tint, const gpu::TextureVertex (&corners)[4]);
    void quad(const gpu::ColorVertex (&corners)[4]);
    std::pair<float, float> apply(float x, float y) const;
    Rect snapped(const Rect& box) const;
    float pixelScale() const;
    using Outline = std::vector<std::pair<float, float>>;
    /** How finely a corner of this radius has to be drawn, to be less than a fifth of a pixel wrong. */
    int stepsOf(float radius) const;
    Outline outlineOf(const Rect& box, const std::array<float, 4>& radii, int steps) const;
    void ring(const Outline& outer, const Outline& inner, uint32_t outerColor, uint32_t innerColor);
    void convex(const Outline& points, uint32_t color);
    /** Makes room for this many corners of triangles, and returns how many there were. */
    size_t startColored(size_t count, gpu::ColorVertex*& to);
    bool picture(const std::string& key, const Rect& box, uint32_t tint, bool isCover);
    /** Draws letters from the left end of the baseline. */
    void letters(std::string_view text, float x, float baseline, float size, bool isBold, uint32_t color);
};

} // namespace gf

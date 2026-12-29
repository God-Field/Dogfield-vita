#include "canvas.hpp"
#include <algorithm>
#include <cmath>
#include "json.hpp"
#include "net/read_file.hpp"
#include "platform/log.hpp"
#include "platform/paths.hpp"

namespace gf {

static constexpr float SMALLEST = 11; // where the web client stops making a text smaller
static constexpr float PI = 3.14159265f;

bool Canvas::init() {
    const auto manifest = nlohmann::json::parse(readFile(GODFIELD_ASSETS "gfx/manifest.json"), nullptr, false);
    if (!manifest.is_object()) {
        logLine("assets/gfx/manifest.json cannot be read");
        return false;
    }
    // Home shows the first two, and the cards come before they are needed.
    std::vector<std::string> names{"ui_0", "screen_home", "screen_menu", "cards_0", "screen_room", "guardians_0"};
    for (const auto& [key, entry] : manifest.items()) {
        auto name = entry["sheet"].get<std::string>();
        if (std::find(names.begin(), names.end(), name) == names.end()) names.push_back(std::move(name));
    }
    std::unordered_map<std::string, const Sheets::Sheet*> sheets;
    for (const auto& name : names) all_.push_back(sheets[name] = sheets_.add(GODFIELD_ASSETS "gfx/" + name + ".png"));
    sheets_.start();
    for (const auto& [key, entry] : manifest.items()) {
        const auto* sheet = sheets[entry["sheet"].get<std::string>()];
        // `<key>@2` is the same picture in half the size.
        if (sheet->texture) sprites_[key.substr(0, key.find('@'))].push_back({sheet, entry["x"].get<float>(), entry["y"].get<float>(), entry["w"].get<float>(), entry["h"].get<float>()});
    }
    for (auto& [key, sizes] : sprites_) std::sort(sizes.begin(), sizes.end(), [](const Sprite& a, const Sprite& b) { return a.w > b.w; });
    const bool hasFonts = fonts_.init();
    for (int i = 0; i < 2; ++i) sheets_.waitFor(all_[i]);
    logLine("Graphics: %u sprites on %u sheets, fonts %s", static_cast<unsigned>(sprites_.size()), static_cast<unsigned>(all_.size()), hasFonts ? "yes" : "NO");
    return hasFonts && !sprites_.empty();
}

void Canvas::shutdown() {
    gpu::finish();
    pictures_.shutdown();
    fonts_.shutdown();
    sprites_.clear();
    all_.clear();
    sheets_.shutdown();
}

void Canvas::begin(uint32_t clearColor) {
    fonts_.trim();
    pictures_.update();
    state_ = {};
    state_.clip = {0, 0, SCREEN_W, SCREEN_H};
    gpu::begin(clearColor);
}

void Canvas::end() {
    flush();
    gpu::end();
}

// Where things are

static Canvas::Matrix times(const Canvas::Matrix& m, const Canvas::Matrix& n) {
    return {m.a * n.a + m.c * n.b, m.b * n.a + m.d * n.b, m.a * n.c + m.c * n.d, m.b * n.c + m.d * n.d, m.a * n.e + m.c * n.f + m.e, m.b * n.e + m.d * n.f + m.f};
}

void Canvas::translate(float x, float y) { state_.matrix = times(state_.matrix, {1, 0, 0, 1, x, y}); }
void Canvas::slide(float x, float y) {
    if (x == 0 && y == 0) return;
    translate(x, y);
    state_.isMoving = true;
}
void Canvas::resize(float scale) {
    state_.matrix = times(state_.matrix, {scale, 0, 0, scale, 0, 0});
    state_.textScale *= scale;
}
void Canvas::zoomAt(float x, float y, float scaleX, float scaleY) {
    if (scaleX == 1 && scaleY == 1) return;
    state_.matrix = times(state_.matrix, {scaleX, 0, 0, scaleY, x - x * scaleX, y - y * scaleY});
    state_.isMoving = true;
}
void Canvas::turnAt(float x, float y, float degrees) {
    if (degrees == 0) return;
    const float s = std::sin(degrees * PI / 180), c = std::cos(degrees * PI / 180);
    state_.matrix = times(state_.matrix, {c, s, -s, c, x - c * x + s * y, y - s * x - c * y});
    state_.isMoving = true;
}

std::pair<float, float> Canvas::apply(float x, float y) const {
    const auto& m = state_.matrix;
    return {m.a * x + m.c * y + m.e, m.b * x + m.d * y + m.f};
}

Rect Canvas::onScreen(const Rect& r) const {
    float left = 1e9f, top = 1e9f, right = -1e9f, bottom = -1e9f;
    for (const auto& [x, y] : {apply(r.x, r.y), apply(r.right(), r.y), apply(r.x, r.bottom()), apply(r.right(), r.bottom())}) {
        left = std::min(left, x), right = std::max(right, x), top = std::min(top, y), bottom = std::max(bottom, y);
    }
    return {left, top, right - left, bottom - top};
}

void Canvas::clip(const Rect& area) {
    const Rect r = onScreen(area);
    auto& c = state_.clip;
    const float left = std::max(c.x, std::round(r.x)), top = std::max(c.y, std::round(r.y));
    c = {left, top, std::max(0.0f, std::min(c.right(), std::round(r.right())) - left), std::max(0.0f, std::min(c.bottom(), std::round(r.bottom())) - top)};
}

float Canvas::pixelScale() const {
    const auto& m = state_.matrix;
    return std::sqrt(std::max(1e-6f, std::fabs(m.a * m.d - m.b * m.c)));
}

/** The box whose edges are on whole pixels, in the numbers of the design. */
Rect Canvas::snapped(const Rect& box) const {
    if (state_.isMoving) return box;
    const auto& m = state_.matrix;
    const float left = std::round(m.a * box.x + m.e), right = std::round(m.a * box.right() + m.e), top = std::round(m.d * box.y + m.f), bottom = std::round(m.d * box.bottom() + m.f);
    return {(left - m.e) / m.a, (top - m.f) / m.d, (right - left) / m.a, (bottom - top) / m.d};
}

// Triangles

void Canvas::flush() {
    if (!colored_.empty()) {
        gpu::draw(colored_.data(), static_cast<int>(colored_.size()));
        colored_.clear();
    }
    if (!textured_.empty()) {
        gpu::draw(texture_, textured_.data(), static_cast<int>(textured_.size()), tint_);
        textured_.clear();
    }
}

static gpu::ColorVertex between(const gpu::ColorVertex& a, const gpu::ColorVertex& b, float t) {
    uint32_t color = 0;
    for (int i = 0; i < 32; i += 8) color |= static_cast<uint32_t>(static_cast<float>(a.color >> i & 255) * (1 - t) + static_cast<float>(b.color >> i & 255) * t + 0.5f) << i;
    return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, color};
}
static gpu::TextureVertex between(const gpu::TextureVertex& a, const gpu::TextureVertex& b, float t) {
    return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.u + (b.u - a.u) * t, a.v + (b.v - a.v) * t};
}

/** Adds the part of a shape that is inside of the clip. The GPU of the Vita only clips blocks of 32 pixels by itself. */
template <typename Vertex>
static void addClipped(std::vector<Vertex>& out, const Vertex* points, int count, const Rect& clip) {
    float left = 1e9f, top = 1e9f, right = -1e9f, bottom = -1e9f;
    for (int i = 0; i < count; ++i) {
        left = std::min(left, points[i].x), right = std::max(right, points[i].x), top = std::min(top, points[i].y), bottom = std::max(bottom, points[i].y);
    }
    if (right <= clip.x || left >= clip.right() || bottom <= clip.y || top >= clip.bottom()) return;
    Vertex buffers[2][12];
    int from = 0;
    if (left < clip.x || right > clip.right() || top < clip.y || bottom > clip.bottom()) {
        std::copy(points, points + count, buffers[0]);
        for (int edge = 0; edge < 4; ++edge) {
            const auto distance = [&](const Vertex& v) {
                return edge == 0 ? v.x - clip.x : edge == 1 ? clip.right() - v.x : edge == 2 ? v.y - clip.y : clip.bottom() - v.y;
            };
            const Vertex* in = buffers[from];
            Vertex* to = buffers[1 - from];
            int kept = 0;
            for (int i = 0; i < count; ++i) {
                const Vertex &a = in[i], &b = in[(i + 1) % count];
                const float da = distance(a), db = distance(b);
                if (da >= 0) to[kept++] = a;
                if ((da >= 0) != (db >= 0)) to[kept++] = between(a, b, da / (da - db));
            }
            count = kept;
            from = 1 - from;
            if (count < 3) return;
        }
        points = buffers[from];
    }
    for (int i = 2; i < count; ++i) {
        out.push_back(points[0]);
        out.push_back(points[i - 1]);
        out.push_back(points[i]);
    }
}

void Canvas::emit(const gpu::ColorVertex& a, const gpu::ColorVertex& b, const gpu::ColorVertex& c) {
    if (!textured_.empty() || colored_.size() > 30000) flush();
    const gpu::ColorVertex points[3] = {a, b, c};
    addClipped(colored_, points, 3, state_.clip);
}

void Canvas::quad(const gpu::ColorVertex (&corners)[4]) {
    if (!textured_.empty() || colored_.size() > 30000) flush();
    addClipped(colored_, corners, 4, state_.clip);
}

void Canvas::quad(const Texture* texture, uint32_t tint, const gpu::TextureVertex (&corners)[4]) {
    if (!colored_.empty() || (!textured_.empty() && (texture_ != texture || tint_ != tint)) || textured_.size() > 30000) flush();
    texture_ = texture;
    tint_ = tint;
    addClipped(textured_, corners, 4, state_.clip);
}

// Shapes

void Canvas::rect(const Rect& box, uint32_t color) { rectDown(box, color, color); }

void Canvas::rectDown(const Rect& box, uint32_t top, uint32_t bottom) {
    if (box.w <= 0 || box.h <= 0) return;
    top = faded(top, state_.alpha), bottom = faded(bottom, state_.alpha);
    if (!(top >> 24) && !(bottom >> 24)) return;
    if (state_.isMoving && top == bottom) return convex(outlineOf(box, {}, 1), top);
    const Rect r = snapped(box);
    const auto [x0, y0] = apply(r.x, r.y);
    const auto [x1, y1] = apply(r.right(), r.y);
    const auto [x2, y2] = apply(r.right(), r.bottom());
    const auto [x3, y3] = apply(r.x, r.bottom());
    quad({{x0, y0, top}, {x1, y1, top}, {x2, y2, bottom}, {x3, y3, bottom}});
}

int Canvas::stepsOf(float radius) const {
    const float pixels = radius * pixelScale();
    return pixels <= 2 ? 2 : pixels <= 10 ? 4 : pixels <= 32 ? 8 : 16;
}

/** The same number of points for every box, so that two of them make a ring. Those of a sharp corner lie on each other. */
Canvas::Outline Canvas::outlineOf(const Rect& box, const std::array<float, 4>& radii, int steps) const {
    static constexpr int FINEST = 16;
    static const auto turns = [] {
        std::array<std::pair<float, float>, FINEST + 1> all;
        for (int i = 0; i <= FINEST; ++i) all[static_cast<size_t>(i)] = {std::cos(PI / 2 * static_cast<float>(i) / FINEST), std::sin(PI / 2 * static_cast<float>(i) / FINEST)};
        return all;
    }();
    Outline points;
    points.reserve(4 * static_cast<size_t>(steps + 1));
    const float most = std::max(0.0f, std::min(box.w, box.h) / 2);
    for (int corner = 0; corner < 4; ++corner) {
        const float r = std::clamp(radii[static_cast<size_t>(corner)], 0.0f, most);
        const bool isRight = corner == 1 || corner == 2, isLow = corner >= 2;
        const float cx = isRight ? box.right() - r : box.x + r, cy = isLow ? box.bottom() - r : box.y + r;
        for (int step = 0; step <= FINEST; step += FINEST / steps) {
            const auto& [c, s] = turns[static_cast<size_t>(step)];
            const float dx = corner == 0 ? -c : corner == 1 ? s : corner == 2 ? c : -s, dy = corner == 0 ? -s : corner == 1 ? -c : corner == 2 ? s : c;
            points.push_back(apply(cx + dx * r, cy + dy * r));
        }
    }
    return points;
}

/** Where a shape lies to the clip. Most are inside, and need no look at each of their pieces. */
enum class Place { Inside, Across, Outside };
static Place placeOf(const std::vector<std::pair<float, float>>& points, const Rect& clip) {
    float left = 1e9f, top = 1e9f, right = -1e9f, bottom = -1e9f;
    for (const auto& [x, y] : points) left = std::min(left, x), right = std::max(right, x), top = std::min(top, y), bottom = std::max(bottom, y);
    if (right <= clip.x || left >= clip.right() || bottom <= clip.y || top >= clip.bottom()) return Place::Outside;
    return left < clip.x || right > clip.right() || top < clip.y || bottom > clip.bottom() ? Place::Across : Place::Inside;
}

void Canvas::ring(const Outline& outer, const Outline& inner, uint32_t outerColor, uint32_t innerColor) {
    const Place place = placeOf(outer, state_.clip); // which holds the inner one
    if (place == Place::Outside) return;
    const size_t count = outer.size();
    gpu::ColorVertex* to = nullptr;
    const size_t before = place == Place::Inside ? startColored(6 * count, to) : 0;
    for (size_t i = 0; i < count; ++i) {
        const size_t next = i + 1 == count ? 0 : i + 1;
        const auto &a = outer[i], &b = outer[next], &c = inner[next], &d = inner[i];
        if (a == b && c == d) continue;
        const gpu::ColorVertex corners[4] = {{a.first, a.second, outerColor}, {b.first, b.second, outerColor}, {c.first, c.second, innerColor}, {d.first, d.second, innerColor}};
        if (place == Place::Across) quad(corners);
        else for (const int corner : {0, 1, 2, 0, 2, 3}) *to++ = corners[corner];
    }
    if (place == Place::Inside) colored_.resize(before + static_cast<size_t>(to - (colored_.data() + before)));
}

size_t Canvas::startColored(size_t count, gpu::ColorVertex*& to) {
    if (!textured_.empty() || colored_.size() > 30000) flush();
    const size_t before = colored_.size();
    colored_.resize(before + count);
    to = colored_.data() + before;
    return before;
}

/** With an edge that fades over a pixel. The points are in pixels of the screen, clockwise. */
void Canvas::convex(const Outline& all, uint32_t color) {
    // A plain root, because hypot() is slow on the Vita.
    const auto areApart = [](const auto& a, const auto& b) {
        const float dx = a.first - b.first, dy = a.second - b.second;
        return dx * dx + dy * dy > 0.0001f;
    };
    Outline points;
    points.reserve(all.size());
    for (const auto& p : all) if (points.empty() || areApart(p, points.back())) points.push_back(p);
    while (points.size() > 1 && !areApart(points[0], points.back())) points.pop_back();
    const size_t count = points.size();
    if (count < 3) return;
    const auto normal = [&](size_t from, size_t to) {
        const float x = points[to].second - points[from].second, y = points[from].first - points[to].first, length = std::sqrt(x * x + y * y);
        return std::pair{x / length, y / length};
    };
    Outline outer(count), inner(count);
    auto [x0, y0] = normal(count - 1, 0);
    for (size_t i = 0; i < count; ++i) {
        const auto [x1, y1] = normal(i, i + 1 == count ? 0 : i + 1);
        const auto& b = points[i];
        const float spread = 0.5f / std::max(0.35f, 1 + x0 * x1 + y0 * y1); // half a pixel from both sides
        const float dx = (x0 + x1) * spread, dy = (y0 + y1) * spread;
        outer[i] = {b.first + dx, b.second + dy};
        inner[i] = {b.first - dx, b.second - dy};
        x0 = x1, y0 = y1;
    }
    const Place place = placeOf(outer, state_.clip);
    if (place == Place::Outside) return;
    if (place == Place::Inside) {
        gpu::ColorVertex* to = nullptr;
        startColored(3 * (count - 2), to);
        for (size_t i = 2; i < count; ++i) for (const size_t corner : {size_t{0}, i - 1, i}) *to++ = {inner[corner].first, inner[corner].second, color};
    } else for (size_t i = 2; i < count; ++i) emit({inner[0].first, inner[0].second, color}, {inner[i - 1].first, inner[i - 1].second, color}, {inner[i].first, inner[i].second, color});
    ring(outer, inner, color & 0xFFFFFF, color);
}

void Canvas::round(const Rect& box, float radius, uint32_t color) {
    if (radius <= 0 && !state_.isMoving) return rect(box, color);
    round(box, {radius, radius, radius, radius}, color);
}

void Canvas::round(const Rect& box, const std::array<float, 4>& radii, uint32_t color) {
    color = faded(color, state_.alpha);
    if (box.w <= 0 || box.h <= 0 || !(color >> 24)) return;
    convex(outlineOf(snapped(box), radii, stepsOf(std::min(*std::max_element(radii.begin(), radii.end()), std::min(box.w, box.h) / 2))), color);
}

void Canvas::border(const Rect& box, float radius, float width, uint32_t color) {
    color = faded(color, state_.alpha);
    if (box.w <= 0 || box.h <= 0 || width <= 0 || !(color >> 24)) return;
    const float half = 0.5f / pixelScale();
    const Rect r = snapped(box);
    if (radius <= 0 && !state_.isMoving) {
        rect({box.x, box.y, box.w, width}, color), rect({box.x, box.bottom() - width, box.w, width}, color);
        rect({box.x, box.y + width, width, box.h - 2 * width}, color), rect({box.right() - width, box.y + width, width, box.h - 2 * width}, color);
        return;
    }
    // Both edges are straight lines on whole pixels, and only the corners need smoothing; the ring does all of it.
    const int steps = stepsOf(std::min(radius, std::min(box.w, box.h) / 2));
    const auto at = [&](float inset) {
        const float corner = std::max(0.0f, radius - inset);
        return outlineOf(r.inset(inset), {corner, corner, corner, corner}, steps);
    };
    const auto a = at(-half), b = at(half), c = at(std::max(half, width - half)), d = at(width + half);
    ring(a, b, color & 0xFFFFFF, color);
    ring(b, c, color, color);
    ring(c, d, color, color & 0xFFFFFF);
}

void Canvas::shape(const std::vector<std::pair<float, float>>& points, uint32_t color) {
    color = faded(color, state_.alpha);
    if (!(color >> 24)) return;
    Outline outline;
    for (const auto& [x, y] : points) outline.push_back(apply(x, y));
    convex(outline, color);
}

void Canvas::line(float x0, float y0, float x1, float y1, float width, uint32_t color) {
    const float length = std::hypot(x1 - x0, y1 - y0);
    if (length <= 0) return;
    const float dx = (y1 - y0) / length * width / 2, dy = (x0 - x1) / length * width / 2;
    shape({{x0 + dx, y0 + dy}, {x1 + dx, y1 + dy}, {x1 - dx, y1 - dy}, {x0 - dx, y0 - dy}}, color);
}

void Canvas::arc(float x, float y, float radius, float width, float from, float to, uint32_t color) {
    color = faded(color, state_.alpha);
    const int steps = std::max(1, static_cast<int>(std::ceil((to - from) / 6)));
    const float half = 0.5f / pixelScale();
    const float radii[4] = {radius + half, radius - half, radius - width + half, radius - width - half};
    const uint32_t colors[4] = {color & 0xFFFFFF, color, color, color & 0xFFFFFF};
    const auto at = [&](int step, int ringIndex) {
        const float angle = (from + (to - from) * static_cast<float>(step) / static_cast<float>(steps)) * PI / 180;
        const auto [px, py] = apply(x + std::sin(angle) * std::max(0.0f, radii[ringIndex]), y - std::cos(angle) * std::max(0.0f, radii[ringIndex]));
        return gpu::ColorVertex{px, py, colors[ringIndex]};
    };
    for (int step = 0; step < steps; ++step) for (int r = 0; r < 3; ++r) quad({at(step, r), at(step + 1, r), at(step + 1, r + 1), at(step, r + 1)});
}

void Canvas::glow(const Rect& box, float radius, float blur, uint32_t color) {
    color = faded(color, state_.alpha);
    const int steps = stepsOf(radius + blur);
    const auto at = [&](float grow) {
        const float corner = radius + grow;
        return outlineOf(box.inset(-grow), {corner, corner, corner, corner}, steps);
    };
    // Falls faster at first, like a shadow in CSS.
    const auto a = at(blur), b = at(blur * 0.4f), c = at(0);
    ring(a, b, color & 0xFFFFFF, faded(color, 0.35f));
    ring(b, c, faded(color, 0.35f), color);
}

// Pictures

bool Canvas::hasSprite(const std::string& key) { return sprites_.contains(key) || pictures_.get(key); }

bool Canvas::sprite(const std::string& key, const Rect& box, uint32_t tint) { return picture(key, box, tint, false); }
bool Canvas::cover(const std::string& key, const Rect& box, uint32_t tint) { return picture(key, box, tint, true); }

bool Canvas::picture(const std::string& key, const Rect& box, uint32_t tint, bool isCover) {
    Sprite part;
    const auto found = sprites_.find(key);
    const Texture* sheet = nullptr;
    if (found != sprites_.end()) {
        const float wanted = box.w * pixelScale() * 0.9f;
        for (const auto& size : found->second) if (!part.sheet || size.w >= wanted) part = size;
        if (!part.sheet->isReady) return true; // it comes in a moment
        sheet = part.sheet->texture;
    } else {
        sheet = pictures_.get(key);
        if (!sheet) return false;
        part.w = static_cast<float>(gpu::widthOf(sheet)), part.h = static_cast<float>(gpu::heightOf(sheet));
    }
    if (isCover) {
        const float scale = std::max(box.w / part.w, box.h / part.h), w = box.w / scale, h = box.h / scale;
        part.x += (part.w - w) / 2, part.y += (part.h - h) / 2, part.w = w, part.h = h;
    }
    tint = faded(tint, state_.alpha);
    if (!(tint >> 24)) return true;
    const Rect r = snapped(box);
    const float w = static_cast<float>(gpu::widthOf(sheet)), h = static_cast<float>(gpu::heightOf(sheet));
    const float u0 = part.x / w, v0 = part.y / h, u1 = (part.x + part.w) / w, v1 = (part.y + part.h) / h;
    const auto [x0, y0] = apply(r.x, r.y);
    const auto [x1, y1] = apply(r.right(), r.y);
    const auto [x2, y2] = apply(r.right(), r.bottom());
    const auto [x3, y3] = apply(r.x, r.bottom());
    quad(sheet, tint, {{x0, y0, u0, v0}, {x1, y1, u1, v0}, {x2, y2, u1, v1}, {x3, y3, u0, v1}});
    return true;
}

// Text

float Canvas::fitted(std::string_view text, float size, bool isBold, float width) {
    const float unit = fonts_.width(text, isBold);
    while (size > SMALLEST && std::round(unit * size) >= width) size -= 1;
    return size;
}

void Canvas::letters(std::string_view text, float x, float baseline, float size, bool isBold, uint32_t color) {
    color = faded(color, state_.alpha);
    if (!(color >> 24) || text.empty()) return;
    // The first scale of a frame is that of the design. What only grows for a moment keeps the letters of its normal size.
    const float scale = state_.textScale, pixels = size * scale;
    const auto& line = fonts_.layout(text, isBold);
    const auto& m = state_.matrix;
    if (!state_.isMoving) {
        const auto [left, bottom] = apply(x, baseline);
        const float y = std::round(bottom);
        for (const auto& letter : line.letters) {
            const float exact = left + letter.x * pixels;
            const float whole = std::floor(exact + 0.5f / Fonts::SUBPIXELS);
            const int quarter = std::clamp(static_cast<int>((exact + 0.5f / Fonts::SUBPIXELS - whole) * Fonts::SUBPIXELS), 0, Fonts::SUBPIXELS - 1);
            const auto& glyph = fonts_.glyph(letter.face, letter.index, pixels, quarter);
            if (!glyph.sheet) continue;
            const float x0 = whole + static_cast<float>(glyph.left), y0 = y - static_cast<float>(glyph.top), x1 = x0 + static_cast<float>(glyph.width), y1 = y0 + static_cast<float>(glyph.height);
            const float u0 = static_cast<float>(glyph.x) / Fonts::SHEET, v0 = static_cast<float>(glyph.y) / Fonts::SHEET;
            const float u1 = static_cast<float>(glyph.x + glyph.width) / Fonts::SHEET, v1 = static_cast<float>(glyph.y + glyph.height) / Fonts::SHEET;
            quad(glyph.sheet, color, {{x0, y0, u0, v0}, {x1, y0, u1, v0}, {x1, y1, u1, v1}, {x0, y1, u0, v1}});
        }
        return;
    }
    (void)m;
    for (const auto& letter : line.letters) {
        const auto& glyph = fonts_.glyph(letter.face, letter.index, pixels, 0);
        if (!glyph.sheet) continue;
        // One more pixel around it, which is empty on the sheet, keeps the edges smooth.
        const float x0 = x + letter.x * size + (static_cast<float>(glyph.left) - 0.5f) / scale, y0 = baseline - (static_cast<float>(glyph.top) + 0.5f) / scale;
        const float x1 = x0 + (static_cast<float>(glyph.width) + 1) / scale, y1 = y0 + (static_cast<float>(glyph.height) + 1) / scale;
        const float u0 = (static_cast<float>(glyph.x) - 0.5f) / Fonts::SHEET, v0 = (static_cast<float>(glyph.y) - 0.5f) / Fonts::SHEET;
        const float u1 = (static_cast<float>(glyph.x + glyph.width) + 0.5f) / Fonts::SHEET, v1 = (static_cast<float>(glyph.y + glyph.height) + 0.5f) / Fonts::SHEET;
        const auto [ax, ay] = apply(x0, y0);
        const auto [bx, by] = apply(x1, y0);
        const auto [cx, cy] = apply(x1, y1);
        const auto [dx, dy] = apply(x0, y1);
        quad(glyph.sheet, color, {{ax, ay, u0, v0}, {bx, by, u1, v0}, {cx, cy, u1, v1}, {dx, dy, u0, v1}});
    }
}

static float baselineIn(const Rect& box, float size) { return box.y + (box.h - (Fonts::ASCENT + Fonts::DESCENT) * size) / 2 + Fonts::ASCENT * size; }

void Canvas::text(std::string_view text, const Rect& box, const Type& type) {
    const float spare = box.w - width(text, type.size, type.isBold);
    // A text that is too long starts at the left, as in a browser.
    const float x = box.x + (type.align == Align::Left ? 0 : type.align == Align::Right ? spare : std::max(0.0f, spare / 2));
    letters(text, x, baselineIn(box, type.size), type.size, type.isBold, type.color);
}

void Canvas::fit(std::string_view words, const Rect& box, Type type) {
    type.size = fitted(words, type.size, type.isBold, box.w);
    text(words, box, type);
}

void Canvas::outlined(std::string_view words, const Rect& box, Type type, uint32_t outline, float width) {
    type.size = fitted(words, type.size, type.isBold, box.w);
    const uint32_t color = type.color;
    type.color = outline;
    for (int i = 0; i < 9; ++i) if (i != 4) text(words, box.moved(static_cast<float>(i % 3 - 1) * width, static_cast<float>(i / 3 - 1) * width), type);
    type.color = color;
    text(words, box, type);
}

std::vector<RichLine> Canvas::parse(std::string_view markup) {
    std::vector<RichLine> lines(1);
    std::vector<uint32_t> colors{0};
    int bold = 0;
    std::string words;
    const auto finish = [&] {
        if (!words.empty()) lines.back().push_back({words, colors.back(), bold > 0});
        words.clear();
    };
    for (size_t at = 0; at < markup.size(); ++at) {
        const char c = markup[at];
        if (c == '\n') {
            finish();
            lines.emplace_back();
        } else if (c == '<') {
            const size_t end = markup.find('>', at);
            if (end == std::string_view::npos) break;
            const auto tag = markup.substr(at + 1, end - at - 1);
            finish();
            if (tag.starts_with("br")) lines.emplace_back();
            else if (tag == "b" || tag == "strong") ++bold;
            else if (tag == "/b" || tag == "/strong") --bold;
            else if (tag.starts_with("span")) {
                const size_t hash = tag.find('#');
                uint32_t color = colors.back();
                if (hash != std::string_view::npos) color = rgb(static_cast<uint32_t>(std::strtoul(std::string(tag.substr(hash + 1, 6)).c_str(), nullptr, 16)));
                colors.push_back(color);
            } else if (tag == "/span" && colors.size() > 1) colors.pop_back();
            at = end;
        } else if (c == '&') {
            static constexpr std::pair<std::string_view, std::string_view> NAMES[] = {{"&amp;", "&"}, {"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""}, {"&nbsp;", " "}, {"&#39;", "'"}};
            bool isKnown = false;
            for (const auto& [name, letter] : NAMES) if (markup.substr(at).starts_with(name)) {
                words += letter;
                at += name.size() - 1;
                isKnown = true;
                break;
            }
            if (!isKnown) words += c;
        } else words += c;
    }
    finish();
    return lines;
}

float Canvas::width(const RichLine& line, float size, bool isBold) {
    float sum = 0;
    for (const auto& span : line) sum += width(span.text, size, isBold || span.isBold);
    return sum;
}

std::vector<RichLine> Canvas::wrap(const std::vector<RichLine>& lines, float width, float size, bool isBold) {
    std::vector<RichLine> out;
    for (const auto& line : lines) {
        out.emplace_back();
        float used = 0;
        for (const auto& span : line) {
            const bool bold = isBold || span.isBold;
            std::string now;
            const auto keep = [&] {
                if (!now.empty()) out.back().push_back({now, span.color, span.isBold});
                now.clear();
            };
            for (size_t at = 0; at < span.text.size();) {
                // A word with the spaces after it, or one letter of a text without spaces
                const size_t start = at;
                size_t after = at;
                const char32_t first = nextLetter(span.text, after);
                at = after;
                if (!isWide(first)) {
                    while (at < span.text.size()) {
                        size_t next = at;
                        const char32_t letter = nextLetter(span.text, next);
                        if (isWide(letter) || (span.text[at - 1] == ' ' && letter != ' ')) break;
                        at = next;
                    }
                } else {
                    // Closing marks do not begin a line.
                    for (size_t next = at; next < span.text.size(); at = next) {
                        const char32_t letter = nextLetter(span.text, next);
                        if (std::u32string_view(U"、。，．！？）」』】〕・ー…：；%,.!?)").find(letter) == std::u32string_view::npos) break;
                    }
                }
                const std::string word = span.text.substr(start, at - start);
                std::string shown = word;
                while (!shown.empty() && shown.back() == ' ') shown.pop_back();
                if (used > 0 && used + this->width(shown, size, bold) > width) {
                    keep();
                    out.emplace_back();
                    used = 0;
                }
                now += word;
                used += this->width(word, size, bold);
            }
            keep();
        }
        for (auto& made : out) if (!made.empty()) while (!made.back().text.empty() && made.back().text.back() == ' ' && &made != &out.back()) made.back().text.pop_back();
    }
    return out;
}

void Canvas::rich(const RichLine& line, const Rect& box, const Type& type) {
    const float spare = box.w - width(line, type.size, type.isBold);
    float x = box.x + (type.align == Align::Left ? 0 : type.align == Align::Right ? spare : std::max(0.0f, spare / 2));
    const float baseline = baselineIn(box, type.size);
    for (const auto& span : line) {
        letters(span.text, x, baseline, type.size, type.isBold || span.isBold, span.color ? span.color : type.color);
        x += width(span.text, type.size, type.isBold || span.isBold);
    }
}

float Canvas::paragraph(const std::vector<RichLine>& lines, const Rect& box, const Type& type, float lineHeight) {
    float y = box.y;
    for (const auto& line : lines) {
        rich(line, {box.x, y, box.w, lineHeight}, type);
        y += lineHeight;
    }
    return y - box.y;
}

void Canvas::fitRich(std::string_view markup, const Rect& box, Type type, float lineHeight) {
    const auto lines = parse(markup);
    float longest = 0;
    for (const auto& line : lines) longest = std::max(longest, width(line, 1, type.isBold));
    while (type.size > SMALLEST && std::round(longest * type.size) >= box.w) type.size -= 1;
    if (lineHeight <= 0) lineHeight = type.size * (Fonts::ASCENT + Fonts::DESCENT);
    const float height = lineHeight * static_cast<float>(lines.size());
    paragraph(lines, {box.x, box.y + (box.h - height) / 2, box.w, height}, type, lineHeight);
}

} // namespace gf

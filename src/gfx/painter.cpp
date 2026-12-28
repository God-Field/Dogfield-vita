#include "painter.hpp"
#include <algorithm>
#include <psp2/pvf.h>
#include "json.hpp"
#include "net/read_file.hpp"
#include "platform/log.hpp"
#include "platform/paths.hpp"

namespace gf {

static constexpr float PVF_PIXELS = 21.0f; // height of the firmware's font at scale 1, about

bool Painter::init() {
    vita2d_init_advanced(4 * 1024 * 1024); // memory for the vertices of a frame
    vita2d_set_clear_color(rgb(0x55bb99));

    const auto manifest = nlohmann::json::parse(readFile(GODFIELD_ASSETS "gfx/manifest.json"), nullptr, false);
    if (!manifest.is_object()) {
        logLine("assets/gfx/manifest.json cannot be read");
        return false;
    }
    for (const auto& [key, entry] : manifest.items()) {
        const auto name = entry["sheet"].get<std::string>();
        auto [sheet, isNew] = sheets_.try_emplace(name, nullptr);
        if (isNew) {
            sheet->second = vita2d_load_PNG_file((GODFIELD_ASSETS "gfx/" + name + ".png").c_str());
            if (sheet->second) vita2d_texture_set_filters(sheet->second, SCE_GXM_TEXTURE_FILTER_LINEAR, SCE_GXM_TEXTURE_FILTER_LINEAR);
            else logLine("Cannot load the sheet %s", name.c_str());
        }
        if (sheet->second) sprites_[key] = {sheet->second, entry["x"].get<float>(), entry["y"].get<float>(), entry["w"].get<float>(), entry["h"].get<float>()};
    }

    fonts_[0] = vita2d_load_font_file(GODFIELD_ASSETS "fonts/regular.ttf");
    fonts_[1] = vita2d_load_font_file(GODFIELD_ASSETS "fonts/bold.ttf");
    logLine("Graphics: %u sprites on %u sheets, Roboto %s", static_cast<unsigned>(sprites_.size()), static_cast<unsigned>(sheets_.size()),
        fonts_[0] && fonts_[1] ? "yes" : "NO");
    return fonts_[0] && fonts_[1] && !sprites_.empty();
}

static int isHangul(unsigned int c) {
    return (c >= 0x1100 && c <= 0x11FF) || (c >= 0x3130 && c <= 0x318F) || (c >= 0xAC00 && c <= 0xD7A3);
}
static int isKana(unsigned int c) {
    return c >= 0x3040 && c <= 0x30FF;
}

void Painter::setLanguage(const std::string& language) {
    const std::string wanted = language.starts_with("zh") ? "zh" : language == "ja" || language == "ko" ? "ja" : "";
    if (wanted.empty() || wanted == asianName_) return; // Roboto is enough, or it is there already
    asianName_ = wanted;
    if (asian_) {
        vita2d_wait_rendering_done(); // the last frame may still draw from it
        vita2d_free_pvf(asian_);
    }
    // The first that wants a letter draws it.
    const vita2d_system_pvf_config fonts[] = {
        {SCE_PVF_LANGUAGE_K, isHangul},
        {SCE_PVF_LANGUAGE_J, isKana},
        {wanted == "zh" ? SCE_PVF_LANGUAGE_C : SCE_PVF_LANGUAGE_J, nullptr},
    };
    asian_ = vita2d_load_system_pvf(static_cast<int>(std::size(fonts)), fonts);
    if (!asian_) logLine("The firmware has no fonts for %s", language.c_str());
}

void Painter::shutdown() {
    vita2d_wait_rendering_done();
    for (auto* font : fonts_) if (font) vita2d_free_font(font);
    if (asian_) vita2d_free_pvf(asian_);
    for (const auto& [name, sheet] : sheets_) if (sheet) vita2d_free_texture(sheet);
    sprites_.clear();
    sheets_.clear();
    vita2d_fini();
}

void Painter::beginFrame() {
    vita2d_start_drawing();
    vita2d_clear_screen();
}

void Painter::endFrame() {
    vita2d_end_drawing();
    vita2d_common_dialog_update(); // the keyboard
    vita2d_swap_buffers();
}

void Painter::rect(float x, float y, float w, float h, uint32_t color) const {
    vita2d_draw_rectangle(x, y, w, h, color);
}

void Painter::round(float x, float y, float w, float h, float radius, uint32_t color) const {
    const auto corner = sprites_.find("corner");
    const float r = std::min({radius, w / 2, h / 2});
    if (corner == sprites_.end() || r < 1.0f) return rect(x, y, w, h, color);
    rect(x + r, y, w - 2 * r, h, color);
    rect(x, y + r, r, h - 2 * r, color);
    rect(x + w - r, y + r, r, h - 2 * r, color);
    const auto& s = corner->second;
    const float scale = r / s.w;
    // A quarter turn for each corner; vita2d turns around the middle of the part.
    for (int i = 0; i < 4; ++i) {
        const float cx = i == 0 || i == 3 ? x + r / 2 : x + w - r / 2, cy = i < 2 ? y + r / 2 : y + h - r / 2;
        vita2d_draw_texture_part_tint_scale_rotate(s.sheet, cx, cy, s.x, s.y, s.w, s.h, scale, scale, static_cast<float>(i) * 1.5707963f, color);
    }
}

void Painter::sprite(const std::string& key, float x, float y, float w, float h, uint32_t tint) const {
    const auto found = sprites_.find(key);
    if (found == sprites_.end()) return;
    const auto& s = found->second;
    vita2d_draw_texture_tint_part_scale(s.sheet, x, y, s.x, s.y, s.w, s.h, w / s.w, h / s.h, tint);
}

void Painter::turned(const std::string& key, float x, float y, float w, float h, float degrees, uint32_t tint) const {
    const auto found = sprites_.find(key);
    if (found == sprites_.end()) return;
    const auto& s = found->second;
    vita2d_draw_texture_part_tint_scale_rotate(s.sheet, x, y, s.x, s.y, s.w, s.h, w / s.w, h / s.h, degrees * 0.01745329f, tint);
}

/** Everything from the CJK punctuation on: kana, Hangul and Chinese letters. */
static bool isAsian(const std::string& text) {
    return std::any_of(text.begin(), text.end(), [](char c) { return static_cast<unsigned char>(c) >= 0xE3 && static_cast<unsigned char>(c) < 0xF0; });
}

int Painter::width(const std::string& text, int size, bool bold) const {
    if (asian_ && isAsian(text)) return vita2d_pvf_text_width(asian_, static_cast<float>(size) / PVF_PIXELS, text.c_str());
    return fonts_[bold] ? vita2d_font_text_width(fonts_[bold], static_cast<unsigned>(size), text.c_str()) : 0;
}

void Painter::text(const std::string& text, float x, float y, float w, float h, TextStyle style) const {
    if (text.empty()) return;
    int length = width(text, style.size, style.bold);
    if (static_cast<float>(length) > w && length > 0) {
        style.size = std::max(8, static_cast<int>(static_cast<float>(style.size) * w / static_cast<float>(length)));
        length = width(text, style.size, style.bold);
    }
    const float spare = w - static_cast<float>(length);
    const int left = static_cast<int>(x + (style.align == Align::Center ? spare / 2 : style.align == Align::Right ? spare : 0.0f));
    const int baseline = static_cast<int>(y + h / 2 + static_cast<float>(style.size) * 0.355f); // half of a capital letter
    if (asian_ && isAsian(text)) vita2d_pvf_draw_text(asian_, left, baseline, style.color, static_cast<float>(style.size) / PVF_PIXELS, text.c_str());
    else if (fonts_[style.bold]) vita2d_font_draw_text(fonts_[style.bold], left, baseline, style.color, static_cast<unsigned>(style.size), text.c_str());
}

} // namespace gf

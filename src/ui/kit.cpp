#include "ui/kit.hpp"
#include <algorithm>
#include <cmath>
#include "game/content.hpp"
#include "game/mods.hpp"
#include "game/rules_engine.hpp"

namespace gf {

template <typename Names>
static int indexOf(const Names& names, const std::string& key) {
    const auto found = std::find(names.begin(), names.end(), key);
    return found == names.end() ? -1 : static_cast<int>(found - names.begin());
}

uint32_t guardianColor(const std::string& guardian) {
    static const uint32_t colors[] = {rgb(0xff6666), rgb(0x6666ff), rgb(0xff9900), rgb(0x6688aa), rgb(0xc5c500), rgb(0xaa55cc), rgb(0x00aaee), rgb(0x008800), rgb(0xeeaaaa), rgb(0xbbbb77)};
    if (const int index = indexOf(allGuardians(), guardian); index >= 0) return colors[index];
    const auto* added = findAdded(addedContent().guardians, guardian);
    return added ? added->color : color::text;
}

uint32_t curseColor(const std::string& curse) {
    static const uint32_t colors[] = {rgb(0x6688aa), rgb(0xff6666), color::text, color::text, rgb(0x6666ff), rgb(0xc5c500), rgb(0xff9900), rgb(0xaa55cc)};
    if (const int index = indexOf(allCurses(), curse); index >= 0) return colors[index];
    const auto* added = findAdded(addedContent().curses, curse);
    return added ? added->color.value_or(color::text) : color::text;
}

uint32_t itemColor(const ItemDefinition& item) { return item.guardian.empty() ? elementColorRGBA(item.element) : guardianColor(item.guardian); }

TeamColors teamColors(int team) {
    static const TeamColors colors[] = {
        {rgb(0xeeeeee), rgb(0xaaaaaa)}, {rgb(0xccffcc), rgb(0x88bb88)}, {rgb(0xffcccc), rgb(0xbb8888)}, {rgb(0xffffcc), rgb(0xaaaa88)}, {rgb(0xccccff), rgb(0x8888bb)},
        {rgb(0xffddbb), rgb(0xbb8855)}, {rgb(0xbbeeee), rgb(0x559999)}, {rgb(0xffccee), rgb(0xbb66aa)}, {rgb(0xdddddd), rgb(0x777777)},
    };
    return colors[team <= 0 ? 0 : (team - 1) % 8 + 1];
}

void Kit::icon(const std::string& name, const Rect& box, uint32_t color, float turn) {
    Canvas::Saved saved(c);
    c.turnAt(box.cx(), box.cy(), turn);
    c.sprite("icons/" + name, box, color);
}

void Kit::teamIcon(int team, const Rect& box, uint32_t color, bool isLarge) {
    static const struct { const char* name; float turn; } shapes[] = {
        {"circle", 0}, {"triangle", 0}, {"triangle", 180}, {"square", 45}, {"square", 0}, {"pentagon", 0}, {"hexagon", 0}, {"star", 0}, {"cross", 0}};
    const auto& shape = shapes[team <= 0 ? 0 : (team - 1) % 8 + 1];
    // A turned square is a little smaller so that its corners stay inside.
    icon(shape.name, shape.turn == 45 ? box.inset(isLarge ? 5 : box.w * 0.05f) : box, color, shape.turn);
}

void Kit::frame(const Rect& box, float radius, float inset, float width, uint32_t color) { c.border(box.inset(inset), std::max(0.0f, radius - inset), width, color); }

Ui::State Kit::button(const std::string& id, const Rect& box, const std::string& label, const Look& look, bool isEnabled, const char* sound, bool isPreferred) {
    Ui::Options options;
    options.radius = look.radius;
    options.isEnabled = isEnabled;
    options.sound = sound;
    options.isPreferred = isPreferred;
    return ui.button(id, box, options, [&] {
        c.round(box, look.radius, look.ground);
        if (look.edge > 0) c.border(box, look.radius, look.edge, look.edgeColor);
        if (look.frameWidth > 0) frame(box, look.frameRadius > 0 ? look.frameRadius : look.radius, look.frameInset, look.frameWidth, look.ink);
        c.fit(label, box.inset(look.edge + look.padding, 0), {look.size, look.ink, look.isBold});
    });
}

Ui::State Kit::mainAction(const std::string& id, const Rect& box, const std::string& label, bool isEnabled, float size, bool isPreferred) {
    Look look;
    look.ground = color::creamYellow, look.ink = color::text, look.edge = 4, look.edgeColor = color::tan;
    look.size = size, look.padding = 14;
    const auto state = button(id, box, label, look, isEnabled, "click", isPreferred);
    if (!isEnabled) c.round(box, look.radius, rgb(0, 128));
    return state;
}

Ui::State Kit::textField(const std::string& id, const Rect& box, const std::string& value, uint32_t edge, uint32_t ink, float size, float width) {
    Ui::Options options;
    options.radius = 10;
    return ui.button(id, box, options, [&] {
        c.round(box, 10, ui.theme.input);
        if (width > 0) c.border(box, 10, width, edge);
        Canvas::Saved saved(c);
        const Rect inner = box.inset(12 + width, 0);
        c.clip(inner);
        // The end stays in sight, where somebody would go on.
        const float spare = std::max(0.0f, c.width(value, size, false) - inner.w);
        c.text(value, {inner.x - spare, inner.y, inner.w + spare, inner.h}, {size, ink, false, Align::Left});
    });
}

// Cards

void Kit::art(const std::string& key, const std::string& name, uint32_t color, const Rect& box, float alpha) {
    Canvas::Saved saved(c);
    c.fade(alpha);
    if (c.sprite(key, box)) return;
    c.round(box, std::min(box.w, box.h) * 0.12f, color);
    c.text(firstLetters(name, 1), box, {box.h * 0.6f, ui.theme.page, true});
}

void Kit::itemArt(const ItemDefinition& item, const Rect& box, float alpha) { art(item.imageKey(), item.name, itemColor(item), box, alpha); }
void Kit::elementIcon(const std::string& element, const Rect& box) { art("elements/" + element, i18n.elementName(element), elementColorRGBA(element), box); }
void Kit::curseIcon(const std::string& curse, const std::string& size, const Rect& box) { art("curses/" + size + "/" + curse, i18n.curseName(curse), curseColor(curse), box); }
void Kit::guardianIcon(const std::string& guardian, const std::string& size, const Rect& box, float alpha) {
    art("guardians/" + size + "/" + guardian, i18n.guardianName(guardian), guardianColor(guardian), box, alpha);
}

void Kit::bubbleFrame(float x, float y, const std::string& title, uint32_t color, const std::string& markup, float width) {
    c.round({x, y, BUBBLE_W, BUBBLE_H}, 5, ui.theme.page);
    const Rect head{x + 90, y + 5, 205, 33}, body{x + 90, y + 39, 205, 46};
    c.round(head, {0, 5, 0, 0}, color::mintPale);
    c.border(head.inset(1), 0, 1, ui.theme.page);
    c.fit(title, {head.x + 7, head.y, 195, 34}, {20, color, true, Align::Left});
    c.round(body, {0, 0, 5, 0}, color::mintPale);
    if (markup.empty()) return;
    // The letters become smaller together until the longest line fits.
    const auto lines = Canvas::parse(markup);
    float size = 15, longest = 0;
    for (const auto& line : lines) longest = std::max(longest, c.width(line, 1, false));
    while (size > 11 && std::round(longest * size) >= width) size -= 1;
    c.paragraph(lines, {body.x + 5, body.y + 4, width, 40}, {size, color, false, Align::Left}, 20);
}

void Kit::itemBubble(float x, float y, const ItemDefinition& item, const ItemDisplay& display, bool isDisguised) {
    const uint32_t color = itemColor(item);
    const bool hasPrice = item.price > 0, hasCost = !hasPrice && item.cost > 0;
    const ItemSummary words = summarizeItem(item, i18n, display);
    bubbleFrame(x, y, item.name, color, words.markup, hasPrice ? 157 : hasCost ? 149 : 206);
    itemArt(item, {x + 5, y + 5, 80, 80});
    if (isDisguised) c.sprite("items/fake", {x + 5, y + 5, 80, 80}, rgb(0xffffff, 128));
    const float left = x + 90, top = y + 39;
    if (!item.element.empty()) elementIcon(item.element, {left + 3, top + 3, 20, 20});
    c.fit(words.primary, {left + 28, top + 3, hasPrice || hasCost ? 125.0f : 170.0f, 22}, {20, color, true, Align::Left});
    c.fit(words.secondary, {left + 5, top + 28, hasPrice ? 155.0f : hasCost ? 150.0f : 195.0f, 16}, {15, color, false, Align::Left});
    if (hasPrice) {
        const Rect badge{left + 160, top + 1, 44, 44};
        c.round(badge, 22, color::yellowPale);
        c.border(badge, 22, 1, color::khaki);
        c.fit(fillField(i18n.game("priceCP"), "price", std::to_string(item.price)), badge.inset(1, 0), {18, color::text});
    } else if (hasCost) {
        c.round({left + 153, top + 2, 50, 42}, 5, color::periwinkle);
        c.fit(i18n.game("cost"), {left + 153, top + 6, 50, 19}, {16, color::lavender});
        c.fit(fillField(i18n.game("costMP"), "mp", std::to_string(item.cost)), {left + 153, top + 25, 50, 19}, {16, color::lavender});
    }
}

void Kit::curseBubble(float x, float y, const std::string& curse) {
    bubbleFrame(x, y, i18n.curseName(curse), curseColor(curse), i18n.curseDesc(curse), 206);
    curseIcon(curse, "medium", {x + 15, y + 29, 60, 32});
}

void Kit::guardianBubble(float x, float y, const std::string& guardian) {
    bubbleFrame(x, y, i18n.guardianName(guardian), guardianColor(guardian), i18n.has("guardianDescriptions", guardian) ? i18n.guardianDesc(guardian) : "", 206);
    guardianIcon(guardian, "medium", {x + 5, y + 13, 80, 64});
}

Rect Kit::infoFrame(const Rect& box, const std::string& title, uint32_t color) {
    c.round(box, 10, ui.theme.page);
    const Rect art = infoArt(box);
    const float left = art.right() + 6, w = box.right() - 6 - left, headH = std::round(art.h * 0.36f);
    const Rect head{left, art.y, w, headH}, body{left, head.bottom() + 3, w, art.bottom() - head.bottom() - 3};
    c.round(head, {0, 6, 0, 0}, color::mintPale);
    c.round(body, {0, 0, 6, 0}, color::mintPale);
    c.fit(title, {head.x + 8, head.y, w - 14, head.h}, {headH * 0.66f, color, true, Align::Left});
    return body.inset(8, 4);
}

void Kit::infoText(const Rect& box, const std::string& markup, uint32_t color) {
    if (markup.empty()) return;
    const auto lines = Canvas::parse(markup);
    for (float size = 20;; size -= 1) {
        const auto wrapped = c.wrap(lines, box.w, size, false);
        const float lineH = size * 1.25f, h = lineH * static_cast<float>(wrapped.size());
        if (h > box.h && size > 11) continue;
        c.paragraph(wrapped, {box.x, box.y + std::max(0.0f, (box.h - h) / 2), box.w, h}, {size, color, false, Align::Left}, lineH);
        return;
    }
}

void Kit::itemInfo(const Rect& box, const ItemDefinition& item) {
    const uint32_t color = itemColor(item);
    const ItemSummary words = summarizeItem(item, i18n, {});
    const bool hasPrice = item.price > 0, hasCost = !hasPrice && item.cost > 0;
    const std::string price = hasPrice ? fillField(i18n.game("priceCP"), "price", std::to_string(item.price)) : hasCost ? fillField(i18n.game("costMP"), "mp", std::to_string(item.cost)) : "";
    const Rect body = infoFrame(box, item.name, color), art = infoArt(box);
    itemArt(item, art);
    if (!price.empty()) { // on the corner of the picture, so that the name has its line for itself
        const float pillW = std::max(46.0f, c.width(price, 20, true) + 16);
        const Rect pill{art.right() - pillW - 4, art.bottom() - 34, pillW, 30};
        c.round(pill, 15, hasCost ? color::periwinkle : color::yellowPale);
        c.border(pill, 15, 1, hasCost ? color::lavender : color::khaki);
        c.text(price, pill, {20, hasCost ? color::lavender : color::text, true});
    }
    // Some have a picture of their element and a strong line, some a weak one under it, and some only a text.
    const bool hasPrimary = !words.primary.empty() || !item.element.empty(), hasSecondary = !words.secondary.empty();
    float y = body.y;
    if (hasPrimary) {
        const float h = hasSecondary || !words.markup.empty() ? body.h * 0.56f : body.h, icon = std::min(h, 32.0f);
        if (!item.element.empty()) elementIcon(item.element, {body.x, y + (h - icon) / 2, icon, icon});
        const float left = item.element.empty() ? 0 : icon + 6;
        c.fit(words.primary, {body.x + left, y, body.w - left, h}, {std::min(30.0f, h * 0.85f), color, true, Align::Left});
        y += h;
    }
    const Rect rest{body.x, y, body.w, body.bottom() - y};
    if (hasSecondary) c.fit(words.secondary, rest, {std::min(20.0f, rest.h * 0.8f), color, false, Align::Left});
    else infoText(rest, words.markup, color);
}

void Kit::curseInfo(const Rect& box, const std::string& curse) {
    const Rect body = infoFrame(box, i18n.curseName(curse), curseColor(curse)), art = infoArt(box);
    const float h = art.w / 1.875f;
    curseIcon(curse, "medium", {art.x, art.cy() - h / 2, art.w, h});
    infoText(body, i18n.curseDesc(curse), curseColor(curse));
}

void Kit::guardianInfo(const Rect& box, const std::string& guardian) {
    const Rect body = infoFrame(box, i18n.guardianName(guardian), guardianColor(guardian)), art = infoArt(box);
    guardianIcon(guardian, "medium", {art.x, art.cy() - art.w * 0.4f, art.w, art.w * 0.8f});
    if (i18n.has("guardianDescriptions", guardian)) infoText(body, i18n.guardianDesc(guardian), guardianColor(guardian));
}

void Kit::gf(const Rect& box, std::optional<int> value, float size, float edge, uint32_t edgeColor) {
    c.round(box, box.h / 2, value ? ui.theme.mint : ui.theme.brand);
    if (edge > 0) c.border(box, box.h / 2, edge, edgeColor);
    if (!value) return c.fit(i18n.privateRoom("tiebreakNone"), box.inset(6, 0), {size, ui.theme.mint});
    c.rich({{"G.F.", ui.theme.orangeDark, true}, {std::to_string(*value), color::pinkLight, true}}, box, {size, ui.theme.orangeDark, true});
}

} // namespace gf

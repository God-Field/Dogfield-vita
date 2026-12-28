#pragma once

#include <functional>
#include <optional>
#include <string>
#include "game/card_summary.hpp"
#include "game/catalog.hpp"
#include "game/i18n.hpp"
#include "ui/ui.hpp"

namespace gf {

uint32_t guardianColor(const std::string& guardian);
uint32_t curseColor(const std::string& curse);
uint32_t itemColor(const ItemDefinition& item);
struct TeamColors { uint32_t ground, line; };
TeamColors teamColors(int team);

/** The parts that several pages share, in the pixels and colours of the web client. */
class Kit {
public:
    Kit(Ui& ui, const I18n& i18n) : ui(ui), c(ui.c), i18n(i18n) {}
    Ui& ui;
    Canvas& c;
    const I18n& i18n;

    void icon(const std::string& name, const Rect& box, uint32_t color, float turn = 0);
    /** The shape of a team in a square. */
    void teamIcon(int team, const Rect& box, uint32_t color, bool isLarge = false);
    /** A line drawn inside the edge, following its corners. */
    void frame(const Rect& box, float radius, float inset, float width, uint32_t color);

    struct Look {
        uint32_t ground = 0, ink = 0;
        float size = 20, radius = 20, lineHeight = 0, padding = 10;
        bool isBold = true;
        float frameInset = 0, frameWidth = 0, frameRadius = 0; // no line without a width
        float edge = 0;                                        // an outer border
        uint32_t edgeColor = 0;
    };
    /** A box with one line of text. */
    Ui::State button(const std::string& id, const Rect& box, const std::string& label, const Look& look, bool isEnabled = true, const char* sound = "click", bool isPreferred = false);
    /** The large cream button that moves a room forward. */
    Ui::State mainAction(const std::string& id, const Rect& box, const std::string& label, bool isEnabled = true, float size = 60, bool isPreferred = false);
    Ui::State barButton(const std::string& id, const Rect& box, const std::string& icon, const std::string& label, const char* sound = "click");
    /** One line that opens the keyboard. */
    Ui::State textField(const std::string& id, const Rect& box, const std::string& value, uint32_t edge, uint32_t ink, float size = 25, float width = 2);

    /** A picture, or until it is there a plate with the first letter of its name. */
    void art(const std::string& key, const std::string& name, uint32_t color, const Rect& box, float alpha = 1);
    void itemArt(const ItemDefinition& item, const Rect& box, float alpha = 1);
    void elementIcon(const std::string& element, const Rect& box);
    void curseIcon(const std::string& curse, const std::string& size, const Rect& box);
    void guardianIcon(const std::string& guardian, const std::string& size, const Rect& box, float alpha = 1);

    static constexpr float BUBBLE_W = 300, BUBBLE_H = 90;
    void itemBubble(float x, float y, const ItemDefinition& item, const ItemDisplay& display = {}, bool isDisguised = false);
    void curseBubble(float x, float y, const std::string& curse);
    void guardianBubble(float x, float y, const std::string& guardian);

    /** The amount of G.F. that ends a battle, or "none", in a pill. */
    void gf(const Rect& box, std::optional<int> value, float size, float edge, uint32_t edgeColor);

private:
    void bubbleFrame(float x, float y, const std::string& title, uint32_t color, const std::string& markup, float markupWidth);
};

} // namespace gf

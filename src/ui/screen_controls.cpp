#include <algorithm>
#include <cmath>
#include "ui/app.hpp"

// The console with a small page of the game on its screen, and lines from its buttons to what they do there.
namespace gf {

namespace {

// Those that move and scroll have no key of their own.
constexpr uint32_t PAD = 1u << 30, RIGHT_STICK = 1u << 29;
constexpr Rect BODY{214, 108, 532, 246}, DISPLAY{316, 134, 328, 186};
constexpr float ZOOM = 328.0f / SCREEN_W;

/** A line that goes sideways, up or down, and sideways again. */
void bend(Canvas& c, float x0, float y0, float x1, float x2, float y2, uint32_t color) {
    constexpr float WIDTH = 2;
    c.line(x0, y0, x1, y0, WIDTH, color);
    c.line(x1, y0, x1, y2, WIDTH, color);
    c.line(x1, y2, x2, y2, WIDTH, color);
    c.circle(x2, y2, 3.5f, color);
}

/** A box with half circles as its ends, finer than the usual round corners because these are large. */
void capsule(Canvas& c, const Rect& box, uint32_t color) {
    constexpr int STEPS = 40;
    const float r = box.h / 2;
    std::vector<std::pair<float, float>> points;
    for (const bool isLeft : {false, true}) for (int i = 0; i <= STEPS; ++i) {
        const float angle = 3.14159265f * (static_cast<float>(i) / STEPS + (isLeft ? 0.5f : -0.5f));
        points.push_back({(isLeft ? box.x + r : box.right() - r) + std::cos(angle) * r, box.cy() + std::sin(angle) * r});
    }
    c.shape(points, color);
}

} // namespace

void App::drawControls() {
    struct Use { uint32_t key; std::string text; float x, y; }; // and where that is on the small page, or 0
    struct Tab { std::string page, title; std::vector<Use> uses; };
    const std::string choose = own("press"), back = own("back"), scroll = own("scroll"), bible = i18n_.reference("reference");
    const Use move{PAD, own("move"), 0, 0}, select{KEY_SELECT, bible, 0, 0}, goBack{KEY_CANCEL, back, 36, 24};
    std::vector<Tab> tabs{
        {"menu", own("menu"), {{KEY_L, own("modes"), 110, 250}, {KEY_R, own("modes"), 850, 250}, move, {KEY_CONFIRM, choose, 480, 330}, goBack, {RIGHT_STICK, scroll, 0, 0}, {KEY_START, own("mainButton"), 0, 0}, select}},
        {"battle", own("battle"), {{KEY_L, own("changeTarget"), 640, 88}, {KEY_R, own("changeTarget"), 640, 164}, move, {KEY_CONFIRM, own("chooseCards"), 55, 474}, {KEY_SQUARE, own("act"), 260, 387}, {KEY_TRIANGLE, i18n_.game("usedMiracles"), 860, 24}, {KEY_CANCEL, own("takeBack"), 36, 24}, select}},
        {"private", i18n_.modeName("private"), {move, {KEY_CONFIRM, choose, 85, 270}, {KEY_TRIANGLE, i18n_.privateRoom("chat"), 0, 0}, {KEY_SQUARE, i18n_.privateRoom("chatLog"), 860, 24}, goBack, {RIGHT_STICK, scroll, 810, 330}, {KEY_START, i18n_.privateRoom("startGame"), 727, 458}, select}},
        {"bible", bible, {{KEY_L, own("turnPage"), 46, 106}, {KEY_R, own("turnPage"), 600, 106}, move, {KEY_CONFIRM, choose, 162, 164}, goBack, {RIGHT_STICK, scroll, 320, 440}, {KEY_SELECT, back, 0, 0}}}};
    // What only servers with these mods have
    if (hasReplays()) {
        const std::string replays = i18n_.text("mod:replays", "replays");
        tabs[0].uses.push_back({KEY_TRIANGLE, replays, 480, 452});
        tabs.push_back({"replay", replays, {{KEY_L, own("turns"), 45, 516}, {KEY_R, own("turns"), 195, 516}, move, {KEY_CONFIRM, choose, 0, 0}, {KEY_TRIANGLE, own("playPause"), 120, 516}, {KEY_SQUARE, own("speed"), 665, 516}, goBack, select}});
    }
    if (modeInfo("open-melee")) tabs.push_back({"rooms", i18n_.modeName("open-melee"), {move, {KEY_CONFIRM, choose, 480, 178}, {KEY_TRIANGLE, i18n_.text("mod:open-melee", "newRoom"), 480, 90}, goBack, {RIGHT_STICK, scroll, 900, 330}, select}});
    const int count = static_cast<int>(tabs.size());
    controlsTab_ = std::clamp(controlsTab_, 0, count - 1);
    const Tab& tab = tabs[controlsTab_];

    const uint32_t ink = ui_.theme.brand, light = ui_.theme.mint, dark = rgb(0x26403a), wire = color::orange;
    c.rect({0, 0, STAGE_W, stageH()}, ui_.theme.cream);

    // For which page
    ui_.hint(KEY_L, "previous");
    ui_.hint(KEY_R, "next");
    int to = controlsTab_;
    if (const int step = ui_.take(KEY_R, true) ? 1 : ui_.take(KEY_L, true) ? -1 : 0) to = (to + step + count) % count, click();
    const float tabW = (STAGE_W - 16) / static_cast<float>(count);
    for (int i = 0; i < count; ++i) {
        const Rect box{12 + static_cast<float>(i) * tabW, 8, tabW - 8, 44};
        const bool isOn = i == controlsTab_;
        Ui::Options options;
        options.radius = 14;
        options.isPreferred = isOn;
        if (ui_.button("controls " + tabs[i].page, box, options, [&] {
            c.round(box, 14, isOn ? ink : light);
            c.border(box, 14, 2, isOn ? ink : ui_.theme.leaf);
            c.fit(tabs[i].title, box.inset(8, 0), {22, isOn ? light : ink, true});
        })) to = i;
    }
    if (to != controlsTab_) later([this, to, page = tabs[to].page] {
        controlsTab_ = to;
        if (ui_.isByKeys()) ui_.focus("controls " + page);
    });

    const auto useOf = [&](uint32_t key) {
        const auto found = std::find_if(tab.uses.begin(), tab.uses.end(), [&](const Use& use) { return use.key == key; });
        return found == tab.uses.end() ? nullptr : &*found;
    };
    // A button without a use here is pale.
    const auto withUse = [&](uint32_t key, const std::function<void()>& draw) {
        Canvas::Saved saved(c);
        if (!useOf(key)) c.fade(0.3f);
        draw();
    };

    // The console, whose upper buttons look out from behind it
    for (const uint32_t key : {KEY_L, KEY_R}) withUse(key, [&] {
        const Rect box{key == KEY_L ? 262.0f : 618.0f, 92, 80, 40};
        c.round(box, 12, ink);
        c.text(key == KEY_L ? "L" : "R", {box.x, box.y, box.w, 18}, {15, light, true});
    });
    capsule(c, BODY, ui_.theme.leaf);
    capsule(c, BODY.inset(3), dark);
    c.round(DISPLAY.inset(-5), 8, color::ink);
    {
        Canvas::Saved saved(c);
        c.clip(DISPLAY);
        c.translate(DISPLAY.x, DISPLAY.y);
        c.resize(ZOOM);
        drawSmallPage(tab.page);
    }
    constexpr float padX = 264, padY = 190, leftX = 272, stickY = 278, rightX = 688, faceX = 696, faceY = 190, AWAY = 26;
    c.round({padX - 26, padY - 9, 52, 18}, 5, light);
    c.round({padX - 9, padY - 26, 18, 52}, 5, light);
    const auto stick = [&](float x) {
        c.circle(x, stickY, 17, light);
        c.circle(x, stickY, 12, dark);
        c.circle(x, stickY, 9, light);
    };
    stick(leftX);
    withUse(RIGHT_STICK, [&] { stick(rightX); });
    // Cross is below and Circle on the right, whichever of them confirms.
    const uint32_t cross = in_.isCircleConfirm ? KEY_CANCEL : KEY_CONFIRM, circle = in_.isCircleConfirm ? KEY_CONFIRM : KEY_CANCEL;
    const std::pair<uint32_t, std::pair<float, float>> faces[] = {{KEY_TRIANGLE, {0, -AWAY}}, {circle, {AWAY, 0}}, {cross, {0, AWAY}}, {KEY_SQUARE, {-AWAY, 0}}};
    for (const auto& [key, at] : faces) withUse(key, [&, key = key, at = at] {
        c.circle(faceX + at.first, faceY + at.second, 14.5f, light);
        drawKey(key, faceX + at.first - 13, faceY + at.second, light, ink);
    });
    for (const uint32_t key : {KEY_SELECT, KEY_START}) withUse(key, [&] { c.round({key == KEY_SELECT ? 658.0f : 684.0f, 312, 20, 9}, 4.5f, light); });

    // Where on the page
    for (const auto& use : tab.uses) {
        if (use.x == 0) continue;
        const float x = DISPLAY.x + use.x * ZOOM, y = DISPLAY.y + use.y * ZOOM;
        if (use.key == RIGHT_STICK) {
            c.circle(x, y, 13, wire);
            c.circle(x, y, 11, ink);
            c.shape({{x, y - 8}, {x + 5, y - 2}, {x - 5, y - 2}}, light);
            c.shape({{x - 5, y + 2}, {x + 5, y + 2}, {x, y + 8}}, light);
        } else if (use.key == KEY_L || use.key == KEY_R || use.key == KEY_START) {
            const float w = use.key == KEY_START ? 58 : 27;
            c.round({x - w / 2 - 2, y - 13, w + 4, 26}, 10, wire);
            drawKey(use.key, x - w / 2, y, light, ink);
        } else {
            c.circle(x, y, 13, wire);
            Canvas::Saved saved(c);
            c.zoomAt(x, y, 0.85f);
            drawKey(use.key, x - 13, y, light, ink);
        }
    }

    // What they do
    const auto label = [&](uint32_t key, const Rect& box) {
        const Use* use = useOf(key);
        if (!use) return false;
        c.round(box, 10, light);
        c.border(box, 10, 2, wire);
        // These two are too small on the console to be known by their place.
        const float named = key == KEY_SELECT || key == KEY_START ? 62 : 0;
        if (named > 0) drawKey(key, box.x + 8, box.cy(), light, ink);
        const auto text = Canvas::parse(use->text);
        std::vector<RichLine> lines;
        float size = 19;
        do lines = c.wrap(text, box.w - 16 - named, size, true); while ((static_cast<float>(lines.size()) * size * 1.12f > box.h - 4 || lines.size() > 2) && --size > 12);
        const float lineH = size * 1.12f, h = lineH * static_cast<float>(lines.size());
        c.paragraph(lines, {box.x + 8 + named, box.cy() - h / 2, box.w - 16 - named, h}, {size, ink, true}, lineH);
        return true;
    };
    constexpr float LEFT = 10, W = 182, H = 44, RIGHT = STAGE_W - LEFT - W;
    if (label(KEY_L, {LEFT, 79, W, H})) bend(c, 284, 101, 230, LEFT + W, 101, wire);
    if (label(PAD, {LEFT, 212, W, H})) {
        bend(c, padX - 26, padY, 203, LEFT + W, 234, wire);
        bend(c, leftX - 17, stickY, 203, LEFT + W, 234, wire);
    }
    if (label(KEY_R, {RIGHT, 68, W, H})) bend(c, 676, 101, 740, RIGHT, 90, wire);
    if (label(KEY_TRIANGLE, {RIGHT, 118, W, H})) bend(c, faceX + 14, faceY - AWAY, 752, RIGHT, 140, wire);
    if (label(circle, {RIGHT, 168, W, H})) bend(c, faceX + AWAY + 14, faceY, 760, RIGHT, 190, wire);
    if (label(cross, {RIGHT, 218, W, H})) bend(c, faceX + 14, faceY + AWAY, 754, RIGHT, 240, wire);
    if (label(KEY_SQUARE, {RIGHT, 268, W, H})) {
        c.line(faceX - AWAY, faceY + 14, faceX - AWAY, 243, 2, wire);
        bend(c, faceX - AWAY, 243, 744, RIGHT, 290, wire);
    }
    if (label(RIGHT_STICK, {RIGHT, 318, W, H})) bend(c, rightX + 17, stickY, 732, RIGHT, 340, wire);
    if (label(KEY_SELECT, {400, 396, 160, H})) {
        c.line(668, 321, 668, 372, 2, wire);
        c.line(668, 372, 480, 372, 2, wire);
        c.line(480, 372, 480, 396, 2, wire);
        c.circle(480, 396, 3.5f, wire);
    }
    if (label(KEY_START, {580, 396, 236, H})) {
        c.line(694, 321, 694, 396, 2, wire);
        c.circle(694, 396, 3.5f, wire);
    }
}

void App::drawSmallPage(const std::string& page) {
    const uint32_t ink = ui_.theme.brand, light = ui_.theme.mint, ground = rgb(0xbfeee4), pale = rgb(0xdff7f0);
    c.rect({0, 0, SCREEN_W, SCREEN_H}, page == "bible" ? color::chatGreen : ground);
    const auto fighters = [&] {
        for (int i = 0; i < 3; ++i) {
            const Rect box{622, 54 + static_cast<float>(i) * 76, 330, 70};
            c.round(box, 12, color::neutral);
            c.border(box, 12, 4, i == 1 ? color::hotPink : color::tan);
            c.round({box.x + 60, box.y + 14, 130, 14}, 7, i == 0 ? ink : color::indigo);
            for (int part = 0; part < 3; ++part) c.round({box.x + 20 + static_cast<float>(part) * 105, box.y + 42, 70, 14}, 7, color::slate);
        }
    };
    const auto cards = [&](float y) {
        const uint32_t colors[] = {color::blueLight, color::tan, color::amberPale, color::pinkLight, color::khaki, color::rose, color::blueLight, color::peach, color::khaki};
        for (int i = 0; i < 9; ++i) {
            const Rect box{8 + static_cast<float>(i) * 94, y - (i == 0 ? 10.0f : 0.0f), 88, 106};
            c.round(box, 6, light);
            c.round({box.x, box.y, box.w, 84}, 6, colors[i]);
            if (i == 0) c.border(box.inset(-4), 8, 6, color::orange);
        }
    };
    if (page == "menu") {
        for (const bool isRight : {false, true}) c.round({isRight ? 742.0f : -240.0f, 126, 460, 220}, 18, isRight ? ink : color::rose);
        const Rect box{252, 84, 456, 300};
        c.round(box, 20, color::lavender);
        c.border(box, 20, 5, ui_.theme.brandBlue);
        kit_.icon("mode-training", {430, 100, 100, 100}, ui_.theme.brandBlue);
        c.fit(i18n_.modeName("training"), {270, 205, 420, 70}, {54, ui_.theme.brandBlue, true});
        for (int i = 0; i < 3; ++i) c.circle(450 + static_cast<float>(i) * 30, 402, i ? 7 : 10, ink);
        if (hasReplays()) {
            c.round({350, 424, 260, 56}, 28, light);
            c.border({350, 424, 260, 56}, 28, 3, ink);
        }
        c.rect({0, SCREEN_H - FOOT, SCREEN_W, FOOT}, ink);
    } else if (page == "battle" || page == "replay") {
        fighters();
        c.round({30, 60, 250, 28}, 14, color::neutral);
        cards(430);
        if (page == "battle") {
            c.round({10, 362, 293, 50}, 14, ui_.theme.brandBlue);
            c.border({6, 358, 301, 58}, 17, 5, color::orange);
            c.fit(i18n_.game("pray"), {20, 362, 200, 50}, {32, light, true});
        } else {
            c.rect({0, SCREEN_H - CONTROLS, SCREEN_W, CONTROLS}, ink);
            c.round({250, 512, 360, 8}, 4, light);
            c.circle(360, 516, 12, light);
            c.round({728, 494, 224, 44}, 10, light);
        }
    } else if (page == "private") {
        c.round({16, 98, 288, 84}, 14, color::slate);
        const uint32_t teams[] = {color::mintPale, rgb(0xffcccc), color::yellowWhisper, rgb(0xccccff)};
        for (int i = 0; i < 4; ++i) c.round({16 + static_cast<float>(i % 2) * 150, 228 + static_cast<float>(i / 2) * 96, 138, 86}, 14, teams[i]);
        c.border({13, 225, 144, 92}, 16, 6, color::orange);
        for (int i = 0; i < 9; ++i) c.round({328, 68 + static_cast<float>(i) * 37, 318, 30}, 15, i < 2 ? color::mintPale : pale);
        c.round({672, 60, 272, 348}, 14, pale);
        for (int i = 0; i < 3; ++i) c.round({682, 118 + static_cast<float>(i) * 54, 252, 44}, 10, ink);
        c.round({16, 420, 218, 78}, 14, ink);
        c.round({248, 420, 248, 78}, 14, color::creamYellow);
        c.round({510, 420, 434, 78}, 14, color::creamYellow);
        c.border({510, 420, 434, 78}, 14, 4, color::orange);
        c.rect({0, SCREEN_H - FOOT, SCREEN_W, FOOT}, ink);
    } else if (page == "bible") {
        c.round({92, 55, 454, 48}, 14, color::blue);
        c.fit(i18n_.reference("weapons"), {110, 55, 418, 48}, {32, color::lavender, true});
        for (const float x : {9.0f, 563.0f}) c.round({x, 55, 74, 48}, 14, color::blue);
        const uint32_t colors[] = {color::khaki, color::blueLight, color::amberPale, color::mintPale, color::tan, color::rose, color::peach};
        for (int i = 0; i < 24; ++i) c.round({12 + static_cast<float>(i % 6) * 103, 114 + static_cast<float>(i / 6) * 103, 97, 97}, 6, colors[(i * 3 + i / 6) % 7]);
        c.border({112, 111, 103, 103}, 8, 6, color::orange);
        c.rect({642, BAR, 318, SCREEN_H}, faded(ink, 0.22f));
        c.round({652, 58, 298, 88}, 10, light);
        c.round({652, 156, 298, 120}, 10, color::noteGreen);
        c.rect({0, SCREEN_H - FOOT, SCREEN_W, FOOT}, ink);
    } else {
        c.round({250, 60, 460, 62}, 16, light);
        c.border({250, 60, 460, 62}, 16, 4, ink);
        for (int i = 0; i < 4; ++i) {
            const float y = 136 + static_cast<float>(i) * 92;
            c.round({22, y, 916, 82}, 12, ink);
            c.round({28, y + 5, 904, 36}, 8, light);
            c.round({230, y + 16, 200, 14}, 7, ink);
        }
        c.rect({0, SCREEN_H - FOOT, SCREEN_W, FOOT}, ink);
    }
    // The upper bar
    c.rect({0, 0, SCREEN_W, BAR}, ink);
    c.round({6, 5, 60, 38}, 10, light);
    const std::string title = page == "menu" ? config_.playerName : page == "bible" ? i18n_.reference("reference") : page == "rooms" ? i18n_.modeName("open-melee") : i18n_.modeName(page == "private" ? "private" : "training");
    c.fit(title, {84, 0, 380, BAR}, {30, light, true, Align::Left});
    c.round({896, 5, 58, 38}, 10, light);
    if (page != "bible" && page != "rooms") c.round({832, 5, 58, 38}, 10, light);
}

} // namespace gf

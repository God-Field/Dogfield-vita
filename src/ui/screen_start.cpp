#include <algorithm>
#include <cmath>
#include "platform/system.hpp"
#include "ui/app.hpp"
#include "ui/texts.hpp"

// The pages before a room: the name, the menu, the settings and who made the game.
namespace gf {

static constexpr int NAME_WIDTH = 18, PASSWORD_LENGTH = 20;

/** Without spaces around it. */
static std::string trimmed(const std::string& text) {
    const char* spaces = " \t\r\n";
    const size_t from = text.find_first_not_of(spaces);
    return from == std::string::npos ? "" : text.substr(from, text.find_last_not_of(spaces) - from + 1);
}

/** A name is as long as it is wide: letters of Asian languages count twice. */
static std::string shortened(const std::string& name) {
    size_t at = 0;
    int width = 0;
    while (at < name.size()) {
        const unsigned char first = static_cast<unsigned char>(name[at]);
        const size_t length = first < 0x80 ? 1 : first < 0xE0 ? 2 : first < 0xF0 ? 3 : 4;
        width += length >= 3 ? 2 : 1;
        if (width > NAME_WIDTH) break;
        at += length;
    }
    return name.substr(0, at);
}

// Home

void App::drawHome() {
    drawBackdrop("home");
    c.sprite("logo", {18, 140, 470, 151});
    const float left = 510, w = 420;
    c.outlined(i18n_.home("userName"), {left + 4, 36, w, 30}, {24, ui_.theme.brand, true, Align::Left}, color::yellowWhisper, 1);
    if (kit_.textField("name", {left, 70, w, 56}, nameDraft_, ui_.theme.olive, ui_.theme.brand, 28)) {
        askText(i18n_.home("userName"), nameDraft_, NAME_WIDTH, [this](const std::string& text) { nameDraft_ = shortened(trimmed(text)); });
    }
    Kit::Look look{ui_.theme.brand, ui_.theme.mint, 48, 22};
    look.frameInset = 4, look.frameWidth = 2;
    const std::string label = isEntering_ ? std::string(1 + static_cast<int>(timeMs_ / 400) % 3, '.') : i18n_.home("setUserName");
    if (kit_.button("enter", {left, 142, w, 96}, label, look, true, "click", true)) submitName();
    else if (ui_.isActive() && ui_.take(KEY_START)) {
        click();
        submitName();
    }
    ui_.hint(KEY_START, "play");

    // Where to play
    const bool isOfficial = config_.serverProfile == "official";
    for (const bool official : {true, false}) {
        const bool isOn = official == isOfficial;
        const Rect box{official ? left : left + w / 2 + 5, 270, w / 2 - 5, 60};
        Kit::Look choice{isOn ? ui_.theme.brand : ui_.theme.mint, isOn ? ui_.theme.mint : ui_.theme.brand, 21, 16};
        choice.edge = 2, choice.edgeColor = ui_.theme.brand, choice.padding = 6;
        if (!kit_.button(official ? "official" : "custom", box, own(official ? "official" : "custom"), choice)) continue;
        if (isOn && official) continue;
        if (official) later([this] { setServer("official"); });
        else if (config_.dogfieldUrl.empty() || isOn) later([this] {
            askText(own("address"), config_.dogfieldUrl.empty() ? "http://" : config_.dogfieldUrl, 128, [this](const std::string& text) {
                const std::string address = trimmed(text);
                if (address.empty() || address == "http://" || address == "https://") return;
                config_.dogfieldUrl = address;
                setServer("dogfield");
            });
        });
        else later([this] { setServer("dogfield"); });
    }
    if (isOfficial) return;
    if (kit_.textField("address", {left, 344, w, 52}, config_.dogfieldUrl, ui_.theme.olive, ui_.theme.brand, 21)) {
        askText(own("address"), config_.dogfieldUrl, 128, [this](const std::string& text) {
            if (trimmed(text).empty()) return;
            config_.dogfieldUrl = trimmed(text);
            setServer("dogfield");
        });
    }
}

void App::submitName() {
    if (isEntering_) return;
    nameDraft_ = shortened(trimmed(nameDraft_));
    if (nameDraft_.empty()) {
        askText(i18n_.home("userName"), "", NAME_WIDTH, [this](const std::string& text) {
            nameDraft_ = shortened(trimmed(text));
            if (!nameDraft_.empty()) submitName();
        });
        return;
    }
    if (nameDraft_ != config_.playerName) {
        config_.playerName = nameDraft_;
        config_.lastMode.clear();
        config_.lastRoomId.clear();
        config_.save();
    }
    isEntering_ = true;
    net_.signInAsync();
}

// The menu

static uint32_t cardGround(const ModeInfo& mode) {
    if (mode.key == "open-melee") return color::mint;
    if (mode.key == "tournament") return color::creamYellow;
    return mode.base == "private" ? color::brand : mode.base == "duel" ? color::roseWhisper : color::lavender;
}
static uint32_t cardInk(const ModeInfo& mode) {
    if (mode.key == "open-melee") return color::brand;
    if (mode.key == "tournament") return color::orangeDark;
    return mode.base == "private" ? color::mint : mode.base == "duel" ? color::pink : color::brandBlue;
}
/** Modes of mods without an icon of their own have that of the mode they come from. */
static std::string cardIcon(const ModeInfo& mode) {
    const bool isKnown = mode.key == "open-melee" || mode.key == "tournament";
    return "mode-" + (isKnown ? mode.key : mode.base == "private" || mode.base == "duel" ? mode.base : std::string("training"));
}

static constexpr float CARD_W = 460, CARD_H = 306, CARD_STEP = 430;

/** `nearness` is 1 in the middle of the screen and 0 where its neighbours stand. */
void App::drawModeCard(const ModeInfo& mode, const Rect& box, float nearness) {
    Canvas::Saved saved(c);
    c.zoomAt(box.cx(), box.cy(), 0.74f + 0.26f * nearness);
    const uint32_t ground = cardGround(mode), ink = cardInk(mode);
    c.glow(box.moved(0, 6), 30, 16, rgb(0, static_cast<int>(70 * nearness)));
    c.round(box, 30, ground);
    c.border(ground == color::brand ? box.inset(4) : box, ground == color::brand ? 26 : 30, ground == color::brand ? 2 : 4, ink);
    kit_.icon(cardIcon(mode), {box.cx() - 42, box.y + 22, 84, 84}, ink);
    c.fit(i18n_.modeName(mode.key), {box.x + 24, box.y + 114, box.w - 48, 70}, {56, ink, true});
    c.fit(i18n_.modeDesc(mode.key), {box.x + 24, box.y + 186, box.w - 48, 36}, {25, ink});
    const Rect line{box.x + 14, box.bottom() - 66, box.w - 28, 52};
    c.round(line, 16, ink);
    const auto count = userCounts_.find(mode.key);
    const std::string people = fillField(i18n_.menu("userCount"), "count", std::to_string(count == userCounts_.end() ? 0 : count->second));
    c.fit(isWaiting_ && createdMode_ == mode.key ? std::string(1 + static_cast<int>(timeMs_ / 400) % 3, '.') : people, line.inset(20, 0), {28, ground, true});
    if (nearness < 1) c.round(box, 30, rgb(0, static_cast<int>(56 * (1 - nearness))));
}

/** The modes stand in a ring that turns: with the pad, L and R, or a finger. */
void App::drawMenu() {
    drawBackdrop("menu");
    const int count = static_cast<int>(modes_.size());
    const auto wrapped = [count](int index) { return ((index % count) + count) % count; };
    const float middle = hasReplays() ? 176 : 204;
    const Rect view{0, 0, STAGE_W, middle + CARD_H / 2 + 12};
    const auto turn = [&](int steps) {
        menuIndex_ += steps;
        click();
        if (ui_.isByKeys()) ui_.focus("mode " + modes_[wrapped(menuIndex_)].key);
    };

    if (ui_.isActive()) {
        if (in_.touchDown && view.contains(in_.touchX, in_.touchY - BAR)) dragX_ = in_.touchX, dragAt_ = menuAt_, isDraggingMenu_ = false;
        else if (in_.touchDown) dragX_ = -1;
        const float moved = in_.touchX - dragX_;
        if (in_.touchHeld && dragX_ >= 0 && (isDraggingMenu_ || std::fabs(moved) > 14)) {
            isDraggingMenu_ = true;
            ui_.cancelPress();
            menuAt_ = dragAt_ - moved / CARD_STEP;
        } else if (isDraggingMenu_) {
            isDraggingMenu_ = false;
            // A short swipe is enough for the next one.
            const int before = static_cast<int>(std::lround(dragAt_)), after = static_cast<int>(std::lround(menuAt_));
            menuIndex_ = after != before ? after : before + (moved < -50 ? 1 : moved > 50 ? -1 : 0);
            if (menuIndex_ != before) click();
        }
        ui_.hint(KEY_R, own("modes"));
        ui_.hint(KEY_L, own("modes"));
        const int step = ui_.take(KEY_R, true) ? 1 : ui_.take(KEY_L, true) ? -1 : ui_.sideways("mode " + modes_[wrapped(menuIndex_)].key);
        if (step) turn(step);
    }
    if (!isDraggingMenu_) {
        menuAt_ += (static_cast<float>(menuIndex_) - menuAt_) * (1 - std::exp(-frameMs_ / 70));
        if (std::fabs(menuAt_ - static_cast<float>(menuIndex_)) < 0.002f) menuAt_ = static_cast<float>(menuIndex_);
    }

    struct Placed { int index; float offset; };
    std::vector<Placed> cards;
    for (int index = static_cast<int>(std::floor(menuAt_)) - 1; index <= static_cast<int>(std::ceil(menuAt_)) + 1; ++index) {
        const float offset = static_cast<float>(index) - menuAt_;
        if (std::fabs(offset) < 1.6f) cards.push_back({index, offset});
    }
    std::sort(cards.begin(), cards.end(), [](const Placed& a, const Placed& b) { return std::fabs(a.offset) > std::fabs(b.offset); });
    for (const auto& [index, offset] : cards) {
        const ModeInfo mode = modes_[wrapped(index)];
        const Rect box{STAGE_W / 2 - CARD_W / 2 + offset * CARD_STEP, middle - CARD_H / 2, CARD_W, CARD_H};
        drawModeCard(mode, box, 1 - std::min(1.0f, std::fabs(offset)));
        const int place = index - menuIndex_;
        if (std::abs(place) > 1) continue;
        Ui::Options options;
        options.radius = 30;
        options.isFocusable = options.isPreferred = options.hasSides = place == 0;
        if (place) options.sound = nullptr;
        const auto state = ui_.area("mode " + mode.key, place ? box.inset(CARD_W * 0.13f, CARD_H * 0.13f) : box, options);
        if (state.isDown && place == 0) ui_.tint(box, 30, state);
        if (!state) continue;
        if (place) turn(place);
        else later([this, mode] { enterMode(mode); });
    }

    const float dots = view.bottom() + 6;
    for (int i = 0; i < count; ++i) {
        const bool isOn = wrapped(menuIndex_) == i;
        c.circle(STAGE_W / 2 + (static_cast<float>(i) - static_cast<float>(count - 1) / 2) * 30, dots + 8, isOn ? 9 : 6, isOn ? ui_.theme.brand : faded(ui_.theme.brand, 0.35f));
    }
    if (!hasReplays()) return;
    const std::string label = i18n_.text("mod:replays", "replays");
    const Rect box{STAGE_W / 2 - 130, dots + 28, 260, 56};
    Ui::Options options;
    options.radius = 28;
    if (ui_.button("replays", box, options, [&] {
        c.round(box, 28, ui_.theme.mint);
        c.border(box, 28, 2, ui_.theme.brand);
        const float w = std::min(190.0f, c.width(label, 25, true)), left = box.cx() - (w + 42) / 2;
        kit_.icon("history", {left, box.cy() - 16, 32, 32}, ui_.theme.brand);
        c.fit(label, {left + 42, box.y, w + 2, box.h}, {25, ui_.theme.brand, true, Align::Left});
    })) later([this] { enterReplays(); });
    else if (ui_.take(KEY_TRIANGLE)) {
        click();
        later([this] { enterReplays(); });
    }
    ui_.hint(KEY_TRIANGLE, label);
}

void App::drawPasswordForm(const std::string& caption, const std::string& action, std::string& value, int maxLength, const std::function<void()>& submit) {
    const Rect box = dialogBox(560, 290);
    c.round(box, 24, ui_.theme.mint);
    c.fit(caption, {box.x + 34, box.y + 22, 492, 34}, {27, ui_.theme.brand, true, Align::Left});
    if (kit_.textField("text", {box.x + 30, box.y + 64, 500, 62}, value, ui_.theme.brand, ui_.theme.brand, 30)) {
        askText(caption, value, maxLength, [&value](const std::string& text) { value = trimmed(text); });
    }
    const auto go = [this, caption, maxLength, submit, &value] { // it runs after the dialog was drawn
        if (!value.empty()) return submit();
        askText(caption, "", maxLength, [&value, submit](const std::string& text) {
            value = trimmed(text);
            if (!value.empty()) submit();
        });
    };
    Kit::Look look{ui_.theme.brand, ui_.theme.mint, 48, 20};
    look.frameInset = 4, look.frameWidth = 2;
    const std::string label = isWaiting_ ? std::string(1 + static_cast<int>(timeMs_ / 400) % 3, '.') : action;
    if (kit_.button("submit", {box.x + 30, box.y + 150, 500, 108}, label, look, true, "click", true)) later(go);
    else if (ui_.take(KEY_START)) {
        click();
        later(go);
    }
    ui_.hint(KEY_START, "play");
}

// Settings

/** Goes with left and right, or under a finger. */
void App::drawVolume(const Rect& row) {
    const int level = config_.muted ? 0 : config_.volume;
    const auto set = [this](int volume) {
        config_.muted = volume == 0;
        if (volume > 0) config_.volume = volume;
        audio_.setMuted(config_.muted);
        audio_.setVolume(config_.volume);
        config_.save();
    };
    const Rect road{row.x + 84, row.y, row.w - 190, row.h};
    Ui::Options options;
    options.radius = 16;
    options.sound = nullptr;
    options.hasSides = true;
    options.isTinted = false;
    const auto state = ui_.button("volume", row, options, [&] {
        c.round(row, 16, ui_.theme.mint);
        c.border(row, 16, 2, ui_.theme.leaf);
        kit_.icon(level == 0 ? "muted" : level <= 50 ? "volume-low" : "volume", {row.x + 20, row.cy() - 19, 38, 38}, ui_.theme.brand);
        c.round({road.x, row.cy() - 6, road.w, 12}, 6, faded(ui_.theme.brand, 0.25f));
        const float at = road.w * static_cast<float>(level) / 100;
        c.round({road.x, row.cy() - 6, std::max(12.0f, at), 12}, 6, ui_.theme.brand);
        c.circle(road.x + at, row.cy(), 16, ui_.theme.brand);
        c.text(std::to_string(level), {row.right() - 96, row.y, 84, row.h}, {26, ui_.theme.brand, true});
    });
    options.isFocusable = options.hasSides = false;
    if (ui_.area("mute", {row.x, row.y, 70, row.h}, options)) return set(level == 0 ? std::max(10, config_.volume) : 0);
    if (const int step = ui_.sideways("volume")) {
        set(std::clamp((level / 10 + step) * 10, 0, 100));
        click(); // tells how loud it is
    } else if (state && ui_.isByKeys()) set(level == 0 ? std::max(10, config_.volume) : 0);
    else if (state.isDown && !ui_.isByKeys()) {
        const int to = static_cast<int>(std::lround(std::clamp((in_.touchX - road.x) / road.w, 0.0f, 1.0f) * 20)) * 5;
        if (to != level) set(to);
    } else if (state) click();
}

void App::drawSettings() {
    c.rect({0, 0, STAGE_W, stageH()}, ui_.theme.cream);
    const float left = 110, w = STAGE_W - 2 * left, h = 62, gap = 10;
    ui_.beginScroll("settings", {0, 0, STAGE_W, stageH()}, 40 + 6 * h + 5 * gap);
    float y = 20;
    const auto row = [&](const std::string& id, const std::string& icon, const std::string& label, const std::string& value, uint32_t ink) {
        const Rect box{left, y, w, h};
        y += h + gap;
        Ui::Options options;
        options.radius = 16;
        options.isPreferred = id == "language";
        return ui_.button(id, box, options, [&] {
            c.round(box, 16, ui_.theme.mint);
            c.border(box, 16, 2, ink == ui_.theme.brand ? ui_.theme.leaf : ink);
            if (!icon.empty()) kit_.icon(icon, {box.x + 20, box.cy() - 19, 38, 38}, ink);
            else { // the console
                const float x = box.x + 18, y = box.cy();
                c.round({x, y - 11, 42, 22}, 11, ink);
                c.round({x + 12, y - 8, 18, 16}, 2, ui_.theme.mint);
                c.circle(x + 6.5f, y, 2.5f, ui_.theme.mint);
                c.circle(x + 35.5f, y, 2.5f, ui_.theme.mint);
            }
            c.fit(label, {box.x + 84, box.y, value.empty() ? w - 130 : 330, h}, {27, ink, true, Align::Left});
            c.fit(value, {box.x + 420, box.y, w - 476, h}, {26, ink, false, Align::Right});
            c.shape({{box.right() - 34, box.cy() - 9}, {box.right() - 22, box.cy()}, {box.right() - 34, box.cy() + 9}}, ink);
        }).isClicked;
    };
    if (row("language", "language", i18n_.settings("language"), i18n_.langName(config_.language), ui_.theme.brand)) later([this] { openDialog({"language", [this] { drawLanguagePicker(); }}); });
    drawVolume({left, y, w, h});
    y += h + gap;
    if (row("controls", "", own("controls"), "", ui_.theme.brand)) later([this] { show(Page::Controls); });
    if (row("credits", "star", own("credits"), "", ui_.theme.brand)) later([this] { show(Page::Credits); });
    if (row("privacy", "lock", i18n_.settings("privacyPolicy"), "", ui_.theme.brand)) openWebPage("https://godfield.net/privacy");
    if (row("delete", "close", i18n_.settings("deleteAccount"), "", color::red)) later([this] { openDialog({"delete", [this] { drawDeleteAccount(); }}); });
    ui_.endScroll();
}

void App::drawLanguagePicker() {
    const Rect box = dialogBox(700, 430);
    c.round(box, 24, ui_.theme.mint);
    auto languages = allLanguages();
    std::sort(languages.begin(), languages.end(), [](const LanguageInfo& a, const LanguageInfo& b) { return a.key < b.key; });
    for (size_t i = 0; i < languages.size(); ++i) {
        const Rect place{box.x + 20 + static_cast<float>(i / 5) * 335, box.y + 20 + static_cast<float>(i % 5) * 79, 325, 70};
        const std::string key = languages[i].key;
        const bool isOn = key == config_.language;
        Kit::Look look{isOn ? ui_.theme.brand : color::lavender, isOn ? ui_.theme.mint : ui_.theme.brandBlue, 32, 14};
        if (kit_.button("language " + key, place, languages[i].name, look, true, "click", isOn)) later([this, key] {
            closeDialog();
            if (key == config_.language) return;
            config_.language = key;
            config_.save();
            loadLanguage(key);
        });
    }
}

void App::drawDeleteAccount() {
    const Rect box = dialogBox(560, 250);
    c.round(box, 24, color::roseWhisper);
    c.fit(i18n_.settings("deleteAccount"), {box.x + 20, box.y + 24, box.w - 40, 60}, {40, color::red, true});
    Kit::Look look{color::red, color::roseWhisper, 44, 20};
    look.frameInset = 4, look.frameWidth = 2;
    if (kit_.button("delete account", {box.x + 30, box.y + 110, box.w - 60, 104}, i18n_.settings("delete"), look)) later([this] {
        closeDialog();
        if (isWaiting_) return;
        isWaiting_ = true;
        net_.deleteAccountAsync();
    });
}

void App::drawControls() {
    // Those that move and scroll have several faces and no key of their own.
    enum Special : uint32_t { PAD = 1u << 30, LEFT_STICK, RIGHT_STICK };
    struct Line { std::vector<uint32_t> keys; std::string text; };
    struct Section { std::string title; std::vector<Line> lines; };
    std::vector<Section> columns[2];
    columns[0] = {
        {own("everywhere"), {{{PAD, LEFT_STICK}, own("move")}, {{KEY_CONFIRM}, own("press")}, {{KEY_CANCEL}, own("back")}, {{RIGHT_STICK}, own("scroll")}, {{KEY_START}, own("mainButton")}, {{KEY_SELECT}, i18n_.reference("reference")}}},
        {own("menu"), {{{KEY_L, KEY_R}, own("modes")}}},
        {i18n_.reference("reference"), {{{KEY_L, KEY_R}, own("turnPage")}}}};
    columns[1] = {
        {own("battle"), {{{KEY_CONFIRM}, own("chooseCards")}, {{KEY_SQUARE}, own("act")}, {{KEY_L, KEY_R}, own("changeTarget")}, {{KEY_TRIANGLE}, i18n_.game("usedMiracles")}, {{KEY_CANCEL}, own("takeBack")}}},
        {i18n_.modeName("private"), {{{KEY_TRIANGLE}, i18n_.privateRoom("chat")}, {{KEY_SQUARE}, i18n_.privateRoom("chatLog")}}}};
    // What only servers with these mods have
    if (modeInfo("open-melee")) columns[0].push_back({i18n_.modeName("open-melee"), {{{KEY_TRIANGLE}, i18n_.text("mod:open-melee", "newRoom")}}});
    if (hasReplays()) {
        const std::string replays = i18n_.text("mod:replays", "replays");
        columns[0][1].lines.push_back({{KEY_TRIANGLE}, replays});
        columns[1].push_back({replays, {{{KEY_L, KEY_R}, own("turns")}, {{KEY_TRIANGLE}, own("playPause")}, {{KEY_SQUARE}, own("speed")}}});
    }

    c.rect({0, 0, STAGE_W, stageH()}, ui_.theme.cream);
    constexpr float EDGE = 12, GAP = 8;
    float h = 38; // of a line, so that the longer column fills the page at most
    for (const auto& column : columns) {
        float lines = 0;
        for (const auto& section : column) lines += 1 + static_cast<float>(section.lines.size());
        h = std::min(h, (stageH() - 2 * EDGE - GAP * static_cast<float>(column.size() - 1)) / lines);
    }
    const uint32_t ink = ui_.theme.brand, light = ui_.theme.mint;
    const auto drawFace = [&](uint32_t key, float x, float y) {
        if (key == PAD) {
            c.round({x + 1, y - 4, 24, 8}, 3, ink);
            c.round({x + 9, y - 12, 8, 24}, 3, ink);
        } else if (key == LEFT_STICK || key == RIGHT_STICK) {
            c.circle(x + 13, y, 13, ink);
            c.border({x + 3, y - 10, 20, 20}, 10, 1.5f, light);
            c.text(key == LEFT_STICK ? "L" : "R", {x, y - 11, 26, 22}, {13, light, true});
        } else drawKey(key, x, y, light, ink);
    };
    for (int side = 0; side < 2; ++side) {
        const float w = (STAGE_W - 3 * EDGE) / 2, x = EDGE + static_cast<float>(side) * (w + EDGE);
        float y = EDGE;
        for (const auto& section : columns[side]) {
            const Rect box{x, y, w, h * (1 + static_cast<float>(section.lines.size()))};
            c.round(box, 12, ui_.theme.mint);
            c.round({x, y, w, h - 3}, {12, 12, 0, 0}, ink);
            c.fit(section.title, {x + 14, y, w - 28, h - 3}, {20, light, true, Align::Left});
            y += h;
            for (const auto& line : section.lines) {
                float at = x + 12;
                for (const uint32_t key : line.keys) drawFace(key, at, y + h / 2 - 1), at += 30;
                c.fit(line.text, {x + 86, y - 1, w - 98, h}, {20, color::text, false, Align::Left});
                y += h;
            }
            y += GAP;
        }
    }
}

void App::drawCredits() {
    c.rect({0, 0, STAGE_W, stageH()}, ui_.theme.cream);
    ui_.beginScroll("credits", {0, 0, STAGE_W, stageH()}, 1130);
    float y = 30;
    const Rect title{STAGE_W / 2 - 200, y, 400, 76};
    c.border(title, 14, 2, ui_.theme.leaf);
    c.fit(i18n_.app("title"), title.inset(10, 0), {34, ui_.theme.leaf, true});
    y += 100;
    const auto credit = [&](const std::string& name, bool isMajor, float space) {
        const float small = isMajor ? 36 : 28, large = isMajor ? 48 : 34;
        c.fit(i18n_.settings(name), {20, y, STAGE_W - 40, small}, {isMajor ? 27.0f : 21.0f, ui_.theme.leaf});
        c.fit(i18n_.settings(name + "Credit"), {20, y + small, STAGE_W - 40, large}, {isMajor ? 38.0f : 26.0f, ui_.theme.leaf, true});
        y += small + large + space;
    };
    credit("design", true, 6);
    Kit::Look look{ui_.theme.leaf, ui_.theme.cream, 25, 14};
    if (kit_.button("author", {STAGE_W / 2 - 130, y, 260, 56}, "X @guuji", look)) openWebPage("https://x.com/guuji");
    y += 86;
    credit("art", true, 24);
    credit("soundMaterials", false, 18);
    for (const char* language : {"pt", "zhHans", "fr", "zhHant", "ko", "ru", "es", "tr"}) credit(std::string(language) + "Translation", false, 18);
    ui_.endScroll();
}

} // namespace gf

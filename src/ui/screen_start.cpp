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
    Canvas::Saved saved(c);
    c.translate(SIDE, 0);
    c.sprite("logo", {240, 90, 590, 190});
    const float left = 300, top = 300;
    c.outlined(i18n_.home("userName"), {left + 50, top, 360, 30}, {25, ui_.theme.brand, true, Align::Left}, color::yellowWhisper, 1);
    if (kit_.textField("name", {left + 50, top + 40, 360, 34}, nameDraft_, ui_.theme.olive, ui_.theme.brand)) {
        askText(i18n_.home("userName"), nameDraft_, NAME_WIDTH, [this](const std::string& text) { nameDraft_ = shortened(trimmed(text)); });
    }
    Kit::Look look{ui_.theme.brand, ui_.theme.mint, 60, 20};
    look.frameInset = 4, look.frameWidth = 2;
    const std::string label = isEntering_ ? std::string(1 + static_cast<int>(timeMs_ / 400) % 3, '.') : i18n_.home("setUserName");
    if (kit_.button("enter", {left, top + 100, 480, 90}, label, look, true, "click", true)) submitName();
    else if (ui_.isActive() && ui_.take(KEY_START)) {
        click();
        submitName();
    }
    ui_.hint(KEY_START, "play");

    // In place of the links to the shops: where to play
    const bool isOfficial = config_.serverProfile == "official";
    for (const bool official : {true, false}) {
        const bool isOn = official == isOfficial;
        const Rect box{official ? 300.0f : 545.0f, 530, 235, 44};
        Kit::Look choice{isOn ? ui_.theme.brand : ui_.theme.mint, isOn ? ui_.theme.mint : ui_.theme.brand, 22, 22};
        choice.edge = 2, choice.edgeColor = ui_.theme.brand;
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
    if (kit_.textField("address", {300, 586, 480, 34}, config_.dogfieldUrl, ui_.theme.olive, ui_.theme.brand, 21)) {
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

void App::drawModeCard(const ModeInfo& mode, const Rect& box) {
    Ui::Options options;
    options.radius = 40;
    const uint32_t ground = cardGround(mode), ink = cardInk(mode);
    const bool isInverse = ground == color::brand;
    if (ui_.button("mode " + mode.key, box, options, [&] {
        c.round(box, 40, ground);
        if (isInverse) c.border(box.inset(4), 36, 2, ink);
        else c.border(box, 40, 4, ink);
        c.fit(i18n_.modeName(mode.key), {box.x + 15, box.y + 15, box.w - 30, 80}, {70, ink, true});
        const Rect line{box.x + 10, box.y + 100, box.w - 20, 50};
        c.rect(line, ink);
        const auto count = userCounts_.find(mode.key);
        c.fit(fillField(i18n_.menu("userCount"), "count", std::to_string(count == userCounts_.end() ? 0 : count->second)), line.inset(20, 0), {30, ground, false, Align::Right});
        c.fit(i18n_.modeDesc(mode.key), {box.x + 10, box.y + 158, box.w - 20, 30}, {22, ink});
        if (isWaiting_ && createdMode_ == mode.key) c.round(box, 40, rgb(0, 64));
    })) later([this, mode] { enterMode(mode); });
}

void App::drawMenu() {
    drawBackdrop("menu");
    const auto modes = menuModes();
    const int count = static_cast<int>(modes.size());
    if (count <= 3) {
        for (int i = 0; i < count; ++i) drawModeCard(modes[i], {(STAGE_W - 500) / 2, 20 + i * 210.0f, 500, 200});
        return;
    }
    // Training comes first and Open Melee after it. With one mode more than the original, those two share the row with Hidden Melee.
    std::vector<ModeInfo> sorted = modes;
    const auto order = [](const ModeInfo& mode) { return mode.key == "training" ? -2 : mode.key == "open-melee" ? -1 : 0; };
    std::stable_sort(sorted.begin(), sorted.end(), [&](const ModeInfo& a, const ModeInfo& b) { return order(a) < order(b); });
    const bool isCross = count == 4 && std::any_of(modes.begin(), modes.end(), [](const ModeInfo& mode) { return mode.key == "open-melee"; });
    struct Place { float x, y; };
    std::vector<Place> places;
    const float w = (STAGE_W - 80) / 2;
    int column = 0, row = 0;
    for (int i = 0; i < count; ++i) {
        const bool isWide = isCross ? sorted[i].key == "training" || sorted[i].key == "duel" : i == count - 1 && count % 2 == 1;
        if (isWide) {
            if (column) ++row, column = 0;
            places.push_back({(STAGE_W - w) / 2, row++ * 210.0f});
        } else {
            places.push_back({30 + column * (w + 20), row * 210.0f});
            if (++column == 2) column = 0, ++row;
        }
    }
    const float height = (row + (column ? 1 : 0)) * 210.0f - 10 + 40, top = std::max(20.0f, (STAGE_H - height) / 2 + 20);
    const Rect view{0, 0, STAGE_W, STAGE_H};
    ui_.beginScroll("menu", view, height);
    for (int i = 0; i < count; ++i) drawModeCard(sorted[i], {places[i].x, places[i].y + top, w, 200});
    ui_.endScroll();
}

void App::drawPasswordForm(const std::string& caption, const std::string& action, std::string& value, int maxLength, const std::function<void()>& submit) {
    const Rect box{300, 180, 480, 300};
    c.round(box, 20, ui_.theme.mint);
    c.fit(caption, {box.x + 30, box.y + 40, 420, 30}, {25, ui_.theme.brand, true, Align::Left});
    if (kit_.textField("text", {box.x + 30, box.y + 80, 420, 35}, value, ui_.theme.brand, ui_.theme.brand)) {
        askText(caption, value, maxLength, [&value](const std::string& text) { value = trimmed(text); });
    }
    const auto go = [this, caption, maxLength, submit, &value] { // it runs after the dialog was drawn
        if (!value.empty()) return submit();
        askText(caption, "", maxLength, [&value, submit](const std::string& text) {
            value = trimmed(text);
            if (!value.empty()) submit();
        });
    };
    Kit::Look look{ui_.theme.brand, ui_.theme.mint, 60, 20};
    look.frameInset = 4, look.frameWidth = 2;
    const std::string label = isWaiting_ ? std::string(1 + static_cast<int>(timeMs_ / 400) % 3, '.') : action;
    if (kit_.button("submit", {box.x + 20, box.y + 150, 440, 100}, label, look, true, "click", true)) later(go);
    else if (ui_.take(KEY_START)) {
        click();
        later(go);
    }
    ui_.hint(KEY_START, "play");
}

// Settings

Ui::State App::settingsAction(const std::string& id, const Rect& box, const std::string& label) {
    Kit::Look look{ui_.theme.leaf, ui_.theme.cream, 25, 5};
    look.isBold = false;
    look.frameInset = 2, look.frameWidth = 1, look.frameRadius = 5;
    return kit_.button(id, box, label, look);
}

void App::drawSettings() {
    c.rect({0, 0, STAGE_W, STAGE_H}, ui_.theme.cream);
    static float modesHeight = 0; // of the last frame
    ui_.beginScroll("settings", {0, 0, STAGE_W, STAGE_H}, 270 + modesHeight);
    c.translate(SIDE, 0);
    kit_.icon("language", {390, 50, 40, 40}, ui_.theme.olive);
    Ui::Options options;
    options.radius = 5;
    const Rect box{440, 50, 200, 40};
    options.isPreferred = true;
    if (ui_.button("language", box, options, [&] {
        c.round(box, 5, ui_.theme.input);
        c.border(box, 5, 2, ui_.theme.olive);
        c.fit(i18n_.langName(config_.language), {box.x + 10, box.y, 152, 40}, {25, ui_.theme.brand, false, Align::Left});
        c.shape({{box.right() - 28, box.y + 16}, {box.right() - 12, box.y + 16}, {box.right() - 20, box.y + 26}}, ui_.theme.brand);
    })) later([this] { openDialog({"language", [this] { drawLanguagePicker(); }}); });
    if (settingsAction("credits", {190, 130, 340, 40}, own("credits"))) later([this] { show(Page::Credits); });
    if (settingsAction("privacy", {550, 130, 340, 40}, i18n_.settings("privacyPolicy"))) openWebPage("https://godfield.net/privacy");
    if (settingsAction("delete", {370, 190, 340, 40}, i18n_.settings("deleteAccount"))) later([this] { openDialog({"delete", [this] { drawDeleteAccount(); }}); });
    modesHeight = drawMenuModes(270);
    ui_.endScroll();
}

void App::drawLanguagePicker() {
    const Rect box{210, 110, 660, 440};
    c.round(box, 20, ui_.theme.mint);
    auto languages = allLanguages();
    std::sort(languages.begin(), languages.end(), [](const LanguageInfo& a, const LanguageInfo& b) { return a.key < b.key; });
    for (size_t i = 0; i < languages.size(); ++i) {
        const Rect place{box.x + 20 + static_cast<float>(i / 5) * 320, box.y + 15 + static_cast<float>(i % 5) * 85, 300, 70};
        Kit::Look look{ui_.theme.brand, ui_.theme.mint, 35, 5};
        look.frameInset = 2, look.frameWidth = 1;
        const std::string key = languages[i].key;
        if (kit_.button("language " + key, place, languages[i].name, look, true, "click", key == config_.language)) later([this, key] {
            closeDialog();
            if (key == config_.language) return;
            config_.language = key;
            config_.save();
            loadLanguage(key);
        });
    }
}

void App::drawDeleteAccount() {
    const Rect box{300, 180, 480, 300};
    c.round(box, 20, color::roseWhisper);
    c.fit(i18n_.settings("deleteAccount"), {box.x + 10, box.y + 40, 460, 70}, {60, color::red, true});
    Kit::Look look{color::red, color::roseWhisper, 60, 20};
    look.frameInset = 4, look.frameWidth = 2;
    if (kit_.button("delete account", {box.x + 20, box.y + 150, 440, 100}, i18n_.settings("delete"), look)) later([this] {
        closeDialog();
        if (isWaiting_) return;
        isWaiting_ = true;
        net_.deleteAccountAsync();
    });
}

void App::drawCredits() {
    c.rect({0, 0, STAGE_W, STAGE_H}, ui_.theme.cream);
    ui_.beginScroll("credits", {0, 0, STAGE_W, STAGE_H}, 1220);
    c.translate(SIDE, 0);

    float y = 50;
    const Rect title{340, y, 400, 80};
    c.border(title.inset(2), 10, 2, ui_.theme.leaf);
    c.fit(i18n_.app("title"), title.inset(10, 0), {30, ui_.theme.leaf, true});
    y += 120;
    const auto credit = [&](const std::string& name, bool isMajor, float space) {
        const float small = isMajor ? 40 : 30, large = isMajor ? 50 : 30;
        c.fit(i18n_.settings(name), {20, y, 1040, small}, {isMajor ? 30.0f : 20.0f, ui_.theme.leaf});
        c.fit(i18n_.settings(name + "Credit"), {20, y + small, 1040, large}, {isMajor ? 40.0f : 24.0f, ui_.theme.leaf, true});
        y += small + large + space;
    };
    credit("design", true, 0);
    if (settingsAction("author", {440, y, 200, 40}, "X @guuji")) openWebPage("https://x.com/guuji");
    y += 80;
    credit("art", true, 30);
    credit("soundMaterials", false, 20);
    for (const char* language : {"pt", "zhHans", "fr", "zhHant", "ko", "ru", "es", "tr"}) credit(std::string(language) + "Translation", false, 20);
    ui_.endScroll();
}

} // namespace gf

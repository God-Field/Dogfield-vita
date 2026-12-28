#include <algorithm>
#include <cmath>
#include "ui/app.hpp"
#include "ui/texts.hpp"

// The two bars with the page between them, and what lies over it.
namespace gf {

void App::drawFrame() {
    // Rooms of the Tournament have colours of their own.
    ui_.theme = Theme{};
    if (page_ == Page::Room && roomMode_ == "tournament") {
        ui_.theme = {rgb(0xf8b878), rgb(0xcc5a00), rgb(0xb85000), rgb(0xfff6ec), rgb(0xfffaf4), rgb(0xffe6c8), rgb(0xe08a3c), rgb(0xa5835c), rgb(0x8a3800)};
    }
    ui_.enter(isBibleOpen_ ? "bible" : std::to_string(static_cast<int>(page_)) + (page_ != Page::Room ? "" : battle_ ? " battle " + roomId_ : isRoomKnown_ ? " lobby " + roomId_ : " waiting"));
    ui_.begin(frameMs_);
    c.begin(ui_.theme.page);
    c.resize(SCREEN_H / FRAME_H);
    {
        Canvas::Saved saved(c);
        c.clip({0, BAR, STAGE_W, STAGE_H});
        c.translate(0, BAR);
        if (isBibleOpen_) drawBible();
        else switch (page_) {
            case Page::Home: drawHome(); break;
            case Page::Menu: drawMenu(); break;
            case Page::Settings: drawSettings(); break;
            case Page::Credits: drawCredits(); break;
            case Page::Duel: drawDuel(); break;
            case Page::Room: drawRoom(); break;
            case Page::Rooms: drawRooms(); break;
            case Page::Replays: drawReplays(); break;
            case Page::Replay: drawBattle(); break;
        }
        if (page_ == Page::Room && isPrivate_) {
            if (!isBibleOpen_ && !chat_.isHidden) drawCrossingMessages();
            if (isLogOpen_ && !isBibleOpen_ && !chat_.isHidden) drawChatLog();
        }
    }
    ui_.setInBar(true);
    drawTopBar();
    drawBottomBar();
    ui_.setInBar(false);
    if (dialog_ && !isBibleOpen_) drawDialog();
    drawStatus();

    // What no part of the page wanted
    ui_.setInBar(true);
    if (canGoBack() && ui_.take(KEY_CANCEL)) later([this] { goBack(); });
    if (ui_.take(KEY_SELECT)) later([this] { toggleBible(); });
    if (canGoBack()) ui_.hint(KEY_CANCEL, "back");
    ui_.hint(KEY_SELECT, "reference");
    ui_.setInBar(false);
    drawHints();
    ui_.end();
    c.end();
}

void App::drawBackdrop(const std::string& name, float alpha) {
    Canvas::Saved saved(c);
    c.fade(alpha);
    c.cover("screens/" + name, {0, 0, STAGE_W, STAGE_H});
}

std::string App::pageTitle() const {
    if (isBibleOpen_) return i18n_.reference("reference");
    switch (page_) {
        case Page::Settings: return i18n_.settings("settings");
        case Page::Credits: return own("credits");
        case Page::Duel: return i18n_.modeName(createdMode_);
        case Page::Rooms: return i18n_.modeName("open-melee");
        case Page::Room: case Page::Replay: return i18n_.modeName(roomMode_);
        case Page::Replays: return i18n_.text("mod:replays", "replays");
        default: return "";
    }
}

void App::drawTopBar() {
    c.rect({0, 0, STAGE_W, BAR}, ui_.theme.brand);
    if (canGoBack() && kit_.barButton("back", {0, 0, 120, BAR}, "back", "", nullptr)) later([this] { goBack(); });
    c.fit(pageTitle(), {130, 4, isCupGame() ? 290.0f : 400.0f, 24}, {22, ui_.theme.mint, true, Align::Left});
    if (battle_ && battle_->hasStarted() && !isBibleOpen_) {
        // Turns until everybody dies
        const auto limit = battle_->doomLimit();
        const float w = limit ? 160 : 120, middle = isCupGame() ? 510 : STAGE_W / 2; // the bracket needs room
        const Rect box{middle - w / 2, 1, w, 28};
        c.round(box, 14, battle_->isLastJudgment() ? color::ink : ui_.theme.mint);
        c.border(box, 14, 2, ui_.theme.brand);
        c.rich({{"G.F.", ui_.theme.orangeDark, true}, {std::to_string(battle_->doomCount()) + (limit ? " /" + std::to_string(*limit) : ""), color::pinkLight, true}}, box, {20, ui_.theme.orangeDark, true});
    }
    if (isCupGame() && cup_.cup && kit_.barButton("bracket", {STAGE_W - 400, 0, 200, BAR}, "ranking", cupText("bracket"))) later([this] { toggleBracket(); });
    if (kit_.barButton("bible", {STAGE_W - 200, 0, 200, BAR}, "reference", i18n_.reference("reference"), nullptr)) later([this] { toggleBible(); });
}

void App::drawBottomBar() {
    c.rect({0, FRAME_H - BAR, STAGE_W, BAR}, ui_.theme.brand);
    Canvas::Saved saved(c);
    c.translate(0, FRAME_H - BAR);
    if (page_ != Page::Home && hasSignedIn_) c.fit(config_.playerName, {10, 0, 200, 30}, {20, ui_.theme.mint});
    const Rect middle{STAGE_W / 2 - 100, 0, 200, BAR};
    if (page_ == Page::Home || page_ == Page::Settings) {
        if (kit_.barButton("settings", middle, "settings", i18n_.settings("settings"), nullptr)) later([this] { toggleSettings(); });
    } else if (page_ == Page::Menu) {
        if (hasReplays() && kit_.barButton("replays", middle, "history", i18n_.text("mod:replays", "replays"))) later([this] { enterReplays(); });
    } else if (page_ == Page::Duel) {
        const auto* mode = modeInfo(createdMode_);
        if (mode && mode->rated && kit_.barButton("ranking", middle, "ranking", i18n_.duel("ranking"))) later([this] {
            isBibleOpen_ = false;
            isRankingOpen_ = !isRankingOpen_;
            if (isRankingOpen_ && ranking_.empty() && rankingTag_ == 0) rankingTag_ = net_.readDocAsync("rankings/" + createdMode_);
        });
    } else if (page_ == Page::Room && isPrivate_ && !room_.users.empty()) drawChatBar();
    else if (page_ == Page::Replay && replay_) drawReplayControls();
    drawVolume();
}

void App::drawVolume() {
    const int level = config_.muted ? 0 : config_.volume;
    const auto set = [this](int volume) {
        config_.muted = volume == 0;
        if (volume > 0) config_.volume = volume;
        audio_.setMuted(config_.muted);
        audio_.setVolume(config_.volume);
        config_.save();
    };
    const float left = STAGE_W - 160;
    Ui::Options options;
    options.radius = 5;
    options.sound = nullptr;
    if (ui_.button("mute", {left, 0, 30, BAR}, options, [&] {
        Canvas::Saved saved(c);
        if (level == 0) c.fade(0.25f);
        kit_.icon(level == 0 ? "muted" : level <= 50 ? "volume-low" : "volume", {left, 0, 30, 30}, ui_.theme.mint);
    })) set(level == 0 ? std::max(10, config_.volume) : 0);
    if (ui_.isFocused("mute")) {
        if (ui_.take(KEY_L, true)) set(std::max(0, level - 10));
        if (ui_.take(KEY_R, true)) set(std::min(100, level + 10));
        ui_.hint(KEY_L, "volume-low");
        ui_.hint(KEY_R, "volume");
    }
    options.isFocusable = false; // too many for the focus, which has L and R for this
    options.radius = 0;
    for (int step = 10; step <= 100; step += 10) {
        const Rect box{left + 30 + (step / 10 - 1) * 12.0f, 0, 12, BAR};
        if (ui_.button("volume " + std::to_string(step), box, options, [&] {
            c.rect({box.x + 1, 5, 10, 20}, faded(ui_.theme.mint, level >= step ? 1 : 0.25f));
        })) set(step);
    }
}

bool App::mainAction(const std::string& id, const Rect& box, const std::string& label, bool isEnabled, float size) {
    const bool isPressed = kit_.mainAction(id, box, label, isEnabled, size, true).isClicked;
    if (!isEnabled || !ui_.isActive()) return false;
    ui_.hint(KEY_START, "play");
    if (isPressed) return true;
    if (!ui_.take(KEY_START)) return false;
    click();
    return true;
}

/** In the middle of a dimmed page. Pressing beside it closes it. */
void App::drawDialog() {
    ui_.beginLayer();
    c.rect({0, BAR, STAGE_W, STAGE_H}, color::dim);
    Ui::Options outside;
    outside.isFocusable = outside.isTinted = false;
    outside.sound = nullptr;
    if (ui_.area("outside", {0, BAR, STAGE_W, STAGE_H}, outside)) later([this] { goBack(); });
    Canvas::Saved saved(c);
    c.clip({0, BAR, STAGE_W, STAGE_H});
    c.translate(0, BAR);
    c.translate(SIDE, 0);
    const Dialog current = *dialog_; // it can be replaced while it is drawn
    current.draw();
}

/** Something that the player should know, for a few seconds. */
void App::drawStatus() {
    if (status_.empty()) return;
    const float w = std::min(1000.0f, c.width(status_, 24, true) + 60);
    const Rect box{(STAGE_W - w) / 2, BAR + 14, w, 46};
    Canvas::Saved saved(c);
    c.fade(std::min(1.0f, statusMs_ / 250));
    c.round(box, 23, color::red);
    c.border(box, 23, 2, color::roseWhisper);
    c.fit(status_, box.inset(20, 0), {24, color::roseWhisper, true});
}

/** What the buttons of the console do now, in the free part of the upper bar. */
void App::drawHints() {
    const uint32_t ink = ui_.theme.mint;
    const auto isPlate = [](uint32_t key) { return key == KEY_START || key == KEY_SELECT; };
    struct Shown { std::vector<uint32_t> keys; std::string text; float w; };
    std::vector<Shown> shown;
    for (const auto& [key, text] : ui_.hints) {
        // L and R that do the same share a place, and of two uses of a button the first one counts.
        if (std::any_of(shown.begin(), shown.end(), [&](const Shown& other) { return std::find(other.keys.begin(), other.keys.end(), key) != other.keys.end(); })) continue;
        const auto same = std::find_if(shown.begin(), shown.end(), [&](const Shown& other) { return other.text == text; });
        if (same != shown.end()) same->keys.push_back(key), same->w += 27;
        else shown.push_back({{key}, text, (isPlate(key) ? 54.0f : 27.0f) + 27 + 12});
    }
    const bool hasPill = battle_ && battle_->hasStarted() && !isBibleOpen_;
    const float from = isCupGame() && hasPill ? 600 : hasPill ? STAGE_W / 2 + 90 : 540, to = STAGE_W - (isCupGame() && cup_.cup ? 400 : 200) - 4;
    float w = 0;
    for (const auto& hint : shown) w += hint.w;
    // The last ones are the same everywhere, and the first to go.
    while (!shown.empty() && w > to - from) w -= shown.back().w, shown.pop_back();
    float x = to - w;
    for (const auto& hint : shown) {
        for (auto key = hint.keys.rbegin(); key != hint.keys.rend(); ++key) {
            drawKey(*key, x, ink);
            x += isPlate(*key) ? 54 : 27;
        }
        const Rect side{x, 3, 24, 24};
        if (c.hasSprite("icons/" + hint.text)) kit_.icon(hint.text, side, ink);
        else c.fit(hint.text, {side.x - 2, side.y, 30, 24}, {16, ink, true});
        x += 27 + 12;
    }
}

/** The face of a button of the console, in a bar. */
void App::drawKey(uint32_t key, float x, uint32_t ink) {
    const uint32_t ground = rgb(0, 72);
    const bool isCircle = key == KEY_CONFIRM ? in_.isCircleConfirm : key == KEY_CANCEL && !in_.isCircleConfirm;
    const bool isCross = !isCircle && (key == KEY_CONFIRM || key == KEY_CANCEL);
    const char* name = key == KEY_START ? "START" : key == KEY_SELECT ? "SELECT" : key == KEY_L ? "L" : key == KEY_R ? "R" : nullptr;
    if (name) {
        const bool isWide = key == KEY_START || key == KEY_SELECT;
        const Rect plate{x, isWide ? 6.0f : 5.0f, isWide ? 51.0f : 24.0f, isWide ? 18.0f : 20.0f};
        c.round(plate, 7, ground);
        c.text(name, plate, {isWide ? 12.0f : 15.0f, ink, true});
        return;
    }
    c.round({x, 3, 24, 24}, 12, ground);
    const float cx = x + 12, cy = 15;
    if (isCircle) c.border({cx - 7, cy - 7, 14, 14}, 7, 2, rgb(0xffaaaa));
    else if (isCross) {
        c.line(cx - 5, cy - 5, cx + 5, cy + 5, 2, rgb(0xbbddff));
        c.line(cx + 5, cy - 5, cx - 5, cy + 5, 2, rgb(0xbbddff));
    } else if (key == KEY_TRIANGLE) {
        c.line(cx, cy - 7, cx + 7, cy + 5, 2, rgb(0xaaffcc));
        c.line(cx + 7, cy + 5, cx - 7, cy + 5, 2, rgb(0xaaffcc));
        c.line(cx - 7, cy + 5, cx, cy - 7, 2, rgb(0xaaffcc));
    } else if (key == KEY_SQUARE) c.border({cx - 6, cy - 6, 12, 12}, 1, 2, rgb(0xffbbdd));
}

} // namespace gf

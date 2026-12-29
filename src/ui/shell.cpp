#include <algorithm>
#include <cmath>
#include "ui/app.hpp"
#include "ui/texts.hpp"

// The two bars with the page between them, and what lies over it.
namespace gf {

float App::stageH() const {
    const bool hasBattle = !isBibleOpen_ && page_ == Page::Room && battle_, hasControls = !isBibleOpen_ && page_ == Page::Replay;
    return SCREEN_H - BAR - (hasBattle ? 0 : hasControls ? CONTROLS : FOOT);
}

void App::drawFrame() {
    // Rooms of the Tournament have colours of their own.
    ui_.theme = Theme{};
    if (page_ == Page::Room && roomMode_ == "tournament") {
        ui_.theme = {rgb(0xf8b878), rgb(0xcc5a00), rgb(0xb85000), rgb(0xfff6ec), rgb(0xfffaf4), rgb(0xffe6c8), rgb(0xe08a3c), rgb(0xa5835c), rgb(0x8a3800)};
    }
    ui_.enter(isBibleOpen_ ? "bible" : std::to_string(static_cast<int>(page_)) + (page_ != Page::Room ? "" : battle_ ? " battle " + roomId_ : isRoomKnown_ ? " lobby " + roomId_ : " waiting"));
    ui_.begin(frameMs_);
    c.begin(ui_.theme.page);
    {
        Canvas::Saved saved(c);
        c.clip({0, BAR, STAGE_W, stageH()});
        c.translate(0, BAR);
        if (isBibleOpen_) drawBible();
        else switch (page_) {
            case Page::Home: drawHome(); break;
            case Page::Menu: drawMenu(); break;
            case Page::Settings: drawSettings(); break;
            case Page::Credits: drawCredits(); break;
            case Page::Controls: drawControls(); break;
            case Page::Duel: drawDuel(); break;
            case Page::Room: drawRoom(); break;
            case Page::Rooms: drawRooms(); break;
            case Page::Replays: drawReplays(); break;
            case Page::Replay: drawBattle(); break;
        }
        if (page_ == Page::Room && isPrivate_ && !isBibleOpen_ && !chat_.isHidden && !(dialog_ && dialog_->name == "chat")) drawCrossingMessages();
    }
    ui_.setInBar(true);
    drawTopBar();
    if (!isBibleOpen_ && page_ == Page::Replay && replay_) {
        c.rect({0, SCREEN_H - CONTROLS, STAGE_W, CONTROLS}, ui_.theme.brand);
        Canvas::Saved saved(c);
        c.translate(0, SCREEN_H - CONTROLS);
        drawReplayControls();
    }
    ui_.setInBar(false);
    if (dialog_ && !isBibleOpen_) drawDialog();
    drawStatus();

    // What no part of the page wanted
    ui_.setInBar(true);
    if (canGoBack() && ui_.take(KEY_CANCEL)) later([this] { goBack(); });
    if (ui_.take(KEY_SELECT)) later([this] { toggleBible(); });
    const bool isCancelUsed = std::any_of(ui_.hints.begin(), ui_.hints.end(), [](const auto& hint) { return hint.first == KEY_CANCEL; });
    if (canGoBack() && !isCancelUsed) ui_.hint(KEY_CANCEL, "back");
    ui_.hint(KEY_SELECT, "reference");
    ui_.setInBar(false);
    drawHints();
    ui_.end();
    c.end();
}

void App::drawBackdrop(const std::string& name, float alpha) {
    Canvas::Saved saved(c);
    c.fade(alpha);
    c.cover("screens/" + name, {0, 0, STAGE_W, stageH()});
}

std::string App::pageTitle() const {
    if (isBibleOpen_) return i18n_.reference("reference");
    switch (page_) {
        case Page::Menu: return config_.playerName;
        case Page::Settings: return i18n_.settings("settings");
        case Page::Credits: return own("credits");
        case Page::Controls: return own("controls");
        case Page::Duel: return i18n_.modeName(createdMode_);
        case Page::Rooms: return i18n_.modeName("open-melee");
        case Page::Room: case Page::Replay: return i18n_.modeName(roomMode_);
        case Page::Replays: return i18n_.text("mod:replays", "replays");
        default: return "";
    }
}

bool App::barTool(const std::string& id, const std::string& icon, bool isOn, const char* sound) {
    barRight_ -= 64;
    const Rect box{barRight_, 0, 64, BAR}, face = box.inset(4, 5);
    Ui::Options options;
    options.radius = 10;
    options.sound = sound;
    return ui_.button(id, box, options, [&] {
        c.round(face, 10, isOn ? color::peach : ui_.theme.mint);
        kit_.icon(icon, {face.cx() - 16, face.cy() - 16, 32, 32}, ui_.theme.brand);
    }).isClicked;
}

void App::drawTopBar() {
    c.rect({0, 0, STAGE_W, BAR}, ui_.theme.brand);
    float left = 16;
    if (canGoBack()) {
        const Rect box{0, 0, 72, BAR}, face = box.inset(6, 5);
        Ui::Options options;
        options.radius = 10;
        options.sound = nullptr;
        if (ui_.button("back", box, options, [&] {
            c.round(face, 10, ui_.theme.mint);
            kit_.icon("back", {face.cx() - 16, face.cy() - 16, 32, 32}, ui_.theme.brand);
        })) later([this] { goBack(); });
        left = 84;
    }
    const bool isBattle = battle_ && !isBibleOpen_, hasPill = isBattle && battle_->hasStarted();
    const std::string title = pageTitle();
    const float room = hasPill ? 176 : 380;
    c.fit(title, {left, 0, room, BAR}, {26, ui_.theme.mint, true, Align::Left});
    hintLeft_ = left + std::min(room, c.width(title, 26, true)) + 20;
    if (hasPill) {
        // Turns until everybody dies
        const auto limit = battle_->doomLimit();
        const Rect box{left + room + 10, 7, limit ? 172.0f : 124.0f, BAR - 14};
        c.round(box, box.h / 2, battle_->isLastJudgment() ? color::ink : ui_.theme.mint);
        c.rich({{"G.F.", ui_.theme.orangeDark, true}, {std::to_string(battle_->doomCount()) + (limit ? " /" + std::to_string(*limit) : ""), color::pinkLight, true}}, box, {24, ui_.theme.orangeDark, true});
        hintLeft_ = box.right() + 16;
    }
    barRight_ = STAGE_W - 4;
    if (barTool("bible", "reference", isBibleOpen_, nullptr)) later([this] { toggleBible(); });
    if (isBibleOpen_) return;
    if (page_ == Page::Home || page_ == Page::Menu || page_ == Page::Settings) {
        if (barTool("settings", "settings", page_ == Page::Settings, nullptr)) later([this] { toggleSettings(); });
    }
    if (page_ == Page::Room && isPrivate_ && !room_.users.empty() && barTool("log", chat_.isHidden ? "chat-hidden" : "chat-all", dialog_ && dialog_->name == "chat")) later([this] { openChat(); });
    if (isCupGame() && cup_.cup && barTool("bracket", "ranking", dialog_ && dialog_->name == "bracket")) later([this] { toggleBracket(); });
    if (hasPill) {
        // In a replay the button plays and pauses.
        const bool hasButton = page_ == Page::Room && !dialog_;
        if (barTool("miracles", "miracles", view_.table == BattleView::Table::Miracles) || (hasButton && ui_.take(KEY_TRIANGLE))) view_.toggleTable(BattleView::Table::Miracles);
        if (hasButton) ui_.hint(KEY_TRIANGLE, "miracles");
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
    const Rect page{0, BAR, STAGE_W, stageH()};
    c.rect(page, color::dim);
    Ui::Options outside;
    outside.isFocusable = outside.isTinted = false;
    outside.sound = nullptr;
    if (ui_.area("outside", page, outside)) later([this] { goBack(); });
    Canvas::Saved saved(c);
    c.clip(page);
    c.translate(0, BAR);
    const Dialog current = *dialog_; // it can be replaced while it is drawn
    current.draw();
}

/** Something that the player should know, for a few seconds. */
void App::drawStatus() {
    if (status_.empty()) return;
    const float w = std::min(900.0f, c.width(status_, 24, true) + 60);
    const Rect box{(STAGE_W - w) / 2, BAR + 12, w, 50};
    Canvas::Saved saved(c);
    c.fade(std::min(1.0f, statusMs_ / 250));
    c.round(box, 25, color::red);
    c.border(box, 25, 2, color::roseWhisper);
    c.fit(status_, box.inset(20, 0), {24, color::roseWhisper, true});
}

/** What the buttons of the console do now: under the page, or in a battle in the free part of the upper bar. */
void App::drawHints() {
    const bool isBelow = stageH() == SCREEN_H - BAR - FOOT;
    const uint32_t ink = ui_.theme.mint;
    const auto isPlate = [](uint32_t key) { return key == KEY_START || key == KEY_SELECT; };
    constexpr float KEY_W = 30, PLATE_W = 62, GAP = 18;
    struct Shown { std::vector<uint32_t> keys; std::string text; float w, textW; };
    std::vector<Shown> shown;
    for (const auto& [key, text] : ui_.hints) {
        // L and R that do the same share a place, and of two uses of a button the first one counts.
        if (std::any_of(shown.begin(), shown.end(), [&](const Shown& other) { return std::find(other.keys.begin(), other.keys.end(), key) != other.keys.end(); })) continue;
        const auto same = std::find_if(shown.begin(), shown.end(), [&](const Shown& other) { return other.text == text; });
        if (same != shown.end()) {
            same->keys.push_back(key), same->w += KEY_W;
            continue;
        }
        const float textW = c.hasSprite("icons/" + text) ? 28 : c.width(text, 18, true) + 4;
        shown.push_back({{key}, text, (isPlate(key) ? PLATE_W : KEY_W) + textW + GAP, textW});
    }
    const float from = isBelow ? 12 : hintLeft_, to = isBelow ? STAGE_W - 12 : barRight_ - 8, y = isBelow ? SCREEN_H - FOOT / 2 : BAR / 2;
    if (isBelow) c.rect({0, SCREEN_H - FOOT, STAGE_W, FOOT}, ui_.theme.brand);
    float w = -GAP;
    for (const auto& hint : shown) w += hint.w;
    // The last ones are the same everywhere, and the first to go.
    while (!shown.empty() && w > to - from) w -= shown.back().w, shown.pop_back();
    float x = isBelow ? (STAGE_W - w) / 2 : to - w;
    for (const auto& hint : shown) {
        for (auto key = hint.keys.rbegin(); key != hint.keys.rend(); ++key) {
            drawKey(*key, x, y, ink);
            x += isPlate(*key) ? PLATE_W : KEY_W;
        }
        if (c.hasSprite("icons/" + hint.text)) kit_.icon(hint.text, {x, y - 13, 26, 26}, ink);
        else c.text(hint.text, {x, y - 14, hint.textW, 28}, {18, ink, true, Align::Left});
        x += hint.textW + GAP;
    }
}

/** The face of a button of the console, in a bar. */
void App::drawKey(uint32_t key, float x, float y, uint32_t ink, uint32_t ground) {
    const bool isCircle = key == KEY_CONFIRM ? in_.isCircleConfirm : key == KEY_CANCEL && !in_.isCircleConfirm;
    const bool isCross = !isCircle && (key == KEY_CONFIRM || key == KEY_CANCEL);
    const char* name = key == KEY_START ? "START" : key == KEY_SELECT ? "SELECT" : key == KEY_L ? "L" : key == KEY_R ? "R" : nullptr;
    if (name) {
        const bool isWide = key == KEY_START || key == KEY_SELECT;
        const Rect plate{x, y - 11, isWide ? 58.0f : 27.0f, 22};
        c.round(plate, 8, ground);
        c.text(name, plate, {isWide ? 13.0f : 17.0f, ink, true});
        return;
    }
    c.circle(x + 13, y, 13, ground);
    const float cx = x + 13, cy = y;
    if (isCircle) c.border({cx - 7, cy - 7, 14, 14}, 7, 2.5f, rgb(0xffaaaa));
    else if (isCross) {
        c.line(cx - 6, cy - 6, cx + 6, cy + 6, 2.5f, rgb(0xbbddff));
        c.line(cx + 6, cy - 6, cx - 6, cy + 6, 2.5f, rgb(0xbbddff));
    } else if (key == KEY_TRIANGLE) {
        c.line(cx, cy - 8, cx + 7, cy + 5, 2.5f, rgb(0xaaffcc));
        c.line(cx + 7, cy + 5, cx - 7, cy + 5, 2.5f, rgb(0xaaffcc));
        c.line(cx - 7, cy + 5, cx, cy - 8, 2.5f, rgb(0xaaffcc));
    } else if (key == KEY_SQUARE) c.border({cx - 6, cy - 6, 12, 12}, 1, 2.5f, rgb(0xffbbdd));
}

} // namespace gf

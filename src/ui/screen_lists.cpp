#include <algorithm>
#include <cmath>
#include <dirent.h>
#include "net/read_file.hpp"
#include "net/save_file.hpp"
#include "platform/paths.hpp"
#include "platform/system.hpp"
#include "ui/app.hpp"
#include "ui/texts.hpp"

// Two lists of mods: the open rooms of Open Melee, and finished battles with the page that plays them.
namespace gf {

static constexpr float LIST_W = 916;
static const std::string REPLAYS = "mod:replays", MELEE = "mod:open-melee";
static std::string dots(float ms) { return std::string(1 + static_cast<int>(ms / 400) % 3, '.'); }

// Open Melee

void App::drawRooms() {
    drawBackdrop("menu");
    constexpr float ROW = 94;
    const float height = 86 + static_cast<float>(openRooms_.size()) * ROW + 4;
    const float offset = ui_.beginScroll("rooms", {0, 0, STAGE_W, stageH()}, height);
    Kit::Look look{ui_.theme.mint, ui_.theme.brand, 36, 20};
    look.edge = 4, look.edgeColor = ui_.theme.brand, look.padding = 16;
    Ui::State state = kit_.button("new room", {STAGE_W / 2 - 230, 10, 460, 66}, i18n_.text(MELEE, "newRoom"), look, true, "click", true);
    if (state || ui_.take(KEY_TRIANGLE)) later([this] {
        roomNameDraft_ = firstLetters(fillField(i18n_.text(MELEE, "room"), "name", config_.playerName), 20);
        openDialog({"new room", [this] {
            drawPasswordForm(i18n_.text(MELEE, "roomName"), i18n_.text(MELEE, "create"), roomNameDraft_, 20, [this] {
                createRoom("open-melee", {{"password", OpenRoom::freeName(roomNameDraft_, openRooms_, 20)}});
            });
        }});
    });
    ui_.hint(KEY_TRIANGLE, i18n_.text(MELEE, "newRoom"));
    float y = 86;
    for (const auto& room : openRooms_) {
        if (y + ROW > offset - 160 && y < offset + stageH() + 160) drawRoomRow(room, {(STAGE_W - LIST_W) / 2, y, LIST_W, ROW - 10});
        y += ROW;
    }
    if (areRoomsKnown_ && openRooms_.empty()) c.fit(i18n_.text(MELEE, "none"), {20, 200, STAGE_W - 40, 50}, {34, ui_.theme.brand});
    ui_.endScroll();
}

void App::drawRoomRow(const OpenRoom& room, const Rect& box) {
    static const char* const names[] = {"waiting", "battle", "closed"};
    const bool isWaiting = room.state == OpenRoom::Waiting, isClosed = room.state == OpenRoom::Closed;
    Ui::Options options;
    options.radius = 10;
    options.isEnabled = !isClosed;
    if (ui_.button("room " + room.id, box, options, [&] {
        const uint32_t line = ui_.theme.brand;
        c.round(box, 14, line);
        const Rect name{box.x + 5, box.y + 5, box.w - 10, 38};
        c.round(name, 10, ui_.theme.mint);
        c.fit(room.name, {name.x + 186, name.y, name.w - 200, 38}, {28, line, true, Align::Left});
        const Rect status{name.x + 3, name.y + 3, 170, 32};
        const uint32_t ink = isWaiting ? rgb(0xcc9944) : isClosed ? color::gray : color::pink;
        c.round(status, 8, isWaiting ? color::yellowWhisper : isClosed ? color::neutral : color::roseWhisper);
        c.border(status, 8, 1, ink);
        c.fit(i18n_.text(MELEE, names[room.state]), status.inset(7, 0), {23, ink});

        const float gfWidth = room.tiebreakGF ? 170 : 126, low = box.y + 64;
        const Rect gf{status.cx() - gfWidth / 2, low - 15, gfWidth, 30};
        c.round(gf, 15, ui_.theme.mint);
        c.rich({{"G.F.", ui_.theme.orangeDark, true}, {std::to_string(room.gf) + (room.tiebreakGF ? " /" + std::to_string(*room.tiebreakGF) : ""), color::pinkLight, true}}, gf, {22, ui_.theme.orangeDark, true});
        const int count = std::max<int>(room.places, static_cast<int>(room.players.size()));
        const float step = std::min(38.0f, (box.w - 370) / static_cast<float>(std::max(1, count)));
        for (int i = 0; i < count; ++i) {
            const float x = box.x + 192 + (static_cast<float>(i) + 0.5f) * step;
            if (i >= static_cast<int>(room.players.size())) {
                c.circle(x, low, 4, ui_.theme.mint);
                continue;
            }
            const auto& seat = room.players[i];
            kit_.teamIcon(seat.team, {x - 15, low - 15, 30, 30}, faded(teamColors(seat.team).ground, seat.dead ? 0.5f : 1));
        }
        c.fit(fillField(i18n_.menu("userCount"), "count", std::to_string(room.users)), {box.right() - 166, low - 17, 150, 34}, {23, ui_.theme.mint, false, Align::Right});
    })) later([this, id = room.id] { openRoom("open-melee", id); });
}

// Replays

void App::enterReplays() {
    net_.stopAllWatches();
    show(Page::Replays);
    ui_.scrollTo("replays", 0);
    loadReplays(false);
}

void App::loadReplays(bool isMore) {
    nlohmann::json data = {{"mine", areReplaysMine_}};
    if (isMore && !replays_.empty()) data["before"] = replays_.back().id;
    else replays_.clear();
    hasMoreReplays_ = false;
    replaysStatus_ = ListStatus::Loading;
    replaysTag_ = net_.callFunctionAsync("replays:list", {{"data", data}});
}

void App::loadReplay(const std::string& id, int seat, const std::string& roomId, bool isSaving) {
    if (!loadingReplay_.empty()) return;
    loadingReplay_ = id;
    isSavingReplay_ = isSaving;
    replaySeat_ = seat;
    replayRoomId_ = roomId;
    net_.loadReplay(id);
}

void App::openReplay(std::shared_ptr<const Recording> recording) {
    // From the list, or from the end of a battle that is still on the screen
    if (page_ != Page::Replays && !(page_ == Page::Room && battle_ && battle_->isOver() && roomId_ == replayRoomId_)) return;
    std::vector<std::string> cards;
    for (const auto& [key, fields] : mods_->cards) cards.push_back(key);
    RoomSetup setup;
    if (recording->setup) {
        setup = *recording->setup;
        std::string names;
        for (const auto& id : setup.mods) names += (names.empty() ? "" : ", ") + id;
        // Cards have numbers in a recording, so the server needs the same ones.
        if (recording->cards != cards || !mods_->knows(setup)) return setStatus(fillField(i18n_.text(REPLAYS, "needsTheseMods"), "mods", names), 5000);
    } else setup.hiddenCards.insert(cards.begin(), cards.end());
    isBibleOpen_ = false;
    show(Page::Replay);
    roomMode_ = recording->mode;
    enterSetup(setup);
    view_.reset();
    replay_ = std::make_unique<Replay>(catalog_, roomRules(), baseOf(roomMode_) == "duel", std::move(recording), replaySeat_);
    battle_ = replay_->battle();
}

void App::closeReplay() {
    closeDialog();
    battle_.reset();
    replay_.reset();
    if (!replayRoomId_.empty()) return openRoom(roomMode_, replayRoomId_, true);
    enterSetup(mods_->setupOf("training"));
    show(Page::Replays);
}

void App::saveReplay(const Recording& recording) {
    const std::string& text = recording.text(), key = "\"endedAt\":\"";
    const size_t at = text.find(key);
    const std::string day = at == std::string::npos ? "" : text.substr(at + key.size(), 10) + "-";
    const std::string file = "god-field-" + day + recording.id.substr(0, 6) + ".json";
    saveFile(GODFIELD_DATA "replays/" + file, text);
    setStatus(fillField(own("saved"), "file", GODFIELD_DATA "replays/" + file), 6000);
}

void App::openReplayFile(const std::string& path) {
    std::string problem;
    const auto recording = Recording::read(readFile(path), problem);
    if (!recording) return setStatus(i18n_.text(REPLAYS, problem), 5000);
    replaySeat_ = 0;
    replayRoomId_.clear();
    openReplay(recording);
}

/** The replays that were saved, or copied there from elsewhere. */
void App::openReplayFiles() {
    std::vector<std::string> files;
    if (DIR* folder = opendir(GODFIELD_DATA "replays")) {
        while (const dirent* entry = readdir(folder)) {
            const std::string name = entry->d_name;
            if (name.size() > 5 && name.compare(name.size() - 5, 5, ".json") == 0) files.push_back(name);
        }
        closedir(folder);
    }
    std::sort(files.rbegin(), files.rend()); // the newest first
    openDialog({"files", [this, files] {
        const Rect box = dialogBox(760, stageH() - 30);
        c.round(box, 24, ui_.theme.mint);
        c.fit(i18n_.text(REPLAYS, "openFile"), {box.x + 20, box.y + 8, box.w - 40, 42}, {30, ui_.theme.brand, true});
        c.fit(GODFIELD_DATA "replays", {box.x + 20, box.y + 48, box.w - 40, 26}, {18, color::text});
        const Rect view{box.x + 20, box.y + 82, box.w - 40, box.h - 100};
        ui_.beginScroll("files", view, static_cast<float>(files.size()) * 70 - 8);
        float y = view.y;
        for (const auto& file : files) {
            Kit::Look look{color::lavender, ui_.theme.brandBlue, 25, 14};
            if (kit_.button("file " + file, {view.x + 4, y, view.w - 14, 62}, file, look)) later([this, file] {
                closeDialog();
                openReplayFile(GODFIELD_DATA "replays/" + file);
            });
            y += 70;
        }
        if (files.empty()) c.fit("—", {view.x, view.y, view.w, 60}, {30, color::text});
        ui_.endScroll();
    }});
}

void App::drawReplays() {
    drawBackdrop("menu");
    const float left = (STAGE_W - LIST_W) / 2;
    const auto tool = [&](const std::string& id, float x, const std::string& label, uint32_t ground, uint32_t ink) {
        const float w = std::min(300.0f, c.width(label, 24, true) + 48);
        Kit::Look look{ground, ink, 24, 27};
        const bool isRight = x > STAGE_W / 2;
        const Rect box{isRight ? x - w : x, 10, w, 54};
        return std::pair{kit_.button(id, box, label, look).isClicked, w};
    };
    float x = left;
    for (const bool isMine : {false, true}) {
        const bool isOn = areReplaysMine_ == isMine;
        const auto [isPressed, w] = tool(isMine ? "mine" : "all", x, i18n_.text(REPLAYS, isMine ? "myGames" : "allGames"), isOn ? ui_.theme.brandBlue : color::lavender, isOn ? color::lavender : ui_.theme.brandBlue);
        if (isPressed) later([this, isMine] { areReplaysMine_ = isMine; ui_.scrollTo("replays", 0); loadReplays(false); });
        x += w + 10;
    }
    if (tool("open file", left + LIST_W, i18n_.text(REPLAYS, "openFile"), ui_.theme.mint, ui_.theme.brand).first) later([this] { openReplayFiles(); });

    const Rect view{left - 6, 74, LIST_W + 16, stageH() - 74};
    ui_.beginScroll("replays", view, replaysHeight_);
    float y = view.y;
    for (const auto& replay : replays_) y += drawReplayRow(replay, y) + 8;
    const auto note = [&](const std::string& text) {
        const Rect box{left, y, LIST_W, 72};
        c.round(box, 14, color::lavender);
        c.fit(text, box.inset(20, 0), {24, color::text});
        y += 80;
    };
    if (replaysStatus_ != ListStatus::Ready) note(replaysStatus_ == ListStatus::Loading ? dots(timeMs_) : i18n_.text(REPLAYS, "listFailed"));
    else if (replays_.empty()) note(i18n_.text(REPLAYS, "none"));
    if (hasMoreReplays_ || (replaysStatus_ == ListStatus::Failed && !replays_.empty())) {
        Kit::Look look{color::lavender, ui_.theme.brandBlue, 25, 20};
        if (kit_.button("more", {left, y, LIST_W, 60}, i18n_.text(REPLAYS, "more"), look)) later([this] { loadReplays(true); });
        y += 68;
    }
    replaysHeight_ = y - 8 - view.y;
    ui_.endScroll();
}

float App::drawReplayRow(const ReplaySummary& replay, float y) {
    const float left = (STAGE_W - LIST_W) / 2, w = replay.seat ? LIST_W - 84 : LIST_W;
    constexpr float LINE = 32;
    // Names in as many lines as they need
    struct Placed { const ReplaySummary::Player* player; float x, y, w; };
    std::vector<Placed> names;
    float x = 0, line = 0;
    for (const auto& player : replay.players) {
        const float width = std::min(w - 36, 32 + c.width(player.name, 23, player.hasWon));
        if (x > 0 && x + width > w - 36) x = 0, line += LINE;
        names.push_back({&player, x, line, width});
        x += width + 18;
    }
    const Rect box{left, y, w, 10 + LINE + line + LINE + 10};
    Ui::Options options;
    options.radius = 14;
    if (ui_.button("replay " + replay.id, box, options, [&] {
        c.round(box, 14, color::lavender);
        const float textLeft = box.x + 16;
        const std::string mode = i18n_.modeName(replay.mode);
        c.text(mode, {textLeft, y + 10, 400, LINE}, {24, ui_.theme.brandBlue, true, Align::Left});
        const bool isComing = loadingReplay_ == replay.id;
        c.text(isComing ? dots(timeMs_) : dateText(replay.endedAt, zoneSeconds()), {textLeft + c.width(mode, 24, true) + 20, y + 10, 340, LINE}, {21, color::text, isComing, Align::Left});
        c.text("G.F. " + std::to_string(replay.gf), {box.right() - 216, y + 10, 200, LINE}, {21, color::text, false, Align::Right});
        for (const auto& [player, dx, dy, width] : names) {
            const Rect place{textLeft + dx, y + 10 + LINE + dy, width, LINE};
            kit_.teamIcon(player->team, {place.x, place.y + 4, 24, 24}, teamColors(player->team).line);
            c.fit(player->name, {place.x + 30, place.y, width - 28, LINE}, {23, player->isBot ? color::indigo : ui_.theme.brand, player->hasWon, Align::Left});
            if (player->hasWon) c.rect({place.x + 30, place.y + 29, width - 32, 2}, color::hotPink);
        }
    })) later([this, id = replay.id, seat = replay.seat] { loadReplay(id, seat, "", false); });
    if (replay.seat) {
        const Rect save{left + LIST_W - 76, y, 76, box.h};
        if (ui_.button("save " + replay.id, save, options, [&] {
            c.round(save, 14, ui_.theme.mint);
            kit_.icon("download", {save.cx() - 21, save.cy() - 21, 42, 42}, ui_.theme.brand);
        })) later([this, id = replay.id] { loadReplay(id, 0, "", true); });
    }
    return box.h;
}

/** One row under the page. */
void App::drawReplayControls() {
    Replay& replay = *replay_;
    const uint32_t ink = ui_.theme.mint;
    const int total = replay.end() + 1, position = replay.position() + 1;
    const bool canGoBack = position > 0, canGoOn = position < total || replay.isPlaying();
    const auto button = [&](const std::string& id, float x, const char* icon, const std::string& label, bool isEnabled) {
        const Rect box{x, 4, 68, CONTROLS - 8};
        Ui::Options options;
        options.radius = 12;
        options.isEnabled = isEnabled;
        return ui_.button(id, box, options, [&] {
            c.round(box, 12, faded(ink, isEnabled ? 0.22f : 0.1f));
            if (icon) kit_.icon(icon, {box.cx() - 18, box.cy() - 18, 36, 36}, faded(ink, isEnabled ? 1 : 0.4f));
            else c.fit(label, box, {26, ink, true});
        }).isClicked;
    };
    if (button("previous turn", 8, "previous", "", canGoBack) || (canGoBack && !dialog_ && ui_.take(KEY_L, true))) replay.step(-1);
    if (button("play", 82, replay.isPlaying() ? "pause" : "play", "", true) || (!dialog_ && ui_.take(KEY_TRIANGLE))) replay.toggle();
    if (button("next turn", 156, "next", "", canGoOn) || (canGoOn && !dialog_ && ui_.take(KEY_R, true))) replay.step(1);
    if (button("speed", 628, nullptr, std::to_string(replay.speed()) + "×", true) || (!dialog_ && ui_.take(KEY_SQUARE))) replay.nextSpeed();
    ui_.hint(KEY_L, "previous");
    ui_.hint(KEY_R, "next");
    ui_.hint(KEY_SQUARE, std::to_string(replay.speed()) + "×");
    ui_.hint(KEY_TRIANGLE, replay.isPlaying() ? "pause" : "play");

    const Rect slider{240, 0, 290, CONTROLS};
    Ui::Options options;
    options.isTinted = options.isFocusable = false; // L and R do the same
    options.sound = nullptr;
    const auto state = ui_.area("position", slider, options);
    const float road = slider.w - 16, share = static_cast<float>(position) / static_cast<float>(std::max(1, total)), knob = slider.x + 8 + road * share;
    c.round({slider.x, CONTROLS / 2 - 5, slider.w, 10}, 5, faded(ink, 0.35f));
    c.round({slider.x, CONTROLS / 2 - 5, knob - slider.x, 10}, 5, ink);
    c.circle(knob, CONTROLS / 2, 14, ink);
    if (state.isDown) {
        const Rect screen = c.onScreen({slider.x + 8, 0, road, CONTROLS});
        const int to = static_cast<int>(std::lround(std::clamp((in_.touchX - screen.x) / screen.w, 0.0f, 1.0f) * static_cast<float>(total))) - 1;
        if (to != replay.position()) replay.seek(to);
    }
    c.fit(std::to_string(position) + "/" + std::to_string(total), {536, 0, 86, CONTROLS}, {23, ink});

    std::string name = i18n_.text(REPLAYS, "noHand");
    for (const auto& player : replay.recording().players) if (player.id == replay.viewer()) name = player.name;
    const Rect select{704, 4, 248, CONTROLS - 8};
    options = {};
    options.radius = 12;
    if (ui_.button("viewer", select, options, [&] {
        c.round(select, 12, ink);
        c.fit(name, {select.x + 14, select.y, 190, select.h}, {23, ui_.theme.brand, true, Align::Left});
        const float x = select.right() - 22, y = select.cy();
        c.shape({{x - 9, y - 5}, {x + 9, y - 5}, {x, y + 7}}, ui_.theme.brand);
    })) later([this] { openViewerPicker(); });
}

/** Whose hand to show */
void App::openViewerPicker() {
    openDialog({"viewer", [this] {
        if (!replay_) return;
        std::vector<Recording::Player> players{{0, i18n_.text(REPLAYS, "noHand")}};
        for (const auto& player : replay_->recording().players) players.push_back(player);
        constexpr float ROW = 66;
        const Rect box = dialogBox(520, std::min(stageH() - 20, static_cast<float>(players.size()) * ROW + 82));
        c.round(box, 24, ui_.theme.mint);
        c.fit(i18n_.text(REPLAYS, "whoseHand"), {box.x + 20, box.y + 14, box.w - 40, 44}, {28, ui_.theme.brand, true});
        const Rect view{box.x + 20, box.y + 62, box.w - 40, box.h - 76};
        ui_.beginScroll("viewers", view, static_cast<float>(players.size()) * ROW - 8);
        float y = view.y;
        for (const auto& player : players) {
            const bool isCurrent = player.id == replay_->viewer();
            Kit::Look look{isCurrent ? ui_.theme.brand : color::lavender, isCurrent ? ui_.theme.mint : ui_.theme.brandBlue, 27, 14};
            if (kit_.button("viewer " + std::to_string(player.id), {view.x + 4, y, view.w - 14, ROW - 8}, player.name, look, true, "click", isCurrent)) later([this, id = player.id] {
                closeDialog();
                if (replay_) replay_->watchAs(id);
            });
            y += ROW;
        }
        ui_.endScroll();
    }});
}

} // namespace gf

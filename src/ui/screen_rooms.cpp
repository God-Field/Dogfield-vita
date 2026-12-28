#include <algorithm>
#include <cmath>
#include <set>
#include "ui/app.hpp"
#include "ui/texts.hpp"

// Rooms before their battle, the queue of Royal Duel, and what a private room has beside its page: people and their chat.
namespace gf {

static std::string withField(const std::string& text, const char* field, int value) { return fillField(text, field, std::to_string(value)); }
static nlohmann::json orNull(std::optional<int> value) { return value ? nlohmann::json(*value) : nlohmann::json(nullptr); }

// Royal Duel

void App::drawDuel() {
    drawBackdrop("menu");
    const bool isSearching = isWaiting_;
    Canvas::Saved saved(c);
    c.translate(SIDE, 0);
    if (!isRankingOpen_) {
        if (!isSearching && mainAction("start", {300, 280, 480, 90}, i18n_.duel("start"))) later([this] { createRoom(createdMode_, {{"lang", config_.language}}); });
        if (record_) {
            const Rect box{390, 460, 300, 160};
            c.round(box, 20, color::pink);
            c.fit(i18n_.duel("rating"), {box.x + 20, box.y, 260, 40}, {25, color::roseWhisper, true});
            c.rect({box.x + 5, box.y + 40, 290, 80}, color::roseWhisper);
            c.fit(std::to_string(record_->first), {box.x + 15, box.y + 40, 280, 80}, {50, color::blue, true});
            c.fit(withField(i18n_.duel("gameCount"), "count", record_->second), {box.x + 20, box.y + 120, 260, 40}, {25, color::roseWhisper, false, Align::Right});
        }
    } else drawRanking();
}

void App::drawRanking() {
    const Rect panel{250, 0, 580, STAGE_H};
    c.rect(panel, color::pink);
    const Rect view{260, 0, 560, STAGE_H};
    const float offset = ui_.beginScroll("ranking", view, 3 + ranking_.size() * 33.0f);
    for (size_t i = 0; i < ranking_.size(); ++i) {
        const float y = 3 + i * 33.0f;
        if (y + 30 < offset || y > offset + STAGE_H) continue;
        const auto& row = ranking_[i];
        const Rect box{265, y, 530, 30};
        c.round(box, 5, color::roseWhisper);
        c.fit(std::to_string(row.rank), {box.x, y, 80, 30}, {25, color::pink, true});
        c.fit(row.name, {box.x + 80, y, 350, 30}, {25, ui_.theme.brand, true, Align::Left});
        c.fit(std::to_string(row.score), {box.x + 430, y, 100, 30}, {25, color::blue, true});
    }
    ui_.endScroll();
}

// The room

void App::drawRoom() {
    if (battle_) return drawBattle();
    drawBackdrop(roomMode_ == "tournament" ? "room-tournament" : "room");
    if (!isRoomKnown_) return;
    if (cup_.cup && !isCupGame()) drawCup({0, 0, STAGE_W, STAGE_H}, false);
    else if (room_.game) return; // its cards are still on their way
    else if (isPrivate_) drawLobby();
    else if (const auto* mode = modeInfo(roomMode_); mode && mode->isQueue) drawMatching();
    else drawTraining();
    if (isPrivate_) drawUsers();
}

void App::drawMatching() {
    if (queueMs_ < 1200) return;
    Canvas::Saved saved(c);
    c.translate(SIDE, 0);
    c.round({240, 280, 600, 100}, 20, color::pink);
    if (queueMs_ < 2000 || std::fmod(queueMs_, 2000) < 1000) c.text("...", {240, 280, 600, 100}, {70, color::roseWhisper, true});
}

int App::trainingPlayers() const {
    const Rules rules = roomRules();
    return std::clamp(config_.trainingPlayers, rules.minPlayers, std::max(rules.minPlayers, rules.maxPlayers));
}

/** The saved choice may not fit the rules of this room. */
std::optional<int> App::trainingTiebreak() const {
    const auto values = roomRules().tiebreakValues;
    return config_.trainingTiebreak && std::find(values.begin(), values.end(), *config_.trainingTiebreak) != values.end() ? config_.trainingTiebreak : std::nullopt;
}

void App::drawTraining() {
    Canvas::Saved saved(c);
    c.translate(SIDE, 0);
    Kit::Look look{color::lavender, ui_.theme.brandBlue, 65, 20};
    look.edge = 4, look.edgeColor = ui_.theme.brandBlue;
    if (kit_.button("count", {240, 150, 600, 100}, withField(i18n_.training("playerCount"), "count", trainingPlayers()), look)) later([this] { openCountPicker(); });
    drawRoomButtons(false, trainingTiebreak(), [this](std::optional<int> value) {
        config_.trainingTiebreak = value;
        config_.save();
    });
    if (mainAction("start", {300, 420, 480, 90}, i18n_.privateRoom("startGame"))) later([this] { startTraining(); });
}

void App::startTraining() {
    sendRoomAction("start-game", {{"lang", config_.language}, {"playerCount", trainingPlayers()}, {"gf", orNull(trainingTiebreak())}});
}

void App::openCountPicker() {
    openDialog({"count", [this] {
        const Rules rules = roomRules();
        const int first = (rules.minPlayers - 1) % 3, count = rules.maxPlayers - rules.minPlayers + 1, rows = (first + count + 2) / 3;
        const float height = std::max(380.0f, 105 + rows * 90.0f);
        const float step = std::min(90.0f, (std::min(height, 640.0f) - 105) / rows); // many fit too
        const Rect box{300, (STAGE_H - std::min(height, 640.0f)) / 2, 480, std::min(height, 640.0f)};
        c.round(box, 20, color::lavender);
        c.fit(i18n_.training("players"), {box.x + 10, box.y + 25, 460, 60}, {50, ui_.theme.brandBlue, true});
        for (int i = 0; i < count; ++i) {
            const int at = first + i, value = rules.minPlayers + i;
            const Rect place{box.x + 20 + (at % 3) * 150.0f, box.y + 100 + (at / 3) * step, 140, step - 20};
            Kit::Look look{ui_.theme.brandBlue, color::lavender, std::min(50.0f, place.h * 0.72f), 10};
            if (!kit_.button("count " + std::to_string(value), place, withField(i18n_.training("countOption"), "count", value), look, true, "click", value == trainingPlayers())) continue;
            later([this, value, least = rules.minPlayers] {
                closeDialog();
                config_.trainingPlayers = value == least ? 0 : value;
                config_.save();
            });
        }
    }, true});
}

/** What can be set before a battle: the Apocalypse and the mods. */
void App::drawRoomButtons(bool isInLobby, std::optional<int> tiebreak, const std::function<void(std::optional<int>)>& select) {
    const bool hasTiebreak = !roomRules().tiebreakValues.empty(), hasMods = !roomMods().empty();
    float x = isInLobby ? 150 : PAGE_W / 2 - (hasTiebreak && hasMods ? 207.5f : 100), y = isInLobby ? 340 : 300;
    if (hasTiebreak) {
        if (drawTiebreakButton({x, y, 200, 70}, tiebreak, !isInLobby || isOwner())) later([this, tiebreak, select] { openTiebreakPicker(tiebreak, select); });
        if (isInLobby) y += 85;
        else x += 215;
    }
    if (!hasMods) return;
    int on = 0;
    for (const auto* mod : roomMods()) on += std::find(setup_.mods.begin(), setup_.mods.end(), mod->id) != setup_.mods.end();
    Kit::Look look{ui_.theme.brand, ui_.theme.mint, 26, 10};
    look.frameInset = 2, look.frameWidth = 1, look.padding = 12;
    if (kit_.button("mods", {x, y, 200, isInLobby ? 56.0f : 70.0f}, "Mods (" + std::to_string(on) + ")", look)) later([this] { openModsDialog(); });
}

bool App::drawTiebreakButton(const Rect& box, std::optional<int> value, bool isEnabled) {
    Ui::Options options;
    options.radius = 10;
    options.isEnabled = isEnabled;
    return ui_.button("tiebreak", box, options, [&] {
        c.round(box, 10, ui_.theme.brand);
        kit_.frame(box, 10, 2, 1, ui_.theme.mint);
        c.fit(i18n_.privateRoom("tiebreak"), {box.x + 10, box.y + 6, box.w - 20, 30}, {24, ui_.theme.mint, true});
        if (value) kit_.gf({box.cx() - 60, box.y + 34, 120, 28}, value, 20, 2, ui_.theme.brand);
        else kit_.gf({box.cx() - 60, box.y + 36, 120, 24}, value, 18, 1, ui_.theme.mint);
    }).isClicked;
}

void App::openTiebreakPicker(std::optional<int> value, std::function<void(std::optional<int>)> select) {
    openDialog({"tiebreak", [this, value, select] {
        std::vector<std::optional<int>> values;
        for (int known : roomRules().tiebreakValues) values.push_back(known);
        values.push_back(std::nullopt);
        const int count = static_cast<int>(values.size());
        // The first choice has a row of its own when the others fill theirs, and the last one always.
        const bool isFirstWide = count % 2 == 0;
        const int rows = (isFirstWide ? 1 : 0) + (count - 1 - (isFirstWide ? 1 : 0) + 1) / 2 + 1;
        const float height = std::min(640.0f, std::max(380.0f, 113 + rows * 70.0f - 20)), step = std::min(70.0f, (height - 93) / rows);
        const Rect box{300, (STAGE_H - height) / 2, 480, height};
        c.round(box, 20, ui_.theme.brand);
        c.border(box, 20, 2, ui_.theme.mint);
        c.fit(i18n_.privateRoom("tiebreak"), {box.x + 10, box.y + 25, 460, 50}, {40, ui_.theme.mint, true});
        float y = box.y + 90;
        int column = 0;
        for (int i = 0; i < count; ++i) {
            const bool isWide = (i == 0 && isFirstWide) || i == count - 1;
            if (isWide && column) column = 0, y += step;
            const Rect place{isWide ? box.cx() - 100 : box.x + 30 + column * 220.0f, y, 200, std::min(50.0f, step - 6)};
            Ui::Options options;
            options.radius = place.h / 2;
            options.isPreferred = values[i] == value;
            if (ui_.button("gf " + std::to_string(i), place, options, [&] { kit_.gf(place, values[i], 35, values[i] ? 0 : 2, ui_.theme.mint); })) {
                later([this, value, chosen = values[i], select] {
                    closeDialog();
                    if (chosen != value) select(chosen);
                });
            }
            if (isWide || ++column == 2) column = 0, y += step;
        }
    }, true});
}

// The lobby of a private room: sides on the left and right, the people who joined in the middle.

void App::drawLobby() {
    const std::string uid = net_.userId();
    const Rules rules = roomRules();
    const auto& entries = room_.entries;
    int own = -1, present = 0;
    std::set<int> presentTeams;
    for (const auto& entry : entries) {
        if (entry.userId == uid) own = entry.team;
        const RoomUser* user = userOf(entry.userId);
        if (user && user->isAway) continue; // battles begin without those who are away
        ++present;
        presentTeams.insert(entry.team);
    }
    // Only what the server accepts can be pressed: a room plays either alone or in teams.
    const bool isSolo = !entries.empty() && entries[0].team == 0;
    const auto canSelect = [&](int team) { return entries.empty() || ((team == 0) == isSolo && (own >= 0 || static_cast<int>(entries.size()) < rules.maxPlayers)); };
    const int teams = static_cast<int>(presentTeams.size());
    const bool canStart = present >= rules.minPlayers && (isSolo || (teams >= 2 && teams < present));

    const auto heading = [&](const char* key, float x) {
        c.round({x, 30, 200, 60}, 10, ui_.theme.brand);
        c.fit(i18n_.privateRoom(key), {x + 10, 30, 180, 60}, {40, ui_.theme.mint, true});
    };
    const auto teamButton = [&](int team, float x, float y, float h) {
        const TeamColors look = teamColors(team);
        const Rect box{x, y, 200, h};
        Ui::Options options;
        options.radius = std::min(20.0f, h / 2);
        options.isEnabled = canSelect(team);
        options.isPreferred = team == std::max(0, own);
        if (ui_.button("team " + std::to_string(team), box, options, [&] {
            c.round(box, options.radius, look.ground);
            c.border(box, options.radius, 1, look.line);
            const float size = std::min(60.0f, (h - 2) * 60 / 68);
            kit_.teamIcon(team, {box.cx() - size / 2, box.cy() - size / 2, size, size}, look.line, true);
            if (!options.isEnabled) c.round(box, options.radius, rgb(0, 128));
        })) {
            if (own == team) sendRoomAction("cancel-entry");
            else sendRoomAction("make-entry", {{"team", team}});
        }
    };
    heading("solo", 150);
    teamButton(0, 150, 100, 70);
    const int shownTeams = std::max(0, rules.maxTeams);
    if (shownTeams > 0) {
        heading("teams", STAGE_W - 350);
        const float height = std::min(70.0f, (410 - (shownTeams - 1) * 10.0f) / shownTeams);
        for (int team = 1; team <= shownTeams; ++team) teamButton(team, STAGE_W - 350, 100 + (team - 1) * (height + 10), height);
    }

    // One column for the original nine people, more beyond that
    const int places = std::max<int>(rules.maxPlayers, entries.size()), columns = std::max(1, (places + 8) / 9);
    const float width = (380 - (columns - 1) * 5.0f) / columns;
    for (int i = 0; i < places; ++i) {
        const Rect box{STAGE_W / 2 - 190 + (i / 9) * (width + 5), 100 + (i % 9) * 35.0f, width, 30};
        if (i >= static_cast<int>(entries.size())) {
            c.border(box, 15, 1, ui_.theme.brand);
            continue;
        }
        const RoomUser* user = userOf(entries[i].userId);
        const TeamColors look = teamColors(entries[i].team);
        Canvas::Saved saved(c);
        if (!user || user->isAway) c.fade(0.4f);
        c.round(box, 15, look.ground);
        c.border(box, 15, 1, look.line);
        kit_.teamIcon(entries[i].team, {box.x + 7, box.y + 5, 20, 20}, look.line);
        c.fit(user ? user->displayName : "", box.inset(columns == 1 ? 30 : 28, 1), {20, ui_.theme.brand, true});
    }

    drawRoomButtons(true, room_.tiebreakGF, [this](std::optional<int> gf) { sendRoomAction("set-tiebreak", {{"gf", orNull(gf)}}); });
    if (isOwner()) {
        if (shownTeams > 0 && kit_.mainAction("shuffle", {STAGE_W / 2 - 190, 440, 380, 90}, i18n_.privateRoom("shuffleTeams"), entries.size() >= 3)) sendRoomAction("shuffle-teams");
        const bool isTournament = roomMode_ == "tournament"; // its people need the corner
        if (mainAction("start", {isTournament ? 30.0f : STAGE_W / 2 - 240, 550, 480, 90}, i18n_.privateRoom("startGame"), canStart)) sendRoomAction("start-game", {{"lang", config_.language}});
    }
    if (ui_.isActive()) {
        ui_.hint(KEY_TRIANGLE, "chat-all");
        if (ui_.take(KEY_TRIANGLE)) later([this] { writeMessage(); });
    }
}

void App::openKickDialog(const RoomUser& user) {
    openDialog({"kick", [this, user] {
        const Rect box{300, 180, 480, 300};
        c.round(box, 20, ui_.theme.mint);
        c.fit(user.displayName, {box.x + 10, box.y + 40, 460, 70}, {60, ui_.theme.brand, true});
        Kit::Look look{ui_.theme.brand, ui_.theme.mint, 60, 20};
        look.frameInset = 4, look.frameWidth = 2;
        if (kit_.button("kick", {box.x + 20, box.y + 150, 440, 100}, i18n_.privateRoom("kick"), look)) later([this, id = user.userId] {
            closeDialog();
            sendRoomAction("kick-user", {{"userId", id}});
        });
    }});
}

void App::openLockDialog() {
    openDialog({"lock", [this] {
        const bool isLocked = room_.isLocked;
        const Rect box{300, 180, 480, 300}, button{320, 280, 440, 100};
        c.round(box, 20, isLocked ? color::roseWhisper : ui_.theme.mint);
        Ui::Options options;
        options.radius = 20;
        if (ui_.button("lock", button, options, [&] {
            const uint32_t ink = isLocked ? color::roseWhisper : color::gray;
            if (isLocked) c.round(button, 20, color::red);
            else c.border(button, 20, 2, color::gray);
            kit_.icon("lock", {button.x + 20, button.y + 20, 60, 60}, ink);
            c.fit(i18n_.privateRoom("roomLocked"), {button.x + 98, button.y, 322, 100}, {60, ink, true, Align::Left});
        })) {
            room_.isLocked = !isLocked; // the switch stays open and shows the state of the room
            sendRoomAction("set-room-locked", {{"isLocked", !isLocked}});
        }
    }});
}

/** Everyone in the room, in columns that grow from the bottom right corner. */
void App::drawUsers() {
    constexpr int PER_COLUMN = 6;
    const int count = static_cast<int>(room_.users.size());
    for (int i = 0; i < count; ++i) {
        const int column = i / PER_COLUMN, inColumn = std::min(PER_COLUMN, count - column * PER_COLUMN);
        const Rect box{STAGE_W - 130 - column * 125.0f, STAGE_H - 2 - (inColumn - i % PER_COLUMN) * 22.0f + 2, 120, 20};
        const RoomUser& user = room_.users[i];
        Canvas::Saved saved(c);
        if (user.isAway) c.fade(0.4f);
        Kit::Look look{ui_.theme.brand, ui_.theme.mint, 16, 10};
        look.isBold = false, look.padding = 2;
        if (kit_.button("user " + user.userId, box, user.displayName, look, isOwner() && i > 0)) later([this, user] { openKickDialog(user); });
    }
}

// The chat

void App::writeMessage() {
    const bool isForTeam = chat_.toTeam;
    askText(i18n_.privateRoom(isForTeam ? "chatToTeam" : "chatToAll"), chat_.draft, roomRules().maxChatLength, [this](const std::string& text) {
        chat_.draft = text;
        if (text.find_first_not_of(' ') == std::string::npos || !chat_.canWrite(net_.userId())) return;
        chat_.draft.clear();
        sendMessage(text);
    });
}

void App::drawChatBar() {
    const bool isForTeam = chat_.toTeam, isHidden = chat_.isHidden;
    if (!isHidden) {
        if (isForTeam) c.rect({210, 0, 660, BAR}, color::periwinkle);
        const uint32_t ink = isForTeam ? color::periwinkle : color::text;
        if (kit_.textField("message", {215, 3, 470, 24}, chat_.draft, 0, ink, 20, 0)) later([this] { writeMessage(); });
        const auto badge = [&](const std::string& id, float x, const std::string& icon, const std::string& label, uint32_t color) {
            const Rect face{x + 10, 3, 160, 24};
            Ui::Options options;
            options.radius = 5;
            return ui_.button(id, {x, 0, 180, BAR}, options, [&] {
                c.round(face, 5, ui_.theme.mint);
                kit_.icon(icon, {face.x + 5, face.y, 24, 24}, color);
                c.fit(label, {face.x + 32, face.y, 123, 24}, {20, color, false, Align::Left});
            }).isClicked;
        };
        // The people of a tournament can talk to those on their side.
        const std::string side = chatTeam_ == 0 && cup_.cup && cup_.cup->currentRound() >= 0 ? cupText(isContestant() ? "contestants" : "watchers") : i18n_.privateRoom("chatToTeam");
        if (badge("audience", 690, isForTeam ? "chat-team" : "chat-all", isForTeam ? side : i18n_.privateRoom("chatToAll"), isForTeam ? color::periwinkle : ui_.theme.brand)) {
            chat_.toTeam = !chat_.toTeam && (chatTeam_ > 0 || (cup_.cup && cup_.cup->currentRound() >= 0));
        }
        if (badge("log", 870, "history", i18n_.privateRoom("chatLog"), ui_.theme.brand)) later([this] {
            closeDialog();
            isLogOpen_ = isBibleOpen_ || !isLogOpen_;
            isBibleOpen_ = false;
        });
    }
    const auto toggle = [&](const std::string& id, float x, const std::string& icon, bool isOn, bool isEnabled) {
        Ui::Options options;
        options.isEnabled = isEnabled;
        return ui_.button(id, {x, 0, 30, BAR}, options, [&] {
            Canvas::Saved saved(c);
            if (!isOn) c.fade(0.25f);
            kit_.icon(icon, {x + 2, 2, 26, 26}, ui_.theme.mint);
        }).isClicked;
    };
    if (toggle("hide chat", 1050, "chat-hidden", isHidden, true)) chat_.isHidden = !isHidden;
    if (toggle("lock room", 1080, "lock", room_.isLocked, isOwner())) later([this] { openLockDialog(); });
}

RichLine App::chatLine(const Chat::Message& message) const {
    return {{message.sender + ": ", ui_.theme.brand, true}, {message.text, message.isTeam ? color::periwinkle : ui_.theme.mint, true}};
}

/** Every letter has a line around it that it can be read against. */
void App::drawChatText(const std::vector<RichLine>& lines, const Rect& box, float size, float lineHeight, const Chat::Message&) {
    float y = box.y;
    for (const auto& line : lines) {
        float x = box.x;
        for (const auto& span : line) {
            const float w = c.width(span.text, size, true);
            c.outlined(span.text, {x, y, w + 10, lineHeight}, {size, span.color, true, Align::Left}, span.color == ui_.theme.mint ? color::text : ui_.theme.mint, 1);
            x += w;
        }
        y += lineHeight;
    }
}

/** Messages drift from the bottom of the page to the top. */
void App::drawCrossingMessages() {
    for (const auto& [message, age] : chat_.crossing()) {
        Canvas::Saved saved(c);
        c.slide(0, STAGE_H - (STAGE_H + 120) * age / Chat::CROSSING_MS);
        drawChatText(c.wrap({chatLine(message)}, STAGE_W - 20, 40, true), {10, 0, STAGE_W - 20, 100}, 40, 50, message);
    }
}

void App::drawChatLog() {
    const Rect panel{STAGE_W - 680, 0, 680, STAGE_H};
    c.rect(panel, ui_.theme.brand);
    const Rect inner{panel.x + 10, 0, 660, STAGE_H};
    c.rect(inner, color::chatGreen);
    Canvas::Saved saved(c);
    c.clip(inner);
    float y = STAGE_H;
    for (auto message = chat_.log().rbegin(); message != chat_.log().rend() && y > 0; ++message) {
        auto lines = c.wrap({chatLine(*message)}, 650, 20, true);
        if (lines.size() > 2) lines.resize(2);
        y -= lines.size() * 25.0f + 1;
        drawChatText(lines, {inner.x + 5, y, 650, 50}, 20, 25, *message);
    }
}

// The battle

void App::drawBattle() {
    if (!battle_) return;
    const bool isReplay = page_ == Page::Replay;
    view_.drawBackdrops(*battle_, roomMode_ == "tournament" && !isReplay ? "room-tournament" : "room", {0, 0, STAGE_W, STAGE_H});
    view_.draw({*battle_, isReplay,
        [this](const nlohmann::json& command) { sendRoomAction("submit-command", {{"command", command}}); },
        [this] { drawBattleResult(); }});
    if (isPrivate_ && !isReplay) drawUsers();
}

/** What comes after the battle: the new ratings, another round or the next game, and the replay. */
void App::drawBattleResult() {
    if (page_ != Page::Room || !battle_->isOver()) return;
    const bool hasWinners = !battle_->board().winnerIds.empty();
    if (hasReplays() && !room_.replayId.empty()) {
        const auto button = [&](const std::string& id, float x, const std::string& icon, const std::string& label) {
            const Rect box{x, hasWinners ? 180.0f : 270.0f, 170, 40};
            Ui::Options options;
            options.radius = 20;
            return ui_.button(id, box, options, [&] {
                c.round(box, 20, ui_.theme.mint);
                kit_.icon(icon, {box.x + 14, box.y + 7, 26, 26}, ui_.theme.brand);
                c.fit(label, {box.x + 46, box.y, 110, 40}, {22, ui_.theme.brand, true});
            }).isClicked;
        };
        const auto* self = battle_->self();
        const bool isComing = !loadingReplay_.empty();
        const std::string dots(1 + static_cast<int>(timeMs_ / 400) % 3, '.');
        if (button("watch again", 20, "play", isComing && !isSavingReplay_ ? dots : i18n_.text("mod:replays", "watchAgain")))
            later([this, seat = self ? self->id : 0] { loadReplay(room_.replayId, seat, roomId_, false); });
        if (self && button("download", 490, "download", isComing && isSavingReplay_ ? dots : i18n_.text("mod:replays", "download")))
            later([this] { loadReplay(room_.replayId, 0, roomId_, true); });
    }
    if (isCupGame()) {
        const bool hasNext = cup_.cup && cup_.cup->waitingOf(net_.userId());
        if (hasNext && mainAction("ready", {100, 340, 235, 90}, cupText("ready"), !isReadyForCup(), 40)) later([this] { readyForCup(); });
        const Rect box = hasNext ? Rect{345, 340, 235, 90} : Rect{100, 340, 480, 90};
        if (hasNext ? kit_.mainAction("to hub", box, cupText("bracket"), true, 40).isClicked : mainAction("to hub", box, cupText("bracket"), true, 40)) later([this] { openCupRoom(cup_.hub); });
        if (const auto note = cupNote(true)) drawCupPanel({170, 240, 340, note->other.empty() ? 70.0f : 90.0f}, *note, 34, 36);
        return;
    }
    const auto* mode = modeInfo(roomMode_);
    if (mode && mode->isQueue) {
        if (!mode->rated) return;
        Kit::Look look{color::lavender, color::blue, 60, 20};
        look.frameWidth = 4;
        if (kit_.button("rating", {100, 340, 480, 90}, i18n_.duel("rating"), look, true, "click", true)) view_.toggleTable(BattleView::Table::Rating);
    } else if (isOwner() && mainAction("reset", {100, 340, 480, 90}, i18n_.game("resetGame"))) later([this] { sendRoomAction("reset-game"); });
}

} // namespace gf

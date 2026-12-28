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
    const auto* mode = modeInfo(createdMode_);
    const bool isRated = mode && mode->rated;
    const float left = isRated ? 40 : 280, w = 400;
    if (!isWaiting_ && mainAction("start", {left, isRated ? 262.0f : 170.0f, w, 116}, i18n_.duel("start"), true, 56)) later([this] { createRoom(createdMode_, {{"lang", config_.language}}); });
    if (!isRated) return;
    const Rect box{left, 66, w, 170};
    c.round(box, 24, color::pink);
    c.fit(i18n_.duel("rating"), {box.x + 24, box.y, w - 48, 44}, {26, color::roseWhisper, true});
    c.rect({box.x + 5, box.y + 44, w - 10, 82}, color::roseWhisper);
    c.fit(record_ ? std::to_string(record_->first) : "...", {box.x + 15, box.y + 44, w - 30, 82}, {58, color::blue, true});
    if (record_) c.fit(withField(i18n_.duel("gameCount"), "count", record_->second), {box.x + 24, box.y + 126, w - 48, 44}, {24, color::roseWhisper});
    drawRanking();
}

void App::drawRanking() {
    const Rect panel{470, 16, 460, stageH() - 32}, view{panel.x + 10, panel.y + 48, panel.w - 14, panel.h - 60};
    c.round(panel, 24, color::pink);
    c.fit(i18n_.duel("ranking"), {panel.x + 20, panel.y + 2, panel.w - 40, 46}, {28, color::roseWhisper, true});
    constexpr float ROW = 44;
    const float offset = ui_.beginScroll("ranking", view, ranking_.size() * ROW + 4);
    for (size_t i = 0; i < ranking_.size(); ++i) {
        const float y = i * ROW;
        if (y + ROW < offset || y > offset + view.h) continue;
        const auto& row = ranking_[i];
        const Rect box{view.x, view.y + y, view.w - 12, ROW - 4};
        c.round(box, 8, color::roseWhisper);
        c.fit(std::to_string(row.rank), {box.x + 4, box.y, 56, box.h}, {24, color::pink, true});
        c.fit(row.name, {box.x + 68, box.y, 260, box.h}, {24, ui_.theme.brand, true, Align::Left});
        c.fit(std::to_string(row.score), {box.right() - 92, box.y, 84, box.h}, {24, color::blue, true, Align::Right});
    }
    ui_.endScroll();
    if (ranking_.empty() && rankingTag_) c.text(std::string(1 + static_cast<int>(timeMs_ / 400) % 3, '.'), {view.x, view.y, view.w, 80}, {48, color::roseWhisper, true});
}

// The room

void App::drawRoom() {
    if (battle_) return drawBattle();
    drawBackdrop(roomMode_ == "tournament" ? "room-tournament" : "room");
    if (!isRoomKnown_) return;
    if (cup_.cup && !isCupGame()) drawCup({0, 0, STAGE_W, stageH()}, false);
    else if (room_.game) return; // its cards are still on their way
    else if (isPrivate_) drawLobby();
    else if (const auto* mode = modeInfo(roomMode_); mode && mode->isQueue) drawMatching();
    else drawTraining();
}

void App::drawMatching() {
    if (queueMs_ < 1200) return;
    const Rect box{180, 172, 600, 120};
    c.round(box, 24, color::pink);
    if (queueMs_ < 2000 || std::fmod(queueMs_, 2000) < 1000) c.text("...", box, {80, color::roseWhisper, true});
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

/** Everything can be chosen right here: how many fight, and when the Apocalypse comes. */
void App::drawTraining() {
    const Rules rules = roomRules();
    const bool hasTiebreak = !rules.tiebreakValues.empty();
    float y = hasTiebreak ? 14 : 60;
    const float left = 30, w = STAGE_W - 2 * left, h = 156;
    const auto panel = [&](const std::string& title, uint32_t ground, uint32_t ink) {
        c.round({left, y, w, h}, 22, ground);
        c.fit(title, {left + 24, y + 8, w - 48, 38}, {26, ink, true, Align::Left});
    };
    /** Places that share the width, in two rows when there are many. */
    const auto place = [&](int index, int count) {
        const int rows = count > 10 ? 2 : 1, perRow = (count + rows - 1) / rows;
        const float tileW = (w - 40 - 10 * static_cast<float>(perRow - 1)) / static_cast<float>(perRow), tileH = (h - 64 - 8 * static_cast<float>(rows - 1)) / static_cast<float>(rows);
        return Rect{left + 20 + static_cast<float>(index % perRow) * (tileW + 10), y + 50 + static_cast<float>(index / perRow) * (tileH + 8), tileW, tileH};
    };
    panel(i18n_.training("players"), color::lavender, ui_.theme.brandBlue);
    const int count = std::max(1, rules.maxPlayers - rules.minPlayers + 1);
    for (int i = 0; i < count; ++i) {
        const int value = rules.minPlayers + i;
        const bool isOn = value == trainingPlayers();
        const Rect box = place(i, count);
        Kit::Look look{isOn ? ui_.theme.brandBlue : rgb(0xffffff), isOn ? color::lavender : ui_.theme.brandBlue, std::min(46.0f, box.h * 0.7f), 14};
        look.padding = 4, look.edge = 2, look.edgeColor = ui_.theme.brandBlue;
        if (kit_.button("count " + std::to_string(value), box, withField(i18n_.training("countOption"), "count", value), look)) {
            config_.trainingPlayers = value == rules.minPlayers ? 0 : value;
            config_.save();
        }
    }
    y += h + 14;
    if (hasTiebreak) {
        panel(i18n_.privateRoom("tiebreak"), ui_.theme.brand, ui_.theme.mint);
        std::vector<std::optional<int>> values(rules.tiebreakValues.begin(), rules.tiebreakValues.end());
        values.push_back(std::nullopt);
        for (size_t i = 0; i < values.size(); ++i) {
            const bool isOn = values[i] == trainingTiebreak();
            const Rect box = place(static_cast<int>(i), static_cast<int>(values.size()));
            Ui::Options options;
            options.radius = 14;
            if (ui_.button("gf " + std::to_string(i), box, options, [&] {
                c.round(box, 14, isOn ? color::creamYellow : ui_.theme.mint);
                if (isOn) c.border(box, 14, 5, color::orange);
                if (values[i]) c.rich({{"G.F.", ui_.theme.orangeDark, true}, {std::to_string(*values[i]), color::pinkLight, true}}, box, {std::min(26.0f, box.w * 0.19f), ui_.theme.orangeDark, true});
                else c.fit(i18n_.privateRoom("tiebreakNone"), box.inset(8, 0), {24, ui_.theme.brand, true});
            })) {
                config_.trainingTiebreak = values[i];
                config_.save();
            }
        }
        y += h + 14;
    }
    if (mainAction("start", {STAGE_W / 2 - 260, y + 6, 520, 92}, i18n_.privateRoom("startGame"), true, 46)) later([this] { startTraining(); });
}

void App::startTraining() {
    sendRoomAction("start-game", {{"lang", config_.language}, {"playerCount", trainingPlayers()}, {"gf", orNull(trainingTiebreak())}});
}

bool App::drawTiebreakButton(const Rect& box, std::optional<int> value, bool isEnabled) {
    Ui::Options options;
    options.radius = 16;
    options.isEnabled = isEnabled;
    return ui_.button("tiebreak", box, options, [&] {
        c.round(box, 16, ui_.theme.brand);
        kit_.frame(box, 16, 3, 1, ui_.theme.mint);
        c.fit(i18n_.privateRoom("tiebreak"), {box.x + 12, box.y + 5, box.w - 24, 32}, {23, ui_.theme.mint, true});
        kit_.gf({box.cx() - 76, box.y + 38, 152, 32}, value, 22, value ? 0 : 1, ui_.theme.mint);
    }).isClicked;
}

void App::openTiebreakPicker(std::optional<int> value, std::function<void(std::optional<int>)> select) {
    openDialog({"tiebreak", [this, value, select] {
        std::vector<std::optional<int>> values;
        for (int known : roomRules().tiebreakValues) values.push_back(known);
        values.push_back(std::nullopt);
        const int count = static_cast<int>(values.size()), rows = (count + 1) / 2;
        const float step = std::min(82.0f, (stageH() - 100) / static_cast<float>(rows));
        const Rect box = dialogBox(560, 76 + static_cast<float>(rows) * step);
        c.round(box, 24, ui_.theme.brand);
        c.border(box, 24, 2, ui_.theme.mint);
        c.fit(i18n_.privateRoom("tiebreak"), {box.x + 20, box.y + 12, box.w - 40, 46}, {34, ui_.theme.mint, true});
        for (int i = 0; i < count; ++i) {
            const Rect place{box.x + 24 + static_cast<float>(i % 2) * 262, box.y + 66 + static_cast<float>(i / 2) * step, 250, step - 12};
            Ui::Options options;
            options.radius = place.h / 2;
            options.isPreferred = values[i] == value;
            if (ui_.button("gf " + std::to_string(i), place, options, [&] { kit_.gf(place, values[i], 34, values[i] ? 0 : 2, ui_.theme.mint); })) {
                later([this, value, chosen = values[i], select] {
                    closeDialog();
                    if (chosen != value) select(chosen);
                });
            }
        }
    }, true});
}

// The lobby of a private room: the sides, those who fight, and everybody who is there.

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

    const float bottom = stageH() - 14, barH = 78, top = 12, listH = bottom - barH - 12 - top;
    const auto heading = [&](const std::string& text, float x, float w) { c.outlined(text, {x + 4, top, w - 8, 34}, {24, ui_.theme.brand, true, Align::Left}, ui_.theme.mint, 1); };

    // The sides
    const float left = 16, sideW = 288;
    const auto teamButton = [&](int team, const Rect& box) {
        const TeamColors look = teamColors(team);
        Ui::Options options;
        options.radius = 18;
        options.isEnabled = canSelect(team);
        options.isPreferred = team == std::max(0, own);
        if (ui_.button("team " + std::to_string(team), box, options, [&] {
            c.round(box, 18, look.ground);
            c.border(box, 18, own == team ? 5 : 2, own == team ? color::orange : look.line);
            const float size = std::min(box.h > 100 ? 110.0f : 52.0f, box.h - 12);
            kit_.teamIcon(team, {box.cx() - size / 2, box.cy() - size / 2, size, size}, look.line, true);
            if (!options.isEnabled) c.round(box, 18, rgb(0, 110));
        })) {
            if (own == team) sendRoomAction("cancel-entry");
            else sendRoomAction("make-entry", {{"team", team}});
        }
    };
    const int shownTeams = std::max(0, rules.maxTeams);
    heading(i18n_.privateRoom("solo"), left, sideW);
    const float soloH = shownTeams > 0 ? 84 : listH - 38;
    teamButton(0, {left, top + 38, sideW, soloH});
    if (shownTeams > 0) {
        const float from = top + 38 + soloH + 8, room = top + listH - from - 38;
        c.outlined(i18n_.privateRoom("teams"), {left + 4, from, sideW - 8, 34}, {24, ui_.theme.brand, true, Align::Left}, ui_.theme.mint, 1);
        const int columns = shownTeams > 8 ? 3 : 2, rows = (shownTeams + columns - 1) / columns;
        const float w = (sideW - 10 * static_cast<float>(columns - 1)) / static_cast<float>(columns), h = std::min(90.0f, (room - 10 * static_cast<float>(rows - 1)) / static_cast<float>(rows));
        for (int i = 0; i < shownTeams; ++i) teamButton(i + 1, {left + static_cast<float>(i % columns) * (w + 10), from + 38 + static_cast<float>(i / columns) * (h + 10), w, h});
    }

    // Those who fight, in one column for the original nine and more beyond that
    const int places = std::max<int>(rules.maxPlayers, entries.size()), columns = std::max(1, (places + 8) / 9), rows = std::max(1, std::min(9, places));
    const Rect list{320, top, 336, listH};
    c.round(list, 18, faded(ui_.theme.mint, 0.55f));
    const float width = (list.w - 20 - static_cast<float>(columns - 1) * 5) / static_cast<float>(columns), step = std::min(36.0f, (list.h - 16) / static_cast<float>(rows));
    for (int i = 0; i < places; ++i) {
        const Rect box{list.x + 10 + static_cast<float>(i / 9) * (width + 5), list.y + 9 + static_cast<float>(i % 9) * step, width, step - 4};
        if (i >= static_cast<int>(entries.size())) {
            c.border(box, box.h / 2, 1, faded(ui_.theme.brand, 0.6f));
            continue;
        }
        const RoomUser* user = userOf(entries[i].userId);
        const TeamColors look = teamColors(entries[i].team);
        Canvas::Saved saved(c);
        if (!user || user->isAway) c.fade(0.4f);
        c.round(box, box.h / 2, look.ground);
        c.border(box, box.h / 2, 1, look.line);
        kit_.teamIcon(entries[i].team, {box.x + 9, box.cy() - 11, 22, 22}, look.line);
        c.fit(user ? user->displayName : "", box.inset(columns == 1 ? 36 : 32, 0), {columns == 1 ? 22.0f : 18.0f, ui_.theme.brand, true});
    }

    drawUsers({672, top, STAGE_W - 672 - 16, listH});

    const float y = bottom - barH;
    float x = left;
    if (!rules.tiebreakValues.empty()) {
        if (drawTiebreakButton({x, y, 220, barH}, room_.tiebreakGF, isOwner())) later([this] {
            openTiebreakPicker(room_.tiebreakGF, [this](std::optional<int> gf) { sendRoomAction("set-tiebreak", {{"gf", orNull(gf)}}); });
        });
        x += 232;
    }
    if (isOwner()) {
        if (shownTeams > 0) {
            if (kit_.mainAction("shuffle", {x, y, 250, barH}, i18n_.privateRoom("shuffleTeams"), entries.size() >= 3, 27)) sendRoomAction("shuffle-teams");
            x += 262;
        }
        if (mainAction("start", {x, y, STAGE_W - 16 - x, barH}, i18n_.privateRoom("startGame"), canStart, 40)) sendRoomAction("start-game", {{"lang", config_.language}});
    }
    if (ui_.isActive()) {
        ui_.hint(KEY_TRIANGLE, i18n_.privateRoom("chat"));
        if (ui_.take(KEY_TRIANGLE)) later([this] { writeMessage(); });
        ui_.hint(KEY_SQUARE, i18n_.privateRoom("chatLog"));
        if (ui_.take(KEY_SQUARE)) later([this] { openChat(); });
    }
}

void App::openKickDialog(const RoomUser& user) {
    openDialog({"kick", [this, user] {
        const Rect box = dialogBox(520, 240);
        c.round(box, 24, ui_.theme.mint);
        c.fit(user.displayName, {box.x + 20, box.y + 22, box.w - 40, 60}, {42, ui_.theme.brand, true});
        Kit::Look look{ui_.theme.brand, ui_.theme.mint, 44, 20};
        look.frameInset = 4, look.frameWidth = 2;
        if (kit_.button("kick", {box.x + 30, box.y + 106, box.w - 60, 100}, i18n_.privateRoom("kick"), look)) later([this, id = user.userId] {
            closeDialog();
            sendRoomAction("kick-user", {{"userId", id}});
        });
    }});
}

/** Everybody in the room. The owner can close the door here, and send people away. */
void App::drawUsers(const Rect& box) {
    constexpr float HEAD = 58, ROW = 52;
    c.round(box, 18, faded(ui_.theme.mint, 0.55f));
    const Rect door{box.right() - 72, box.y + 8, 62, HEAD - 12};
    c.fit(withField(i18n_.privateRoom("userCount"), "count", static_cast<int>(room_.users.size())), {box.x + 14, box.y, box.w - 96, HEAD}, {23, ui_.theme.brand, true, Align::Left});
    Ui::Options options;
    options.radius = 12;
    options.isEnabled = isOwner();
    const bool isLocked = room_.isLocked;
    if (ui_.button("lock room", door, options, [&] {
        c.round(door, 12, isLocked ? color::red : options.isEnabled ? ui_.theme.brand : faded(ui_.theme.brand, 0.35f));
        kit_.icon("lock", {door.cx() - 16, door.cy() - 16, 32, 32}, faded(color::roseWhisper, isLocked ? 1 : 0.55f));
    })) {
        room_.isLocked = !isLocked; // the server tells it a moment later
        sendRoomAction("set-room-locked", {{"isLocked", !isLocked}});
    }
    const int count = static_cast<int>(room_.users.size());
    const Rect view{box.x, box.y + HEAD, box.w, box.h - HEAD - 6};
    ui_.beginScroll("people", view, static_cast<float>(count) * ROW);
    for (int i = 0; i < count; ++i) {
        const RoomUser& user = room_.users[i];
        const Rect row{box.x + 10, view.y + static_cast<float>(i) * ROW, box.w - 20, ROW - 6};
        Canvas::Saved saved(c);
        if (user.isAway) c.fade(0.4f);
        Kit::Look look{ui_.theme.brand, ui_.theme.mint, 22, 12};
        look.isBold = false;
        if (kit_.button("user " + user.userId, row, user.displayName, look, isOwner() && i > 0)) later([this, user] { openKickDialog(user); });
    }
    ui_.endScroll();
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

void App::openChat() {
    if (dialog_ && dialog_->name == "chat") return closeDialog();
    ui_.scrollTo("log", 1e6f);
    openDialog({"chat", [this] { drawChatPanel(); }, true});
}

/** What was said, at the right side of the page. During a battle the people stand beside it. */
void App::drawChatPanel() {
    const bool hasPeople = battle_ != nullptr;
    const float peopleW = hasPeople ? 270 : 0;
    const Rect panel{STAGE_W - 540 - peopleW, 0, 540 + peopleW, stageH()};
    Ui::Options inside;
    inside.isFocusable = inside.isTinted = false;
    inside.sound = nullptr;
    ui_.area("panel", panel, inside); // or a finger beside a button would close it
    c.rect(panel, ui_.theme.brand);
    if (hasPeople) drawUsers({panel.x + 8, 8, peopleW - 8, panel.h - 16});
    const Rect box{panel.x + peopleW + 8, 8, 524, panel.h - 16};

    Ui::Options options;
    options.radius = 12;
    // The people of a tournament can talk to those on their side.
    const bool isInCup = cup_.cup && cup_.cup->currentRound() >= 0, hasTeam = chatTeam_ > 0 || isInCup, isForTeam = chat_.toTeam;
    const std::string side = chatTeam_ == 0 && isInCup ? cupText(isContestant() ? "contestants" : "watchers") : i18n_.privateRoom("chatToTeam");
    const uint32_t ink = isForTeam ? color::periwinkle : ui_.theme.brand;
    const Rect audience{box.x, box.y, box.w - 74, 54}, hide{box.right() - 66, box.y, 66, 54};
    options.isEnabled = hasTeam;
    if (ui_.button("audience", audience, options, [&] {
        c.round(audience, 12, ui_.theme.mint);
        kit_.icon(isForTeam ? "chat-team" : "chat-all", {audience.x + 14, audience.cy() - 16, 32, 32}, ink);
        c.fit(isForTeam ? side : i18n_.privateRoom("chatToAll"), {audience.x + 58, audience.y, audience.w - 110, audience.h}, {24, ink, true, Align::Left});
        if (hasTeam) kit_.icon("swap", {audience.right() - 46, audience.cy() - 14, 32, 28}, ink);
    })) chat_.toTeam = !isForTeam;
    options.isEnabled = true;
    if (ui_.button("hide chat", hide, options, [&] {
        c.round(hide, 12, chat_.isHidden ? color::red : ui_.theme.mint);
        kit_.icon("chat-hidden", {hide.cx() - 16, hide.cy() - 16, 32, 32}, chat_.isHidden ? color::roseWhisper : ui_.theme.brand);
    })) chat_.isHidden = !chat_.isHidden;

    const Rect paper{box.x, box.y + 62, box.w, box.h - 62 - 72}, view = paper.inset(4);
    c.round(paper, 10, color::chatGreen);
    static size_t linesBefore = 0;
    std::vector<std::vector<RichLine>> texts;
    size_t lineCount = 0;
    if (!chat_.isHidden) for (const auto& message : chat_.log()) lineCount += texts.emplace_back(c.wrap({chatLine(message)}, view.w - 28, 23, true)).size();
    if (std::exchange(linesBefore, lineCount) != lineCount) ui_.scrollTo("log", 1e6f);
    const float height = static_cast<float>(lineCount) * 29 + static_cast<float>(texts.size()) * 5;
    ui_.beginScroll("log", view, height);
    float y = view.y + std::max(0.0f, view.h - height); // the last ones stand at the bottom
    for (size_t i = 0; i < texts.size(); ++i) {
        drawChatText(texts[i], {view.x + 8, y, view.w, 0}, 23, 29);
        y += static_cast<float>(texts[i].size()) * 29 + 5;
    }
    ui_.endScroll();

    const Rect field{box.x, box.bottom() - 62, box.w - 74, 62}, send{box.right() - 66, box.bottom() - 62, 66, 62};
    options.isPreferred = true;
    if (kit_.textField("message", field, chat_.draft, ink, ink, 25)) later([this] { writeMessage(); });
    if (ui_.button("write", send, options, [&] {
        c.round(send, 12, ui_.theme.mint);
        kit_.icon("send", {send.cx() - 17, send.cy() - 17, 34, 34}, ink);
    }) || ui_.take(KEY_TRIANGLE)) later([this] { writeMessage(); });
    ui_.hint(KEY_TRIANGLE, "send");
}

RichLine App::chatLine(const Chat::Message& message) const {
    return {{message.sender + ": ", ui_.theme.brand, true}, {message.text, message.isTeam ? color::periwinkle : ui_.theme.mint, true}};
}

/** Every letter has a line around it that it can be read against. */
void App::drawChatText(const std::vector<RichLine>& lines, const Rect& box, float size, float lineHeight) {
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
        c.slide(0, stageH() - (stageH() + 100) * age / Chat::CROSSING_MS);
        drawChatText(c.wrap({chatLine(message)}, STAGE_W - 24, 32, true), {12, 0, STAGE_W - 24, 90}, 32, 42);
    }
}

// The battle

void App::drawBattle() {
    if (!battle_) return;
    const bool isReplay = page_ == Page::Replay;
    view_.drawBackdrops(*battle_, roomMode_ == "tournament" && !isReplay ? "room-tournament" : "room", {0, 0, STAGE_W, stageH()});
    view_.draw({*battle_, isReplay,
        [this](const nlohmann::json& command) { sendRoomAction("submit-command", {{"command", command}}); },
        [this] { drawBattleResult(); }}, stageH());
}

/** What comes after the battle: the new ratings, another round or the next game, and the replay. */
void App::drawBattleResult() {
    if (page_ != Page::Room || !battle_->isOver()) return;
    static constexpr Rect MIDDLE{144, 304, 392, 92};
    if (hasReplays() && !room_.replayId.empty()) {
        const auto button = [&](const std::string& id, float x, const std::string& icon, const std::string& label) {
            const Rect box{x, 304, 124, 92};
            Ui::Options options;
            options.radius = 20;
            return ui_.button(id, box, options, [&] {
                c.round(box, 20, ui_.theme.mint);
                c.border(box, 20, 2, ui_.theme.brand);
                kit_.icon(icon, {box.cx() - 21, box.y + 10, 42, 42}, ui_.theme.brand);
                c.fit(label, {box.x + 8, box.y + 56, box.w - 16, 28}, {21, ui_.theme.brand, true});
            }).isClicked;
        };
        const auto* self = battle_->self();
        const bool isComing = !loadingReplay_.empty();
        const std::string dots(1 + static_cast<int>(timeMs_ / 400) % 3, '.');
        if (button("watch again", 10, "play", isComing && !isSavingReplay_ ? dots : i18n_.text("mod:replays", "watchAgain")))
            later([this, seat = self ? self->id : 0] { loadReplay(room_.replayId, seat, roomId_, false); });
        if (self && button("download", 546, "download", isComing && isSavingReplay_ ? dots : i18n_.text("mod:replays", "download")))
            later([this] { loadReplay(room_.replayId, 0, roomId_, true); });
    }
    if (isCupGame()) {
        const bool hasNext = cup_.cup && cup_.cup->waitingOf(net_.userId());
        if (hasNext && mainAction("ready", {144, 304, 190, 92}, cupText("ready"), !isReadyForCup(), 40)) later([this] { readyForCup(); });
        const Rect box = hasNext ? Rect{344, 304, 192, 92} : MIDDLE;
        if (hasNext ? kit_.mainAction("to hub", box, cupText("bracket"), true, 40).isClicked : mainAction("to hub", box, cupText("bracket"), true, 40)) later([this] { openCupRoom(cup_.hub); });
        if (const auto note = cupNote(true)) drawCupPanel({170, 206, 340, note->other.empty() ? 70.0f : 90.0f}, *note, 34, 36);
        return;
    }
    const auto* mode = modeInfo(roomMode_);
    if (mode && mode->isQueue) {
        if (!mode->rated) return;
        Kit::Look look{color::lavender, color::blue, 54, 20};
        look.frameWidth = 4;
        if (kit_.button("rating", MIDDLE, i18n_.duel("rating"), look, true, "click", true)) view_.toggleTable(BattleView::Table::Rating);
    } else if (isOwner() && mainAction("reset", MIDDLE, i18n_.game("resetGame"), true, 50)) later([this] { sendRoomAction("reset-game"); });
}

} // namespace gf

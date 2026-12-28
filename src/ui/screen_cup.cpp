#include <algorithm>
#include "net/http_client.hpp"
#include "ui/app.hpp"

// The bracket of a tournament: a column for each round, whose matches stand between the two that lead to them.
namespace gf {

std::optional<App::CupNote> App::cupNote(bool isOnlyOwn) const {
    if (!cup_.cup) return std::nullopt;
    const Cup& cup = *cup_.cup;
    const std::string uid = net_.userId();
    if (cup.playingOf(uid) || (isOnlyOwn && !isContestant())) return std::nullopt;
    const int round = cup.currentRound();
    const auto waiting = cup.waiting();
    const CupMatch* own = cup.waitingOf(uid);
    if (!own && isContestant()) {
        const bool isSemiFinal = round >= 0 && cup.rounds[round].size() == 2;
        return CupNote{cupText("after"), cupText(isSemiFinal ? "otherSemiFinal" : "otherGames"), ""};
    }
    if (waiting.empty()) return std::nullopt;
    int64_t startsAt = own ? own->startsAt : waiting[0]->startsAt;
    if (!own) for (const auto* match : waiting) startsAt = std::min(startsAt, match->startsAt);
    const int64_t now = HttpClient::serverTimeMs();
    CupNote note{cupText(own ? "yourGame" : "nextGame"), std::to_string(std::max<int64_t>(0, (startsAt - now + 500) / 1000)), ""};
    if (own) for (const int player : own->players) {
        if (player < 0 || cup.entrants[player].userId.empty() || cup.entrants[player].userId == uid) continue;
        note.other = fillField(cupText(cup.isReady(*own, player) ? "isReady" : "waitsFor"), "name", cup.entrants[player].name);
    }
    return note;
}

void App::drawCupPanel(const Rect& box, const CupNote& note, float size, float lineHeight) {
    c.round(box, 20, ui_.theme.orangeDark);
    const float height = 28 + lineHeight + (note.other.empty() ? 0 : 20);
    float y = box.cy() - height / 2;
    c.fit(note.title, {box.x + 14, y, box.w - 28, 28}, {24, ui_.theme.mint});
    c.fit(note.text, {box.x + 14, y + 28, box.w - 28, lineHeight}, {size, ui_.theme.mint, true});
    if (!note.other.empty()) c.fit(note.other, {box.x + 14, y + 28 + lineHeight, box.w - 28, 20}, {18, ui_.theme.mint});
}

void App::drawCupMatch(const CupMatch& match, const Rect& box, float row, bool isFixed) {
    const Cup& cup = *cup_.cup;
    const std::string uid = net_.userId();
    const bool isPlaying = match.isPlaying && !match.roomId.empty();
    Ui::Options options;
    options.radius = 12;
    options.isEnabled = isPlaying && !isFixed;
    options.isPreferred = cup.playsIn(match, uid);
    if (ui_.button("match " + std::to_string(static_cast<int>(box.x)) + " " + std::to_string(static_cast<int>(box.y)), box, options, [&] {
        Canvas::Saved saved(c);
        if (match.isBye()) c.fade(0.6f);
        c.round(box, 12, isPlaying ? color::orange : ui_.theme.brand);
        const float w = box.w - 6 - (isPlaying ? 73 : 0);
        for (int i = 0; i < 2; ++i) {
            Canvas::Saved player(c);
            const Rect name{box.x + 3, box.y + 3 + static_cast<float>(i) * (row + 2), w, row};
            const bool isOwn = match.players[i] >= 0 && cup.entrants[match.players[i]].userId == uid, hasWon = match.winner == i;
            if (match.winner >= 0 && !hasWon) c.fade(0.75f);
            c.round(name, 9, hasWon ? ui_.theme.brand : isOwn ? color::yellowWhisper : ui_.theme.mint);
            if (match.players[i] < 0) continue;
            const float size = std::min(23.0f, row * 0.82f);
            c.fit(cup.entrants[match.players[i]].name, {name.x + 8, name.y, w - (match.isBye() ? 16 : 40), row}, {size, hasWon ? ui_.theme.mint : ui_.theme.brand, true, Align::Left});
            if (!match.isBye()) c.text(std::to_string(match.wins[i]), {name.right() - 28, name.y, 20, row}, {size, hasWon ? color::yellowPale : ui_.theme.orangeDark, true, Align::Right});
        }
        if (isPlaying) c.fit(cupText(isFixed ? "now" : cup.playsIn(match, uid) ? "play" : "watch"), {box.right() - 73, box.y, 70, box.h}, {20, ui_.theme.mint, true});
    })) later([this, roomId = match.roomId] { openCupRoom(roomId); });
}

void App::drawCup(const Rect& box, bool isFixed) {
    const Cup cup = *cup_.cup;
    const float count = static_cast<float>(cup.rounds.size()), gap = 16;
    if (count == 0) return;
    const float w = std::min(330.0f, (box.w - 24 - gap * (count - 1)) / count), left = box.cx() - (count * w + (count - 1) * gap) / 2;
    const float top = box.y + 10, h = box.h - 16;
    const int current = cup.currentRound();
    float x = left;
    for (size_t round = 0; round < cup.rounds.size(); ++round) {
        const auto& matches = cup.rounds[round];
        c.round({x, top, w, 40}, 10, static_cast<int>(round) == current ? ui_.theme.orangeDark : ui_.theme.brand);
        c.fit(roundName(static_cast<int>(matches.size())), {x + 10, top, w - 20, 40}, {26, ui_.theme.mint, true});
        const float cell = (h - 46) / static_cast<float>(matches.size()), row = std::min(32.0f, (cell - 10) / 2), height = 2 * row + 8;
        for (size_t i = 0; i < matches.size(); ++i) drawCupMatch(matches[i], {x, top + 46 + cell * (static_cast<float>(i) + 0.5f) - height / 2, w, height}, row, isFixed);
        x += w + gap;
    }
    // Above the final there is room for what comes next.
    const float last = left + (count - 1) * (w + gap);
    const auto* champion = cup.champion();
    if (champion) drawCupPanel({last, top + 48, w, 92}, {cupText("champion"), champion->name, ""}, 40, 48);
    else if (const auto note = cupNote(false)) drawCupPanel({last, top + 48, w, note->other.empty() ? 92.0f : 108.0f}, *note, 40, 48);
    if (isFixed) return;
    if (cup.waitingOf(net_.userId()) && mainAction("ready", {last, box.bottom() - 100, w, 84}, cupText("ready"), !isReadyForCup(), 38)) later([this] { readyForCup(); });
    if (champion && isOwner() && mainAction("again", {last, box.bottom() - 100, w, 84}, cupText("again"), true, 34)) later([this] { sendRoomAction("tournament:again", {{"data", nullptr}}); });
}

/** During a game, over it. */
void App::toggleBracket() {
    const bool isOpen = dialog_ && dialog_->name == "bracket" && !isBibleOpen_;
    isBibleOpen_ = false;
    if (isOpen) return closeDialog();
    openDialog({"bracket", [this] {
        const Rect box = dialogBox(STAGE_W - 40, stageH() - 30);
        c.round(box, 20, ui_.theme.page);
        if (cup_.cup) drawCup(box, true);
    }, true});
}

} // namespace gf

// Watches recorded battles like the mod Replays does, through the eyes of everybody and of nobody.
#include <algorithm>
#include <fstream>
#include <iostream>
#include <map>
#include "game/catalog.hpp"
#include "game/decode.hpp"
#include "game/replay.hpp"

using namespace gf;

static std::map<std::string, int> problems;
static int shown = 0;

static void complain(const std::string& kind, const std::string& details) {
    ++problems[kind];
    if (++shown <= 25) std::cout << kind << ": " << details << '\n';
}

static std::vector<std::string> cardsOf(const BattleSession& session) {
    std::vector<std::string> cards;
    for (const auto& card : session.hand()) cards.push_back(card.model ? std::to_string(card.id) + ":" + std::to_string(card.model->id) + (card.fake ? "~" + std::to_string(card.fake->id) : "") + (card.used ? "*" : "") : "empty");
    std::sort(cards.begin(), cards.end());
    return cards;
}

static std::vector<std::string> cardsOf(const PlayerStatus& player) {
    std::vector<std::string> cards;
    for (const auto& slot : player.items) cards.push_back(slot.modelId > 0 ? std::to_string(slot.id) + ":" + std::to_string(slot.modelId) + (slot.fakeModelId ? "~" + std::to_string(slot.fakeModelId) : "") + (slot.used ? "*" : "") : "empty");
    std::sort(cards.begin(), cards.end());
    return cards;
}

static std::string describe(const std::vector<std::string>& cards) {
    std::string text;
    for (const auto& card : cards) text += card + " ";
    return text;
}

static void compare(const BattleSession& session, const GameState& state, int viewer, const std::string& place, bool isHandSure) {
    for (const auto& player : state.players) {
        const Fighter* fighter = session.findFighter(player.id);
        if (!fighter) { complain("missing fighter", place); continue; }
        if (fighter->dead != player.dead || fighter->stats.hp != player.hp || fighter->stats.mp != player.mp || fighter->stats.cp != player.cp) complain("stats", place);
        if (!player.dead && fighter->guardian != player.guardian) complain("guardian", place);
        if (player.id != viewer || player.dead || !isHandSure) continue;
        const auto client = cardsOf(session), server = cardsOf(player);
        if (client != server) complain("hand", place + ": " + describe(client) + "instead of " + describe(server));
        for (const auto& card : session.hand()) if (card.isChosen) complain("card stays chosen", place);
    }
    if (state.isOver != session.isOver()) complain("end", place);
}

int main(int argc, char** argv) {
    nlohmann::json texts, games;
    std::ifstream("assets/i18n/en.json") >> texts;
    std::ifstream(argc > 1 ? argv[1] : "tests/games/games.json") >> games;
    ItemCatalog catalog;
    catalog.loadFromJson(texts["items"]);
    const Rules rules;
    int views = 0, updates = 0;

    for (const auto& game : games) {
        nlohmann::json data = {{"format", 1}, {"id", "a \"quoted\" \\ id"}, {"mode", "training"}, {"updates", game["snapshots"]}};
        std::string problem;
        // Both ways to write it down
        const auto recording = Recording::read(views % 2 ? data.dump(1) : data.dump(), problem);
        if (!recording || !problem.empty()) { complain("not read", problem); continue; }
        const int count = static_cast<int>(game["snapshots"].size());
        if (recording->count() != count || recording->id != data["id"].get<std::string>()) complain("read wrong", "");
        std::vector<GameState> states;
        for (int i = 0; i < count; ++i) states.push_back(recording->update(i));
        std::vector<std::pair<int, bool>> viewers = {{0, false}};
        for (const auto& player : states[0].players) viewers.push_back({player.id, player.isBot});
        if (recording->players.size() < states[0].players.size()) complain("players", "");
        for (const auto& [viewer, isBot] : viewers) {
            const std::string place = "game " + game["seed"].dump() + " viewer " + std::to_string(viewer) + " update ";
            ++views;
            // What the events tell on their own
            BattleSession session(catalog, rules, "", false);
            session.watchAs(viewer);
            for (int i = 0; i < count; ++i, ++updates) {
                session.receive(states[i]);
                int frames = 0;
                while (session.isPlaying() && ++frames < 100000) {
                    session.update(100);
                    if (session.isOwnTurn() || session.command().phase != CommandPhase::None) { complain("asked for a command", place + std::to_string(i)); break; }
                }
                while (session.popSound()) {}
                if (session.isPlaying()) complain("never ends", place + std::to_string(i));
                compare(session, states[i], viewer, place + std::to_string(i), !isBot);
                session.correct(states[i]);
                compare(session, states[i], viewer, place + std::to_string(i) + " corrected", true);
            }
            // The player
            Replay replay(catalog, rules, false, recording, viewer);
            int frames = 0;
            while (replay.isPlaying() && ++frames < 1000000) replay.update(100);
            if (replay.position() != count - 1 || !replay.battle()->isOver()) complain("player does not get to the end", place + std::to_string(replay.position()));
            compare(*replay.battle(), states[count - 1], viewer, place + "last", true);
            for (int at : {count / 2, 0, count - 1, count / 3}) {
                replay.seek(at);
                compare(*replay.battle(), states[at], viewer, place + std::to_string(at) + " sought", true);
            }
            const int third = count / 3;
            replay.step(-1);
            if (replay.position() != third - 1) complain("step back", place + std::to_string(replay.position()));
            if (!replay.isPlaying()) replay.toggle();
            while (!replay.battle()->isPlaying() && replay.position() < count - 1) replay.update(100);
            const int playing = replay.position();
            replay.step(1);
            if (replay.position() != playing) complain("step to the end of the update", place);
            compare(*replay.battle(), states[playing], viewer, place + std::to_string(playing) + " stepped", true);
            replay.seek(count - 1);
            if (replay.isPlaying()) complain("goes on after the end", place);
            replay.toggle();
            if (replay.position() != -1 || !replay.isPlaying()) complain("does not start again", place);
        }
    }

    // What is no replay
    std::string problem;
    for (const auto& [text, expected] : std::vector<std::pair<std::string, std::string>>{
        {"", "notAReplay"}, {"[]", "notAReplay"}, {"{\"format\":1}", "notAReplay"}, {"{\"updates\":[{\"a\":", "notAReplay"}, {"{\"format\":2,\"updates\":[]}", "otherVersion"},
        {"{\"format\":1,\"updates\":[]}", "damaged"}, {"{\"format\":1,\"updates\":[{}]}", "damaged"}}) {
        if (Recording::read(text, problem) || problem != expected) complain("wrong problem", text + " " + problem);
    }

    std::cout << "Watched " << games.size() << " battles, " << views << " views with " << updates << " updates\n";
    for (const auto& [kind, count] : problems) std::cout << "  " << kind << ": " << count << '\n';
    if (!problems.empty()) return 1;
    std::cout << "ALL RECORDINGS PLAY LIKE THEY WENT!\n";
}

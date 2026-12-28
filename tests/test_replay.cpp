// Replays recorded battles from the seat of every player, and compares what the client believes with what the server says.
#include <algorithm>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include "game/battle_director.hpp"
#include "game/catalog.hpp"
#include "game/decode.hpp"

using namespace gf;

static std::map<std::string, int> problems;

static std::string describe(const std::vector<std::string>& cards) {
    std::string text;
    for (const auto& card : cards) text += card + " ";
    return text;
}

static std::string cardName(int id, int modelId, int fakeId, bool used) {
    return modelId <= 0 ? "empty" : std::to_string(id) + ":" + std::to_string(modelId) + (fakeId ? "~" + std::to_string(fakeId) : "") + (used ? "*" : "");
}

/** Puts the recorded command together by pressing cards, like a player does. */
static std::string answer(BattleSession& session, const nlohmann::json& command) {
    if (session.command().phase == CommandPhase::Purchase) {
        const auto sent = session.buildPurchaseCommand(command.value("bought", false));
        return sent.value("bought", false) == command.value("bought", false) ? "" : "purchase answer";
    }
    std::vector<int> wanted = command.contains("itemIds") && command["itemIds"].is_array() ? command["itemIds"].get<std::vector<int>>() : std::vector<int>{};
    for (int id : wanted) {
        int at = -2;
        if (id == 0) at = -1;
        for (size_t i = 0; i < session.hand().size(); ++i) if (id != 0 && session.hand()[i].id == id && session.hand()[i].model) at = static_cast<int>(i);
        if (at == -2) return "card is not in the hand";
        if (!session.canChooseHandCard(at)) return "card cannot be chosen";
        session.toggleHandCard(at);
    }
    if (session.command().phase == CommandPhase::Attack) session.aimAt(command.value("targetPlayerId", 0));
    std::string alert;
    const auto sent = session.buildSubmitCommand(alert);
    if (!sent) return "command refused: " + alert;
    std::vector<int> ids = sent->contains("itemIds") ? (*sent)["itemIds"].get<std::vector<int>>() : std::vector<int>{};
    return ids == wanted ? "" : "other cards sent";
}

int main(int argc, char** argv) {
    nlohmann::json texts, games;
    std::ifstream("assets/i18n/en.json") >> texts;
    std::ifstream(argc > 1 ? argv[1] : "tests/games/games.json") >> games;
    ItemCatalog catalog;
    catalog.loadFromJson(texts["items"]);
    const Rules rules;
    int seats = 0, updates = 0, shown = 0;
    std::set<std::string> actions;

    for (const auto& game : games) {
        const auto& snapshots = game["snapshots"];
        for (const auto& seat : snapshots[0]["players"]) {
            const int selfId = seat["id"];
            BattleSession session(catalog, rules, seat["userId"], false);
            ++seats;
            for (size_t step = 0; step < snapshots.size(); ++step) {
                const auto& data = snapshots[step];
                auto complain = [&](const std::string& kind, const std::string& details) {
                    ++problems[kind];
                    if (++shown > 25) return;
                    std::cout << "game " << game["seed"] << " seat " << selfId << " update " << step << ": " << kind << " (" << details << ") after";
                    for (const auto& event : data["events"]) std::cout << ' ' << event["action"].get<std::string>();
                    std::cout << '\n';
                };
                if (step > 0 && data.value("by", 0) == selfId) {
                    if (!session.isOwnTurn()) complain("not asked for a command", "");
                    else if (const std::string problem = answer(session, data["command"]); !problem.empty()) complain(problem, data["command"].dump());
                }
                const GameState state = decodeGameState(data);
                for (const auto& event : state.events) actions.insert(event.action);
                session.receive(state);
                int frames = 0;
                while (session.isPlaying() && ++frames < 100000) session.update(100.0f);
                while (session.popSound()) {}
                ++updates;
                if (session.isPlaying()) complain("never ends", "");

                for (const auto& player : state.players) {
                    const Fighter* fighter = session.findFighter(player.id);
                    if (!fighter) { complain("missing fighter", ""); continue; }
                    auto compare = [&](const char* what, int client, int server) {
                        if (client != server) complain(what, "player " + std::to_string(player.id) + ": " + std::to_string(client) + " instead of " + std::to_string(server));
                    };
                    compare("dead", fighter->dead, player.dead);
                    compare("hp", fighter->stats.hp, player.hp);
                    compare("mp", fighter->stats.mp, player.mp);
                    compare("cp", fighter->stats.cp, player.cp);
                    if (player.dead) continue;
                    if (!state.isOver) compare("confusion", fighter->confusionCount, player.confusionCount);
                    if (fighter->guardian != player.guardian) complain("guardian", fighter->guardian + " instead of " + player.guardian);
                    if (std::set<std::string>(fighter->curses.begin(), fighter->curses.end()) != player.curses) complain("curses", "player " + std::to_string(player.id));
                    std::multiset<int> used, performed;
                    for (const auto& slot : player.items) if (slot.used) performed.insert(slot.shownModelId());
                    for (const auto* model : fighter->usedMiracles) used.insert(model->id);
                    if (used != performed) complain("performed miracles", "player " + std::to_string(player.id) + ": " + std::to_string(used.size()) + " instead of " + std::to_string(performed.size()));
                }

                for (const auto& player : state.players) if (player.id == selfId && !player.dead) {
                    std::vector<std::string> client, server;
                    for (const auto& card : session.hand()) client.push_back(cardName(card.id, card.model ? card.model->id : 0, card.fake ? card.fake->id : 0, card.used));
                    for (const auto& slot : player.items) server.push_back(cardName(slot.id, slot.modelId, slot.fakeModelId, slot.used));
                    std::sort(client.begin(), client.end());
                    std::sort(server.begin(), server.end());
                    if (client != server) complain("hand", describe(client) + "instead of " + describe(server));
                }
                if (state.isOver != session.isOver()) complain("end", "");
                if (!state.isOver && session.doomCount() != state.gf) complain("turn count", "");

                // Whoever comes back in this moment has to see the same board.
                BattleSession fresh(catalog, rules, seat["userId"], false);
                GameState still = state;
                still.events.clear();
                fresh.receive(still);
                while (fresh.popSound()) {}
                const BoardState &a = session.board(), &b = fresh.board();
                if (state.isOver) {
                    if (a.winnerIds != b.winnerIds) complain("winners", "");
                    continue;
                }
                if (session.command().phase != fresh.command().phase) complain("phase", "");
                if (a.isReversed != b.isReversed) complain("direction", "");
                if (a.guardian != b.guardian) complain("board guardian", a.guardian + " instead of " + b.guardian);
                for (int side : {0, 1}) {
                    const int left = a.badges[side] ? a.badges[side]->fighterId : 0, right = b.badges[side] ? b.badges[side]->fighterId : 0;
                    if (left != right) complain("badge", std::to_string(left) + " instead of " + std::to_string(right));
                }
                auto modelsOf = [](const std::vector<BoardCard>& cards) {
                    std::vector<int> ids;
                    for (const auto& card : cards) if (card.model) ids.push_back(card.model->id);
                    return ids;
                };
                const int attackSide = static_cast<int>(a.attackSide());
                if (modelsOf(a.cards[attackSide]) != modelsOf(b.cards[attackSide])) complain("attack cards", "");
                if (state.attack && a.attackPanel && b.attackPanel) {
                    if (a.attackPanel->canHurt() != b.attackPanel->canHurt()) complain("attack value", "");
                    if (a.attackPanel->element() != b.attackPanel->element()) complain("attack element", "");
                }
            }
        }
    }
    std::cout << "Replayed " << games.size() << " battles from " << seats << " seats: " << updates << " updates with " << actions.size() << " kinds of events\n";
    for (const auto& [kind, count] : problems) std::cout << "  " << kind << ": " << count << '\n';
    if (!problems.empty()) return 1;
    std::cout << "ALL REPLAYS MATCH THE SERVER!\n";
}

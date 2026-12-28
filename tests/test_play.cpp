// Plays battles with the code of the client against the engine of the server, which tools/play_games.mjs runs.
// It reads one state per line for every seat, and answers with the command of the seat whose turn it is.
// The player behind it presses anything that the interface allows, in any order.
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <memory>
#include <random>
#include <set>
#include "game/battle_director.hpp"
#include "game/catalog.hpp"
#include "game/content.hpp"
#include "game/decode.hpp"
#include "game/mods.hpp"

using namespace gf;
using nlohmann::json;

struct Seat {
    std::string userId;
    std::unique_ptr<BattleSession> session;
};

int main() {
    json texts;
    std::ifstream("assets/i18n/en.json") >> texts;
    ItemCatalog catalog;
    // Mods add cards that this client does not know. With GF_CARDS it only knows the first ones, and must still not break.
    if (const char* known = std::getenv("GF_CARDS")) {
        const int last = std::atoi(known);
        json items = json::array();
        for (int i = 0; i < last; ++i) items.push_back(texts["items"][i]);
        texts["items"] = items;
    }
    catalog.loadFromJson(texts["items"]);
    Rules rules;
    std::vector<Seat> seats;
    std::mt19937 random;
    auto below = [&](int count) { return count <= 0 ? 0 : static_cast<int>(random() % count); };

    for (std::string line; std::getline(std::cin, line);) {
        const json input = json::parse(line);
        // The mods of the server, and what they come to in the next battles
        if (input.contains("mods")) {
            seats.clear();
            const ServerMods mods = ServerMods::read(input["mods"].get<std::string>());
            setAddedContent(mods.content);
            catalog.addCards(mods.cards);
            const RoomSetup setup = decodeRoomSetup(input["setup"]);
            catalog.apply(setup);
            rules = Rules{}.with(setup.rules);
            continue;
        }
        if (input.contains("seats")) {
            seats.clear();
            random.seed(input["seed"].get<unsigned>());
            std::srand(input["seed"].get<unsigned>());
            for (const auto& user : input["seats"]) seats.push_back({user, std::make_unique<BattleSession>(catalog, rules, user, input["seats"].size() == 2)});
            continue;
        }
        json answer = {{"problems", json::array()}, {"by", -1}};
        auto complain = [&](size_t seat, const std::string& text) { answer["problems"].push_back("seat " + std::to_string(seat) + ": " + text); };

        const bool mustAnswer = input.value("mustAnswer", true);
        // Somebody may miss a state, and get along with the next one. Not whoever has to answer, so those who missed it look again if nobody does.
        std::vector<size_t> order, missed;
        for (size_t i = 0; i < seats.size(); ++i) (below(30) == 0 ? missed : order).push_back(i);
        const size_t seen = order.size();
        order.insert(order.end(), missed.begin(), missed.end());
        for (size_t at = 0; at < order.size(); ++at) {
            const size_t i = order[at];
            if (at >= seen && answer["by"] != -1) break;
            auto& session = seats[i].session;
            const GameState state = decodeGameState(input["states"][i]);
            // Now and then somebody loses the connection and comes back.
            const bool isBack = below(40) == 0;
            if (isBack) session = std::make_unique<BattleSession>(catalog, rules, seats[i].userId, seats.size() == 2);
            session->receive(state);
            // Somebody may press buttons while the events are still being shown, and further states can arrive meanwhile.
            const int impatience = below(3) == 0 ? below(60) : 100000;
            for (int frame = 0; session->isPlaying() && (frame < impatience || mustAnswer); ++frame) {
                session->update(below(4) == 0 ? 400.0f : 16.7f * (1 + below(6)));
                while (session->popSound()) {}
                if (below(50) == 0) {
                    session->toggleHandCard(below(static_cast<int>(session->hand().size()) + 2) - 1);
                    session->aimAt(session->fighters()[below(static_cast<int>(session->fighters().size()))].id);
                    session->changeExchange(below(2), 1);
                    std::string alert;
                    if (session->isPlaying() && session->buildSubmitCommand(alert)) complain(i, "a command while events are shown");
                }
                if (frame > 200000) { complain(i, "never ends"); break; }
            }
            if (session->isPlaying()) continue;

            for (const auto& player : state.players) {
                const Fighter* fighter = session->findFighter(player.id);
                if (!fighter) { complain(i, "missing fighter"); continue; }
                if (fighter->dead != player.dead) complain(i, "dead");
                if (fighter->stats.hp != player.hp || fighter->stats.mp != player.mp || fighter->stats.cp != player.cp) complain(i, "values of player " + std::to_string(player.id));
                if (player.dead) continue;
                if (fighter->guardian != player.guardian) complain(i, "guardian");
                if (std::set<std::string>(fighter->curses.begin(), fighter->curses.end()) != player.curses) complain(i, "curses");
                if (player.userId != seats[i].userId) continue;
                std::multiset<std::string> client, server;
                auto name = [](int id, int model, int fake, bool used) { return model <= 0 ? std::string("empty") : std::to_string(id) + ":" + std::to_string(model) + "~" + std::to_string(fake) + (used ? "*" : ""); };
                for (const auto& card : session->hand()) client.insert(name(card.id, card.model ? card.model->id : 0, card.fake ? card.fake->id : 0, card.used));
                for (const auto& slot : player.items) server.insert(name(slot.id, slot.modelId, slot.fakeModelId, slot.used));
                if (client != server) {
                    std::string text = isBack ? "hand after coming back" : "hand";
                    for (const auto& card : client) text += " " + card;
                    text += " instead of";
                    for (const auto& card : server) text += " " + card;
                    complain(i, text);
                }
            }
            if (state.isOver != session->isOver()) complain(i, "end");
            if (session->doomLimit() != state.tiebreakGF) complain(i, "the limit of G.F.");
            if (!state.isOver && session->doomCount() != state.gf) complain(i, "G.F. " + std::to_string(session->doomCount()) + " instead of " + std::to_string(state.gf) + (isBack ? " after coming back" : ""));
            if (!session->isOwnTurn()) continue;
            if (answer["by"] != -1) complain(i, "two seats are asked for a command");
            answer["by"] = i;
            answer["phase"] = static_cast<int>(session->command().phase);
            answer["limit"] = session->doomLimit().value_or(-1);
            answer["gf"] = session->doomCount();
        }

        if (mustAnswer && answer["by"] != -1) {
            const size_t by = answer["by"];
            BattleSession& session = *seats[by].session;
            json cards = json::array();
            for (const auto& card : session.hand()) if (card.model) cards.push_back({card.id, card.shown()->name, card.used});
            answer["hand"] = cards;
            if (session.command().phase == CommandPhase::Purchase) {
                answer["command"] = session.buildPurchaseCommand(below(2));
            } else {
                std::string alert;
                for (int attempt = 0; attempt < 400 && !answer.contains("command"); ++attempt) {
                    const int cardsCount = static_cast<int>(session.hand().size());
                    for (int press = below(attempt < 200 ? 9 : 3); press >= 0; --press) {
                        switch (below(8)) {
                            // Only those that the interface offers
                            case 0: session.aimAt(session.fighters()[below(static_cast<int>(session.fighters().size()))].id); break;
                            case 1: session.changeExchange(below(2), std::vector<int>{10, 1, -1, -10}[below(4)]); break;
                            default: session.toggleHandCard(below(cardsCount + 1) - 1);
                        }
                    }
                    alert.clear();
                    std::string chosen;
                    for (int index : session.command().chosenIndices) {
                        const auto* card = index == -1 ? &*session.tradeCard() : &session.hand()[index];
                        chosen += card->shown()->name + ", ";
                    }
                    if (const auto command = session.buildSubmitCommand(alert)) {
                        answer["command"] = *command;
                        answer["chosen"] = chosen;
                    }
                }
                if (!answer.contains("command")) complain(by, "no way to answer: " + alert);
                else if (session.isOwnTurn()) complain(by, "still asked after the answer");
            }
        }
        std::cout << answer.dump() << std::endl;
    }
}

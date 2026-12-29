#include "ui/app.hpp"

namespace gf {

/** What goes on, for the tests on the PC. */
nlohmann::json App::describe() const {
    static const char* const pages[] = {"home", "menu", "settings", "credits", "duel", "room", "rooms", "replays", "replay", "controls"};
    nlohmann::json all = {{"page", pages[static_cast<int>(page_)]}, {"dialog", dialog_ ? dialog_->name : ""}, {"isBibleOpen", isBibleOpen_}, {"status", status_}, {"focus", ui_.focused()},
        {"isByKeys", ui_.isByKeys()}, {"keyboard", keyboard_.isOpen()}, {"mode", roomMode_}, {"room", roomId_}, {"isRoomKnown", isRoomKnown_}, {"users", room_.users.size()}, {"entries", room_.entries.size()},
        {"mods", setup_.mods}, {"serverMods", mods_->ids}, {"isSignedIn", hasSignedIn_}, {"userId", net_.userId()}, {"rooms", openRooms_.size()}, {"replays", replays_.size()}, {"log", nlohmann::json::array()}};
    for (const auto& mode : modes_) all["menu"].push_back(mode.key);
    for (const auto& message : chat_.log()) all["log"].push_back(message.sender + ": " + message.text);
    for (const auto& [key, text] : ui_.hints) all["hints"].push_back({key, text});
    if (cup_.cup) all["cup"] = {{"hub", cup_.hub}, {"round", cup_.cup->currentRound()}, {"rounds", cup_.cup->rounds.size()}, {"isContestant", isContestant()}, {"isOver", cup_.cup->champion() != nullptr}};
    if (replay_) all["replay"] = {{"position", replay_->position()}, {"end", replay_->end()}, {"isPlaying", replay_->isPlaying()}, {"speed", replay_->speed()}, {"viewer", replay_->viewer()}};
    if (!battle_) return all;
    static const char* const phases[] = {"none", "attack", "defense", "purchase"};
    nlohmann::json& battle = all["battle"];
    const auto& command = battle_->command();
    battle = {{"hasStarted", battle_->hasStarted()}, {"isPlaying", battle_->isPlaying()}, {"isOver", battle_->isOver()}, {"isOwnTurn", battle_->isOwnTurn()}, {"phase", phases[static_cast<int>(command.phase)]},
        {"gf", battle_->doomCount()}, {"aim", command.aimPlayerId}, {"hand", nlohmann::json::array()}, {"fighters", nlohmann::json::array()}, {"effects", nlohmann::json::array()}, {"winners", battle_->board().winnerIds},
        {"turnMs", battle_->turnRemainingMs()}, {"isFoggy", battle_->fogCover() == CoverState::On}, {"exchange", command.exchange.has_value()}, {"self", battle_->self() ? battle_->self()->id : 0}};
    for (size_t i = 0; i < battle_->hand().size(); ++i) {
        const auto& card = battle_->hand()[i];
        battle["hand"].push_back({{"id", "card " + std::to_string(card.key)}, {"name", card.shown() ? card.shown()->name : ""}, {"category", card.shown() ? card.shown()->category : ""},
            {"canChoose", battle_->canChooseHandCard(static_cast<int>(i))}, {"isChosen", card.isChosen}, {"isUsed", card.used}, {"isAdded", card.shown() && card.shown()->isAdded}});
    }
    for (const auto& fighter : battle_->fighters()) {
        battle["fighters"].push_back({{"id", fighter.id}, {"name", fighter.shownName()}, {"team", fighter.team}, {"isDead", fighter.dead}, {"hp", fighter.stats.hp}, {"mp", fighter.stats.mp}, {"cp", fighter.stats.cp},
            {"curses", fighter.curses}, {"guardian", fighter.guardian}});
    }
    for (const auto& effect : battle_->effects()) battle["effects"].push_back(effect.kind);
    return all;
}

} // namespace gf

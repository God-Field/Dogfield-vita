#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>
#include "json.hpp"

namespace gf {

/** Two players of a tournament, who play until one has won more games. */
struct CupMatch {
    int players[2] = {-1, -1}; // indexes of the entrants, or -1 for nobody or not known yet
    int wins[2] = {0, 0};
    std::string roomId;        // of the last game
    bool isPlaying = false;
    int64_t startsAt = 0;      // when the next game may start, by the clock of the server
    std::vector<int> ready;    // entrants who do not want to wait until then
    int winner = -1;           // 0 or 1, or -1 while it is open
    bool isBye() const { return winner >= 0 && (players[0] < 0 || players[1] < 0); }
};

/** The tournament of the mod with this name, as the room where people signed up has it. */
struct Cup {
    struct Entrant { std::string name, userId; }; // computers have no account
    std::vector<Entrant> entrants;
    std::vector<std::vector<CupMatch>> rounds;    // the last one is the final

    static std::optional<Cup> read(const nlohmann::json& data);

    /** The number of the round that is played, or -1 when the tournament is over. */
    int currentRound() const;
    /** Whether somebody of the current round plays there. */
    bool playsIn(const CupMatch& match, const std::string& userId) const;
    /** Those of the current round that only wait for their time. */
    std::vector<const CupMatch*> waiting() const;
    const CupMatch* waitingOf(const std::string& userId) const;
    const CupMatch* playingOf(const std::string& userId) const;
    bool isReady(const CupMatch& match, int player) const;
    const Entrant* champion() const;
    /** Whether they can still win. */
    bool isContestant(const std::string& userId) const;

private:
    bool hasPeople(const CupMatch& match) const;
};

} // namespace gf

#pragma once

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "types.hpp"

namespace gf {

/** What the list of replays tells about a battle. */
struct ReplaySummary {
    struct Player { std::string name; int team = 0; bool isBot = false, hasWon = false; };
    std::string id, mode;
    std::string endedAt; // in the time zone of the server, UTC
    int gf = 0;
    std::vector<Player> players;
    int seat = 0;        // the number of the player that this account was, or 0

    static std::vector<ReplaySummary> readAll(const nlohmann::json& answer);
};

/** "2026-12-28T04:05:06.789Z" as "2026-12-28 05:05", some seconds further east. */
std::string dateText(const std::string& iso, long zoneSeconds);

/**
 * A finished battle of the mod "replays". Hundreds of updates would not fit into the memory once they are
 * decoded, so it keeps the text and decodes one at a time.
 */
class Recording {
public:
    struct Player { int id; std::string name; };

    /** Nothing when the text is no replay. Then `outProblem` is the key of a text that says why. */
    static std::shared_ptr<const Recording> read(std::string text, std::string& outProblem);

    std::string id, mode;
    std::optional<RoomSetup> setup;  // only of battles with mods
    std::vector<std::string> cards;  // keys of all cards that mods added, in the order of their numbers
    std::vector<Player> players;     // also those who joined later or left

    int count() const { return static_cast<int>(updates_.size()); }
    GameState update(int index) const;
    /** The file as the server sent it. */
    const std::string& text() const { return text_; }

private:
    std::string text_;
    std::vector<std::pair<size_t, size_t>> updates_; // where each one begins, and its length
};

} // namespace gf

#include "cup.hpp"
#include <algorithm>

// The same questions as in cup.ts of the mod, which the server asks too.
namespace gf {

static int64_t wholeAt(const nlohmann::json& object, const char* key, int64_t otherwise) {
    const auto found = object.find(key);
    return found != object.end() && found->is_number() ? found->get<int64_t>() : otherwise;
}

std::optional<Cup> Cup::read(const nlohmann::json& data) {
    if (!data.is_object() || !data.contains("rounds") || !data["rounds"].is_array() || !data.contains("entrants") || !data["entrants"].is_array()) return std::nullopt;
    Cup cup;
    for (const auto& entrant : data["entrants"]) {
        if (!entrant.is_object()) return std::nullopt;
        const auto text = [&](const char* key) { return entrant.contains(key) && entrant[key].is_string() ? entrant[key].get<std::string>() : std::string(); };
        cup.entrants.push_back({text("name"), text("userId")});
    }
    const int count = static_cast<int>(cup.entrants.size());
    for (const auto& round : data["rounds"]) {
        if (!round.is_array() || round.empty()) return std::nullopt;
        auto& matches = cup.rounds.emplace_back();
        for (const auto& found : round) {
            if (!found.is_object()) return std::nullopt;
            CupMatch match;
            for (int i : {0, 1}) {
                const auto at = [&](const char* key) { return found.contains(key) && found[key].is_array() && static_cast<int>(found[key].size()) > i ? found[key][i] : nlohmann::json(); };
                if (const auto player = at("players"); player.is_number_integer() && player.get<int>() >= 0 && player.get<int>() < count) match.players[i] = player.get<int>();
                if (const auto wins = at("wins"); wins.is_number_integer()) match.wins[i] = wins.get<int>();
            }
            if (found.contains("roomId") && found["roomId"].is_string()) match.roomId = found["roomId"].get<std::string>();
            match.isPlaying = found.contains("isPlaying") && found["isPlaying"] == true && !match.roomId.empty();
            match.startsAt = wholeAt(found, "startsAt", 0);
            if (found.contains("ready") && found["ready"].is_array()) for (const auto& player : found["ready"]) if (player.is_number_integer()) match.ready.push_back(player.get<int>());
            const auto winner = wholeAt(found, "winner", -1);
            match.winner = winner == 0 || winner == 1 ? static_cast<int>(winner) : -1;
            matches.push_back(std::move(match));
        }
    }
    if (cup.rounds.empty()) return std::nullopt;
    return cup;
}

int Cup::currentRound() const {
    for (size_t i = 0; i < rounds.size(); ++i) {
        if (std::any_of(rounds[i].begin(), rounds[i].end(), [](const CupMatch& match) { return match.winner < 0; })) return static_cast<int>(i);
    }
    return -1;
}

bool Cup::hasPeople(const CupMatch& match) const {
    return std::any_of(match.players, match.players + 2, [this](int player) { return player >= 0 && !entrants[player].userId.empty(); });
}

bool Cup::playsIn(const CupMatch& match, const std::string& userId) const {
    return !userId.empty() && std::any_of(match.players, match.players + 2, [&](int player) { return player >= 0 && entrants[player].userId == userId; });
}

std::vector<const CupMatch*> Cup::waiting() const {
    std::vector<const CupMatch*> found;
    const int current = currentRound();
    if (current < 0) return found;
    const auto& round = rounds[current];
    for (size_t i = 0; i < round.size(); ++i) {
        if (round[i].winner >= 0 || round[i].isPlaying) continue;
        // The semi-finals are played one after another, so that everybody can watch. Nobody waits for computers.
        const bool isLater = round.size() == 2 && i == 1 && hasPeople(round[1]) && round[0].winner < 0 && hasPeople(round[0]);
        if (!isLater) found.push_back(&round[i]);
    }
    return found;
}

const CupMatch* Cup::waitingOf(const std::string& userId) const {
    for (const auto* match : waiting()) if (playsIn(*match, userId)) return match;
    return nullptr;
}

const CupMatch* Cup::playingOf(const std::string& userId) const {
    const int current = currentRound();
    if (current >= 0) for (const auto& match : rounds[current]) if (match.isPlaying && playsIn(match, userId)) return &match;
    return nullptr;
}

bool Cup::isReady(const CupMatch& match, int player) const {
    return player < 0 || entrants[player].userId.empty() || std::find(match.ready.begin(), match.ready.end(), player) != match.ready.end();
}

const Cup::Entrant* Cup::champion() const {
    const auto& final = rounds.back().front();
    return final.winner < 0 || final.players[final.winner] < 0 ? nullptr : &entrants[final.players[final.winner]];
}

bool Cup::isContestant(const std::string& userId) const {
    if (userId.empty() || currentRound() < 0) return false;
    for (int i = 0; i < static_cast<int>(entrants.size()); ++i) {
        if (entrants[i].userId != userId) continue;
        const bool hasLost = std::any_of(rounds.begin(), rounds.end(), [&](const auto& round) {
            return std::any_of(round.begin(), round.end(), [&](const CupMatch& match) { return match.winner >= 0 && match.players[1 - match.winner] == i; });
        });
        if (!hasLost) return true;
    }
    return false;
}

} // namespace gf

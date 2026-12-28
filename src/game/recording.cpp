#include "recording.hpp"
#include <algorithm>
#include <cstdio>
#include <string_view>
#include "decode.hpp"

namespace gf {

static std::string textAt(const nlohmann::json& object, const char* key) {
    const auto found = object.find(key);
    return found != object.end() && found->is_string() ? found->get<std::string>() : "";
}

static int numberAt(const nlohmann::json& object, const char* key) {
    const auto found = object.find(key);
    return found != object.end() && found->is_number_integer() ? found->get<int>() : 0;
}

std::vector<ReplaySummary> ReplaySummary::readAll(const nlohmann::json& answer) {
    std::vector<ReplaySummary> rows;
    if (!answer.is_object() || !answer.contains("replays") || !answer["replays"].is_array()) return rows;
    for (const auto& entry : answer["replays"]) {
        if (!entry.is_object() || textAt(entry, "id").empty()) continue;
        ReplaySummary row;
        row.id = textAt(entry, "id");
        row.mode = textAt(entry, "mode");
        row.endedAt = textAt(entry, "endedAt");
        row.gf = numberAt(entry, "gf");
        row.seat = numberAt(entry, "seat");
        if (entry.contains("players") && entry["players"].is_array()) for (const auto& player : entry["players"]) {
            if (player.is_object()) row.players.push_back({textAt(player, "name"), numberAt(player, "team"), player.value("isBot", false), player.value("won", false)});
        }
        rows.push_back(std::move(row));
    }
    return rows;
}

std::string dateText(const std::string& iso, long zoneSeconds) {
    int year = 0, month = 0, day = 0, hour = 0, minute = 0;
    if (std::sscanf(iso.c_str(), "%d-%d-%dT%d:%d", &year, &month, &day, &hour, &minute) != 5 || month < 1 || month > 12) return iso;
    static const int lengths[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const auto daysOf = [&]() { return lengths[month - 1] + (month == 2 && year % 4 == 0 && (year % 100 != 0 || year % 400 == 0) ? 1 : 0); };
    long minutes = hour * 60 + minute + zoneSeconds / 60;
    // A time zone is less than a day away.
    if (minutes < 0) {
        minutes += 24 * 60;
        if (--day < 1) {
            if (--month < 1) month = 12, --year;
            day = daysOf();
        }
    } else if (minutes >= 24 * 60) {
        minutes -= 24 * 60;
        if (++day > daysOf()) {
            day = 1;
            if (++month > 12) month = 1, ++year;
        }
    }
    char text[48];
    std::snprintf(text, sizeof(text), "%04d-%02d-%02d %02ld:%02ld", year, month, day, minutes / 60, minutes % 60);
    return text;
}

// Where the parts of a JSON text are, without decoding them

static size_t skipSpace(const std::string& text, size_t at) {
    while (at < text.size() && (text[at] == ' ' || text[at] == '\n' || text[at] == '\r' || text[at] == '\t')) ++at;
    return at;
}

/** The place after a value, or npos. */
static size_t skipValue(const std::string& text, size_t at) {
    int depth = 0;
    bool isInside = false;
    for (; at < text.size(); ++at) {
        const char letter = text[at];
        if (isInside) {
            if (letter == '\\') ++at;
            else if (letter == '"') {
                isInside = false;
                if (depth == 0) return at + 1;
            }
        } else if (letter == '"') isInside = true;
        else if (letter == '{' || letter == '[') ++depth;
        else if (letter == '}' || letter == ']') {
            // The end of what a number stands in
            if (depth == 0) return at;
            if (--depth == 0) return at + 1;
        } else if (depth == 0 && letter == ',') return at;
    }
    return std::string::npos;
}

std::shared_ptr<const Recording> Recording::read(std::string text, std::string& outProblem) {
    auto found = std::make_shared<Recording>();
    outProblem = "notAReplay";
    nlohmann::json about = nlohmann::json::object();
    size_t at = skipSpace(text, 0);
    if (at >= text.size() || text[at] != '{') return nullptr;
    at = skipSpace(text, at + 1);
    bool hasUpdates = false;
    while (at < text.size() && text[at] == '"') {
        const size_t end = skipValue(text, at);
        if (end == std::string::npos) return nullptr;
        const std::string key = text.substr(at + 1, end - at - 2);
        at = skipSpace(text, end);
        if (at >= text.size() || text[at] != ':') return nullptr;
        at = skipSpace(text, at + 1);
        const size_t next = skipValue(text, at);
        if (next == std::string::npos) return nullptr;
        if (key == "updates" && text[at] == '[') {
            hasUpdates = true;
            for (size_t begin = skipSpace(text, at + 1); begin < next && text[begin] == '{';) {
                const size_t after = skipValue(text, begin);
                if (after == std::string::npos) return nullptr;
                found->updates_.emplace_back(begin, after - begin);
                begin = skipSpace(text, after);
                if (begin < next && text[begin] == ',') begin = skipSpace(text, begin + 1);
            }
        } else about[key] = nlohmann::json::parse(text.begin() + at, text.begin() + next, nullptr, false);
        at = skipSpace(text, next);
        if (at < text.size() && text[at] == ',') at = skipSpace(text, at + 1);
    }
    if (!hasUpdates) return nullptr;
    if (numberAt(about, "format") != 1) {
        outProblem = "otherVersion";
        return nullptr;
    }
    outProblem = "damaged";
    found->id = textAt(about, "id");
    found->mode = textAt(about, "mode");
    if (about.contains("setup") && about["setup"].is_object()) found->setup = decodeRoomSetup(about["setup"]);
    if (about.contains("cards") && about["cards"].is_array()) for (const auto& card : about["cards"]) if (card.is_string()) found->cards.push_back(card.get<std::string>());
    found->text_ = std::move(text);
    if (found->updates_.empty()) return nullptr;
    // Only an update in which somebody joins has new names.
    for (int i = 0; i < found->count(); ++i) {
        const auto [begin, length] = found->updates_[i];
        const bool hasNews = i == 0 || i + 1 == found->count() || std::string_view(found->text_).substr(begin, length).find("\"join\"") != std::string_view::npos;
        if (!hasNews) continue;
        const GameState state = found->update(i);
        if (state.players.empty()) return nullptr;
        for (const auto& player : state.players) {
            const auto known = std::find_if(found->players.begin(), found->players.end(), [&](const Player& other) { return other.id == player.id; });
            if (known == found->players.end()) found->players.push_back({player.id, player.name});
        }
    }
    outProblem.clear();
    return found;
}

GameState Recording::update(int index) const {
    const auto [begin, length] = updates_.at(index);
    return decodeGameState(nlohmann::json::parse(text_.begin() + begin, text_.begin() + begin + length, nullptr, false));
}

} // namespace gf

#include "mods.hpp"
#include <algorithm>
#include "decode.hpp"

namespace gf {

// The modes of mods that have a screen here, and the original modes they are like.
static const std::vector<ModeInfo> KNOWN_MODES = {{"open-melee", "private", false, false, 0}, {"tournament", "private", false, false, 0}};

static const nlohmann::json& at(const nlohmann::json& object, const std::string& key) {
    static const nlohmann::json nothing;
    if (!object.is_object()) return nothing;
    const auto found = object.find(key);
    return found == object.end() ? nothing : *found;
}

static std::string textAt(const nlohmann::json& object, const std::string& key) {
    const auto& value = at(object, key);
    return value.is_string() ? value.get<std::string>() : "";
}

static int numberAt(const nlohmann::json& object, const std::string& key) {
    const auto& value = at(object, key);
    return value.is_number_integer() ? value.get<int>() : 0;
}

ServerMods ServerMods::read(const std::string& text) {
    ServerMods found;
    // The order of the cards counts, which the usual objects do not keep.
    const auto ordered = nlohmann::ordered_json::parse(text, nullptr, false);
    if (!ordered.is_object()) return found;
    if (const auto cards = ordered.find("cards"); cards != ordered.end() && cards->is_object()) {
        for (const auto& [key, fields] : cards->items()) found.cards.emplace_back(key, nlohmann::json(fields));
    }
    const auto part = [&](const char* name) { return ordered.contains(name) ? nlohmann::json(ordered[name]) : nlohmann::json(); };
    nlohmann::json added = nlohmann::json::object();
    for (const char* kind : {"categories", "curses", "elements", "guardians", "abilities"}) added[kind] = part(kind);
    found.content = AddedContent::read(added);
    const auto modes = part("modes"), mods = part("mods"), setups = part("setups");
    for (const auto& known : KNOWN_MODES) if (textAt(at(modes, known.key), "base") == known.base) found.modes.push_back(known);
    if (mods.is_array()) for (const auto& mod : mods) if (const auto id = textAt(mod, "id"); !id.empty()) found.ids.push_back(id);
    if (setups.is_object()) for (const auto& [mode, setup] : setups.items()) found.setups[mode] = decodeRoomSetup(setup);
    if (auto locales = part("locales"); locales.is_object()) found.locales = std::move(locales);
    return found;
}

const RoomSetup& ServerMods::setupOf(const std::string& mode) const {
    static const RoomSetup original;
    const auto found = setups.find(mode);
    return found == setups.end() ? original : found->second;
}

bool ServerMods::knows(const RoomSetup& setup) const {
    if (!std::all_of(setup.mods.begin(), setup.mods.end(), [this](const std::string& id) { return std::find(ids.begin(), ids.end(), id) != ids.end(); })) return false;
    std::set<std::string> keys;
    for (const auto& [key, fields] : cards) keys.insert(key);
    return std::all_of(setup.hiddenCards.begin(), setup.hiddenCards.end(), [&](const std::string& key) {
        const auto& originals = allCategories();
        return keys.contains(key) || std::find(originals.begin(), originals.end(), key.substr(0, key.find('/'))) != originals.end();
    });
}

std::vector<OpenRoom> OpenRoom::readAll(const nlohmann::json& answer) {
    std::vector<OpenRoom> rooms;
    const auto& list = at(answer, "rooms");
    if (!list.is_array()) return rooms;
    for (const auto& entry : list) {
        OpenRoom room;
        room.id = textAt(entry, "id");
        room.name = textAt(entry, "name");
        if (room.id.empty()) continue;
        room.users = numberAt(entry, "users");
        const std::string state = textAt(entry, "state");
        room.state = state == "battle" ? Battle : state == "closed" ? Closed : Waiting;
        room.gf = numberAt(entry, "gf");
        if (at(entry, "limit").is_number_integer()) room.tiebreakGF = numberAt(entry, "limit");
        const auto& players = at(entry, "players");
        if (players.is_array()) {
            for (const auto& player : players) room.players.push_back({numberAt(player, "team"), at(player, "dead") == true});
        }
        room.places = numberAt(entry, "places");
        rooms.push_back(std::move(room));
    }
    return rooms;
}

std::string firstLetters(const std::string& text, size_t count) {
    size_t end = 0;
    for (; end < text.size(); ++end) {
        const bool isStart = (text[end] & 0xC0) != 0x80;
        if (isStart && count-- == 0) break;
    }
    return text.substr(0, end);
}

std::string OpenRoom::freeName(const std::string& name, const std::vector<OpenRoom>& rooms, size_t maxLength) {
    std::string free = firstLetters(name, maxLength);
    for (int count = 2; std::any_of(rooms.begin(), rooms.end(), [&](const OpenRoom& room) { return room.name == free; }); ++count) {
        const std::string number = " " + std::to_string(count);
        free = firstLetters(name, maxLength - number.size()) + number;
    }
    return free;
}

} // namespace gf

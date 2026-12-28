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

static ModInfo readInfo(const nlohmann::ordered_json& entry) {
    ModInfo info;
    const nlohmann::json plain = entry;
    info.id = textAt(plain, "id");
    info.name = textAt(plain, "name");
    info.description = textAt(plain, "description");
    info.category = textAt(plain, "category");
    info.chosenBy = textAt(plain, "chosenBy");
    info.isDefault = at(plain, "isDefault") == true;
    info.isListed = at(plain, "isListed") == true;
    if (at(plain, "requires").is_array()) for (const auto& id : plain["requires"]) if (id.is_string()) info.needed.push_back(id.get<std::string>());
    // The settings are shown in the order of the file.
    if (const auto settings = entry.find("settings"); settings != entry.end() && settings->is_object()) for (const auto& [key, value] : settings->items()) {
        ModSetting setting;
        setting.key = key;
        const nlohmann::json fields = value;
        setting.initial = at(fields, "default");
        if (at(fields, "min").is_number_integer()) setting.min = numberAt(fields, "min");
        if (at(fields, "max").is_number_integer()) setting.max = numberAt(fields, "max");
        if (at(fields, "options").is_array()) for (const auto& option : fields["options"]) if (option.is_string()) setting.options.push_back(option.get<std::string>());
        if (setting.initial.is_boolean() || setting.initial.is_number_integer() || setting.initial.is_string()) info.settings.push_back(std::move(setting));
    }
    return info;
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
    const auto modes = part("modes"), setups = part("setups");
    for (const auto& known : KNOWN_MODES) if (textAt(at(modes, known.key), "base") == known.base) found.modes.push_back(known);
    if (modes.is_object()) for (const auto& [mode, entry] : modes.items()) found.modOfMode[mode] = textAt(entry, "mod");
    if (ordered.contains("mods") && ordered["mods"].is_array()) for (const auto& entry : ordered["mods"]) if (auto info = readInfo(entry); !info.id.empty()) {
        found.ids.push_back(info.id);
        found.infos.push_back(std::move(info));
    }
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

static bool contains(const std::vector<std::string>& ids, const std::string& id) { return std::find(ids.begin(), ids.end(), id) != ids.end(); }

bool ModSetting::isAllowed(const nlohmann::json& value) const {
    if (!options.empty()) return value.is_string() && contains(options, value.get<std::string>());
    if (initial.is_number_integer()) return value.is_number_integer() && value.get<int>() >= min && value.get<int>() <= max;
    return value.type() == initial.type();
}

const ModSetting* ModInfo::setting(const std::string& key) const {
    for (const auto& entry : settings) if (entry.key == key) return &entry;
    return nullptr;
}

bool RoomChoice::has(const std::string& id) const { return contains(mods, id); }

const ModInfo* ServerMods::find(const std::string& id) const {
    for (const auto& info : infos) if (info.id == id) return &info;
    return nullptr;
}

std::vector<const ModInfo*> ServerMods::listedFor(const std::string& mode) const {
    const auto own = modOfMode.find(mode);
    std::vector<const ModInfo*> listed;
    for (const auto& info : infos) {
        if (info.isListed && (info.chosenBy == "room" || (info.chosenBy == "mode" && own != modOfMode.end() && own->second == info.id && !info.settings.empty()))) listed.push_back(&info);
    }
    return listed;
}

std::vector<std::string> ServerMods::enabledFor(const std::string& mode, const std::vector<std::string>* wanted) const {
    std::set<std::string> enabled;
    if (const auto own = modOfMode.find(mode); own != modOfMode.end()) enabled.insert(own->second);
    for (const auto& info : infos) if (info.chosenBy == "room" && (info.isListed && wanted ? contains(*wanted, info.id) : info.isDefault)) enabled.insert(info.id);
    // Mods load after the ones they need.
    for (auto info = infos.rbegin(); info != infos.rend(); ++info) {
        if (info->chosenBy != "nobody" && !enabled.contains(info->id)) continue;
        enabled.insert(info->id);
        enabled.insert(info->needed.begin(), info->needed.end());
    }
    std::vector<std::string> sorted;
    for (const auto& id : ids) if (enabled.contains(id)) sorted.push_back(id);
    return sorted;
}

nlohmann::json ServerMods::settingValues(const nlohmann::json& changes) const {
    nlohmann::json values = nlohmann::json::object();
    for (const auto& info : infos) {
        auto& own = values[info.id] = nlohmann::json::object();
        for (const auto& setting : info.settings) {
            const auto& value = at(at(changes, info.id), setting.key);
            own[setting.key] = info.isListed && setting.isAllowed(value) ? value : setting.initial;
        }
    }
    return values;
}

nlohmann::json ServerMods::changesOf(const std::string& mode, const RoomChoice& choice) const {
    const auto defaults = enabledFor(mode);
    const auto now = settingValues(choice.settings);
    nlohmann::json changes = {{"mods", nlohmann::json::object()}, {"settings", nlohmann::json::object()}};
    for (const auto& info : infos) {
        if (choice.has(info.id) != contains(defaults, info.id)) changes["mods"][info.id] = choice.has(info.id);
        for (const auto& setting : info.settings) if (now[info.id][setting.key] != setting.initial) changes["settings"][info.id][setting.key] = now[info.id][setting.key];
    }
    return changes;
}

RoomChoice ServerMods::withChanges(const std::string& mode, const nlohmann::json& changes) const {
    const auto defaults = enabledFor(mode);
    RoomChoice choice;
    for (const auto& info : infos) {
        const auto& wanted = at(at(changes, "mods"), info.id);
        if (info.isListed && wanted.is_boolean() ? wanted == true : contains(defaults, info.id)) choice.mods.push_back(info.id);
    }
    choice.settings = settingValues(at(changes, "settings"));
    return choice;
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

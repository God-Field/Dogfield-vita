#pragma once

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include "content.hpp"
#include "json.hpp"
#include "types.hpp"

namespace gf {

/** A room that everybody can join. */
struct OpenRoom {
    std::string id, name;
    int users = 0;
    enum State { Waiting, Battle, Closed } state = Waiting;
    int gf = 0;
    std::optional<int> tiebreakGF;
    struct Seat { int team = 0; bool dead = false; };
    std::vector<Seat> players;
    int places = 0; // how many players fit, or 0 during a battle

    static std::vector<OpenRoom> readAll(const nlohmann::json& answer);
    /** Rooms with the same name are the same room, so a new one gets a number. The server allows `maxLength` letters. */
    static std::string freeName(const std::string& name, const std::vector<OpenRoom>& rooms, size_t maxLength);
};

/** The first letters of a text. */
std::string firstLetters(const std::string& text, size_t count);

/** Something that room owners can choose. The first value decides the kind: a number, a switch, or one of `options`. */
struct ModSetting {
    std::string key;
    nlohmann::json initial;
    int min = 0, max = 99;
    std::vector<std::string> options;
    bool isAllowed(const nlohmann::json& value) const;
};

/** A mod as `/mods.json` tells about it. */
struct ModInfo {
    std::string id, name, description, category;
    std::string chosenBy; // "room", "player", "nobody" or "mode"
    bool isDefault = false, isListed = false;
    std::vector<std::string> needed;
    std::vector<ModSetting> settings;
    const ModSetting* setting(const std::string& key) const;
};

/** The mods that are on, in the order they load, and their settings by mod and key. */
struct RoomChoice {
    std::vector<std::string> mods;
    nlohmann::json settings = nlohmann::json::object();
    bool has(const std::string& id) const;
};

/** What a server tells about its mods. This app only has screens for some modes. */
struct ServerMods {
    std::vector<ModeInfo> modes;                                         // those that this app can show
    std::unordered_map<std::string, std::string> modOfMode;              // whose mode it is
    std::vector<std::string> ids;                                        // of all mods, in the order they load
    std::vector<ModInfo> infos;                                          // the same mods
    std::vector<std::pair<std::string, nlohmann::json>> cards;           // by key, in the order the server counts them
    AddedContent content;
    std::unordered_map<std::string, RoomSetup> setups;                   // of rooms that do not tell their own, by mode
    nlohmann::json locales = nlohmann::json::object();                   // texts by mod and language

    /** Reads `/mods.json`. Anything unexpected counts as no mods. */
    static ServerMods read(const std::string& text);
    const RoomSetup& setupOf(const std::string& mode) const;
    /** Whether all mods and cards of a room are in here, or else the server has new ones. */
    bool knows(const RoomSetup& setup) const;

    const ModInfo* find(const std::string& id) const;
    /** Those that the owner of such a room can choose, and the one that the mode belongs to if it has settings. */
    std::vector<const ModInfo*> listedFor(const std::string& mode) const;
    /** What is on in a room of this mode. Without a choice of its owner it is the default. */
    std::vector<std::string> enabledFor(const std::string& mode, const std::vector<std::string>* wanted = nullptr) const;
    nlohmann::json settingValues(const nlohmann::json& changes) const;
    /** How a choice differs from the defaults, which is what the app keeps, so that defaults that change still count. */
    nlohmann::json changesOf(const std::string& mode, const RoomChoice& choice) const;
    RoomChoice withChanges(const std::string& mode, const nlohmann::json& changes) const;
};

} // namespace gf

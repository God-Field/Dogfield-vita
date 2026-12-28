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

/** What a server tells about its mods. This app only has screens for some modes. */
struct ServerMods {
    std::vector<ModeInfo> modes;                                         // those that this app can show
    std::vector<std::string> ids;                                        // of all mods, in the order they load
    std::vector<std::pair<std::string, nlohmann::json>> cards;           // by key, in the order the server counts them
    AddedContent content;
    std::unordered_map<std::string, RoomSetup> setups;                   // of rooms that do not tell their own, by mode
    nlohmann::json locales = nlohmann::json::object();                   // texts by mod and language

    /** Reads `/mods.json`. Anything unexpected counts as no mods. */
    static ServerMods read(const std::string& text);
    const RoomSetup& setupOf(const std::string& mode) const;
    /** Whether all mods and cards of a room are in here, or else the server has new ones. */
    bool knows(const RoomSetup& setup) const;
};

} // namespace gf

#pragma once

#include <optional>
#include <string>
#include <unordered_map>
#include "json.hpp"
#include "platform/paths.hpp"


namespace gf {

struct SavedAccount {
    std::string uid;
    std::string token;
    std::string refreshToken;
};

struct AppConfig {
    std::string playerName;
    std::string language = "en";
    int volume = 80;
    bool muted = false;
    std::string serverProfile = "official"; // "official" or "dogfield"
    std::string dogfieldUrl; // the address of a server of one's own
    std::string roomPassword;
    std::string browserValidationOverride;
    std::string lastMode;
    std::string lastRoomId;
    std::string lastServer; // that the room is on

    int trainingPlayers = 0; // 0 for as few as the rules allow
    std::optional<int> trainingTiebreak;
    // What the player chose on servers with mods, by the address of the server
    nlohmann::json trainingMods = nlohmann::json::object();
    nlohmann::json menuModes = nlohmann::json::object(); // by mode, whether it is in the menu

    std::string activeServerKey() const {
        return serverProfile == "official" ? "official" : dogfieldUrl;
    }

    bool canReturn() const {
        return !lastMode.empty() && !lastRoomId.empty() && lastServer == activeServerKey();
    }

    bool load(const std::string& path = GODFIELD_DATA "config.json");
    void save(const std::string& path = GODFIELD_DATA "config.json") const;
};

class AccountStore {
public:
    bool load(const std::string& path = GODFIELD_DATA "accounts.json");
    void save(const std::string& path = GODFIELD_DATA "accounts.json") const;

    const SavedAccount* get(const std::string& serverKey) const;
    void set(const std::string& serverKey, const SavedAccount& acc);
    void remove(const std::string& serverKey);

private:
    std::unordered_map<std::string, SavedAccount> accounts_;
};

} // namespace gf

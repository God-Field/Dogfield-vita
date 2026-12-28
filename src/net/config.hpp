#pragma once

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
    float depth3d = 1.0f;
    bool battleMotion = true; // cards fly and hits shake the board, which the original does not have
    std::string serverProfile = "official"; // "official" or "dogfield"
    std::string dogfieldUrl = "http://192.168.1.100:8787";
    std::string roomPassword;
    std::string browserValidationOverride;
    std::string lastMode;
    std::string lastRoomId;
    std::string lastServer; // that the room is on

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

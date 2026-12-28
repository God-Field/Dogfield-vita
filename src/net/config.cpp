#include "config.hpp"
#include <fstream>
#include "json.hpp"
#include "save_file.hpp"

namespace gf {

bool AppConfig::load(const std::string& path) {
    std::ifstream f(path);
    if (!f.is_open()) return false;
    try {
        nlohmann::json j;
        f >> j;
        if (!j.is_object()) return false;
        if (j.contains("playerName") && j["playerName"].is_string()) playerName = j["playerName"];
        if (j.contains("language") && j["language"].is_string()) language = j["language"];
        if (j.contains("volume") && j["volume"].is_number_integer()) volume = j["volume"];
        if (j.contains("muted") && j["muted"].is_boolean()) muted = j["muted"];
        if (j.contains("depth3d") && j["depth3d"].is_number()) depth3d = j["depth3d"];
        if (j.contains("battleMotion") && j["battleMotion"].is_boolean()) battleMotion = j["battleMotion"];
        if (j.contains("serverProfile") && j["serverProfile"].is_string()) serverProfile = j["serverProfile"];
        if (j.contains("dogfieldUrl") && j["dogfieldUrl"].is_string()) dogfieldUrl = j["dogfieldUrl"];
        if (j.contains("roomPassword") && j["roomPassword"].is_string()) roomPassword = j["roomPassword"];
        if (j.contains("browserValidationOverride") && j["browserValidationOverride"].is_string())
            browserValidationOverride = j["browserValidationOverride"];
        if (j.contains("lastMode") && j["lastMode"].is_string()) lastMode = j["lastMode"];
        if (j.contains("lastRoomId") && j["lastRoomId"].is_string()) lastRoomId = j["lastRoomId"];
        if (j.contains("lastServer") && j["lastServer"].is_string()) lastServer = j["lastServer"];
        return true;
    } catch (...) {
        return false;
    }
}

void AppConfig::save(const std::string& path) const {
    nlohmann::json j = {
        {"playerName", playerName},
        {"language", language},
        {"volume", volume},
        {"muted", muted},
        {"depth3d", depth3d},
        {"battleMotion", battleMotion},
        {"serverProfile", serverProfile},
        {"dogfieldUrl", dogfieldUrl},
        {"roomPassword", roomPassword},
        {"browserValidationOverride", browserValidationOverride},
        {"lastMode", lastMode},
        {"lastRoomId", lastRoomId},
        {"lastServer", lastServer}
    };
    saveFile(path, j.dump(2));
}

bool AccountStore::load(const std::string& path) {
    std::ifstream f(path);
    if (!f.is_open()) return false;
    try {
        nlohmann::json j;
        f >> j;
        if (!j.is_object()) return false;
        accounts_.clear();
        for (auto it = j.begin(); it != j.end(); ++it) {
            if (!it.value().is_object()) continue;
            SavedAccount acc;
            if (it.value().contains("uid") && it.value()["uid"].is_string()) acc.uid = it.value()["uid"];
            if (it.value().contains("token") && it.value()["token"].is_string()) acc.token = it.value()["token"];
            if (it.value().contains("refreshToken") && it.value()["refreshToken"].is_string()) acc.refreshToken = it.value()["refreshToken"];
            accounts_[it.key()] = std::move(acc);
        }
        return true;
    } catch (...) {
        return false;
    }
}

void AccountStore::save(const std::string& path) const {
    nlohmann::json j = nlohmann::json::object();
    for (const auto& [k, v] : accounts_) {
        j[k] = {
            {"uid", v.uid},
            {"token", v.token},
            {"refreshToken", v.refreshToken}
        };
    }
    saveFile(path, j.dump(2));
}

const SavedAccount* AccountStore::get(const std::string& serverKey) const {
    auto it = accounts_.find(serverKey);
    return it != accounts_.end() ? &it->second : nullptr;
}

void AccountStore::set(const std::string& serverKey, const SavedAccount& acc) {
    accounts_[serverKey] = acc;
}

void AccountStore::remove(const std::string& serverKey) {
    accounts_.erase(serverKey);
}

} // namespace gf

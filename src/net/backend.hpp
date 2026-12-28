#pragma once

#include <atomic>
#include <functional>
#include <string>
#include "json.hpp"

namespace gf {

class ServerBackend {
public:
    virtual ~ServerBackend() = default;

    virtual bool isSignedIn() const = 0;
    virtual std::string userId() const = 0;

    virtual bool signIn(std::string& outError) = 0;
    virtual bool deleteAccount(std::string& outError) = 0;

    virtual bool callFunction(
        const std::string& action,
        const nlohmann::json& payload,
        nlohmann::json& outResult,
        long& outStatus,
        std::string& outError) = 0;

    virtual bool readDoc(
        const std::string& path,
        nlohmann::json& outDoc,
        long& outStatus,
        std::string& outError) = 0;

    /** What the server tells about its mods, for ServerMods::read. Empty when it has none. */
    virtual bool readMods(std::string& /*outText*/, long& /*outStatus*/, std::string& /*outError*/) { return true; }

    /** A finished battle of the mod Replays, as text. */
    virtual bool readReplay(const std::string& /*id*/, std::string& /*outText*/, std::string& outError) {
        outError = "No replays";
        return false;
    }

    // Blocking watch loop on a worker thread until *stopFlag is true.
    virtual void watchDoc(
        const std::string& path,
        const std::atomic<bool>* stopFlag,
        const std::function<void(const nlohmann::json& doc)>& onSnapshot,
        const std::function<void()>& onReconnected) = 0;
};

} // namespace gf

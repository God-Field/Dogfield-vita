#pragma once

#include <string>
#include "backend.hpp"
#include "config.hpp"

namespace gf {

class DogfieldBackend : public ServerBackend {
public:
    static std::string normalizeUrl(std::string url);
    DogfieldBackend(std::string baseUrl, AccountStore& accounts);

    bool isSignedIn() const override { return !uid_.empty() && !token_.empty(); }
    std::string userId() const override { return uid_; }

    bool signIn(std::string& outError) override;
    bool deleteAccount(std::string& outError) override;

    bool callFunction(
        const std::string& action,
        const nlohmann::json& payload,
        nlohmann::json& outResult,
        long& outStatus,
        std::string& outError) override;

    bool readDoc(
        const std::string& path,
        nlohmann::json& outDoc,
        long& outStatus,
        std::string& outError) override;

    bool readMods(std::string& outText, long& outStatus, std::string& outError) override;
    bool readReplay(const std::string& id, std::string& outText, std::string& outError) override;

    void watchDoc(
        const std::string& path,
        const std::atomic<bool>* stopFlag,
        const std::function<void(const nlohmann::json& doc)>& onSnapshot,
        const std::function<void()>& onReconnected) override;

private:
    std::string baseUrl_;
    AccountStore& accounts_;
    std::string uid_;
    std::string token_;

};

} // namespace gf

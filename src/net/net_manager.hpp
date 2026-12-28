#pragma once

#include <atomic>
#include <deque>
#include <memory>
#include <string>
#include <vector>
#include <condition_variable>
#include <mutex>
#include "backend.hpp"
#include "config.hpp"
#include "game/mods.hpp"
#include "game/recording.hpp"
#include "platform/worker.hpp"

namespace gf {

enum class NetEventType {
    SignInResult,
    DeleteAccountResult,
    FunctionResult,
    DocResult,
    WatchSnapshot,
    WatchReconnected,
    ModList,
    ReplayLoaded
};

struct NetEvent {
    NetEventType type;
    uint32_t tag = 0;
    int watchSlot = -1;
    std::string actionOrPath;
    bool ok = false;
    long status = 0;
    std::string error;
    nlohmann::json data;
    std::shared_ptr<const ServerMods> mods;
    std::shared_ptr<const Recording> recording; // or else `error` is a key of the texts of the mod
#ifdef GODFIELD_LOG
    std::string timing;
#endif
};

class NetManager {
public:
    NetManager(AppConfig& config, AccountStore& accounts);
    ~NetManager();

    void init();
    void shutdown();

    void rebuildBackend();
    bool isSignedIn() const;
    std::string userId() const;

    // Async operations (deliver NetEvent to pollEvent())
    uint32_t signInAsync();
    uint32_t deleteAccountAsync();
    uint32_t callFunctionAsync(const std::string& action, const nlohmann::json& payload, uint32_t tag = 0);
    uint32_t readDocAsync(const std::string& path, uint32_t tag = 0);

    // Managed watch slots: 0 = room/user_count, 1 = chat_all, 2 = chat_team, 3 = the sign-up room of a tournament, 4 = what its other rooms tell this player
    void startWatch(int slot, const std::string& path);
    void stopWatch(int slot);
    void stopAllWatches();
    /** Asks for the mods of the server, beside everything else because the list can be long. It tries until there is an answer. */
    void loadMods();
    /** Fetches a replay in the same way. Another one takes its place. */
    void loadReplay(const std::string& id);
    void stopReplay() { stopWatch(REPLAY); }
    /** Connects again, for example after the console slept: the old connections are dead then. */
    void restartWatches();

    bool pollEvent(NetEvent& outEvent);

private:
    bool hasTasks();
    struct ActionTask {
        enum Kind { SignIn, DeleteAccount, CallFunction, ReadDoc } kind;
        uint32_t tag = 0;
        std::string actionOrPath;
        nlohmann::json payload;
    };

    struct Watch {
        int index = 0;
        std::string path;
        std::atomic<bool> stopFlag{false}, isDone{false};
        std::shared_ptr<ServerBackend> backend;
        Worker thread; // the last, so that it ends before the rest goes
    };

    AppConfig& config_;
    AccountStore& accounts_;
    std::shared_ptr<ServerBackend> backend_; // requests and watches that still run keep the one they started with

    std::mutex queueLock_, backendLock_;
    std::condition_variable hasWork_;
    std::atomic<bool> running_{false};
    std::atomic<uint32_t> nextTag_{1};

    std::deque<ActionTask> taskQueue_;
    std::deque<NetEvent> eventQueue_;
    Worker actionThread_;
    static constexpr int WATCHES = 5, MOD_LIST = WATCHES, REPLAY = WATCHES + 1; // the last slots load one thing each
    std::unique_ptr<Watch> watches_[REPLAY + 1];
    std::vector<std::unique_ptr<Watch>> stoppedWatches_; // their threads end by themselves

    void pushEvent(NetEvent ev);
    void joinStopped(bool isWaiting);
    std::shared_ptr<ServerBackend> currentBackend();
    uint32_t addTask(ActionTask task);
    void runActions();
    void runWatch(Watch& watch);
    void loadModList(Watch& watch);
    void loadRecording(Watch& watch);
    void startThread(int slot, const std::string& path, void (NetManager::*work)(Watch&));
};

} // namespace gf

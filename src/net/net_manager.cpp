#include "net_manager.hpp"
#include "dogfield_backend.hpp"
#include "official_backend.hpp"
#include "http_client.hpp"
#include <algorithm>
#include <chrono>
#include <thread>

namespace gf {

NetManager::NetManager(AppConfig& config, AccountStore& accounts)
    : config_(config), accounts_(accounts)
{}

NetManager::~NetManager() {
    shutdown();
}

void NetManager::init() {
    if (running_.load()) return;
    running_.store(true);
    rebuildBackend();
    actionThread_.start([this] { runActions(); });
}

void NetManager::shutdown() {
    if (!running_.load()) return;
    stopAllWatches();
    stopWatch(MOD_LIST);
    stopReplay();
    joinStopped(true);
    {
        std::lock_guard<std::mutex> lock(queueLock_);
        running_.store(false);
    }
    hasWork_.notify_all();
    actionThread_.join();
}

void NetManager::rebuildBackend() {
    stopAllWatches();
    stopWatch(MOD_LIST); // of the former server
    stopReplay();
    std::lock_guard<std::mutex> lock(backendLock_);
    if (config_.serverProfile == "official") {
        backend_ = std::make_shared<OfficialBackend>(config_, accounts_);
    } else {
        backend_ = std::make_shared<DogfieldBackend>(config_.dogfieldUrl, accounts_);
    }
}

bool NetManager::isSignedIn() const {
    return backend_ && backend_->isSignedIn();
}

std::string NetManager::userId() const {
    return backend_ ? backend_->userId() : "";
}

void NetManager::pushEvent(NetEvent ev) {
    std::lock_guard<std::mutex> lock(queueLock_);
    eventQueue_.push_back(std::move(ev));
}

bool NetManager::hasTasks() {
    std::lock_guard<std::mutex> lock(queueLock_);
    return !taskQueue_.empty();
}

bool NetManager::pollEvent(NetEvent& outEvent) {
    std::lock_guard<std::mutex> lock(queueLock_);
    if (eventQueue_.empty()) return false;
    outEvent = std::move(eventQueue_.front());
    eventQueue_.pop_front();
    return true;
}

uint32_t NetManager::addTask(ActionTask task) {
    const uint32_t tag = task.tag ? task.tag : task.tag = nextTag_++;
    {
        std::lock_guard<std::mutex> lock(queueLock_);
        taskQueue_.push_back(std::move(task));
    }
    hasWork_.notify_one();
    return tag;
}

uint32_t NetManager::signInAsync() {
    return addTask({ActionTask::SignIn, 0, "", nullptr});
}

uint32_t NetManager::deleteAccountAsync() {
    return addTask({ActionTask::DeleteAccount, 0, "", nullptr});
}

uint32_t NetManager::callFunctionAsync(const std::string& action, const nlohmann::json& payload, uint32_t tag) {
    return addTask({ActionTask::CallFunction, tag, action, payload});
}

uint32_t NetManager::readDocAsync(const std::string& path, uint32_t tag) {
    return addTask({ActionTask::ReadDoc, tag, path, nullptr});
}

void NetManager::startWatch(int slot, const std::string& path) {
    if (slot >= 0 && slot < WATCHES) startThread(slot, path, &NetManager::runWatch);
}

void NetManager::loadMods() {
    startThread(MOD_LIST, "mods.json", &NetManager::loadModList);
}

void NetManager::loadReplay(const std::string& id) {
    startThread(REPLAY, id, &NetManager::loadRecording);
}

void NetManager::startThread(int slot, const std::string& path, void (NetManager::*work)(Watch&)) {
    stopWatch(slot);
    if (!backend_) return;
    auto watch = std::make_unique<Watch>();
    watch->index = slot;
    watch->path = path;
    watch->backend = backend_;
    const auto run = [this, work, target = watch.get()] {
        (this->*work)(*target);
        target->isDone.store(true);
    };
    if (!watch->thread.start(run)) {
        // No memory for another stack until the old watches are gone.
        joinStopped(true);
        watch->thread.start(run);
    }
    watches_[slot] = std::move(watch);
}

/** Waiting for the thread here would freeze the screens for up to a second. */
void NetManager::stopWatch(int slot) {
    if (slot < 0 || slot > REPLAY) return;
    joinStopped(false);
    if (!watches_[slot]) return;
    std::unique_lock<std::mutex> lock(queueLock_);
    watches_[slot]->stopFlag.store(true);
    // What it already reported belongs to the place that the player leaves.
    eventQueue_.erase(std::remove_if(eventQueue_.begin(), eventQueue_.end(), [slot](const NetEvent& ev) { return ev.watchSlot == slot; }), eventQueue_.end());
    lock.unlock();
    if (watches_[slot]->thread.isStarted()) stoppedWatches_.push_back(std::move(watches_[slot]));
    watches_[slot].reset();
}

void NetManager::stopAllWatches() {
    for (int i = 0; i < WATCHES; ++i) stopWatch(i);
}

void NetManager::restartWatches() {
    HttpClient::forgetConnections();
    for (int i = 0; i < WATCHES; ++i) if (watches_[i]) startWatch(i, std::string(watches_[i]->path));
}

void NetManager::joinStopped(bool isWaiting) {
    std::erase_if(stoppedWatches_, [isWaiting](const std::unique_ptr<Watch>& watch) {
        if (!isWaiting && !watch->isDone.load()) return false;
        watch->thread.join();
        return true;
    });
}

std::shared_ptr<ServerBackend> NetManager::currentBackend() {
    std::lock_guard<std::mutex> lock(backendLock_);
    return backend_;
}

void NetManager::runActions() {
    while (true) {
        ActionTask task;
        {
            std::unique_lock<std::mutex> lock(queueLock_);
            hasWork_.wait(lock, [this] { return !running_.load() || !taskQueue_.empty(); });
            if (!running_.load()) return;
            task = std::move(taskQueue_.front());
            taskQueue_.pop_front();
        }

        NetEvent ev;
        ev.tag = task.tag;
        [[maybe_unused]] int tries = 1;
        ev.actionOrPath = task.actionOrPath;

        const auto b = currentBackend();
        if (!b) {
            ev.ok = false;
            ev.error = "No backend";
        } else if (task.kind == ActionTask::SignIn) {
            ev.type = NetEventType::SignInResult;
            ev.ok = b->signIn(ev.error);
        } else if (task.kind == ActionTask::DeleteAccount) {
            ev.type = NetEventType::DeleteAccountResult;
            ev.ok = b->deleteAccount(ev.error);
        } else if (task.kind == ActionTask::CallFunction) {
            ev.type = NetEventType::FunctionResult;
            ev.ok = b->callFunction(task.actionOrPath, task.payload, ev.data, ev.status, ev.error);
            // Without a connection the cards never left. Better to try again for a while than to let the player choose them again.
            const auto isUnsent = [&ev] { return !ev.ok && HttpClient::wasUnsent; };
            const auto& action = task.actionOrPath;
            const bool isWaitingPlayer = action == "submit-command" || action == "join-room" || action == "make-entry" || action == "cancel-entry" || action == "start-game" || action == "reset-game" || action == "create-room";
            const auto start = std::chrono::steady_clock::now();
            while (isWaitingPlayer && isUnsent() && std::chrono::steady_clock::now() - start < std::chrono::seconds(15) && running_.load() && !hasTasks()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(500));
                ev.error.clear();
                ++tries;
                ev.ok = b->callFunction(task.actionOrPath, task.payload, ev.data, ev.status, ev.error);
            }
        } else if (task.kind == ActionTask::ReadDoc) {
            ev.type = NetEventType::DocResult;
            ev.ok = b->readDoc(task.actionOrPath, ev.data, ev.status, ev.error);
        }

#ifdef GODFIELD_LOG
        ev.timing = HttpClient::lastTiming + " tries=" + std::to_string(tries);
#endif
        pushEvent(std::move(ev));
    }
}

void NetManager::runWatch(Watch& watch) {
    // Under the lock, so that nothing arrives any more once the watch was told to stop.
    const auto report = [this, &watch](NetEventType type, const nlohmann::json& doc) {
        NetEvent ev;
        ev.type = type;
        ev.watchSlot = watch.index;
        ev.actionOrPath = watch.path;
        ev.ok = true;
        ev.data = doc;
        std::lock_guard<std::mutex> lock(queueLock_);
        if (!watch.stopFlag.load()) eventQueue_.push_back(std::move(ev));
    };
    watch.backend->watchDoc(
        watch.path,
        &watch.stopFlag,
        [&](const nlohmann::json& doc) { report(NetEventType::WatchSnapshot, doc); },
        [&]() { report(NetEventType::WatchReconnected, nullptr); });
}

void NetManager::loadRecording(Watch& watch) {
    NetEvent ev;
    ev.type = NetEventType::ReplayLoaded;
    ev.watchSlot = watch.index;
    ev.actionOrPath = watch.path;
    std::string content;
    if (!watch.backend->readReplay(watch.path, content, ev.error)) {
        ev.error = "loadFailed";
    } else if (!watch.stopFlag.load()) {
        try {
            ev.recording = Recording::read(std::move(content), ev.error);
        } catch (const std::exception&) {
            ev.error = "damaged";
        }
    }
    ev.ok = ev.recording != nullptr;
    std::lock_guard<std::mutex> lock(queueLock_);
    if (!watch.stopFlag.load()) eventQueue_.push_back(std::move(ev));
}

void NetManager::loadModList(Watch& watch) {
    while (!watch.stopFlag.load()) {
        NetEvent ev;
        ev.type = NetEventType::ModList;
        ev.watchSlot = watch.index;
        ev.actionOrPath = watch.path;
        std::string content;
        ev.ok = watch.backend->readMods(content, ev.status, ev.error);
        if (ev.ok) {
            ev.mods = std::make_shared<const ServerMods>(ServerMods::read(content));
#ifdef GODFIELD_LOG
            ev.timing = HttpClient::lastTiming;
#endif
            std::lock_guard<std::mutex> lock(queueLock_);
            if (!watch.stopFlag.load()) eventQueue_.push_back(std::move(ev));
            break;
        }
        for (int i = 0; i < 50 && !watch.stopFlag.load(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}

} // namespace gf

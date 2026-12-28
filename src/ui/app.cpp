#include "ui/app.hpp"
#include <algorithm>
#include <cmath>
#include "game/content.hpp"
#include "game/decode.hpp"
#include "net/dogfield_backend.hpp"
#include "net/http_client.hpp"
#include "net/read_file.hpp"
#include "platform/paths.hpp"
#include "ui/texts.hpp"

// What goes on in the game. The other files of this class draw it.
namespace gf {

/** How long everybody sees the end of a game of a tournament before the next one opens. */
static constexpr float CUP_END_MS = 4000;
/** A private room that nobody touched for this long tells the server that it is still in use. */
static constexpr float KEEP_ALIVE_MS = 200000;
/** How long to wait for opponents where the mode does not say otherwise. */
static constexpr int QUEUE_SECONDS = 10;
static constexpr float ROOM_LIST_MS = 2000;

App::App(Canvas& canvas, AudioManager& audio)
    : c(canvas), audio_(audio), ui_(canvas, in_, audio), kit_(ui_, i18n_), net_(config_, accounts_), view_(kit_) {}

App::~App() { net_.shutdown(); }

void App::init() {
    config_.load();
    accounts_.load();
    audio_.setVolume(config_.volume);
    audio_.setMuted(config_.muted);
    nameDraft_ = config_.playerName;
    loadLanguage(config_.language);
    net_.init();
}

std::string App::ownTextIn(const std::string& key) const { return ownText(config_.language, key); }

void App::loadLanguage(const std::string& key) {
    const auto read = [](const std::string& language) { return nlohmann::json::parse(readFile(GODFIELD_ASSETS "i18n/" + language + ".json"), nullptr, false); };
    const nlohmann::json english = read("en");
    nlohmann::json chosen = key == "en" ? english : read(key);
    if (english.is_discarded()) return setStatus("assets/i18n is missing");
    if (chosen.is_discarded()) chosen = english;
    catalog_.loadFromJson((chosen.contains("items") ? chosen : english)["items"]);
    c.setLanguage(key);
    i18n_.setLanguageKey(key);
    i18n_.loadFromJson(english, chosen);
    catalog_.addCards(mods_->cards);
    applySetup();
}

void App::setStatus(const std::string& text, float ms) {
    status_ = text;
    statusMs_ = ms;
}

void App::askText(const std::string& title, const std::string& initial, int maxLength, std::function<void(const std::string&)> done) {
    if (!keyboard_.open(title, initial, maxLength)) return;
    onText_ = std::move(done);
}

// Each frame

void App::frame(const InputState& input, float dtMs) {
    timeMs_ += dtMs;
    frameMs_ = dtMs;
    in_ = input;
    if (keyboard_.isOpen()) {
        const auto result = keyboard_.update();
        if (result == Keyboard::Result::Done || result == Keyboard::Result::Cancelled) {
            const auto done = std::move(onText_);
            onText_ = nullptr;
            if (result == Keyboard::Result::Done && done) done(keyboard_.text());
        }
        // Its buttons are not for the game.
        in_ = InputState{};
        in_.isCircleConfirm = input.isCircleConfirm;
        in_.touchX = input.touchX, in_.touchY = input.touchY;
    }
    processNetEvents();
    c.pictures().update();
    advance(dtMs);
    drawFrame();
    // A button can open another page, which must not happen while this one is drawn.
    auto actions = std::move(later_);
    later_.clear();
    for (auto& action : actions) action();
}

void App::advance(float dtMs) {
    if (statusMs_ > 0 && (statusMs_ -= dtMs) <= 0) status_.clear();
    if (page_ == Page::Replay) {
        if (!replay_) closeReplay(); // the server got other mods
        else {
            // The player still has a place in the room.
            if (!replayRoomId_.empty() && isPrivate_ && (idleMs_ += dtMs) >= KEEP_ALIVE_MS) sendRoomAction("keep-alive");
            const bool isCovered = isBibleOpen_ || dialog_.has_value();
            try {
                if (!isCovered) replay_->update(dtMs);
                battle_ = replay_->battle();
            } catch (const std::exception&) {
                setStatus(i18n_.text("mod:replays", "damaged"));
                closeReplay();
            }
        }
    } else if (battle_) {
        try {
            battle_->update(dtMs);
        } catch (const std::exception& error) {
            // The server still knows how the battle stands.
            setStatus(error.what());
            battle_.reset();
            reloadRoom();
        }
    }
    if (battle_) while (const auto sound = battle_->popSound()) audio_.play(*sound);
    chat_.update(dtMs);

    if (page_ == Page::Rooms && roomListTag_ == 0 && (roomListMs_ += dtMs) >= ROOM_LIST_MS) {
        roomListMs_ = 0;
        roomListTag_ = net_.callFunctionAsync("open-melee:list", nlohmann::json::object());
    }
    if (page_ != Page::Room) return;
    if (isPrivate_ && (idleMs_ += dtMs) >= KEEP_ALIVE_MS) sendRoomAction("keep-alive");
    if (battle_) {
        // Nobody waits forever: whoever runs out of time loses the place to a bot.
        if (battle_->isOutOfTime()) {
            isBibleOpen_ = false;
            const bool isCup = isCupGame();
            sendRoomAction("leave-room");
            isLeaving_ = true;
            if (isCup) return openCupRoom(cup_.hub);
            rememberRoom(false, "");
            net_.stopAllWatches();
            return enterMenu();
        }
        if (battle_->takeTimeoutReport()) sendRoomAction("kick-user");
    } else if (const auto* mode = modeInfo(roomMode_); mode && mode->isQueue && wasMember_) {
        queueMs_ += dtMs;
        if (queueMs_ >= static_cast<float>(mode->waitSeconds > 0 ? mode->waitSeconds : QUEUE_SECONDS) * 1000) return leaveRoom();
    }
    advanceCup(dtMs);
}

// Answers of the server

void App::processNetEvents() {
    NetEvent ev;
    while (net_.pollEvent(ev)) {
        try {
            handleNetEvent(ev);
        } catch (const std::exception& error) {
            isWaiting_ = false;
            setStatus(error.what()); // an answer that is not as expected
        }
    }
}

void App::handleNetEvent(const NetEvent& ev) {
    const bool isRefused = ev.status >= 400 && ev.status < 500;
    const auto failure = [&] { return isRefused ? own("refused") + (ev.error.empty() ? "" : " (" + ev.error + ")") : own("noAnswer"); };
    if (ev.type == NetEventType::SignInResult) {
        isWaiting_ = isEntering_ = false;
        if (!ev.ok) return setStatus(own("noAccount") + (ev.error.empty() ? "" : ": " + ev.error), 5000);
        net_.loadMods();
        if (!hasSignedIn_) {
            hasSignedIn_ = true;
            net_.callFunctionAsync("update-account", nlohmann::json::object());
        }
        if (page_ != Page::Home) return;
        // Back into a battle that the app was closed in. The room of a mod needs the mods first.
        isRestoring_ = config_.canReturn();
        if (isRestoring_ && modeInfo(config_.lastMode)) openRoom(config_.lastMode, config_.lastRoomId);
        else enterMenu();
    } else if (ev.type == NetEventType::DeleteAccountResult) {
        isWaiting_ = false;
        if (!ev.ok) return setStatus(failure());
        hasSignedIn_ = false;
        rememberRoom(false, "");
        net_.stopAllWatches();
        setStatus(own("accountDeleted"));
        show(Page::Home);
    } else if (ev.type == NetEventType::ModList) {
        setMods(ev.mods, true);
        if (isRestoring_ && page_ == Page::Menu && !dialog_ && modeInfo(config_.lastMode) && config_.canReturn()) openRoom(config_.lastMode, config_.lastRoomId);
        else if (page_ != Page::Room) isRestoring_ = false;
    } else if (ev.type == NetEventType::ReplayLoaded) {
        if (ev.actionOrPath != loadingReplay_) return;
        loadingReplay_.clear();
        if (!ev.recording) return setStatus(i18n_.text("mod:replays", ev.error));
        if (isSavingReplay_) saveReplay(*ev.recording);
        else openReplay(ev.recording);
    } else if (ev.type == NetEventType::DocResult) {
        if (ev.tag != rankingTag_ || rankingTag_ == 0) return;
        rankingTag_ = 0;
        ranking_.clear();
        if (!ev.ok) {
            isRankingOpen_ = false;
            return setStatus(failure());
        }
        if (!ev.data.contains("records") || !ev.data["records"].is_array()) return;
        int rank = 0, index = 0, previous = 0;
        for (const auto& record : ev.data["records"]) {
            if (!record.is_object()) continue;
            const int rating = record.contains("rating") && record["rating"].is_number_integer() ? record["rating"].get<int>() : 0;
            // Equal ratings share a rank.
            if (++index == 1 || rating != previous) rank = index;
            previous = rating;
            ranking_.push_back({rank, record.contains("userName") && record["userName"].is_string() ? record["userName"].get<std::string>() : "", BASE_RATING + rating});
        }
    } else if (ev.type == NetEventType::FunctionResult) {
        const auto takes = [&](uint32_t& tag) { return tag != 0 && ev.tag == tag ? (tag = 0, true) : false; };
        if (takes(createRoomTag_)) {
            isWaiting_ = false;
            if (!ev.ok || !ev.data.contains("roomId") || !ev.data["roomId"].is_string()) return setStatus(failure());
            const std::string id = ev.data["roomId"];
            if (page_ == Page::Menu || page_ == Page::Duel || page_ == Page::Rooms) return openRoom(createdMode_, id);
            // Whoever went somewhere else in the meantime does not want it any more.
            net_.callFunctionAsync("leave-room", {{"mode", createdMode_}, {"roomId", id}});
        } else if (takes(roomListTag_)) {
            roomListMs_ = 0;
            if (page_ != Page::Rooms) return;
            if (ev.ok) {
                areRoomsKnown_ = true;
                openRooms_ = OpenRoom::readAll(ev.data);
            } else if (isRefused) {
                setStatus(own("notHere")); // any more
                net_.loadMods();
                enterMenu();
            } else if (!areRoomsKnown_) setStatus(failure());
        } else if (takes(replaysTag_)) {
            replaysStatus_ = ev.ok ? ListStatus::Ready : ListStatus::Failed;
            if (!ev.ok) return;
            for (auto& row : ReplaySummary::readAll(ev.data)) replays_.push_back(std::move(row));
            hasMoreReplays_ = ev.data.is_object() && ev.data.value("hasMore", false) && !replays_.empty();
        } else if (takes(recordTag_)) {
            const auto number = [&](const char* key) { return ev.data.contains(key) && ev.data[key].is_number_integer() ? ev.data[key].get<int>() : 0; };
            if (ev.ok && ev.data.is_object()) record_ = {BASE_RATING + number("rating"), number("gameCount")};
        } else if (roomTags_.erase(ev.tag)) {
            const std::string& action = ev.actionOrPath;
            if (takes(setModsTag_)) {
                isWaiting_ = false;
                if (ev.ok) {
                    if (modChoice_ && baseOf(roomMode_) == "training") {
                        config_.trainingMods[config_.activeServerKey()] = mods_->changesOf(roomMode_, *modChoice_);
                        config_.save();
                    }
                    modChoice_.reset();
                    if (dialog_ && dialog_->name == "mods") closeDialog();
                } else setStatus(failure()); // the dialog stays open
                return;
            }
            if (ev.ok || page_ != Page::Room || isLeaving_) return;
            if (action == "start-game" || action == "reset-game") isStarting_ = false;
            if (action == "join-room" && isRefused) return leaveLostRoom(isRestoring_ ? "" : failure());
            if (action == "kick-user") return; // is repeated anyway
            if (action != "keep-alive") setStatus(failure());
            // Whatever went wrong, the server's view of the room is the right one.
            if (action != "post-message" && action != "tournament:whisper") reloadRoom();
        }
    } else if (ev.type == NetEventType::WatchSnapshot) {
        const nlohmann::json& doc = ev.data.is_object() ? ev.data : nlohmann::json::object();
        if (ev.watchSlot == 0) {
            if (page_ == Page::Menu) {
                for (const auto& [mode, count] : doc.items()) if (count.is_number_integer()) userCounts_[mode] = count.get<int>();
            } else if (page_ == Page::Room) handleRoomSnapshot(doc);
            else if (page_ == Page::Replay && !replayRoomId_.empty()) {
                // The next battle begins there.
                const RoomState room = decodeLobbyState(doc);
                if (!room.game || !room.game->isOver) closeReplay();
            }
        } else if (page_ != Page::Room) return;
        else if (ev.watchSlot == 1 || ev.watchSlot == 2) handleChatSnapshot(ev.watchSlot, doc);
        else if (ev.watchSlot == 3) setCup(decodeLobbyState(doc).cup);
        else if (ev.watchSlot == 4) handleWhisper(doc);
    }
}

const RoomUser* App::userOf(const std::string& userId) const {
    for (const auto& user : room_.users) if (user.userId == userId) return &user;
    return nullptr;
}

void App::handleRoomSnapshot(const nlohmann::json& doc) {
    const std::string uid = net_.userId();
    if (doc.empty()) {
        if (isCupGame() && !isLeaving_) return openCupRoom(cup_.hub);
        if (wasMember_ || isLeaving_) return exitRoom();
        return leaveLostRoom(isRestoring_ ? "" : own("roomGone"));
    }
    RoomState next = decodeLobbyState(doc);
    const RoomSetup& setup = next.setup ? *next.setup : mods_->setupOf(roomMode_);
    if (areModsKnown_ && !hasAskedForMods_ && !mods_->knows(setup)) {
        // The server started again with others.
        hasAskedForMods_ = true;
        areModsKnown_ = false;
        net_.loadMods();
    }
    enterSetup(setup);
    const bool isMember = std::any_of(next.users.begin(), next.users.end(), [&](const RoomUser& user) { return user.userId == uid; });
    const bool isDropped = std::find(next.droppedUserIds.begin(), next.droppedUserIds.end(), uid) != next.droppedUserIds.end();
    if (!isMember) {
        room_ = std::move(next);
        if (isLeaving_) return exitRoom();
        if (wasMember_ && !isDropped && isCupGame()) return openCupRoom(cup_.hub);
        if ((wasMember_ || isRestoring_) && !isDropped) return exitRoom();
        if (!isJoining_) {
            isJoining_ = true;
            sendRoomAction("join-room", {{"userName", config_.playerName}});
        }
        return;
    }
    const RoomState before = std::exchange(room_, std::move(next));
    isJoining_ = isRestoring_ = false;
    wasMember_ = true;
    const bool isReloading = std::exchange(needsReload_, false);
    // Other news of the room can come before the battle does.
    if (room_.game.has_value() != wasInBattle_) isStarting_ = false;
    if (!room_.cupHub.empty()) { // a game of a tournament
        if (cup_.hub != room_.cupHub) {
            cup_.hub = room_.cupHub;
            net_.startWatch(3, "modes/" + roomMode_ + "/rooms/" + cup_.hub);
        }
    } else if (room_.cup || cup_.hub == roomId_) {
        cup_.hub = roomId_;
        isStarting_ = false;
        setCup(room_.cup);
    }
    if (!room_.game) {
        if (!battle_ && isRoomKnown_ && isPrivate_) playLobbyChange(before, room_);
        isRoomKnown_ = true;
        battle_.reset();
        lastUpdate_ = 0;
        return watchTeamChat(0);
    }
    // Without the mods some cards would be missing. The room comes again after them.
    if (!areModsKnown_ && !mods_->knows(setup)) return;
    isRoomKnown_ = true;
    const GameState& game = *room_.game;
    // What people choose or look up in a lobby would cover the battle.
    if (!battle_ && dialog_ && dialog_->staysUnderBible && dialog_->name != "bracket") closeDialog();
    // A smaller count is another battle, whose lobby this console did not see.
    if (isReloading || game.updateCount < lastUpdate_) battle_.reset();
    if (!battle_) {
        battle_ = std::make_shared<BattleSession>(catalog_, roomRules(), uid, baseOf(roomMode_) == "duel", baseOf(roomMode_) != "training");
        view_.reset();
        lastUpdate_ = 0;
        cup_.overMs = 0;
    }
    if (game.updateCount != lastUpdate_) {
        lastUpdate_ = game.updateCount;
        battle_->receive(game);
    }
    // Between the games of a tournament, its own room is the one to return to.
    if (!isCupGame()) rememberRoom(battle_->self() && !battle_->isOver(), roomId_);
    if (isPrivate_) watchTeamChat(battle_->self() ? battle_->self()->team : 0);
}

void App::playLobbyChange(const RoomState& before, const RoomState& after) {
    const auto teamBefore = [&](const RoomPlayer& entry) {
        for (const auto& other : before.entries) if (other.userId == entry.userId) return other.team;
        return -1;
    };
    int changed = 0;
    bool isAdded = false;
    for (const auto& entry : after.entries) {
        const int team = teamBefore(entry);
        if (team < 0) isAdded = true;
        else if (team != entry.team) ++changed;
    }
    if (after.teamsShuffled || changed >= 2) audio_.play("shuffle-teams");
    else if (after.tiebreakGF != before.tiebreakGF) audio_.play("increase");
    else if (isAdded || changed) audio_.play("make-entry");
    else if (after.entries.size() < before.entries.size()) audio_.play("cancel-entry");
}

// The chat

void App::watchTeamChat(int team) {
    if (team == chatTeam_) return;
    chatTeam_ = team;
    lastChats_[2] = nullptr;
    if (team > 0) return net_.startWatch(2, "modes/" + roomMode_ + "/rooms/" + roomId_ + "/messages/team" + std::to_string(team));
    net_.stopWatch(2);
    // Never carry an unsent team message into the public channel after a battle.
    if (!isContestant()) chat_.toTeam = false;
}

void App::handleChatSnapshot(int slot, const nlohmann::json& doc) {
    // The rooms of a tournament share their messages, where the others also know the name.
    nlohmann::json message = doc;
    message.erase("name");
    nlohmann::json& last = lastChats_[slot];
    // A new connection starts with the message that is already here.
    const bool isNew = !last.is_null() && message != last;
    last = std::move(message);
    if (!isNew) return;
    const auto text = [&](const char* key) { return doc.contains(key) && doc[key].is_string() ? doc[key].get<std::string>() : std::string(); };
    const RoomUser* user = userOf(text("userId"));
    const std::string sender = user ? user->displayName : text("name");
    if (sender.empty() || text("text").empty()) return;
    chat_.receive({text("userId"), sender, text("text"), slot == 2});
}

/** What contestants of a tournament say among themselves, wherever they are, and those who watch. */
void App::handleWhisper(const nlohmann::json& doc) {
    const nlohmann::json message = doc.contains("message") && doc["message"].is_object() ? doc["message"] : nlohmann::json::object();
    const bool isNew = !lastWhisper_.is_null() && message != lastWhisper_;
    lastWhisper_ = message;
    if (isNew && !message.empty()) chat_.receive({message.value("userId", ""), message.value("name", ""), message.value("text", ""), true});
}

void App::sendMessage(const std::string& text) {
    if (text.empty()) return;
    if (chat_.toTeam && chatTeam_ == 0 && cup_.cup) return sendRoomAction("tournament:whisper", {{"data", text}});
    sendRoomAction("post-message", {{"text", text}, {"team", chat_.toTeam && chatTeam_ > 0 ? nlohmann::json(chatTeam_) : nlohmann::json(nullptr)}});
}

// Pages

void App::show(Page page) {
    page_ = page;
    closeDialog();
    isLogOpen_ = isRankingOpen_ = false;
}

void App::toggleBible() {
    click();
    if (dialog_ && !dialog_->staysUnderBible) closeDialog();
    isBibleOpen_ = !isBibleOpen_;
    if (isBibleOpen_) audio_.play("reference");
}

void App::toggleSettings() {
    click();
    const bool wasBible = std::exchange(isBibleOpen_, false);
    // The modes of a custom server can be chosen there, also before the player signs in.
    if (page_ != Page::Settings && !areModsKnown_ && config_.serverProfile != "official") net_.loadMods();
    if (wasBible || page_ != Page::Settings) return show(Page::Settings);
    show(Page::Home);
}

bool App::canGoBack() const { return page_ != Page::Home || dialog_ || isBibleOpen_; }

void App::goBack() {
    if (!canGoBack()) return;
    click();
    if (isBibleOpen_) {
        isBibleOpen_ = false;
        return;
    }
    if (dialog_) return closeDialog();
    if (isLogOpen_ || isRankingOpen_) {
        isLogOpen_ = isRankingOpen_ = false;
        return;
    }
    switch (page_) {
        case Page::Home: return;
        case Page::Menu:
            net_.stopAllWatches();
            isRestoring_ = false;
            return show(Page::Home);
        case Page::Settings: return show(Page::Home);
        case Page::Credits: return show(Page::Settings);
        case Page::Duel: case Page::Rooms: case Page::Replays: return enterMenu();
        case Page::Replay: return closeReplay();
        case Page::Room: break;
    }
    if (battle_ ? isCupGame() : false) return openCupRoom(cup_.hub); // the game goes on
    if (battle_ ? battle_->canAbandon() : isContestant()) {
        return openDialog({"abandon", [this] {
            const Rect box{300, 180, 480, 300};
            c.round(box, 20, color::roseWhisper);
            Kit::Look look{color::red, color::roseWhisper, 60, 20};
            look.frameInset = 4, look.frameWidth = 2;
            if (kit_.button("abandon", {box.x + 20, box.y + 100, 440, 100}, i18n_.game("abandon"), look)) later([this] { closeDialog(); leaveRoom(); });
        }});
    }
    leaveRoom();
}

void App::setServer(const std::string& profile) {
    config_.serverProfile = profile;
    config_.save();
    net_.stopAllWatches();
    net_.rebuildBackend();
    setMods(std::make_shared<const ServerMods>(), false); // those of the former server
    hasSignedIn_ = isWaiting_ = isEntering_ = false;
    userCounts_.clear();
}

void App::enterMenu() {
    net_.stopAllWatches();
    net_.stopReplay();
    cup_ = CupState{};
    loadingReplay_.clear();
    battle_.reset();
    enterSetup(mods_->setupOf("training"));
    show(Page::Menu);
    net_.startWatch(0, "status/user_count");
}

void App::enterDuel() {
    net_.stopAllWatches();
    show(Page::Duel);
    record_.reset();
    ranking_.clear();
    recordTag_ = net_.callFunctionAsync("get-record", {{"mode", createdMode_}});
    rankingTag_ = 0;
}

void App::enterRooms() {
    net_.stopAllWatches();
    show(Page::Rooms);
    areRoomsKnown_ = false;
    openRooms_.clear();
    roomListTag_ = 0;
    roomListMs_ = ROOM_LIST_MS;
}

void App::enterMode(const ModeInfo& mode) {
    if (isWaiting_) return;
    createdMode_ = mode.key;
    if (mode.isQueue) return enterDuel();
    if (mode.key == "open-melee") return enterRooms();
    if (mode.base != "private") return createRoom(mode.key);
    passwordDraft_ = config_.roomPassword;
    openDialog({"password", [this, key = mode.key] {
        drawPasswordForm(i18n_.menu("roomPassword"), i18n_.menu("setRoomPassword"), passwordDraft_, 20, [this, key] {
            config_.roomPassword = passwordDraft_;
            config_.save();
            createRoom(key, {{"password", passwordDraft_}});
        });
    }});
}

void App::createRoom(const std::string& mode, nlohmann::json extra) {
    if (isWaiting_) return;
    isWaiting_ = true;
    createdMode_ = mode;
    extra["mode"] = mode;
    extra["userName"] = config_.playerName;
    // Training starts with the mods of last time.
    const std::string server = config_.activeServerKey();
    if (baseOf(mode) == "training" && config_.trainingMods.contains(server) && !mods_->ids.empty()) {
        const RoomChoice choice = mods_->withChanges(mode, config_.trainingMods[server]);
        extra["mods"] = choice.mods;
        extra["settings"] = choice.settings;
    }
    createRoomTag_ = net_.callFunctionAsync("create-room", extra);
}

void App::openRoom(const std::string& mode, const std::string& roomId, bool isSameCup) {
    net_.stopAllWatches();
    net_.stopReplay();
    loadingReplay_.clear();
    show(Page::Room);
    if (!isSameCup) {
        cup_ = CupState{};
        chat_ = Chat{};
        lastWhisper_ = nullptr;
        for (auto& last : lastChats_) last = nullptr;
    }
    cup_.overMs = 0;
    roomMode_ = createdMode_ = mode;
    roomId_ = roomId;
    isPrivate_ = baseOf(mode) == "private";
    isJoining_ = isLeaving_ = wasMember_ = isRoomKnown_ = isStarting_ = wasInBattle_ = needsReload_ = hasAskedForMods_ = false;
    roomTags_.clear();
    setModsTag_ = 0;
    modChoice_.reset();
    idleMs_ = queueMs_ = 0;
    room_ = RoomState{};
    battle_.reset();
    lastUpdate_ = 0;
    chatTeam_ = 0;
    enterSetup(mods_->setupOf(mode));
    const std::string path = "modes/" + mode + "/rooms/" + roomId;
    net_.startWatch(0, path);
    if (isPrivate_) net_.startWatch(1, path + "/messages/all");
}

void App::leaveRoom() {
    const auto* mode = modeInfo(roomMode_);
    // Whoever is out of a duel or watches it has nothing to tell the server.
    const bool isSilent = mode && mode->isQueue && battle_ && !battle_->canAbandon();
    if (!isSilent && !isLeaving_) sendRoomAction("leave-room");
    isLeaving_ = true;
    rememberRoom(false, "");
    exitRoom();
}

void App::exitRoom() {
    net_.stopAllWatches();
    battle_.reset();
    const std::string mode = roomMode_;
    const bool wasRestoring = std::exchange(isRestoring_, false);
    enterSetup(mods_->setupOf("training"));
    const auto* info = modeInfo(mode);
    createdMode_ = mode;
    if (wasRestoring) rememberRoom(false, "");
    if (!wasRestoring && info && info->isQueue) enterDuel();
    else if (!wasRestoring && mode == "open-melee" && info) enterRooms();
    else enterMenu();
}

void App::leaveLostRoom(const std::string& reason) {
    // The room of a game goes when everybody has left it.
    if (isCupGame()) return openCupRoom(cup_.hub);
    if (!reason.empty()) setStatus(reason);
    rememberRoom(false, "");
    exitRoom();
}

/** An unfinished battle opens again after the app was closed. */
void App::rememberRoom(bool isIn, const std::string& roomId) {
    if (isIn) {
        if (config_.lastRoomId == roomId && config_.lastMode == roomMode_ && config_.canReturn()) return;
        config_.lastMode = roomMode_;
        config_.lastRoomId = roomId;
        config_.lastServer = config_.activeServerKey();
    } else {
        if (config_.lastRoomId.empty()) return;
        config_.lastMode.clear();
        config_.lastRoomId.clear();
    }
    config_.save();
}

/** Asks for the room again, and starts the battle over from there. Until then the old one stays on the screen. */
void App::reloadRoom() {
    needsReload_ = true;
    isJoining_ = false;
    net_.startWatch(0, "modes/" + roomMode_ + "/rooms/" + roomId_);
}

void App::sendRoomAction(const std::string& action, nlohmann::json extra) {
    // The buttons are already there while the server lets the player in.
    if (!wasMember_ && action != "join-room" && action != "leave-room") return;
    if (action == "start-game" || action == "reset-game") {
        if (isStarting_ && timeMs_ - startedMs_ < 8000) return;
        isStarting_ = true;
        startedMs_ = timeMs_;
        wasInBattle_ = battle_ != nullptr;
    }
    idleMs_ = 0;
    extra["mode"] = roomMode_;
    extra["roomId"] = roomId_;
    const uint32_t tag = net_.callFunctionAsync(action, extra);
    roomTags_.insert(tag);
    if (action == "set-mods") setModsTag_ = tag;
}

// Mods

bool App::hasMod(const std::string& id) const { return std::find(mods_->ids.begin(), mods_->ids.end(), id) != mods_->ids.end(); }

void App::setMods(std::shared_ptr<const ServerMods> mods, bool isAnswer) {
    mods_ = std::move(mods);
    areModsKnown_ = isAnswer;
    battle_.reset();
    replay_.reset();
    setAddedContent(mods_->content);
    i18n_.setMods(mods_->locales, mods_->ids);
    catalog_.addCards(mods_->cards);
    c.pictures().setServer(mods_->ids.empty() || config_.serverProfile == "official" ? "" : DogfieldBackend::normalizeUrl(config_.dogfieldUrl));
    modes_ = originalModes();
    modes_.insert(modes_.end(), mods_->modes.begin(), mods_->modes.end());
    const bool isInRoom = page_ == Page::Room;
    setup_ = isInRoom && room_.setup ? *room_.setup : mods_->setupOf(isInRoom ? roomMode_ : "training");
    applySetup();
    if (isInRoom && isAnswer) reloadRoom();
}

void App::enterSetup(const RoomSetup& setup) {
    if (setup == setup_) return;
    setup_ = setup;
    applySetup();
}

void App::applySetup() {
    // They point at cards.
    battle_.reset();
    replay_.reset();
    view_.reset();
    i18n_.setModsOn(setup_.mods);
    catalog_.apply(setup_, i18n_.cardNames());
    bibleCategory_ = bibleItem_ = 0;
    // The pictures of a few cards are here before the first one is dealt.
    std::vector<std::string> pictures;
    for (const auto& card : catalog_.models()) if (card.isAdded && !card.isHidden) pictures.push_back(card.imageKey());
    if (pictures.size() <= 40) for (const auto& key : pictures) c.hasSprite(key);
}

const ModeInfo* App::modeInfo(const std::string& mode) const {
    for (const auto& known : modes_) if (known.key == mode) return &known;
    return nullptr;
}

std::string App::baseOf(const std::string& mode) const {
    const auto* info = modeInfo(mode);
    return info ? info->base : mode;
}

bool App::isInMenuAtFirst(const std::string& mode) const {
    const auto owner = mods_->modOfMode.find(mode);
    const ModInfo* mod = owner == mods_->modOfMode.end() ? nullptr : mods_->find(owner->second);
    return !mod || mod->isDefault;
}

/** The modes of mods that are on by default are there until the player hides them, and others once the player adds them. */
std::vector<ModeInfo> App::menuModes() const {
    std::vector<ModeInfo> shown;
    const nlohmann::json& all = config_.menuModes;
    const std::string server = config_.activeServerKey();
    for (const auto& mode : modes_) {
        bool isShown = isInMenuAtFirst(mode.key);
        if (all.contains(server) && all[server].is_object() && all[server].contains(mode.key) && all[server][mode.key].is_boolean()) isShown = all[server][mode.key];
        if (isShown) shown.push_back(mode);
    }
    return shown;
}

void App::chooseMenuMode(const std::string& mode, bool isShown) {
    nlohmann::json& own = config_.menuModes[config_.activeServerKey()];
    if (!own.is_object()) own = nlohmann::json::object();
    if (isShown == isInMenuAtFirst(mode)) own.erase(mode);
    else own[mode] = isShown;
    config_.save();
}

// Tournaments: people sign up in a private room, whose bracket leads to the rooms of the games.

void App::setCup(std::optional<Cup> cup) {
    if (!cup) cup_.opened.clear(); // the next one begins with new rooms
    const bool isFirst = cup && !cup_.cup;
    cup_.cup = std::move(cup);
    if (cup_.hub.empty()) return;
    rememberRoom(isContestant(), cup_.hub);
    if (isFirst) {
        lastWhisper_ = nullptr;
        net_.startWatch(4, "playerData/tournament/" + net_.userId());
    }
}

/** From the room where people signed up to a game or back. The chat goes on. */
void App::openCupRoom(const std::string& roomId) {
    if (roomId.empty() || roomId == roomId_) return;
    // Whoever leaves the own game before its end would leave the tournament.
    const bool isPlaying = battle_ && battle_->self() && !battle_->isOver();
    if (isCupGame() && !isPlaying && !isLeaving_) sendRoomAction("leave-room");
    openRoom(roomMode_, roomId, true);
    if (roomId != cup_.hub) net_.startWatch(3, "modes/" + roomMode_ + "/rooms/" + cup_.hub);
    if (cup_.cup) net_.startWatch(4, "playerData/tournament/" + net_.userId());
}

/** The own game opens by itself, but only once. For that one and those of others there is the bracket. */
void App::advanceCup(float dtMs) {
    if (page_ != Page::Room || !cup_.cup || isLeaving_) return;
    if (battle_ && battle_->isOver()) cup_.overMs += dtMs;
    const CupMatch* own = cup_.cup->playingOf(net_.userId());
    if (!own || cup_.opened.contains(own->roomId)) return;
    const std::string next = own->roomId;
    if (next != roomId_) {
        if (battle_ && battle_->self() && (!battle_->isOver() || cup_.overMs < CUP_END_MS)) return;
        isBibleOpen_ = false;
        openCupRoom(next);
    }
    cup_.opened.insert(next);
}

bool App::isReadyForCup() const {
    const std::string uid = net_.userId();
    const CupMatch* match = cup_.cup ? cup_.cup->waitingOf(uid) : nullptr;
    if (!match) return true;
    return std::any_of(match->players, match->players + 2, [&](int player) { return player >= 0 && cup_.cup->entrants[player].userId == uid && cup_.cup->isReady(*match, player); });
}

void App::readyForCup() {
    if (isReadyForCup()) return;
    cup_.overMs = CUP_END_MS; // the next game need not wait either
    sendRoomAction("tournament:ready", {{"data", nullptr}});
}

std::string App::roundName(int matches) const { return cupText(matches == 1 ? "final" : matches == 2 ? "semiFinals" : matches == 4 ? "quarterFinals" : "firstRound"); }

} // namespace gf

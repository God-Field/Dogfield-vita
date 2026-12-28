#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "game/battle_director.hpp"
#include "game/catalog.hpp"
#include "game/i18n.hpp"
#include "game/mods.hpp"
#include "game/replay.hpp"
#include "net/config.hpp"
#include "net/net_manager.hpp"
#include "ui/battle_view.hpp"
#include "ui/chat.hpp"
#include "ui/kit.hpp"
#include "ui/ui.hpp"

namespace gf {

enum class Page { Home, Menu, Settings, Credits, Duel, Room, Rooms, Replays, Replay };

/** The page of the web client between its bars is as high as the screen here, and as wide: 1080 pixels there, and a bit more on this screen. */
inline constexpr float STAGE_H = 660, BAR = 30, FRAME_H = STAGE_H + 2 * BAR, STAGE_W = SCREEN_W * FRAME_H / SCREEN_H;
/** What stands in the middle of a page keeps the place that it has on the web, SIDE further to the right. */
inline constexpr float PAGE_W = 1080, SIDE = (STAGE_W - PAGE_W) / 2;

/**
 * The whole game: it knows what goes on, and draws it like the web client on a wide window. Each frame updates and draws in one go.
 * What a button does to the page happens after the frame is drawn, see `later`.
 */
class App {
public:
    App(Canvas& canvas, AudioManager& audio);
    ~App();

    void init();
    void frame(const InputState& input, float dtMs);
    /** After the console slept, when the connections are dead. */
    void reconnect() { net_.restartWatches(); }
    /** Keeps the screen on during a battle. */
    bool isBusy() const { return battle_ != nullptr; }

    // For the tests on the PC
    const Ui& ui() const { return ui_; }
    nlohmann::json describe() const;

private:
    Canvas& c;
    AudioManager& audio_;
    InputState in_; // of this frame, or nothing while the keyboard of the console is open
    Ui ui_;
    AppConfig config_;
    AccountStore accounts_;
    ItemCatalog catalog_;
    I18n i18n_;
    Kit kit_;
    NetManager net_;
    Keyboard keyboard_;
    std::function<void(const std::string&)> onText_;
    std::vector<std::function<void()>> later_;

    Page page_ = Page::Home;
    float timeMs_ = 0, frameMs_ = 0;
    std::string status_;
    float statusMs_ = 0;

    bool isBibleOpen_ = false;
    int bibleCategory_ = 0;

    /** What lies over the page. One at a time. */
    struct Dialog {
        std::string name;
        std::function<void()> draw;
        bool staysUnderBible = false; // or the Bible closes it
    };
    std::optional<Dialog> dialog_;

    // What this server has: the original modes, and those of its mods that this app can show
    std::shared_ptr<const ServerMods> mods_ = std::make_shared<const ServerMods>();
    std::vector<ModeInfo> modes_ = originalModes();
    bool areModsKnown_ = false;    // or else the server has not answered yet
    bool hasAskedForMods_ = false; // again, because this room has some that are not in the list
    RoomSetup setup_;              // of the room, and outside of rooms the one of Training, as in the original

    bool hasSignedIn_ = false, isWaiting_ = false; // for the answer to a button
    bool isEntering_ = false;                      // signing in, to go to the menu
    std::unordered_map<std::string, int> userCounts_;
    uint32_t createRoomTag_ = 0;
    std::string createdMode_;

    // Royal Duel
    struct RankingRow { int rank; std::string name; int score; };
    std::optional<std::pair<int, int>> record_; // rating and games
    std::vector<RankingRow> ranking_;
    uint32_t recordTag_ = 0, rankingTag_ = 0;
    bool isRankingOpen_ = false;

    // The list of open rooms
    std::vector<OpenRoom> openRooms_;
    bool areRoomsKnown_ = false;
    uint32_t roomListTag_ = 0;
    float roomListMs_ = 0;

    // The room
    std::string roomMode_, roomId_;
    RoomState room_;
    bool isRoomKnown_ = false, isPrivate_ = false, isJoining_ = false, isLeaving_ = false, wasMember_ = false, isRestoring_ = false;
    std::unordered_set<uint32_t> roomTags_; // what was asked of the server for this room
    bool isStarting_ = false, wasInBattle_ = false; // which a second press must not ask for again
    float startedMs_ = 0;
    bool needsReload_ = false; // show the battle as the server knows it, whatever happened here
    float idleMs_ = 0, queueMs_ = 0;
    std::shared_ptr<BattleSession> battle_; // on the page Replay it is the one of the replay
    int lastUpdate_ = 0;
    BattleView view_;
    std::optional<RoomChoice> modChoice_; // in the dialog, until it is sent
    uint32_t setModsTag_ = 0;

    // Its chat
    Chat chat_;
    bool isLogOpen_ = false;
    int chatTeam_ = 0;
    nlohmann::json lastChats_[3]; // the last message of each channel, or null before the first answer
    nlohmann::json lastWhisper_;

    /** The tournament, whose games have rooms of their own. It stays while the player goes from one to the other. */
    struct CupState {
        std::string hub; // the room where people signed up
        std::optional<Cup> cup;
        std::unordered_set<std::string> opened; // rooms of own games, which open by themselves only once
        float overMs = 0;                       // since the end of the game on screen
    } cup_;

    // Replays
    std::vector<ReplaySummary> replays_;
    enum class ListStatus { Loading, Ready, Failed } replaysStatus_ = ListStatus::Loading;
    bool hasMoreReplays_ = false, areReplaysMine_ = false;
    uint32_t replaysTag_ = 0;
    std::unique_ptr<Replay> replay_;
    std::string loadingReplay_;
    bool isSavingReplay_ = false; // instead of watching it
    int replaySeat_ = 0;
    std::string replayRoomId_; // where it was opened after a battle, or empty when it is from the list

    // app.cpp: what goes on
    void later(std::function<void()> action) { later_.push_back(std::move(action)); }
    void click() { ui_.play("click"); }
    std::string own(const std::string& key) const { return ownTextIn(key); }
    std::string ownTextIn(const std::string& key) const;
    void loadLanguage(const std::string& key);
    void setStatus(const std::string& text, float ms = 3500);
    void askText(const std::string& title, const std::string& initial, int maxLength, std::function<void(const std::string&)> done);
    void processNetEvents();
    void handleNetEvent(const NetEvent& ev);
    void handleRoomSnapshot(const nlohmann::json& doc);
    void handleChatSnapshot(int slot, const nlohmann::json& doc);
    void handleWhisper(const nlohmann::json& doc);
    void playLobbyChange(const RoomState& before, const RoomState& after);
    void advance(float dtMs);

    void show(Page page);
    void openDialog(Dialog dialog) { dialog_ = std::move(dialog); }
    void closeDialog() { dialog_.reset(); }
    void toggleBible();
    void toggleSettings();
    bool canGoBack() const;
    void goBack();
    void setServer(const std::string& profile);
    void enterMenu();
    void enterDuel();
    void enterRooms();
    void enterMode(const ModeInfo& mode);
    void createRoom(const std::string& mode, nlohmann::json extra = nlohmann::json::object());
    void openRoom(const std::string& mode, const std::string& roomId, bool isSameCup = false);
    void leaveRoom();
    void leaveBattle();
    /** To the page from which the room was opened. */
    void exitRoom();
    void leaveLostRoom(const std::string& reason);
    void rememberRoom(bool isIn, const std::string& roomId);
    void reloadRoom();
    void sendRoomAction(const std::string& action, nlohmann::json extra = nlohmann::json::object());
    void sendMessage(const std::string& text);
    void watchTeamChat(int team);

    void setMods(std::shared_ptr<const ServerMods> mods, bool isAnswer);
    /** Changes the cards and texts to those of a room. A battle that runs has to start over from the server's view then. */
    void enterSetup(const RoomSetup& setup);
    void applySetup();
    bool hasMod(const std::string& id) const;
    std::vector<ModeInfo> menuModes() const;
    void chooseMenuMode(const std::string& mode, bool isShown);
    bool isInMenuAtFirst(const std::string& mode) const;
    const ModeInfo* modeInfo(const std::string& mode) const;
    std::string baseOf(const std::string& mode) const;
    Rules roomRules() const { return Rules::forMode(roomMode_).with(setup_.rules); }
    bool isOwner() const { return !room_.users.empty() && room_.users[0].userId == net_.userId() && !isCupGame(); }
    const RoomUser* userOf(const std::string& userId) const;

    // Tournaments
    bool isCupGame() const { return page_ == Page::Room && !cup_.hub.empty() && roomId_ != cup_.hub; }
    bool isContestant() const { return cup_.cup && cup_.cup->isContestant(net_.userId()); }
    std::string cupText(const std::string& key) const { return i18n_.text("mod:tournament", key); }
    std::string roundName(int matches) const;
    void setCup(std::optional<Cup> cup);
    void openCupRoom(const std::string& roomId);
    void advanceCup(float dtMs);
    void readyForCup();
    bool isReadyForCup() const;

    // Replays
    bool hasReplays() const { return hasMod("replays"); }
    void enterReplays();
    void loadReplays(bool isMore);
    void loadReplay(const std::string& id, int seat, const std::string& roomId, bool isSaving);
    void openReplay(std::shared_ptr<const Recording> recording);
    void saveReplay(const Recording& recording);
    void openReplayFile(const std::string& path);
    void closeReplay();

    // shell.cpp: the bars and what lies over the page
    void drawFrame();
    void drawBackdrop(const std::string& name, float alpha = 1);
    void drawTopBar();
    void drawBottomBar();
    void drawVolume();
    void drawDialog();
    void drawStatus();
    void drawHints();
    void drawKey(uint32_t key, float x, uint32_t ink);
    std::string pageTitle() const;
    /** The button that starts what the page is for, also with START. */
    bool mainAction(const std::string& id, const Rect& box, const std::string& label, bool isEnabled = true, float size = 60);

    // screen_start.cpp
    void drawHome();
    void drawMenu();
    void drawModeCard(const ModeInfo& mode, const Rect& box);
    void drawPasswordForm(const std::string& caption, const std::string& action, std::string& value, int maxLength, const std::function<void()>& submit);
    void drawSettings();
    void drawCredits();
    void drawLanguagePicker();
    void drawDeleteAccount();
    Ui::State settingsAction(const std::string& id, const Rect& box, const std::string& label);
    void submitName();
    void startGame();
    std::string nameDraft_, passwordDraft_, roomNameDraft_;

    // screen_rooms.cpp
    void drawDuel();
    void drawRanking();
    void drawRoom();
    void drawMatching();
    void drawTraining();
    void drawLobby();
    void drawRoomButtons(bool isInLobby, std::optional<int> tiebreak, const std::function<void(std::optional<int>)>& select);
    bool drawTiebreakButton(const Rect& box, std::optional<int> value, bool isEnabled);
    void openTiebreakPicker(std::optional<int> value, std::function<void(std::optional<int>)> select);
    void openCountPicker();
    void openKickDialog(const RoomUser& user);
    void openLockDialog();
    void drawUsers();
    void drawChatBar();
    void drawCrossingMessages();
    void drawChatLog();
    RichLine chatLine(const Chat::Message& message) const;
    void drawChatText(const std::vector<RichLine>& lines, const Rect& box, float size, float lineHeight, const Chat::Message& message);
    void writeMessage();
    void startTraining();
    int trainingPlayers() const;
    std::optional<int> trainingTiebreak() const;
    void drawBattle();
    void drawBattleResult();

    // screen_bible.cpp
    void drawBible();
    std::vector<std::string> bibleCategories() const;
    std::string bibleNote(const std::string& key) const;
    std::string colorElements(std::string text) const;
    std::vector<std::string> bibleRate(const ItemDefinition& item) const;
    /** A text that becomes smaller until it is no taller than its box. */
    void drawBlock(const std::string& markup, const Rect& box, float size, float lineHeight);
    void drawNote(const std::string& markup, const Rect& box, float lineHeight = 28);
    void drawBibleElements();
    void drawBibleCurses();
    void drawBibleCards(const std::string& category);
    void drawBibleGuardians();
    void drawBiblePreview(const ItemDefinition& item);
    void drawBibleTile(const std::string& id, float x, float y, const ItemDefinition& item);
    int bibleItem_ = 0; // the card that is explained, or 0
    std::string bibleGuardian_;

    // screen_mods.cpp
    void openModsDialog();
    void drawModsDialog();
    std::vector<const ModInfo*> roomMods() const { return mods_->listedFor(roomMode_); }
    struct ModLook { uint32_t ground, ink; };
    ModLook modLook(int index) const;
    std::string modText(const ModInfo& mod, const std::string& key, const std::string& fallback) const;
    /**
     * A switch and what it is about, in a box with room for settings below that. `options` draws them from the place that it gets.
     * Returns the height of the box, and whether the switch was pressed.
     */
    std::pair<float, bool> drawChoice(const std::string& id, const Rect& place, const std::string& name, const std::string& about, bool isOn, bool isEnabled, const ModLook& look,
        float optionsHeight, const std::function<void(float)>& options);
    /** One setting of a mod. Returns its new value, or nothing. */
    std::optional<nlohmann::json> drawSetting(const std::string& id, const Rect& row, const std::string& name, const ModInfo& mod, const ModSetting& setting, const nlohmann::json& value,
        bool isFixed, const ModLook& look);
    float settingHeight(const std::string& name) const;
    float drawMenuModes(float y);
    float modsHeight_ = 0; // of the list in the dialog, in the last frame

    // screen_lists.cpp: open rooms and replays
    void drawRooms();
    void drawRoomRow(const OpenRoom& room, const Rect& box);
    void drawReplays();
    float drawReplayRow(const ReplaySummary& replay, float y);
    void drawReplayControls();
    void openReplayFiles();
    void openViewerPicker();
    float replaysHeight_ = 0;

    // screen_cup.cpp: the bracket of a tournament
    /** With `isFixed` it only shows how things stand. */
    void drawCup(const Rect& box, bool isFixed);
    void drawCupMatch(const CupMatch& match, const Rect& box, float row, bool isFixed);
    struct CupNote { std::string title, text, other; };
    /** When the next game starts: the own one, or for whoever has none the first one. */
    std::optional<CupNote> cupNote(bool isOnlyOwn) const;
    void drawCupPanel(const Rect& box, const CupNote& note, float size, float lineHeight);
    void toggleBracket();
};

} // namespace gf

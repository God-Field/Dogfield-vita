#pragma once

#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>
#include "json.hpp"
#include "cup.hpp"

namespace gf {

struct Disease {
    std::string id;
    int damage = 0;
};

struct Rules {
    int startingHp = 40;
    int startingMp = 10;
    int startingCp = 20;
    int maxHp = 99;
    int maxMp = 99;
    int maxCp = 99;
    int initialItems = 9;
    int maxItems = 18;
    int minPlayers = 2;
    int maxPlayers = 9;
    int maxTeams = 4;
    int turnSeconds = 60;
    int animationPercent = 100;
    int maxChatLength = 50;
    int confusionTurns = 3;
    int guardianLeavePercent = 10;
    int guardianActionPercent = 25;
    int diseaseWorsenPercent = 5;
    int devilPercent = 25;
    int tearHealPercent = 50;
    int broomItems = 3;
    int soapMiracles = 2;
    int tricksterItems = 2;
    int mpAttackMultiplier = 2;
    int doubleAttackStrikes = 2;
    int counterMultiplier = 2;
    int dyingAttack = 30;
    int dyingHitRate = 75;
    std::vector<int> tiebreakValues = {1, 50, 75, 100, 150};
    std::vector<Disease> diseases = {
        {"cold", 1}, {"fever", 2}, {"hell", 5}, {"heaven", -5}
    };

    static Rules defaults();
    static Rules forMode(const std::string& modeKey);
    /** With what the mods of a room changed. */
    Rules with(const nlohmann::json& changes) const;
};

// Constants matching src/domain/constants.ts
inline constexpr int ITEM_SLOTS_PER_ROW = 9;
inline constexpr int BASE_RATING = 1500;
inline constexpr int MAX_CHAT_MESSAGES_PER_USER = 5;
inline constexpr int PRIVATE_TURN_TIMEOUT_MS = 60000;
inline constexpr int DUEL_TURN_TIMEOUT_MS = 15000;

struct ItemDefinition {
    int id = 0;
    std::string key;            // `<mod>/<card>`, or `<category>/<imageName>` for the original ones
    bool isAdded = false;       // by a mod
    bool isHidden = false;      // the room does not have it
    std::string name;
    std::string imageName;
    std::string category;       // "trade", "weapons", "armor", "sundries", "miracles", "devils", "guardians", "phenomena"
    std::string group;          // a category of a mod, whose rules are those of `category`
    std::string element;        // "", "fire", "water", "wood", "stone", "light", "darkness"
    int attack = 0;
    bool isPlusAttack = false;
    int hitRate = 0;
    int defense = 0;
    std::string ability;
    std::string effect;         // an ability of a mod; `ability` is then the original one whose rules it follows, if there is one
    bool isPassive = false;     // that ability only works from the hand
    int abilityValue = 0;
    std::string curse;          // "", "cold", "fever", "hell", "heaven", "fog", "flash", "dream", "darkcloud"
    std::string guardian;       // "", "mars", "mercury", "jupiter", "saturn", "uranus", "pluto", "neptune", "venus", "earth", "moon"
    int price = 0;
    int cost = 0;
    int giftRate = 0;
    int appearanceRate = 0;
    int guardianAttackRate = 0;
    bool targeted = false;
    std::vector<std::string> combinesWith;                    // cards to play it with, or to keep it apart from; see listsCard
    std::optional<std::vector<std::string>> defendsAgainst;   // the only attacks it can be played against, whatever their element

    const std::string& shownCategory() const {
        return group.empty() ? category : group;
    }

    /** `items/<category>/<name>`, or a path on the server for pictures elsewhere. */
    std::string imageKey() const;
    /** The Moon Amulet brings the dead back, which is the only thing they can be chosen for. */
    bool isForTheDead() const { return key == "moon-amulet/moon-amulet"; }

    bool isItemTargetingCommand() const;
    bool isDirectTargetCommand(bool isGuardian = false) const;
    std::string getWeaponResponseAction(const std::string& itemCategory, const std::string& filterElement) const;
    bool matchesCommandElement(const std::string& elem) const;
};

struct ItemSlot {
    int id = 0;
    int modelId = 0;
    int fakeModelId = 0;
    bool used = false;

    int shownModelId() const {
        return fakeModelId != 0 ? fakeModelId : modelId;
    }
    bool isDisguised() const {
        return fakeModelId != 0;
    }
};

struct AttackCommand {
    int playerId = 0;
    std::string guardian;
    std::vector<int> itemModelIds;
    int attack = 0;
    int hitRate = 0;
    int mp = 0;
    int cp = 0;
    int targetPlayerId = 0;
    bool reversed = false;
    int buyingItemModelId = 0;
};

struct PlayerStatus {
    int id = 0;
    std::string userId;
    std::string name;
    std::string alias;
    int team = 0;               // 0 = solo, 1..8 = team1..team8
    bool isBot = false;
    int hp = 0;
    int mp = 0;
    int cp = 0;
    std::set<std::string> curses;
    std::string guardian;
    int confusionCount = 0;
    bool dead = false;
    std::vector<ItemSlot> items;
    int rating = 0;
    int ratingGain = 0;
};

struct BattleEvent {
    std::string action;
    int playerId = 0;
    std::optional<AttackCommand> attack;
    int damage = 0;
    int hp = 0;
    int mp = 0;
    int cp = 0;
    std::string curse;
    std::vector<std::string> curses;
    std::string guardian;
    std::vector<std::string> guardians;
    int itemModelId = 0;
    std::optional<ItemSlot> item;
    std::vector<ItemSlot> items;
    std::optional<ItemSlot> overflowItem;
    int index = 0;
    bool bought = false;
    bool natural = false;
    nlohmann::json raw;
};

struct GameState {
    std::vector<PlayerStatus> players;
    int gf = 0;
    std::optional<int> tiebreakGF;
    int attackTurnPlayerId = 0;
    std::optional<AttackCommand> attack;
    bool isOver = false;
    std::vector<BattleEvent> events;
    int updateCount = 0;
};

struct RoomUser {
    std::string userId;
    std::string displayName;
    bool isAway = false;
};

struct RoomPlayer {
    std::string userId;
    int team = 0;
};

/** What the mods of a room come to. */
struct RoomSetup {
    std::vector<std::string> mods;                                    // that are on
    nlohmann::json settings = nlohmann::json::object();               // of those mods, by mod and key
    nlohmann::json rules;                                             // null when the server does not tell
    std::vector<std::pair<std::string, nlohmann::json>> patches;      // what they change on cards, by key
    std::set<std::string> hiddenCards;                                // keys of those that the room does not have
    bool operator==(const RoomSetup&) const = default;
};

struct RoomState {
    std::optional<Cup> cup;   // of the mod Tournament, where people signed up
    std::string cupHub;       // that room, when this one is a game of it
    std::string replayId;     // of the battle that just ended
    std::string password; // or the name of an open room
    std::optional<RoomSetup> setup; // or else the one of its mode
    std::vector<RoomUser> users;
    bool isLocked = false;
    std::vector<RoomPlayer> entries;
    std::optional<int> tiebreakGF;
    std::optional<GameState> game;
    bool teamsShuffled = false;
    std::vector<std::string> droppedUserIds;
};

struct ChatMessage {
    std::string userId;
    std::string messageText;
    std::string sender;
    bool isTeamMessage = false;
};

struct StatValues {
    int hp = 0;
    int mp = 0;
    int cp = 0;
};

// Known enums / lists
inline const std::vector<std::string>& allCategories() {
    static const std::vector<std::string> cats = {
        "trade", "weapons", "armor", "sundries", "miracles", "devils", "guardians", "phenomena"
    };
    return cats;
}

inline const std::vector<std::string>& allElements() {
    static const std::vector<std::string> elems = {
        "fire", "water", "wood", "stone", "light", "darkness"
    };
    return elems;
}

inline const std::vector<std::string>& allCurses() {
    static const std::vector<std::string> curses = {
        "cold", "fever", "hell", "heaven", "fog", "flash", "dream", "darkcloud"
    };
    return curses;
}

inline const std::vector<std::string>& allGuardians() {
    static const std::vector<std::string> guards = {
        "mars", "mercury", "jupiter", "saturn", "uranus", "pluto", "neptune", "venus", "earth", "moon"
    };
    return guards;
}

struct LanguageInfo {
    std::string key;
    std::string name;
};

inline const std::vector<LanguageInfo>& allLanguages() {
    static const std::vector<LanguageInfo> langs = {
        {"en", "English"},
        {"ja", "日本語"},
        {"es", "Español"},
        {"fr", "Français"},
        {"ko", "한국어"},
        {"pt", "Português"},
        {"ru", "Русский"},
        {"tr", "Türkçe"},
        {"zh-hans", "简体中文"},
        {"zh-hant", "繁體中文"},
    };
    return langs;
}

struct ModeInfo {
    std::string key;
    std::string base; // the original mode that it works and looks like
    bool isQueue = false;
    bool rated = true;
    int waitSeconds = 0;
};

/** The modes that every server has. */
inline const std::vector<ModeInfo>& originalModes() {
    static const std::vector<ModeInfo> modes = {
        {"training", "training", false, false, 0},
        {"private", "private", false, false, 0},
        {"duel", "duel", true, true, 10},
    };
    return modes;
}

} // namespace gf

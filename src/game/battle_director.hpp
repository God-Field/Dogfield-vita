#pragma once

#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>
#include "catalog.hpp"
#include "rules_engine.hpp"
#include "types.hpp"

namespace gf {

enum class Side { Left = 0, Right = 1 };
inline Side otherSide(Side s) { return s == Side::Left ? Side::Right : Side::Left; }

enum class CoverState { Off, Appearing, On, Fading };
enum class FogState { Clear, Closing, Closed, Opening };
enum class CardCover { None, Closed, Seen, Opening };
enum class CardGlow { None, Damage, Pulse };
enum class CommandPhase { None, Attack, Defense, Purchase };

struct Fighter {
    int id = 0;
    std::string userId;
    std::string name;
    std::string alias;
    int team = 0;
    bool isBot = false;
    StatValues stats;
    bool dead = false;
    std::vector<std::string> curses;
    std::string guardian;
    int confusionCount = 0;
    std::vector<const ItemDefinition*> usedMiracles;
    FogState fog = FogState::Clear;
    int rating = 0;
    int ratingGain = 0;
    bool hasRating = false;
    bool isJoining = false;

    const std::string& shownName() const { return alias.empty() ? name : alias; }
    bool isHidden() const { return fog != FogState::Clear; }
    bool isEnemyOf(const Fighter& other) const {
        return (team == 0 && id != other.id) || (team != other.team);
    }
    bool hasCurse(const std::string& c) const;
    std::string disease(const Rules& rules) const;
    void addCurse(const std::string& c, const Rules& rules);
    void removeCurse(const std::string& c);
    void addUsedMiracles(const std::vector<ItemSlot>& slots, const ItemCatalog& catalog);
    void removeUsedMiracles(const std::vector<ItemSlot>& slots, const ItemCatalog& catalog);
    void loadFromStatus(const PlayerStatus& ps, const ItemCatalog& catalog, const Rules& rules);
};

struct HandCard {
    int key = 0;
    int id = 0;
    const ItemDefinition* model = nullptr;
    const ItemDefinition* fake = nullptr;
    bool used = false;
    CardCover cover = CardCover::Closed;
    bool isWaking = false;
    bool isChosen = false;
    int chosenOrder = 0;

    const ItemDefinition* shown() const { return fake ? fake : model; }
    void fill(const ItemSlot& slot, const ItemCatalog& catalog);
};

struct BoardCard {
    int key = 0;
    const ItemDefinition* model = nullptr;
    bool disguised = false;
    int damage = 0;
    int hitRate = 0;
    int mpBoost = 0;
    int cpTaken = 0;
    std::string counterCurse;
    CardCover cover = CardCover::None;
    CardGlow glow = CardGlow::None;
    float animT = 0.0f; // 0 -> 1 fly-in animation
    float slide = 0.0f; // from the other side, while an attack turns around: 1 or -1 -> 0
    const ItemDefinition* former = nullptr; // what a dream took it for, which fades away
    float formerMs = 0.0f, coverMs = 0.0f, glowMs = 0.0f; // since the change
};

struct BoardBadge {
    int fighterId = 0;
    CardCover cover = CardCover::None;
};

struct BoardState {
    std::optional<BoardBadge> badges[2];
    std::vector<BoardCard> cards[2];
    std::optional<AttackPanel> attackPanel;
    std::optional<DefensePanel> defensePanel;
    std::optional<Side> panelSide[2]; // which kind on each side
    std::optional<Side> target;
    std::string guardian;
    std::optional<Side> flash;
    std::string banner; // "", "opening", "apocalypse"
    bool isOver = false;
    std::vector<int> winnerIds;
    bool isReversed = false;

    Side attackSide() const { return isReversed ? Side::Right : Side::Left; }
    Side targetSide() const { return otherSide(attackSide()); }
    Side affectedSide() const { return badges[(int)targetSide()].has_value() ? targetSide() : attackSide(); }
    void clear();
    void clearSide(Side s);
};

struct PlayingEffect {
    int key = 0;
    std::string kind; // "outcome", "word", "damage", "stat", "exchange", "purchase", "coins", "item", "removal", "curse", "disease", "disease-worse", "heaven", "curses-removed", "guardian", "confusion", "redraw", "death"
    Side side = Side::Left;
    Side fromSide = Side::Left;
    Side toSide = Side::Right;
    std::string text;
    int amount = 0;
    bool isDark = false;
    bool isBought = false;
    bool isOffering = false;
    bool isAlone = false; // an item without its price, or the other way around
    float delayMs = 0.0f; // before it begins to move
    int team = 0;
    StatValues before;
    StatValues after;
    std::string curse;
    std::string curse2;
    std::vector<std::string> curses;
    std::string guardian;
    std::vector<std::string> names; // of the two in a game of a tournament, whose wins are in amount and amount2
    int amount2 = 0, round = 0;     // 1 is the final
    std::string move; // "arrives", "attacks", "leaves"
    const ItemDefinition* model = nullptr;
    std::vector<const ItemDefinition*> models;
    float elapsedMs = 0.0f;
    float durationMs = 500.0f;
};

struct CommandState {
    CommandPhase phase = CommandPhase::None;
    std::optional<AttackPanel> incoming;
    std::vector<int> chosenIndices; // indices in hand
    int aimPlayerId = 0;
    std::optional<StatValues> exchange;
    std::string alertKey;
};

class BattleSession {
public:
    BattleSession(const ItemCatalog& catalog, const Rules& rules, std::string selfUserId, bool isDuel, bool hasTurnLimit = true);

    /** Only shows the battle, through the eyes of this player or of nobody with 0. Nobody is asked for a command. */
    void watchAs(int fighterId) {
        isWatching_ = true;
        watchedId_ = fighterId;
    }
    /** After an update of a replay: puts right what its events did not tell, like the new cards of a computer. */
    void correct(const GameState& gs);

    void receive(const GameState& gs);
    /** Shows the battle as it stands now, without the moves that led there. */
    void catchUp(const GameState& gs);
    void update(float dtMs);

    // Command interaction
    bool canChooseHandCard(int handIndex) const;
    void toggleHandCard(int handIndex);
    void aimAt(int fighterId);
    void changeExchange(bool isMp, int delta);
    std::optional<nlohmann::json> buildSubmitCommand(std::string& outAlert);
    nlohmann::json buildPurchaseCommand(bool bought);

    // Queries
    const std::vector<Fighter>& fighters() const { return fighters_; }
    const Fighter* self() const;
    Fighter* findFighter(int id);
    const Fighter* findFighter(int id) const;
    std::vector<const Fighter*> aliveFighters() const;
    std::vector<const Fighter*> enemiesOfSelf() const;
    /** Whether the chosen cards can be for this one: everybody alive, or for a card that brings the dead back, them and oneself. */
    bool canAimAt(const Fighter& fighter) const;
    /** Whether the chosen card can bring somebody back, which nobody would guess without seeing the names. */
    bool canReachTheDead() const;
    /** Whom the buttons go through. */
    std::vector<const Fighter*> aimTargets() const;

    const std::vector<HandCard>& hand() const { return hand_; }
    const std::optional<HandCard>& tradeCard() const { return tradeCard_; }
    const BoardState& board() const { return board_; }
    const std::vector<PlayingEffect>& effects() const { return effects_; }
    const CommandState& command() const { return command_; }

    bool hasStarted() const { return hasStarted_; }
    bool isPlaying() const { return isPlaying_; }
    bool isOver() const { return isOver_; }
    bool canAbandon() const;
    int doomCount() const { return doomCount_; }
    std::optional<int> doomLimit() const { return doomLimit_; }
    bool isLastJudgment() const { return doomLimit_.has_value() && doomCount_ >= *doomLimit_; }
    CoverState fogCover() const { return fogCover_; }
    CoverState darknessCover() const { return darknessCover_; }
    bool isDark() const { return isLastJudgment() && fogCover_ != CoverState::On; }

    float turnRemainingMs() const { return turnRemainingMs_; }
    /** Nothing where a turn may last forever, as in Training. */
    float turnTotalMs() const { return turnTotalMs_; }
    /** The last third of a turn. */
    bool isTurnAlarming() const { return turnTotalMs_ > 0.0f && turnRemainingMs_ < turnTotalMs_ / 3.0f; }
    bool isOwnTurn() const { return command_.phase != CommandPhase::None && !isPlaying_; }
    /** How long the parts of a battle take here, where mods can shorten them. 1 is as in the original. */
    float pace() const { return paced(1); }
    const Rules& rules() const { return rules_; }
    /** Whether the player's own turn has run out. */
    bool isOutOfTime() const { return turnKickReady_ && isOwnTurn(); }
    /** True when somebody else has let a turn run out, which the players tell the server, and again until the battle goes on. */
    bool takeTimeoutReport();

    std::optional<std::string> popSound();

private:
    struct Step {
        float waitMs = 0.0f;
        std::function<void()> action;
    };

    const ItemCatalog& catalog_;
    Rules rules_;
    std::string selfUserId_;
    bool isDuel_ = false;
    bool isWatching_ = false; // a replay
    int watchedId_ = 0;
    int nextKey_ = 1;

    std::vector<Fighter> fighters_;
    std::vector<HandCard> hand_;
    std::optional<HandCard> tradeCard_;
    BoardState board_;
    std::vector<PlayingEffect> effects_;
    CommandState command_;

    bool hasStarted_ = false;
    bool isPlaying_ = false;
    bool isOver_ = false;
    int doomCount_ = 0;
    std::optional<int> doomLimit_;
    int updateCount_ = 0;
    CoverState fogCover_ = CoverState::Off;
    CoverState darknessCover_ = CoverState::Off;

    float turnRemainingMs_ = 0.0f;
    float turnTotalMs_ = 60000.0f;
    bool turnTimerActive_ = false;
    bool turnKickReady_ = false;
    std::optional<float> reportMs_; // until this player reports whoever does not answer
    std::set<int> wakingIds_; // who just woke from a dream, and needs more time because the hand is still changing

    std::deque<BattleEvent> events_; // still to be shown
    std::deque<Step> steps_;        // of the event that is being shown
    std::vector<Step> script_;       // added by the current step
    float stepTimerMs_ = 0.0f;
    std::deque<std::string> soundQueue_;

    void pushSound(const std::string& s) { soundQueue_.push_back(s); }
    float paced(float ms) const { return ms * static_cast<float>(rules_.animationPercent) / 100.0f; }

    Fighter makeFighter(const PlayerStatus& player) const;
    void loadHand(const std::vector<ItemSlot>& slots);
    void loadImmediate(const GameState& gs);
    void enqueueSnapshot(const GameState& gs);
    void endBattle();
    void startTurn();
    void startCommand(CommandPhase phase);
    void stopCommand();
    void withdrawCommand();
    void updateCommandPanels();
    void arrangeHand(bool keepOrder = false);
    void settleHand(std::optional<int> commandCardId = std::nullopt);
    int addEffect(PlayingEffect eff);

    // battle_events.cpp
    void act(std::function<void()> action);
    void wait(float ms);
    void flushScript();
    void advanceSteps(float dtMs);
    void playEvent(const BattleEvent& event);
    void playEventOf(int id, const BattleEvent& event);
    void restoreBoard(std::shared_ptr<const BoardState> before);

    Fighter* fighterOn(Side side);
    int idOn(Side side) const;
    std::optional<Side> sideOf(int id) const;
    bool isSelf(int id) const;
    /** Whether this player is asked now, and not only watched. */
    bool isAsked(int id) const { return !isWatching_ && isSelf(id); }
    void dealWatched(int id, const std::vector<ItemSlot>& slots);
    void with(int id, const std::function<void(Fighter&)>& change);
    void beside(int id, const std::function<void(Side)>& run);

    void setBadge(Side side, int id, bool isCovered = false);
    void uncoverBadge(Side side);
    BoardCard& addCard(Side side, const ItemDefinition* model, bool isDisguised = false, bool isCovered = false);
    BoardCard& addCard(Side side, const ItemSlot& slot, bool isCovered = false);
    BoardCard* cardOf(int key);
    std::vector<const ItemDefinition*> modelsOn(Side side) const;
    bool isAttackHidden() const;
    void uncoverCards(Side side);
    void wakeCard(Side side, const ItemSlot& slot, int damage = 0, int hitRate = 0);
    void pulseCard(Side side, int index);
    void pointAt(int id);
    void turnAround();
    void loadAttack(const AttackCommand& command);
    void keepRoomForGuardian(Side side, size_t itemCount);

    static PlayingEffect makeEffect(const std::string& kind, Side side);
    void show(PlayingEffect effect, float ms, const std::string& sound = "");
    void showWord(const std::string& word, Side side);
    void showOutcome(const std::string& outcome);
    void showStat(const std::string& stat, int amount, Side side);
    void showExchange(int team, StatValues before, StatValues after);
    void showItem(const ItemDefinition* model, Side from, Side to, bool isAlone);
    void showCoins(int amount, Side from, Side to, bool hasItem = false);
    void showSale(const ItemDefinition* model, Side from, Side to, bool isItemAlone);
    void showRemoval(std::vector<const ItemDefinition*> models, Side side, bool isOffering);
    void showGuardian(const std::string& move, const std::string& guardian, Side side);
    void setFog(bool isFoggy);

    HandCard* handCard(int id);
    void addToHand(const ItemSlot* slot = nullptr);
    void takeInHand(int fighterId, const ItemSlot& slot);
    void showLoss(Side side, const std::vector<ItemSlot>& slots, bool leavesPlace = false);
    void loseOverflow(Side side, const std::optional<ItemSlot>& slot, bool leavesPlace = false);
    void removeRest(Side side, bool isOffering);
    void useOwnCard(int fighterId, Side side, const ItemSlot& slot);

    void spendAllMp();
    void playAttack(const std::vector<ItemSlot>& slots);
    void playGuardianAttack(const AttackCommand& attack);
    void playDyingAttack(const AttackCommand& attack, const ItemSlot& slot);
    void playTarget(int id);
    void announceTarget(int id);
    void waitForDefense(int id);
    void playDefense(const std::vector<ItemSlot>& slots);
    void playRevive(int id, const ItemSlot& slot);
};

} // namespace gf

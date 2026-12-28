#include "battle_director.hpp"
#include "decode.hpp"
#include <algorithm>
#include <memory>
#include <unordered_set>

// What the events of a battle look like, one after another. This follows the original's director step by step:
// `act` does something, `wait` lets time pass, and whatever a step adds happens right after it.
namespace gf {

static constexpr float FAST = 250, NORMAL = 500, SLOW = 750, LONG = 1000, DISPLAY = 1500, MESSAGE = 2000, DEATH = 2500;

/** Acts whose cards stay hidden while the prophet is behind fog. */
static const std::unordered_set<std::string> QUIET_ACTS = {
    "exchange", "boostHP", "boostMP", "boostCP", "removeMildCurses", "removeAllCurses", "setGuardian"};
/** Attacks that pick their victim themselves, so that fog on the attacker hides nothing. */
static const std::unordered_set<std::string> UNDIRECTED_ACTS = {"attackSomebody", "danger"};

void BattleSession::act(std::function<void()> action) { script_.push_back({0.0f, std::move(action)}); }
void BattleSession::wait(float ms) { script_.push_back({ms, nullptr}); }

void BattleSession::flushScript() {
    steps_.insert(steps_.begin(), std::make_move_iterator(script_.begin()), std::make_move_iterator(script_.end()));
    script_.clear();
}

void BattleSession::advanceSteps(float dtMs) {
    if (!isPlaying_) return;
    stepTimerMs_ -= dtMs;
    while (isPlaying_ && stepTimerMs_ <= 0.0f) {
        if (steps_.empty()) {
            if (events_.empty()) {
                isPlaying_ = false;
                stepTimerMs_ = 0.0f;
                if (!isOver_) startTurn();
                return;
            }
            const BattleEvent event = std::move(events_.front());
            events_.pop_front();
            const auto shown = event.raw.find("shownPlayerId");
            if (event.raw.is_object() && shown != event.raw.end() && shown->is_number_integer()) playEventOf(shown->get<int>(), event);
            else playEvent(event);
            flushScript();
            continue;
        }
        const Step step = std::move(steps_.front());
        steps_.pop_front();
        if (step.action) {
            step.action();
            flushScript();
        }
        stepTimerMs_ += paced(step.waitMs);
    }
}

// Who and where

Fighter* BattleSession::fighterOn(Side side) {
    const auto& badge = board_.badges[static_cast<int>(side)];
    return badge ? findFighter(badge->fighterId) : nullptr;
}

int BattleSession::idOn(Side side) const {
    const auto& badge = board_.badges[static_cast<int>(side)];
    return badge ? badge->fighterId : 0;
}

std::optional<Side> BattleSession::sideOf(int id) const {
    if (id != 0 && idOn(board_.targetSide()) == id) return board_.targetSide();
    if (id != 0 && idOn(board_.attackSide()) == id) return board_.attackSide();
    return std::nullopt;
}

bool BattleSession::isSelf(int id) const {
    const Fighter* own = self();
    return own && own->id == id;
}

/** Shows cards in the hand of a computer when they are used, because no event tells about its gifts. */
void BattleSession::dealWatched(int id, const std::vector<ItemSlot>& slots) {
    const Fighter* fighter = findFighter(id);
    if (!isWatching_ || !isSelf(id) || !fighter || !fighter->isBot) return;
    for (const auto& slot : slots) {
        if (slot.id == 0 || slot.modelId == 0 || handCard(slot.id)) continue;
        auto empty = std::find_if(hand_.begin(), hand_.end(), [](const HandCard& card) { return !card.model; });
        if (empty == hand_.end()) addToHand(&slot);
        else {
            empty->fill(slot, catalog_);
            empty->cover = CardCover::None;
        }
    }
}

void BattleSession::with(int id, const std::function<void(Fighter&)>& change) {
    if (Fighter* fighter = findFighter(id)) change(*fighter);
}

/** Runs an effect on the side of a prophet, who takes the place of the target for a moment when they are not on the board. */
void BattleSession::beside(int id, const std::function<void(Side)>& run) {
    if (const auto side = sideOf(id)) return run(*side);
    const Side side = board_.targetSide();
    auto before = std::make_shared<BoardState>(board_);
    act([this, side, id] { setBadge(side, id); });
    run(side);
    restoreBoard(before);
}

/** An event about somebody, whom mods can name even when they are not on the board. */
void BattleSession::playEventOf(int id, const BattleEvent& event) {
    const Side side = board_.targetSide();
    const int shown = id == idOn(board_.attackSide()) ? 0 : id;
    if (shown == idOn(side)) return playEvent(event);
    auto before = std::make_shared<BoardState>(board_);
    setBadge(side, shown);
    playEvent(event);
    restoreBoard(before);
}

void BattleSession::restoreBoard(std::shared_ptr<const BoardState> before) {
    act([this, before] {
        for (int i : {0, 1}) {
            board_.badges[i] = before->badges[i];
            board_.cards[i] = before->cards[i];
        }
        board_.attackPanel = before->attackPanel;
        board_.defensePanel = before->defensePanel;
    });
}

// The board

void BattleSession::setBadge(Side side, int id, bool isCovered) {
    auto& badge = board_.badges[static_cast<int>(side)];
    if (id == 0) badge.reset();
    else badge = BoardBadge{id, isCovered ? CardCover::Closed : CardCover::None};
}

/** Shows who is behind the fog. */
void BattleSession::uncoverBadge(Side side) {
    auto cover = [this, side](CardCover next) {
        act([this, side, next] { if (auto& badge = board_.badges[static_cast<int>(side)]) badge->cover = next; });
    };
    cover(CardCover::Closed);
    wait(FAST);
    cover(CardCover::Opening);
    wait(FAST);
    cover(CardCover::None);
}

BoardCard& BattleSession::addCard(Side side, const ItemDefinition* model, bool isDisguised, bool isCovered) {
    BoardCard card;
    card.key = nextKey_++;
    card.model = model;
    card.disguised = isDisguised;
    card.cover = isCovered ? CardCover::Closed : CardCover::None;
    auto& cards = board_.cards[static_cast<int>(side)];
    cards.push_back(card);
    return cards.back();
}

BoardCard& BattleSession::addCard(Side side, const ItemSlot& slot, bool isCovered) {
    return addCard(side, catalog_.findById(slot.shownModelId()), slot.isDisguised(), isCovered);
}

BoardCard* BattleSession::cardOf(int key) {
    for (auto& cards : board_.cards) for (auto& card : cards) if (card.key == key) return &card;
    return nullptr;
}

std::vector<const ItemDefinition*> BattleSession::modelsOn(Side side) const {
    std::vector<const ItemDefinition*> models;
    for (const auto& card : board_.cards[static_cast<int>(side)]) if (card.model) models.push_back(card.model);
    return models;
}

bool BattleSession::isAttackHidden() const {
    const auto& cards = board_.cards[static_cast<int>(Side::Left)];
    return !cards.empty() && cards[0].cover != CardCover::None;
}

void BattleSession::uncoverCards(Side side) {
    for (const auto& card : board_.cards[static_cast<int>(side)]) {
        if (card.cover == CardCover::None) continue;
        const int key = card.key;
        act([this, key] {
            if (BoardCard* found = cardOf(key)) {
                found->cover = CardCover::Opening;
                found->coverMs = 0;
            }
        });
        wait(NORMAL);
        act([this, key] { if (BoardCard* found = cardOf(key)) found->cover = CardCover::None; });
    }
}

/** The last card turns out to be another one than its owner dreamed. */
void BattleSession::wakeCard(Side side, const ItemSlot& slot, int damage, int hitRate) {
    wait(NORMAL);
    act([=, this] {
        pushSound("dream");
        auto& cards = board_.cards[static_cast<int>(side)];
        if (cards.empty()) return;
        BoardCard& card = cards.back();
        card.former = card.model;
        card.formerMs = 0;
        card.model = catalog_.findById(slot.modelId);
        card.disguised = false;
        card.damage = damage;
        card.hitRate = hitRate;
        if (card.cover != CardCover::None) card.cover = CardCover::Seen;
    });
    wait(SLOW);
    act([this, side] {
        auto& cards = board_.cards[static_cast<int>(side)];
        if (!cards.empty()) cards.back().former = nullptr;
    });
}

void BattleSession::pulseCard(Side side, int index) {
    auto& cards = board_.cards[static_cast<int>(side)];
    if (index >= 0 && index < static_cast<int>(cards.size())) {
        const int key = cards[index].key;
        act([this, key] {
            if (BoardCard* card = cardOf(key)) {
                card->glow = CardGlow::Pulse;
                card->glowMs = 0;
            }
        });
        wait(LONG);
        act([this, key] { if (BoardCard* card = cardOf(key)) card->glow = CardGlow::None; });
    } else wait(LONG);
}

void BattleSession::pointAt(int id) {
    if (id == idOn(board_.attackSide())) board_.target = board_.attackSide();
    else {
        setBadge(board_.targetSide(), id);
        board_.target = board_.targetSide();
    }
}

/** The attack slides over and continues from the other side. */
void BattleSession::turnAround() {
    act([this] {
        const Side side = board_.attackSide(), opposite = board_.targetSide();
        const int attack = board_.attackPanel ? board_.attackPanel->attack : 0, hitRate = board_.attackPanel ? board_.attackPanel->hitRate : 0;
        board_.badges[static_cast<int>(side)].reset();
        board_.target.reset();
        board_.attackPanel.reset();
        board_.guardian.clear();
        board_.flash.reset();
        // Cards that filter the element stay with the attack; the rest of the defense is gone.
        auto& own = board_.cards[static_cast<int>(side)];
        auto& defense = board_.cards[static_cast<int>(opposite)];
        while (!defense.empty() && !(defense.back().model && defense.back().model->ability == "filterAtkElement")) defense.pop_back();
        std::vector<BoardCard> moved;
        for (auto& card : own) if (card.model) {
            card.slide = side == Side::Left ? -1.0f : 1.0f;
            moved.push_back(card);
        }
        for (const auto& card : defense) if (card.model) moved.push_back(card);
        defense = std::move(moved);
        own.clear();
        wait(SLOW);
        act([this, attack, hitRate] {
            board_.isReversed = !board_.isReversed;
            board_.defensePanel.reset();
            board_.attackPanel = makeAttackPanel(modelsOn(board_.attackSide()), false, attack, hitRate);
        });
    });
}

/** Lays out an attack from a snapshot. */
void BattleSession::loadAttack(const AttackCommand& command) {
    board_.clear();
    board_.isReversed = command.reversed;
    const Side side = board_.attackSide();
    setBadge(side, command.playerId);
    board_.guardian = command.guardian;
    if (!command.guardian.empty()) keepRoomForGuardian(side, command.itemModelIds.size());
    for (int id : command.itemModelIds) {
        const ItemDefinition* model = catalog_.findById(id);
        if (!model) continue;
        BoardCard& card = addCard(side, model);
        card.animT = 1.0f;
        const std::string& ability = model->ability;
        if (ability == "atkBy2xMP" || ability == "attackDyingly" || ability == "counterAtk" || ability == "counter2xAtk") card.damage = command.attack;
        if (ability == "attackDyingly") card.hitRate = command.hitRate;
        if (ability == "counterBoost2xMP") card.mpBoost = command.mp;
        if (ability == "counterTakeCP") card.cpTaken = command.cp;
        if (ability == "counterCurse") card.counterCurse = model->curse;
    }
    board_.attackPanel = makeAttackPanel(modelsOn(side), false, command.attack, command.hitRate);
}

void BattleSession::keepRoomForGuardian(Side side, size_t itemCount) {
    addCard(side, nullptr);
    if (itemCount == 1) addCard(side, nullptr);
}

// Pictures over the board

/** Shows a picture and waits until it is gone. */
void BattleSession::show(PlayingEffect effect, float ms, const std::string& sound) {
    effect.durationMs = paced(ms);
    act([this, effect = std::move(effect), sound]() {
        if (!sound.empty()) pushSound(sound);
        addEffect(effect);
    });
    wait(ms);
}

void BattleSession::showWord(const std::string& word, Side side) {
    PlayingEffect effect = makeEffect("word", side);
    effect.text = word;
    show(effect, FAST + LONG, word);
}

void BattleSession::showOutcome(const std::string& outcome) {
    PlayingEffect effect = makeEffect("outcome", Side::Right);
    effect.text = outcome;
    show(effect, FAST + SLOW, outcome);
}

void BattleSession::showStat(const std::string& stat, int amount, Side side) {
    PlayingEffect effect = makeEffect("stat", side);
    effect.text = stat;
    effect.amount = amount;
    show(effect, LONG, "boost-" + stat);
}

void BattleSession::showExchange(int team, StatValues before, StatValues after) {
    act([=, this] {
        PlayingEffect effect = makeEffect("exchange", Side::Left);
        effect.team = team;
        effect.before = before;
        effect.after = after;
        effect.durationMs = paced(2 * NORMAL + DISPLAY);
        addEffect(effect);
        pushSound("exchange");
    });
    for (int step = 0; step < 2; ++step) {
        wait(NORMAL);
        act([this] { pushSound("exchange"); });
    }
    wait(DISPLAY);
}

void BattleSession::showItem(const ItemDefinition* model, Side from, Side to, bool isAlone) {
    PlayingEffect effect = makeEffect("item", to);
    effect.model = model;
    effect.fromSide = from;
    effect.toSide = to;
    effect.isAlone = isAlone;
    effect.durationMs = paced(SLOW + LONG);
    act([this, effect] { addEffect(effect); });
}

void BattleSession::showCoins(int amount, Side from, Side to, bool hasItem) {
    act([=, this] {
        if (amount <= 0) return;
        PlayingEffect effect = makeEffect("coins", to);
        effect.amount = amount;
        effect.fromSide = from;
        effect.toSide = to;
        effect.isAlone = !hasItem;
        effect.durationMs = paced(SLOW + LONG);
        addEffect(effect);
    });
    wait(SLOW);
    act([this] { pushSound("move-cp"); });
    wait(LONG);
}

/** An item goes one way and its price the other. */
void BattleSession::showSale(const ItemDefinition* model, Side from, Side to, bool isItemAlone) {
    showItem(model, from, to, isItemAlone);
    showCoins(model ? model->price : 0, to, from, !isItemAlone);
}

void BattleSession::showRemoval(std::vector<const ItemDefinition*> models, Side side, bool isOffering) {
    PlayingEffect effect = makeEffect("removal", side);
    effect.models = std::move(models);
    effect.isOffering = isOffering;
    show(effect, 2 * NORMAL, isOffering ? "sacrifice" : "remove-items");
}

void BattleSession::showGuardian(const std::string& move, const std::string& guardian, Side side) {
    PlayingEffect effect = makeEffect("guardian", side);
    effect.guardian = guardian;
    effect.move = move;
    if (move == "arrives") show(effect, MESSAGE + LONG, "set-guardian");
    else if (move == "attacks") show(effect, NORMAL, "attack-by-guardian");
    else show(effect, LONG + NORMAL, "remove-guardian");
}

// Fog

/** The fog around this player closes or lifts, and with it all enemies. */
void BattleSession::setFog(bool isFoggy) {
    act([this, isFoggy] {
        const Fighter* own = self();
        if (!own || (fogCover_ == CoverState::On) == isFoggy || enemiesOfSelf().empty()) return;
        for (auto& fighter : fighters_) {
            if (!fighter.dead && fighter.isEnemyOf(*own)) fighter.fog = isFoggy ? FogState::Closed : FogState::Clear;
        }
        fogCover_ = isFoggy ? CoverState::On : CoverState::Off;
        wait(NORMAL);
    });
}

// The hand

HandCard* BattleSession::handCard(int id) {
    if (id == 0) return tradeCard_ ? &*tradeCard_ : nullptr;
    for (auto& card : hand_) if (card.id == id && card.model) return &card;
    return nullptr;
}

/** Without a card this adds an empty place, where a gift will go. */
void BattleSession::addToHand(const ItemSlot* slot) {
    if (static_cast<int>(hand_.size()) >= rules_.maxItems) {
        const auto empty = std::find_if(hand_.rbegin(), hand_.rend(), [](const HandCard& card) { return !card.model; });
        if (empty != hand_.rend()) hand_.erase(std::next(empty).base());
    }
    HandCard card;
    card.key = nextKey_++;
    if (slot && slot->modelId > 0) {
        card.fill(*slot, catalog_);
        card.cover = CardCover::None;
    }
    hand_.push_back(card);
}

void BattleSession::takeInHand(int fighterId, const ItemSlot& slot) {
    if (!isSelf(fighterId)) return;
    act([this, slot] {
        addToHand(&slot);
        arrangeHand();
    });
    wait(NORMAL);
}

/** Shows cards that leave a hand. */
void BattleSession::showLoss(Side side, const std::vector<ItemSlot>& slots, bool leavesPlace) {
    act([=, this] {
        const bool isOwn = isSelf(idOn(side));
        for (const auto& slot : slots) {
            act([=, this] {
                pushSound("show-removed-item");
                addCard(side, slot);
                if (isOwn) hand_.erase(std::remove_if(hand_.begin(), hand_.end(), [&](const HandCard& card) { return card.model && card.id == slot.id; }), hand_.end());
            });
            if (slot.isDisguised()) wakeCard(side, slot);
            wait(NORMAL);
        }
        if (isOwn) act([this, leavesPlace] {
            if (leavesPlace) addToHand();
            arrangeHand(true);
        });
    });
}

/** A full hand gives up a card for a new one. */
void BattleSession::loseOverflow(Side side, const std::optional<ItemSlot>& slot, bool leavesPlace) {
    if (!slot) return;
    wait(NORMAL);
    act([this, side] { addCard(side, nullptr); });
    showLoss(side, {*slot}, leavesPlace);
    act([this, side] { board_.cards[static_cast<int>(side)].clear(); });
    showRemoval({nullptr, catalog_.findById(slot->modelId)}, side, false);
    act([this, side, slot] { with(idOn(side), [&](Fighter& fighter) { fighter.removeUsedMiracles({*slot}, catalog_); }); });
}

/** All cards but the first fall away, or rise as an offering. */
void BattleSession::removeRest(Side side, bool isOffering) {
    act([=, this] {
        auto models = modelsOn(side);
        auto& cards = board_.cards[static_cast<int>(side)];
        if (cards.size() > 1) cards.resize(1);
        if (!models.empty()) models[0] = nullptr;
        showRemoval(models, side, isOffering);
    });
}

/** A card that works by itself leaves the hand of its owner. */
void BattleSession::useOwnCard(int fighterId, Side side, const ItemSlot& slot) {
    const bool isOwn = isSelf(fighterId);
    if (isOwn) act([this, slot] { if (HandCard* card = handCard(slot.id)) card->isChosen = true; });
    wait(NORMAL);
    if (slot.isDisguised()) wakeCard(side, slot);
    wait(NORMAL);
    if (isOwn) act([this] {
        settleHand();
        arrangeHand();
    });
}

// Attacking

void BattleSession::spendAllMp() {
    act([this] {
        const Side side = board_.attackSide();
        const Fighter* attacker = fighterOn(side);
        const int attack = attacker ? rules_.mpAttackMultiplier * attacker->stats.mp : 0;
        int key = 0;
        for (const auto& card : board_.cards[static_cast<int>(side)]) if (card.model) { key = card.key; break; }
        wait(NORMAL);
        act([this, key] {
            pushSound("atk-by-2x-mp");
            if (BoardCard* card = cardOf(key)) {
                card->glow = CardGlow::Damage;
                card->glowMs = 0;
            }
        });
        wait(FAST);
        act([this, key, attack] { if (BoardCard* card = cardOf(key)) card->damage = attack; });
        wait(FAST);
        act([this, key, side, attack] {
            if (BoardCard* card = cardOf(key)) card->glow = CardGlow::None;
            board_.attackPanel = makeAttackPanel(modelsOn(side), false, attack);
        });
        wait(NORMAL);
        act([this, side] { with(idOn(side), [](Fighter& fighter) { fighter.stats.mp = 0; }); });
    });
}

void BattleSession::playAttack(const std::vector<ItemSlot>& slots) {
    const Side side = board_.attackSide();
    const int id = idOn(side);
    const Fighter* attacker = findFighter(id);
    if (!attacker) return;
    // The server plays for whoever is confused, and in a replay nobody presses the cards.
    const bool isConfusedSelf = isSelf(id) && (attacker->confusionCount > 0 || isWatching_), isChoosing = attacker->confusionCount == 0;
    if (slots.empty()) {
        act([this] {
            pushSound("use-no-items");
            board_.attackPanel = makeAttackPanel({});
        });
        wait(NORMAL);
        if (isConfusedSelf) act([this, isChoosing] { if (!isChoosing || static_cast<int>(hand_.size()) < rules_.maxItems) addToHand(); });
    } else {
        dealWatched(id, slots);
        // A discard starts with the card beside the hand.
        if (isConfusedSelf && isChoosing && slots[0].id == 0) {
            HandCard trade;
            trade.fill(slots[0], catalog_);
            trade.cover = CardCover::None;
            tradeCard_ = trade;
        }
        const ItemDefinition* first = catalog_.findById(slots[0].modelId);
        const bool isHidden = attacker->isHidden() && first && first->category != "miracles" && QUIET_ACTS.count(first->ability);
        for (const auto& slot : slots) {
            act([=, this] {
                pushSound("select-item");
                addCard(side, slot, isHidden);
                board_.attackPanel = makeAttackPanel(modelsOn(side));
                if (!isHidden && isConfusedSelf) if (HandCard* card = handCard(slot.id)) card->isChosen = true;
            });
            if (slot.isDisguised()) {
                wakeCard(side, slot);
                act([this, side] { board_.attackPanel = makeAttackPanel(modelsOn(side)); });
            }
            wait(NORMAL);
        }
        if (isHidden) wait(NORMAL);
        act([=, this] {
            const auto models = modelsOn(side);
            const std::string ability = models.empty() ? "" : models[0]->ability;
            with(id, [&](Fighter& fighter) {
                changeMp(fighter.stats.hp, fighter.stats.mp, -calculateMpCost(models), rules_);
                if (ability == "discard" || ability == "sacrifice") fighter.removeUsedMiracles(slots, catalog_);
                else if (ability != "sell") fighter.addUsedMiracles(slots, catalog_);
            });
            if (ability == "atkBy2xMP") spendAllMp();
            if (isConfusedSelf) act([this, slots] {
                if (!isAttackHidden()) for (const auto& slot : slots) if (HandCard* card = handCard(slot.id)) card->isChosen = true;
                settleHand(slots[0].id);
                tradeCard_.reset();
                arrangeHand();
            });
        });
    }
    act([this, id] { with(id, [](Fighter& fighter) { if (fighter.confusionCount > 0) --fighter.confusionCount; }); });
}

void BattleSession::playGuardianAttack(const AttackCommand& attack) {
    act([this] { board_.clear(); });
    wait(NORMAL);
    act([this, attack] {
        const Side side = board_.attackSide();
        setBadge(side, attack.playerId);
        showGuardian("attacks", attack.guardian, Side::Left);
        act([this, attack, side] {
            if (const Fighter* fighter = findFighter(attack.playerId)) board_.guardian = fighter->guardian;
            keepRoomForGuardian(side, attack.itemModelIds.size());
        });
        for (int modelId : attack.itemModelIds) {
            act([this, side, modelId] {
                pushSound("select-item");
                addCard(side, catalog_.findById(modelId));
                board_.attackPanel = makeAttackPanel(modelsOn(side));
            });
            wait(NORMAL);
        }
        const ItemDefinition* first = attack.itemModelIds.empty() ? nullptr : catalog_.findById(attack.itemModelIds[0]);
        if (first && first->ability == "atkBy2xMP") spendAllMp();
    });
}

void BattleSession::playDyingAttack(const AttackCommand& attack, const ItemSlot& slot) {
    act([this] { board_.clear(); });
    wait(NORMAL);
    act([this, attack, slot] {
        pushSound("attack-dyingly");
        const Side side = board_.attackSide();
        const bool isWrong = slot.isDisguised() && slot.modelId != slot.fakeModelId, isOwn = isSelf(attack.playerId);
        setBadge(side, attack.playerId);
        BoardCard& card = addCard(side, slot);
        if (!isWrong) {
            card.damage = attack.attack;
            card.hitRate = attack.hitRate;
        }
        board_.attackPanel = makeAttackPanel(modelsOn(side), false, card.damage, card.hitRate);
        if (isOwn) if (HandCard* own = handCard(slot.id)) own->isChosen = true;
        wait(DISPLAY);
        if (slot.isDisguised()) {
            wakeCard(side, slot, attack.attack, attack.hitRate);
            act([this, side, attack] { board_.attackPanel = makeAttackPanel(modelsOn(side), false, attack.attack, attack.hitRate); });
        }
        act([this, isOwn] {
            if (isOwn) settleHand();
            if (isOwn || (self() && self()->dead)) arrangeHand();
        });
        wait(NORMAL);
    });
}

void BattleSession::playTarget(int id) {
    pointAt(id);
    const Fighter* attacker = fighterOn(board_.attackSide());
    const Fighter* target = findFighter(id);
    if (!attacker || !target) return;
    const bool isAlone = !fighterOn(board_.targetSide());
    if (!isAlone) uncoverCards(board_.attackSide());
    const auto models = modelsOn(board_.attackSide());
    int enemies = 0;
    for (const auto& fighter : fighters_) if (!fighter.dead && fighter.isEnemyOf(*attacker)) ++enemies;
    const bool isGuess = !attacker->isHidden() && attacker->hasCurse("fog") && board_.guardian.empty() && target->isEnemyOf(*attacker)
        && enemies >= 2 && !models.empty() && models[0]->category != "armor" && !UNDIRECTED_ACTS.count(models[0]->ability)
        && std::none_of(models.begin(), models.end(), [](const ItemDefinition* model) { return model->ability == "attackEveryEnemy"; });
    if (isGuess) {
        act([this] { pushSound("fog"); });
        uncoverBadge(board_.affectedSide());
    } else announceTarget(id);
    if (isAlone) wait(NORMAL);
    else waitForDefense(id);
}

/** A target who is asked to defend hears the sound of their own turn instead. */
void BattleSession::announceTarget(int id) {
    act([this, id] {
        const Fighter* fighter = findFighter(id);
        if (!fighterOn(board_.targetSide()) || !fighter || fighter->dead || !isAsked(id)) pushSound("target-player");
    });
}

/** Leaves a moment to see the attack when nobody has to decide. */
void BattleSession::waitForDefense(int id) {
    act([this, id] {
        const Fighter* fighter = findFighter(id);
        if (!fighter || (!fighter->dead && !fighter->isBot && !isWatching_)) return;
        if (fighter->hasCurse("flash") && !fighter->isHidden()) board_.flash = board_.affectedSide();
        wait(NORMAL);
    });
}

// Defending

void BattleSession::playDefense(const std::vector<ItemSlot>& slots) {
    const Side side = board_.affectedSide();
    const int id = idOn(side);
    auto answer = [this, side] {
        if (!board_.attackPanel) return;
        std::vector<const ItemDefinition*> models;
        for (const auto* model : modelsOn(side)) if (model->ability != "filterAtkElement") models.push_back(model);
        board_.defensePanel = makeDefensePanel(models, *board_.attackPanel);
    };
    if (slots.empty()) {
        act([this, answer] {
            pushSound("use-no-items");
            answer();
        });
        return wait(NORMAL);
    }
    const bool isWatched = isWatching_ && isSelf(id);
    dealWatched(id, slots);
    for (const auto& slot : slots) {
        act([=, this] {
            pushSound("select-item");
            addCard(side, slot);
            if (isWatched) if (HandCard* card = handCard(slot.id)) card->isChosen = true;
            const ItemDefinition* model = catalog_.findById(slot.shownModelId());
            if (model && model->ability == "filterAtkElement") {
                if (slot.isDisguised()) wakeCard(side, slot);
                act([this] { if (board_.attackPanel) board_.attackPanel->isFiltered = true; });
            } else {
                answer();
                if (slot.isDisguised()) {
                    wakeCard(side, slot);
                    act(answer);
                }
            }
            wait(NORMAL);
        });
    }
    act([=, this] {
        std::vector<const ItemDefinition*> models;
        for (const auto* model : modelsOn(side)) if (model->ability != "filterAtkElement") models.push_back(model);
        with(id, [&](Fighter& fighter) {
            changeMp(fighter.stats.hp, fighter.stats.mp, -calculateMpCost(models), rules_);
            fighter.addUsedMiracles(slots, catalog_);
        });
        if (isWatched) {
            settleHand();
            arrangeHand();
        }
    });
}

void BattleSession::playRevive(int id, const ItemSlot& slot) {
    beside(id, [this, id, slot](Side side) {
        act([this, side] {
            if (side == board_.attackSide()) board_.guardian.clear();
            else board_.flash.reset();
            board_.clearSide(side);
        });
        wait(NORMAL);
        act([this, side, slot] {
            pushSound("revive");
            addCard(side, slot);
        });
        useOwnCard(id, side, slot);
    });
}

// Everything else

void BattleSession::playEvent(const BattleEvent& event) {
    const std::string& action = event.action;
    const Side side = board_.affectedSide(), attackSide = board_.attackSide();
    const int affected = idOn(side), attacker = idOn(attackSide), id = event.playerId == 0 ? affected : event.playerId;
    const bool isAlone = !fighterOn(board_.targetSide()), isHidden = isAttackHidden();
    const ItemSlot slot = event.item.value_or(ItemSlot{});
    const ItemDefinition* model = event.item ? catalog_.findById(slot.shownModelId()) : nullptr;
    auto changeCpOf = [this](int who, int amount) {
        with(who, [&](Fighter& fighter) { changeCp(fighter.stats.hp, fighter.stats.mp, fighter.stats.cp, amount, rules_); });
    };
    auto curseEffect = [&](const char* kind, const std::string& curse, Side where) {
        PlayingEffect effect = makeEffect(kind, where);
        effect.curse = curse;
        return effect;
    };

    if (action == "startGame") {
        wait(NORMAL);
        act([this, raw = event.raw] {
            pushSound("start-game");
            doomCount_ = 0;
            board_.banner = "opening";
            // Sent only when a mod changes the usual start.
            if (raw.contains("players") && raw["players"].is_array()) for (const auto& data : raw["players"]) {
                const PlayerStatus player = decodePlayerStatus(data);
                with(player.id, [&](Fighter& fighter) { fighter.loadFromStatus(player, catalog_, rules_); });
            }
            const bool hasCount = raw.contains("itemCount") && raw["itemCount"].is_number_integer();
            const int count = hasCount ? raw["itemCount"].get<int>() : rules_.initialItems;
            hand_.clear();
            if (self()) for (int i = 0; i < count; ++i) addToHand();
            hasStarted_ = true;
        });
        wait(DISPLAY);
    } else if (action == "gift") {
        if (!isSelf(id) || !event.item) return;
        auto isEmpty = [](const HandCard& card) { return !card.model; };
        if (std::none_of(hand_.begin(), hand_.end(), isEmpty)) addToHand();
        const auto empty = std::find_if(hand_.begin(), hand_.end(), isEmpty);
        empty->fill(slot, catalog_);
        empty->cover = CardCover::Opening;
        pushSound("gift");
        wait(FAST);
        act([this, model] {
            bool hasEmpty = false;
            for (auto& card : hand_) {
                if (card.cover == CardCover::Opening) card.cover = CardCover::None;
                hasEmpty = hasEmpty || !card.model;
            }
            if (!hasEmpty && !(model && model->category == "devils")) arrangeHand();
        });
    } else if (action == "useDevilItem") {
        act([this] { board_.clear(); });
        wait(NORMAL);
        std::string sound;
        float duration = 0;
        if (model && model->ability == "dealDamage") {
            const int stage = model->abilityValue == 10 ? 1 : model->abilityValue == 20 ? 2 : 3;
            sound = "devil-to-deal-damage-" + std::to_string(stage);
            duration = 500.0f + 250 * stage;
        } else if (model && (model->ability == "removeSomething" || model->ability == "boostSomething")) {
            sound = model->ability == "removeSomething" ? "devil-to-remove-something" : "devil-to-boost-something";
            duration = DISPLAY;
        }
        act([=, this] {
            if (!sound.empty()) pushSound(sound);
            setBadge(Side::Right, id);
            addCard(Side::Right, model);
            if (isSelf(id)) if (HandCard* card = handCard(slot.id)) card->isChosen = true;
        });
        wait(duration);
        if (isSelf(id)) act([this, slot] { settleHand(slot.id); });
    } else if (action == "advanceGF") {
        act([this] { board_.clear(); });
        wait(NORMAL);
        act([this, id = event.playerId] {
            ++doomCount_;
            if (doomLimit_ == 1 && doomCount_ == 1) darknessCover_ = CoverState::On;
            else if (doomLimit_ && doomCount_ == *doomLimit_) {
                pushSound("tiebreak");
                board_.banner = "apocalypse";
                darknessCover_ = CoverState::On;
                wait(MESSAGE + NORMAL);
                act([this] { board_.clear(); });
                wait(NORMAL);
            }
            act([this, id] {
                setBadge(board_.attackSide(), id);
                const Fighter* fighter = findFighter(id);
                if (!fighter) return;
                if (fighter->confusionCount > 0) return show(makeEffect("confusion", Side::Left), 4 * FAST, "confusion");
                if (!isAsked(id)) pushSound("turn-player");
                if (fighter->isBot) wait(NORMAL);
            });
        });
    } else if (action == "attackByGuardian") {
        if (event.attack) playGuardianAttack(*event.attack);
    } else if (action == "useAttackItems") {
        playAttack(event.items);
    } else if (action == "pray") {
        showWord("pray", Side::Left);
        loseOverflow(Side::Left, event.overflowItem, true);
    } else if (action == "discard" || action == "sacrifice") {
        wait(NORMAL);
        removeRest(attackSide, action == "sacrifice");
    } else if (action == "phenomenon") {
        wait(MESSAGE);
        act([this, attackSide, modelId = event.itemModelId] {
            pushSound("phenomenon");
            auto& cards = board_.cards[static_cast<int>(attackSide)];
            if (!board_.guardian.empty() && !cards.empty()) cards.erase(cards.begin());
            addCard(attackSide, catalog_.findById(modelId));
            board_.attackPanel = makeAttackPanel(modelsOn(attackSide));
        });
        wait(MESSAGE);
    } else if (action == "useDefenseItems") {
        playDefense(event.items);
    } else if (action == "nextAttack") {
        if (event.attack) loadAttack(*event.attack);
        wait(NORMAL);
    } else if (action == "setTargetPlayer") {
        playTarget(id);
    } else if (action == "hit") {
        pointAt(id);
        const Fighter *fighter = findFighter(id), *own = self();
        if (!fighter) return;
        const bool isBlind = own && !own->dead && own->hasCurse("fog") && fighter->isEnemyOf(*own);
        showOutcome(fighter->hasCurse("darkcloud") && !isBlind ? "darkcloud" : "hit");
        waitForDefense(id);
    } else if (action == "miss") {
        pointAt(id);
        showOutcome("miss");
    } else if (action == "danger") {
        wait(MESSAGE);
    } else if (action == "attractDanger") {
        pushSound("attract-danger");
        pointAt(id);
        const Side where = board_.affectedSide();
        auto& cards = board_.cards[static_cast<int>(where)];
        if (!board_.guardian.empty() && !cards.empty()) cards.erase(cards.begin());
        addCard(where, slot);
        useOwnCard(id, where, slot);
    } else if (action == "bounce") {
        showWord("bounce", side);
        turnAround();
        act([this, id = event.playerId] { pointAt(id); });
        announceTarget(event.playerId);
        act([this, id = event.playerId] { fighterOn(board_.targetSide()) ? waitForDefense(id) : wait(NORMAL); });
    } else if (action == "reflect") {
        showWord("reflect", side);
        turnAround();
        act([this, attacker] { pointAt(attacker); });
        announceTarget(attacker);
        waitForDefense(attacker);
    } else if (action == "block") {
        showWord("block", side);
    } else if (action == "safe") {
        if (!isHidden) showWord("safe", side);

    // Trading
    } else if (action == "exchange") {
        const StatValues after{event.hp, event.mp, event.cp};
        if (const Fighter* fighter = findFighter(attacker); fighter && !isHidden) showExchange(fighter->team, fighter->stats, after);
        act([=, this] { with(attacker, [&](Fighter& fighter) { fighter.stats = after; }); });
    } else if (action == "sell") {
        auto& cards = board_.cards[static_cast<int>(attackSide)];
        if (!cards.empty()) cards.pop_back();
        if (isAlone) showSale(model, Side::Left, Side::Left, false);
        else {
            board_.flash.reset();
            showSale(model, attackSide, side, !board_.guardian.empty());
        }
        const int price = model ? model->price : 0;
        act([=] {
            changeCpOf(affected, -price);
            changeCpOf(attacker, price);
        });
        loseOverflow(side, event.overflowItem);
        takeInHand(affected, slot);
    } else if (action == "buy") {
        if (!isAlone) {
            board_.flash.reset();
            board_.clearSide(side);
            addCard(side, nullptr);
        }
        showLoss(side, {slot});
    } else if (action == "canNotBuy") {
        if (isAlone) wait(NORMAL);
        showWord(isAlone ? "safe" : "poor", isAlone ? side : attackSide);
        takeInHand(affected, slot);
    } else if (action == "setBought") {
        board_.guardian.clear();
        board_.cards[static_cast<int>(attackSide)].clear();
        wait(NORMAL);
        PlayingEffect answer = makeEffect("purchase", attackSide);
        answer.isBought = event.bought;
        show(answer, event.bought ? NORMAL : LONG, "buy");
        if (event.bought) {
            const int price = model ? model->price : 0;
            act([this, side] { board_.cards[static_cast<int>(side)].clear(); });
            showSale(model, side, attackSide, false);
            act([=] {
                changeCpOf(attacker, -price);
                changeCpOf(affected, price);
            });
            loseOverflow(attackSide, event.overflowItem);
        }
        takeInHand(event.bought ? attacker : affected, slot);
    } else if (action == "addItem") {
        wait(NORMAL);
        act([this, attackSide] {
            board_.guardian.clear();
            board_.cards[static_cast<int>(attackSide)].clear();
            pushSound("add-item");
        });
        showItem(model, Side::Left, Side::Left, true);
        wait(SLOW + LONG);
        loseOverflow(attackSide, event.overflowItem);
        // It takes the place of a card that is still to come.
        if (isSelf(attacker) && !event.overflowItem) act([this] {
            const auto empty = std::find_if(hand_.begin(), hand_.end(), [](const HandCard& card) { return !card.model; });
            if (empty != hand_.end()) hand_.erase(empty);
        });
        takeInHand(attacker, slot);
    } else if (action == "takeCP") {
        // The coins come from the target, also when the attack has turned around.
        showCoins(event.cp, board_.targetSide(), attackSide);
        act([=, cp = event.cp] {
            changeCpOf(affected, -cp);
            changeCpOf(attacker, cp);
        });
    } else if (action == "collectCPOfEverybody") {
        int sum = 0;
        for (auto& fighter : fighters_) if (!fighter.dead) {
            sum += fighter.stats.cp;
            fighter.stats.cp = 0;
        }
        changeCpOf(event.playerId, sum);

    // Damage and help
    } else if (action == "dealDamage" || action == "dealDarkDamage") {
        const bool isDark = action == "dealDarkDamage";
        const Fighter* fighter = findFighter(isDark ? affected : id);
        if (!fighter) return;
        const int amount = isDark ? fighter->stats.hp : event.damage, who = fighter->id;
        beside(who, [=, this](Side where) {
            PlayingEffect effect = makeEffect("damage", where);
            effect.amount = amount;
            effect.isDark = isDark;
            show(effect, isDark ? 1750 : 1000, isDark ? "deal-dark-damage" : "deal-damage");
        });
        act([=, this] { with(who, [&](Fighter& hurt) { hurt.stats.hp = isDark ? 0 : changeHp(hurt.stats.hp, -amount, rules_); }); });
    } else if (action == "boostHP" || action == "boostMP") {
        const bool isHp = action == "boostHP";
        const int amount = isHp ? event.hp : event.mp;
        if (!isHidden) beside(id, [=, this](Side where) { showStat(isHp ? "hp" : "mp", amount, where); });
        act([=, this] {
            with(id, [&](Fighter& fighter) {
                if (isHp) fighter.stats.hp = changeHp(fighter.stats.hp, amount, rules_);
                else changeMp(fighter.stats.hp, fighter.stats.mp, amount, rules_);
            });
        });
    } else if (action == "boostCP") {
        if (!isHidden) showStat("cp", event.cp, side);
        act([=, cp = event.cp] { changeCpOf(affected, cp); });
    } else if (action == "boostCPOfEverybody") {
        pushSound("boost-cp");
        wait(LONG);
        act([this, changeCpOf, cp = event.cp] { for (const auto& fighter : fighters_) if (!fighter.dead) changeCpOf(fighter.id, cp); });
    } else if (action == "setHPOfEverybody") {
        for (auto& fighter : fighters_) if (!fighter.dead) fighter.stats.hp = event.hp;

    // Curses
    } else if (action == "addCurse") {
        show(curseEffect("curse", event.curse, side), NORMAL + FAST + LONG, "add-curse");
        act([this, affected, curse = event.curse] {
            with(affected, [&](Fighter& fighter) {
                fighter.addCurse(curse, rules_);
                if (curse == "fog" && isSelf(affected) && !fighter.dead) setFog(true);
            });
        });
    } else if (action == "setCurseOfEverybody") {
        for (auto& fighter : fighters_) if (!fighter.dead) fighter.addCurse(event.curse, rules_);
        if (event.curse == "fog" && self() && !self()->dead) setFog(true);
    } else if (action == "disease") {
        const Fighter* fighter = findFighter(id);
        if (!fighter) return;
        const std::string curse = fighter->disease(rules_);
        Side where = Side::Left;
        if (const auto found = sideOf(id)) {
            where = *found;
            if (where == side) board_.flash.reset();
            board_.clearSide(where);
        } else {
            board_.clear();
            wait(NORMAL);
            act([this, id] { setBadge(Side::Left, id); });
        }
        show(curseEffect("disease", curse, where), SLOW, "disease");
    } else if (action == "upgradeDisease") {
        const Fighter* fighter = findFighter(id);
        if (!fighter) return;
        const std::string before = fighter->disease(rules_);
        beside(id, [&](Side where) {
            PlayingEffect effect = curseEffect("disease-worse", before, where);
            effect.curse2 = event.curse;
            effect.delayMs = event.natural ? 0.0f : paced(NORMAL);
            effect.durationMs = effect.delayMs + paced(NORMAL + LONG);
            act([this, effect] { addEffect(effect); });
            if (!event.natural) wait(NORMAL);
            act([this] { pushSound("upgrade-disease"); });
            wait(NORMAL + LONG);
        });
        act([this, id, curse = event.curse] { with(id, [&](Fighter& ill) { ill.addCurse(curse, rules_); }); });
    } else if (action == "upgradeHeaven") {
        beside(id, [&](Side where) {
            PlayingEffect effect = curseEffect("heaven", event.curse.empty() ? "heaven" : event.curse, where);
            effect.delayMs = event.natural ? 0.0f : paced(NORMAL);
            effect.durationMs = effect.delayMs + paced(2 * SLOW);
            act([this, effect] { addEffect(effect); });
            if (!event.natural) wait(NORMAL);
            act([this] { pushSound("upgrade-heaven"); });
            wait(2 * SLOW);
        });
    } else if (action == "removeCurses") {
        if (!isHidden) {
            PlayingEffect effect = makeEffect("curses-removed", side);
            effect.curses = event.curses;
            show(effect, event.curses.size() * NORMAL + DISPLAY, "remove-curses");
        }
        act([this, affected, curses = event.curses] {
            auto has = [&](const char* curse) { return std::find(curses.begin(), curses.end(), curse) != curses.end(); };
            with(affected, [&](Fighter& fighter) { for (const auto& curse : curses) fighter.removeCurse(curse); });
            if (has("dream")) wakingIds_.insert(affected);
            if (!isSelf(affected)) return;
            if (has("fog")) setFog(false);
            if (!has("dream")) return;
            for (const auto& card : hand_) if (card.fake) {
                act([this, key = card.key] { for (auto& found : hand_) if (found.key == key) found.isWaking = true; });
                wait(NORMAL);
                act([this, key = card.key] {
                    for (auto& found : hand_) if (found.key == key) {
                        found.fake = nullptr;
                        found.isWaking = false;
                    }
                });
            }
        });
    } else if (action == "confuseEverybody") {
        for (auto& fighter : fighters_) if (!fighter.dead) fighter.confusionCount += rules_.confusionTurns;
    } else if (action == "selfCurse" || action == "counterAttack") {
        pushSound(action == "selfCurse" ? "self-curse" : "counter-attack");
        pulseCard(side, event.index);

    // Guardians
    } else if (action == "setGuardian") {
        if (!isHidden) showGuardian("arrives", event.guardian, side);
        act([this, affected, guardian = event.guardian] { with(affected, [&](Fighter& fighter) { fighter.guardian = guardian; }); });
    } else if (action == "removeGuardian") {
        const Fighter* fighter = findFighter(id);
        if (!fighter) return;
        if (!fighter->isHidden()) beside(id, [&](Side where) { showGuardian("leaves", fighter->guardian, where); });
        act([this, id] { with(id, [](Fighter& left) { left.guardian.clear(); }); });
    } else if (action == "setGuardianOfEverybody") {
        size_t index = 0;
        for (auto& fighter : fighters_) if (!fighter.dead && index < event.guardians.size()) fighter.guardian = event.guardians[index++];

    // Losing cards
    } else if (action == "removeItems" || action == "removeUsedMiracles") {
        // Used miracles go from behind the card that removes them.
        const bool areUsed = action == "removeUsedMiracles";
        board_.flash.reset();
        board_.clearSide(side);
        if (areUsed) addCard(side, nullptr);
        if (isAlone) wait(NORMAL);
        showLoss(side, event.items);
        if (areUsed) act([this, affected, items = event.items] { with(affected, [&](Fighter& fighter) { fighter.removeUsedMiracles(items, catalog_); }); });
        wait(NORMAL);
        act([this, side, areUsed] {
            auto models = modelsOn(side);
            board_.cards[static_cast<int>(side)].clear();
            if (areUsed) models.insert(models.begin(), nullptr);
            showRemoval(models, side, false);
        });
    } else if (action == "removeSomething") {
        showLoss(Side::Right, event.items);
        act([this, affected, items = event.items] { with(affected, [&](Fighter& fighter) { fighter.removeUsedMiracles(items, catalog_); }); });
        wait(NORMAL);
        removeRest(Side::Right, false);
    } else if (action == "redraw") {
        show(makeEffect("redraw", side), 2 * LONG, "redraw");
    } else if (action == "replaceItems") {
        with(id, [](Fighter& fighter) { fighter.usedMiracles.clear(); });
        if (!isSelf(id)) return;
        // A storm can bring more or fewer cards than there were. Without a new card a place is empty.
        size_t index = 0;
        auto refill = [&](HandCard& card) {
            HandCard next;
            next.key = nextKey_++;
            if (index < event.items.size()) {
                next.fill(event.items[index++], catalog_);
                next.cover = CardCover::None;
            }
            card = next;
        };
        std::vector<HandCard*> places;
        for (auto& card : hand_) if (!card.model) places.push_back(&card);
        for (auto& card : hand_) if (card.model) refill(card);
        for (HandCard* place : places) if (index < event.items.size()) refill(*place);
        while (index < event.items.size() && static_cast<int>(hand_.size()) < rules_.maxItems) addToHand(&event.items[index++]);
        arrangeHand();
        wait(NORMAL);
    } else if (action == "attackDyingly") {
        if (event.attack) playDyingAttack(*event.attack, slot);
    } else if (action == "revive") {
        playRevive(id, slot);
    } else if (action == "moon-amulet:revive") {
        // Of a mod. What comes with it has events of its own.
        pushSound("revive");
        with(id, [&](Fighter& fighter) {
            fighter.dead = false;
            fighter.stats.mp = event.mp;
            fighter.stats.cp = event.cp;
            if (self() && fogCover_ == CoverState::On && fighter.isEnemyOf(*self())) fighter.fog = FogState::Closed;
        });
        wait(NORMAL);
    } else if (action == "storm:strike") {
        // Lightning of the mod Storm, before its damage
        pushSound("devil-to-deal-damage-1");
        wait(NORMAL);

    } else if (action == "tournament:game") {
        // Who plays which game of the mod Tournament
        const auto& raw = event.raw;
        PlayingEffect effect = makeEffect("cup-game", Side::Left);
        if (raw.contains("names") && raw["names"].is_array()) for (const auto& name : raw["names"]) if (name.is_string()) effect.names.push_back(name.get<std::string>());
        if (effect.names.size() != 2) return;
        if (raw.contains("wins") && raw["wins"].is_array() && raw["wins"].size() == 2 && raw["wins"][0].is_number_integer() && raw["wins"][1].is_number_integer()) {
            effect.amount = raw["wins"][0].get<int>();
            effect.amount2 = raw["wins"][1].get<int>();
        }
        effect.round = raw.contains("round") && raw["round"].is_number_integer() ? raw["round"].get<int>() : 1;
        effect.isAlone = raw.contains("isSwitched") && raw["isSwitched"] == true;
        show(effect, MESSAGE, "start-game");

    // The end of prophets and battles
    } else if (action == "die") {
        const Fighter* fighter = findFighter(id);
        if (!fighter) return;
        if (fighter->isHidden()) {
            with(id, [](Fighter& found) { found.fog = FogState::Clear; });
            if (const auto where = sideOf(id)) uncoverCards(*where);
        }
        beside(id, [this](Side where) { show(makeEffect("death", where), DEATH, "die"); });
        act([this, id] {
            with(id, [](Fighter& gone) {
                gone.dead = true;
                gone.confusionCount = 0;
            });
            if (!isSelf(id)) return;
            arrangeHand();
            if (fogCover_ == CoverState::On) setFog(false);
        });
    } else if (action == "endGame") {
        board_.clear();
        for (auto& fighter : fighters_) {
            fighter.confusionCount = 0;
            fighter.fog = FogState::Clear;
        }
        fogCover_ = CoverState::Off;
        wait(NORMAL);
        act([this] {
            pushSound(aliveFighters().empty() ? "draw-game" : "win-game");
            endBattle();
        });

    // Mods send these.
    } else if (action == "syncPlayer" || action == "join") {
        if (!event.raw.contains("player")) return;
        const PlayerStatus player = decodePlayerStatus(event.raw["player"]);
        if (action == "join") {
            if (!findFighter(player.id)) fighters_.push_back(makeFighter(player));
            with(player.id, [&](Fighter& fighter) {
                if (self() && fogCover_ == CoverState::On && fighter.isEnemyOf(*self())) fighter.fog = FogState::Closed;
            });
            pushSound("make-entry");
            wait(NORMAL);
        } else if (const Fighter* fighter = findFighter(player.id)) {
            const StatValues before = fighter->stats, after{player.hp, player.mp, player.cp};
            const int team = fighter->team;
            if (event.itemModelId > 0) {
                showItem(catalog_.findById(event.itemModelId), sideOf(player.id).value_or(Side::Left), sideOf(player.id).value_or(Side::Left), true);
                wait(SLOW + LONG);
            }
            if (before.hp != after.hp || before.mp != after.mp || before.cp != after.cp) showExchange(team, before, after);
        }
        act([this, player] {
            with(player.id, [&](Fighter& fighter) { fighter.loadFromStatus(player, catalog_, rules_); });
            const Fighter* own = self();
            if (!own || own->id != player.id || own->dead) return;
            loadHand(player.items);
            setFog(own->hasCurse("fog"));
        });
    } else if (action == "leave") {
        fighters_.erase(std::remove_if(fighters_.begin(), fighters_.end(), [&](const Fighter& fighter) { return fighter.id == event.playerId; }), fighters_.end());
    }
}

} // namespace gf

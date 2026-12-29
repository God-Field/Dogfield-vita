#include "battle_director.hpp"
#include "decode.hpp"
#include <algorithm>
#include <cstdlib>

namespace gf {

static constexpr float MS_FAST    = 250.0f;
static constexpr float MS_SLOW    = 750.0f;

static constexpr float GRACE_MS = 3000, WAKING_GRACE_MS = 9000, REPORT_STEP_MS = 2000;
static constexpr int DISCARD_MODEL_ID   = 1;
static constexpr int SACRIFICE_MODEL_ID = 2;

// Fighter methods
bool Fighter::hasCurse(const std::string& c) const {
    return std::find(curses.begin(), curses.end(), c) != curses.end();
}

std::string Fighter::disease(const Rules& rules) const {
    for (const auto& c : curses) {
        if (isVisibleStatusEffect(c, rules)) return c;
    }
    return "";
}

void Fighter::addCurse(const std::string& c, const Rules& rules) {
    if (c.empty()) return;
    if (isVisibleStatusEffect(c, rules)) {
        std::string cur = disease(rules);
        if (!cur.empty()) removeCurse(cur);
    }
    if (!hasCurse(c)) curses.push_back(c);
}

void Fighter::removeCurse(const std::string& c) {
    curses.erase(std::remove(curses.begin(), curses.end(), c), curses.end());
}

void Fighter::addUsedMiracles(const std::vector<ItemSlot>& slots, const ItemCatalog& catalog) {
    bool added = false;
    for (const auto& slot : slots) {
        if (slot.used) continue;
        const auto* m = catalog.findById(slot.shownModelId());
        if (m && m->category == "miracles") {
            usedMiracles.push_back(m);
            added = true;
        }
    }
    if (added) {
        std::sort(usedMiracles.begin(), usedMiracles.end(), [](const ItemDefinition* a, const ItemDefinition* b) {
            return a->id < b->id;
        });
    }
}

void Fighter::removeUsedMiracles(const std::vector<ItemSlot>& slots, const ItemCatalog& catalog) {
    for (const auto& slot : slots) {
        if (!slot.used) continue;
        const auto* m = catalog.findById(slot.shownModelId());
        if (!m) continue;
        auto it = std::find(usedMiracles.begin(), usedMiracles.end(), m);
        if (it != usedMiracles.end()) usedMiracles.erase(it);
    }
}

void Fighter::loadFromStatus(const PlayerStatus& ps, const ItemCatalog& catalog, const Rules& rules) {
    curses.clear();
    stats = {ps.hp, ps.mp, ps.cp};
    for (const auto& c : ps.curses) addCurse(c, rules);
    guardian = ps.guardian;
    confusionCount = std::max(0, ps.confusionCount);
    usedMiracles.clear();
    for (const auto& slot : ps.items) {
        if (slot.used) {
            const auto* m = catalog.findById(slot.shownModelId());
            if (m) usedMiracles.push_back(m);
        }
    }
    std::sort(usedMiracles.begin(), usedMiracles.end(), [](const ItemDefinition* a, const ItemDefinition* b) {
        return a->id < b->id;
    });
    dead = ps.dead;
    if (dead) confusionCount = 0;
}

void HandCard::fill(const ItemSlot& slot, const ItemCatalog& catalog) {
    id = slot.id;
    model = slot.modelId > 0 ? catalog.findById(slot.modelId) : nullptr;
    fake = slot.fakeModelId > 0 ? catalog.findById(slot.fakeModelId) : nullptr;
    used = slot.used;
}

void BoardState::clear() {
    badges[0].reset();
    badges[1].reset();
    cards[0].clear();
    cards[1].clear();
    attackPanel.reset();
    defensePanel.reset();
    panelSide[0].reset();
    panelSide[1].reset();
    target.reset();
    guardian.clear();
    flash.reset();
    banner.clear();
    isReversed = false;
}

void BoardState::clearSide(Side s) {
    int idx = (int)s;
    cards[idx].clear();
    if (panelSide[idx] == s) {
        // clear panel on this side
    }
    if (attackSide() == s) attackPanel.reset();
    else defensePanel.reset();
}

// BattleSession
BattleSession::BattleSession(const ItemCatalog& catalog, const Rules& rules, std::string selfUserId, bool isDuel, bool hasTurnLimit)
    : catalog_(catalog), rules_(rules), selfUserId_(std::move(selfUserId)), isDuel_(isDuel)
{
    turnTotalMs_ = hasTurnLimit ? static_cast<float>(rules_.turnSeconds) * 1000.0f : 0.0f;
}

const Fighter* BattleSession::self() const {
    if (isWatching_) return findFighter(watchedId_);
    for (const auto& f : fighters_) {
        if (!selfUserId_.empty() && f.userId == selfUserId_) return &f;
    }
    return nullptr;
}

Fighter* BattleSession::findFighter(int id) {
    for (auto& f : fighters_) {
        if (f.id == id) return &f;
    }
    return nullptr;
}

const Fighter* BattleSession::findFighter(int id) const {
    for (const auto& f : fighters_) {
        if (f.id == id) return &f;
    }
    return nullptr;
}

std::vector<const Fighter*> BattleSession::aliveFighters() const {
    std::vector<const Fighter*> out;
    for (const auto& f : fighters_) {
        if (!f.dead) out.push_back(&f);
    }
    return out;
}

std::vector<const Fighter*> BattleSession::enemiesOfSelf() const {
    std::vector<const Fighter*> out;
    const auto* s = self();
    if (!s) return out;
    for (const auto& f : fighters_) {
        if (!f.dead && f.isEnemyOf(*s)) out.push_back(&f);
    }
    return out;
}

static bool isForTheDead(const CommandState& command, const std::vector<HandCard>& hand) {
    const int first = command.chosenIndices.empty() ? -1 : command.chosenIndices[0];
    return first >= 0 && first < static_cast<int>(hand.size()) && hand[first].shown() && hand[first].shown()->isForTheDead();
}

bool BattleSession::canAimAt(const Fighter& fighter) const {
    if (!isForTheDead(command_, hand_)) return !fighter.dead;
    // Whoever left the room stays dead, and a bot has the place.
    return fighter.id == (self() ? self()->id : 0) || (fighter.dead && !(fighter.isBot && !fighter.userId.empty()));
}

std::vector<const Fighter*> BattleSession::aimTargets() const {
    if (!isForTheDead(command_, hand_)) return enemiesOfSelf();
    std::vector<const Fighter*> targets;
    for (const auto& fighter : fighters_) if (fighter.dead && canAimAt(fighter)) targets.push_back(&fighter);
    return targets;
}

bool BattleSession::canReachTheDead() const { return isForTheDead(command_, hand_) && !aimTargets().empty(); }

bool BattleSession::canAbandon() const {
    const auto* s = self();
    return !isOver_ && s != nullptr && !s->dead;
}

std::optional<std::string> BattleSession::popSound() {
    if (soundQueue_.empty()) return std::nullopt;
    std::string s = std::move(soundQueue_.front());
    soundQueue_.pop_front();
    return s;
}

int BattleSession::addEffect(PlayingEffect eff) {
    eff.key = nextKey_++;
    effects_.push_back(std::move(eff));
    return eff.key;
}

PlayingEffect BattleSession::makeEffect(const std::string& kind, Side side) {
    PlayingEffect eff;
    eff.kind = kind;
    eff.side = side;
    return eff;
}

void BattleSession::receive(const GameState& gs) {
    if (gs.updateCount < updateCount_) return;
    for (const auto& ps : gs.players) {
        if (auto* f = findFighter(ps.id)) f->isBot = ps.isBot;
    }
    if (gs.updateCount == updateCount_) return;

    if (gs.isOver && isDuel_) {
        for (const auto& ps : gs.players) {
            if (auto* f = findFighter(ps.id)) {
                if (!f->hasRating) {
                    f->rating = ps.rating;
                    f->ratingGain = ps.ratingGain;
                    f->hasRating = true;
                }
            }
        }
    }

    bool isNext = (gs.updateCount == updateCount_ + 1) && !gs.events.empty();
    bool isFirst = (updateCount_ == 0);
    updateCount_ = gs.updateCount;
    doomLimit_ = gs.tiebreakGF;

    if (!isNext) {
        loadImmediate(gs);
        return;
    }

    if (isFirst) {
        fighters_.clear();
        for (const auto& ps : gs.players) {
            bool isJoining = false;
            for (const auto& ev : gs.events) {
                if (ev.action == "join" && ev.raw.contains("player")) {
                    auto jp = decodePlayerStatus(ev.raw["player"]);
                    if (jp.id == ps.id) { isJoining = true; break; }
                }
            }
            if (isJoining) continue;
            Fighter f = makeFighter(ps);
            f.stats = {rules_.startingHp, rules_.startingMp, rules_.startingCp};
            fighters_.push_back(std::move(f));
        }
    }

    enqueueSnapshot(gs);
}

void BattleSession::catchUp(const GameState& gs) {
    updateCount_ = gs.updateCount;
    doomLimit_ = gs.tiebreakGF;
    loadImmediate(gs);
    soundQueue_.clear();
}

Fighter BattleSession::makeFighter(const PlayerStatus& player) const {
    Fighter fighter;
    fighter.id = player.id;
    fighter.userId = player.userId;
    fighter.name = player.name;
    // In a duel the other one has another name, but not for whoever watches.
    if (!isWatching_ && !selfUserId_.empty() && player.userId != selfUserId_) fighter.alias = player.alias;
    fighter.team = player.team;
    fighter.isBot = player.isBot;
    return fighter;
}

void BattleSession::loadHand(const std::vector<ItemSlot>& slots) {
    hand_.clear();
    for (const auto& slot : slots) {
        HandCard card;
        card.key = nextKey_++;
        if (slot.modelId > 0) {
            card.fill(slot, catalog_);
            card.cover = CardCover::None;
        }
        hand_.push_back(card);
    }
    arrangeHand();
}

void BattleSession::correct(const GameState& gs) {
    for (const auto& player : gs.players) {
        Fighter* fighter = findFighter(player.id);
        if (!fighter) continue;
        const int confusion = fighter->confusionCount;
        fighter->loadFromStatus(player, catalog_, rules_);
        if (gs.isOver) fighter->confusionCount = confusion;
        if (player.id != watchedId_ || player.dead) continue;
        // Cards that are there already keep their places.
        std::vector<HandCard> cards;
        std::vector<ItemSlot> missing;
        for (const auto& slot : player.items) {
            const auto found = std::find_if(hand_.begin(), hand_.end(), [&](const HandCard& card) { return card.model && slot.modelId > 0 && card.id == slot.id; });
            if (found == hand_.end()) missing.push_back(slot);
        }
        for (auto& card : hand_) {
            const auto slot = std::find_if(player.items.begin(), player.items.end(), [&](const ItemSlot& other) { return card.model && other.modelId > 0 && other.id == card.id; });
            if (slot == player.items.end()) continue;
            card.fill(*slot, catalog_);
            card.isChosen = card.isWaking = false;
            cards.push_back(card);
        }
        // New cards take the empty places, which would open for them.
        std::vector<HandCard> places;
        for (const auto& card : hand_) if (!card.model) places.push_back(card);
        for (size_t i = 0; i < missing.size(); ++i) {
            HandCard card;
            card.key = i < places.size() ? places[i].key : nextKey_++;
            if (missing[i].modelId > 0) {
                card.fill(missing[i], catalog_);
                card.cover = CardCover::None;
            }
            cards.push_back(card);
        }
        hand_ = std::move(cards);
        arrangeHand();
    }
}

void BattleSession::endBattle() {
    isOver_ = true;
    stopCommand();
    board_.isOver = true;
    board_.winnerIds.clear();
    // Dead members of a winning team win too.
    const auto alive = aliveFighters();
    if (alive.empty()) return;
    for (const auto& fighter : fighters_) {
        if (fighter.id == alive[0]->id || (alive[0]->team != 0 && fighter.team == alive[0]->team)) board_.winnerIds.push_back(fighter.id);
    }
}

/** Shows a battle that is already going on. */
void BattleSession::loadImmediate(const GameState& gs) {
    steps_.clear();
    events_.clear();
    effects_.clear();
    isPlaying_ = false;
    turnTimerActive_ = false;
    turnKickReady_ = false;
    reportMs_.reset();
    wakingIds_.clear();
    stopCommand();

    doomCount_ = gs.gf;
    hasStarted_ = true;
    isOver_ = false;

    fighters_.clear();
    const PlayerStatus* own = nullptr;
    for (const auto& player : gs.players) {
        Fighter fighter = makeFighter(player);
        fighter.loadFromStatus(player, catalog_, rules_);
        if (gs.isOver && isDuel_) {
            fighter.rating = player.rating;
            fighter.ratingGain = player.ratingGain;
            fighter.hasRating = true;
        }
        if (isWatching_ ? player.id == watchedId_ : !selfUserId_.empty() && player.userId == selfUserId_) own = &player;
        fighters_.push_back(std::move(fighter));
    }
    fogCover_ = CoverState::Off;
    if (own) {
        const Fighter* fighter = self();
        if (fighter->hasCurse("fog") && !fighter->dead && !gs.isOver) {
            fogCover_ = CoverState::On;
            for (auto& other : fighters_) if (!other.dead && other.isEnemyOf(*fighter)) other.fog = FogState::Closed;
        }
        loadHand(own->items);
    }
    darknessCover_ = isLastJudgment() ? CoverState::On : CoverState::Off;
    board_.clear();
    if (gs.isOver) return endBattle();

    if (gs.attack) {
        loadAttack(*gs.attack);
        if (gs.attack->targetPlayerId > 0) {
            pointAt(gs.attack->targetPlayerId);
            if (gs.attack->buyingItemModelId > 0) {
                addCard(board_.targetSide(), nullptr);
                addCard(board_.targetSide(), catalog_.findById(gs.attack->buyingItemModelId)).animT = 1.0f;
            }
        }
    } else if (gs.attackTurnPlayerId > 0) setBadge(board_.attackSide(), gs.attackTurnPlayerId);
    startTurn();
}

void BattleSession::enqueueSnapshot(const GameState& gs) {
    turnTimerActive_ = false;
    reportMs_.reset();
    events_.insert(events_.end(), gs.events.begin(), gs.events.end());
    if (isPlaying_) return;
    withdrawCommand();
    isPlaying_ = true;
    stepTimerMs_ = 0.0f;
}

void BattleSession::update(float dtMs) {
    // Animate board cards
    for (int s = 0; s < 2; ++s) {
        for (auto& bc : board_.cards[s]) {
            if (bc.animT < 1.0f) {
                bc.animT = std::min(1.0f, bc.animT + dtMs / paced(MS_FAST));
            }
            bc.slide = bc.slide > 0 ? std::max(0.0f, bc.slide - dtMs / paced(MS_SLOW)) : std::min(0.0f, bc.slide + dtMs / paced(MS_SLOW));
            bc.coverMs += dtMs;
            bc.formerMs += dtMs;
            bc.glowMs += dtMs;
        }
    }

    // Update effects
    for (auto& eff : effects_) eff.elapsedMs += dtMs;
    effects_.erase(std::remove_if(effects_.begin(), effects_.end(), [](const PlayingEffect& e) {
        return e.elapsedMs >= e.durationMs;
    }), effects_.end());

    advanceSteps(dtMs);

    if (reportMs_ && !isOver_) *reportMs_ -= dtMs;

    // Update turn timer
    if (turnTimerActive_ && !isOver_) {
        const bool wasAlarming = isTurnAlarming();
        turnRemainingMs_ -= dtMs;
        if (isOwnTurn() && isTurnAlarming() && !wasAlarming) pushSound("time-gauge-alarm");
        if (turnRemainingMs_ <= 0.0f) {
            turnRemainingMs_ = 0.0f;
            turnKickReady_ = true;
        }
    }
}

bool BattleSession::takeTimeoutReport() {
    if (!reportMs_ || *reportMs_ > 0.0f || isOver_) return false;
    // The clock of the server may be behind, and it does not say when a report comes too early.
    reportMs_ = 2 * GRACE_MS;
    return true;
}

void BattleSession::startTurn() {
    if (isOver_) return;
    Side atkSide = board_.attackSide();
    Side tgtSide = board_.targetSide();
    auto atkBadge = board_.badges[(int)atkSide];
    auto tgtBadge = board_.badges[(int)tgtSide];
    bool isOffer = !board_.cards[(int)tgtSide].empty();
    bool isDefense = tgtBadge.has_value() && !isOffer;
    int activeId = isDefense ? tgtBadge->fighterId : (atkBadge ? atkBadge->fighterId : 0);

    if (isDefense) if (const auto* target = findFighter(tgtBadge->fighterId)) {
        if (target->hasCurse("flash") && !target->isHidden()) board_.flash = tgtSide;
    }

    if (isWatching_) {
        wakingIds_.clear();
        return;
    }
    const auto* s = self();
    turnRemainingMs_ = turnTotalMs_;
    turnTimerActive_ = turnTotalMs_ > 0.0f;
    turnKickReady_ = false;

    const bool isWaking = wakingIds_.contains(activeId);
    wakingIds_.clear();
    reportMs_.reset();
    if (!s || activeId != s->id) {
        stopCommand();
        // The players report one after another.
        if (s && turnTimerActive_) reportMs_ = turnTotalMs_ + (isWaking ? WAKING_GRACE_MS : GRACE_MS) + (isDuel_ ? 0 : s->id - 1) * REPORT_STEP_MS;
        return;
    }

    pushSound("start-turn");
    if (tgtBadge.has_value() && isOffer) {
        board_.guardian.clear();
        board_.cards[(int)atkSide].clear();
        startCommand(CommandPhase::Purchase);
    } else {
        startCommand(isDefense ? CommandPhase::Defense : CommandPhase::Attack);
    }
}

void BattleSession::startCommand(CommandPhase phase) {
    command_.chosenIndices.clear();
    command_.aimPlayerId = 0;
    command_.exchange.reset();
    command_.alertKey.clear();
    command_.incoming = (phase == CommandPhase::Defense) ? board_.attackPanel : std::nullopt;
    command_.phase = phase;

    for (auto& hc : hand_) {
        hc.isChosen = false;
        hc.chosenOrder = 0;
    }

    if (phase == CommandPhase::Attack) {
        HandCard tc;
        tc.key = 0;
        tc.id = 0;
        tc.model = catalog_.findById(isLastJudgment() ? SACRIFICE_MODEL_ID : DISCARD_MODEL_ID);
        tc.cover = CardCover::None;
        tradeCard_ = tc;
    } else {
        tradeCard_.reset();
    }

    if (phase != CommandPhase::Purchase) {
        updateCommandPanels();
    }
}

/** Takes the choice back when the battle goes on before the player has decided. */
void BattleSession::withdrawCommand() {
    if (command_.phase == CommandPhase::Attack || command_.phase == CommandPhase::Defense) {
        const bool isAttack = command_.phase == CommandPhase::Attack;
        board_.cards[(int)(isAttack ? board_.attackSide() : board_.targetSide())].clear();
        if (isAttack) {
            board_.badges[(int)board_.targetSide()].reset();
            board_.target.reset();
            board_.attackPanel.reset();
        } else {
            board_.defensePanel.reset();
            if (board_.attackPanel) board_.attackPanel->isFiltered = false;
        }
    }
    stopCommand();
}

void BattleSession::stopCommand() {
    for (auto& hc : hand_) {
        hc.isChosen = false;
        hc.chosenOrder = 0;
    }
    if (tradeCard_) {
        tradeCard_->isChosen = false;
        tradeCard_->chosenOrder = 0;
    }
    command_.chosenIndices.clear();
    command_.aimPlayerId = 0;
    command_.exchange.reset();
    command_.phase = CommandPhase::None;
    tradeCard_.reset();
}

bool BattleSession::canChooseHandCard(int handIndex) const {
    if (command_.phase != CommandPhase::Attack && command_.phase != CommandPhase::Defense) return false;
    const HandCard* hc = (handIndex == -1)
        ? (tradeCard_ ? &(*tradeCard_) : nullptr)
        : (handIndex >= 0 && handIndex < (int)hand_.size() ? &hand_[handIndex] : nullptr);
    if (!hc || !hc->model) return false;
    if (hc->isChosen) return true;

    std::vector<const ItemDefinition*> selected;
    for (int idx : command_.chosenIndices) {
        const HandCard* c = (idx == -1) ? &(*tradeCard_) : &hand_[idx];
        if (c->shown()) selected.push_back(c->shown());
    }
    CommandSelectionContext ctx;
    ctx.mode = (command_.phase == CommandPhase::Defense) ? CommandMode::Defense : CommandMode::Normal;
    ctx.hasFlashCurse = self() && self()->hasCurse("flash");
    ctx.candidateHasSelectionOverlay = hc->used;
    if (ctx.mode == CommandMode::Defense && command_.incoming.has_value()) {
        ctx.incomingAttack = IncomingAttackContext{command_.incoming->items, command_.incoming->canHurt()};
    }
    return isDiscardOrSaleCommand(selected, *hc->shown(), ctx);
}

void BattleSession::toggleHandCard(int handIndex) {
    if (isPlaying_ || !canChooseHandCard(handIndex)) return;
    HandCard* hc = (handIndex == -1) ? &(*tradeCard_) : &hand_[handIndex];
    pushSound(hc->isChosen ? "cancel-item" : "select-item");

    if (hc->isChosen) {
        auto it = std::find(command_.chosenIndices.begin(), command_.chosenIndices.end(), handIndex);
        if (it != command_.chosenIndices.end()) {
            if (it == command_.chosenIndices.begin() && command_.phase == CommandPhase::Attack) {
                for (int idx : command_.chosenIndices) {
                    HandCard* c = (idx == -1) ? &(*tradeCard_) : &hand_[idx];
                    c->isChosen = false;
                    c->chosenOrder = 0;
                }
                command_.chosenIndices.clear();
            } else {
                // What only fitted because of this card goes back too. Cards before it always stay.
                CommandSelectionContext ctx;
                ctx.mode = (command_.phase == CommandPhase::Defense) ? CommandMode::Defense : CommandMode::Normal;
                ctx.hasFlashCurse = self() && self()->hasCurse("flash");
                if (ctx.mode == CommandMode::Defense && command_.incoming.has_value()) {
                    ctx.incomingAttack = IncomingAttackContext{command_.incoming->items, command_.incoming->canHurt()};
                }
                const size_t position = it - command_.chosenIndices.begin();
                std::vector<int> kept;
                std::vector<const ItemDefinition*> models;
                for (size_t i = 0; i < command_.chosenIndices.size(); ++i) {
                    const int idx = command_.chosenIndices[i];
                    HandCard& other = (idx == -1) ? *tradeCard_ : hand_[idx];
                    ctx.candidateHasSelectionOverlay = other.used;
                    if (i < position || (i > position && canApplyCommand(models, *other.shown(), ctx))) {
                        kept.push_back(idx);
                        models.push_back(other.shown());
                    } else {
                        other.isChosen = false;
                        other.chosenOrder = 0;
                    }
                }
                command_.chosenIndices = kept;
            }
        }
        if (command_.chosenIndices.empty()) command_.exchange.reset();
        if (const auto* aim = findFighter(command_.aimPlayerId); aim && !canAimAt(*aim)) aimAt(0);
    } else {
        // Pop incompatible cards from back
        CommandSelectionContext ctx;
        ctx.mode = (command_.phase == CommandPhase::Defense) ? CommandMode::Defense : CommandMode::Normal;
        ctx.hasFlashCurse = self() && self()->hasCurse("flash");
        ctx.candidateHasSelectionOverlay = hc->used;
        if (ctx.mode == CommandMode::Defense && command_.incoming.has_value()) {
            ctx.incomingAttack = IncomingAttackContext{command_.incoming->items, command_.incoming->canHurt()};
        }
        while (!command_.chosenIndices.empty()) {
            std::vector<const ItemDefinition*> trial;
            for (int idx : command_.chosenIndices) {
                const HandCard* c = (idx == -1) ? &(*tradeCard_) : &hand_[idx];
                trial.push_back(c->shown());
            }
            if (canApplyCommand(trial, *hc->shown(), ctx)) break;
            int popped = command_.chosenIndices.back();
            command_.chosenIndices.pop_back();
            HandCard* pc = (popped == -1) ? &(*tradeCard_) : &hand_[popped];
            pc->isChosen = false;
            pc->chosenOrder = 0;
        }
        hc->isChosen = true;
        command_.chosenIndices.push_back(handIndex);

        if (command_.phase == CommandPhase::Attack && command_.chosenIndices.size() == 1) {
            const auto* s = self();
            if (hc->shown()->ability == "exchange" && s) {
                command_.exchange = s->stats;
            } else {
                command_.exchange.reset();
            }
            const auto enemies = enemiesOfSelf();
            bool aimedAtEnemy = false;
            for (const auto* e : enemies) if (e->id == command_.aimPlayerId) aimedAtEnemy = true;
            if (hc->shown()->isDirectTargetCommand()) {
                if (!aimedAtEnemy && !enemies.empty()) {
                    aimAt(enemies[std::rand() % enemies.size()]->id);
                }
            } else if (const auto* aim = findFighter(command_.aimPlayerId); aimedAtEnemy || (aim && !canAimAt(*aim))) {
                aimAt(0);
            }
        }
    }

    for (size_t i = 0; i < command_.chosenIndices.size(); ++i) {
        HandCard* c = (command_.chosenIndices[i] == -1) ? &(*tradeCard_) : &hand_[command_.chosenIndices[i]];
        c->chosenOrder = static_cast<int>(i + 1);
    }

    // Mirror chosen cards onto the board
    Side ownSide = (command_.phase == CommandPhase::Defense) ? board_.targetSide() : board_.attackSide();
    board_.cards[(int)ownSide].clear();
    for (int idx : command_.chosenIndices) {
        const HandCard* c = (idx == -1) ? &(*tradeCard_) : &hand_[idx];
        BoardCard bc;
        bc.key = nextKey_++;
        bc.model = c->shown();
        bc.disguised = (c->fake != nullptr);
        bc.animT = 1.0f;
        board_.cards[(int)ownSide].push_back(bc);
    }
    updateCommandPanels();
}

void BattleSession::aimAt(int fighterId) {
    if (isPlaying_ || command_.phase != CommandPhase::Attack || command_.aimPlayerId == fighterId) return;
    if (const auto* fighter = findFighter(fighterId); fighter && !canAimAt(*fighter)) return;
    command_.aimPlayerId = fighterId;
    pushSound("target-player");
    const auto* s = self();
    bool isOther = (fighterId != 0 && (!s || fighterId != s->id));
    Side tgtSide = board_.targetSide();
    if (isOther) {
        const auto* f = findFighter(fighterId);
        board_.badges[(int)tgtSide] = BoardBadge{fighterId, (f && f->isHidden()) ? CardCover::Closed : CardCover::None};
        board_.target = tgtSide;
    } else {
        board_.badges[(int)tgtSide].reset();
        board_.target = (fighterId == 0) ? std::nullopt : std::optional<Side>(board_.attackSide());
    }
}

void BattleSession::changeExchange(bool isMp, int delta) {
    if (!command_.exchange.has_value()) return;
    pushSound("increase");
    int maxT = isMp ? rules_.maxMp : rules_.maxCp;
    int& curT = isMp ? command_.exchange->mp : command_.exchange->cp;
    auto res = transferStat(command_.exchange->hp, curT, delta, rules_.maxHp, maxT);
    command_.exchange->hp = res.hp;
    curT = res.target;
}

void BattleSession::updateCommandPanels() {
    std::vector<const ItemDefinition*> attackers;
    for (const auto& c : board_.cards[(int)board_.attackSide()]) {
        if (c.model) attackers.push_back(c.model);
    }
    if (command_.phase == CommandPhase::Defense && command_.incoming.has_value()) {
        bool filtered = false;
        if (!command_.chosenIndices.empty()) {
            int firstIdx = command_.chosenIndices[0];
            const HandCard* fc = (firstIdx == -1) ? &(*tradeCard_) : &hand_[firstIdx];
            filtered = (fc->shown() && fc->shown()->ability == "filterAtkElement");
        }
        board_.attackPanel = makeAttackPanel(attackers, filtered, command_.incoming->attack, command_.incoming->hitRate);
        std::vector<const ItemDefinition*> defenders;
        for (const auto& c : board_.cards[(int)board_.targetSide()]) {
            if (c.model) defenders.push_back(c.model);
        }
        board_.defensePanel = makeDefensePanel(defenders, *board_.attackPanel);
    } else {
        int atk = 0;
        if (!attackers.empty() && attackers[0]->ability == "atkBy2xMP" && self()) {
            atk = std::max(0, rules_.mpAttackMultiplier * (self()->stats.mp - calculateMpCost(attackers)));
        }
        board_.attackPanel = makeAttackPanel(attackers, false, atk, 0);
    }
}

std::optional<nlohmann::json> BattleSession::buildSubmitCommand(std::string& outAlert) {
    if (isPlaying_ || (command_.phase != CommandPhase::Attack && command_.phase != CommandPhase::Defense)) {
        return std::nullopt;
    }
    std::vector<const ItemDefinition*> models;
    std::vector<int> itemIds;
    for (int idx : command_.chosenIndices) {
        const HandCard* c = (idx == -1) ? &(*tradeCard_) : &hand_[idx];
        if (c->shown()) models.push_back(c->shown());
        itemIds.push_back(c->id); // 0 for the discard and sacrifice cards, which the server has to know about
    }
    const auto* s = self();
    int mp = s ? s->stats.mp : 0;
    bool hasWeapon = false;
    for (const auto& hc : hand_) {
        if (hc.shown() && hc.shown()->category == "weapons") { hasWeapon = true; break; }
    }
    outAlert = validateItemAction(
        models, mp,
        command_.phase == CommandPhase::Defense ? CommandMode::Defense : CommandMode::Normal,
        hasWeapon);
    if (!outAlert.empty()) {
        pushSound("alert");
        return std::nullopt;
    }

    pushSound("command");
    CommandPayloadInput payload;
    payload.itemIds = itemIds;
    if (command_.exchange.has_value()) {
        payload.mp = command_.exchange->mp;
        payload.cp = command_.exchange->cp;
    }
    if (command_.aimPlayerId > 0) {
        payload.targetPlayerId = command_.aimPlayerId;
    }
    // The cards leave the hand now. The board shows them again when everybody sees them.
    const bool isDefending = command_.phase == CommandPhase::Defense, hasCards = !command_.chosenIndices.empty();
    board_.clearSide(isDefending ? board_.targetSide() : board_.attackSide());
    if (isDefending) settleHand();
    else {
        board_.badges[(int)board_.targetSide()].reset();
        board_.target.reset();
        settleHand(hasCards ? std::optional<int>(itemIds[0]) : std::nullopt);
        if (!hasCards && (int)hand_.size() < rules_.maxItems) addToHand();
    }
    if (hasCards) arrangeHand();
    stopCommand();
    return createCommandPayload(payload);
}

nlohmann::json BattleSession::buildPurchaseCommand(bool bought) {
    pushSound("command");
    CommandPayloadInput payload;
    payload.bought = bought;
    stopCommand();
    return createCommandPayload(payload);
}

void BattleSession::arrangeHand(bool keepOrder) {
    std::vector<std::pair<int, HandCard>> ranked;
    for (int i = 0; i < (int)hand_.size(); ++i) {
        const auto& hc = hand_[i];
        int r = !hc.model ? (100000 + i)
            : (hc.used ? 200000 : 0) + (keepOrder ? 0 : 100 * hc.shown()->id) + i;
        ranked.push_back({r, hc});
    }
    std::sort(ranked.begin(), ranked.end(), [](const auto& a, const auto& b) {
        return a.first < b.first;
    });
    hand_.clear();
    for (auto& p : ranked) hand_.push_back(std::move(p.second));
}

/** Clears the chosen cards away once they are played. `commandCardId` is the first card of an attack. */
void BattleSession::settleHand(std::optional<int> commandCardId) {
    std::string ability;
    if (commandCardId) if (const HandCard* first = handCard(*commandCardId)) ability = first->model->ability;
    const bool keepsMiracles = !isRemovalAction(ability);
    const std::vector<HandCard> before = hand_;
    auto at = [this](int key) { return std::find_if(hand_.begin(), hand_.end(), [key](const HandCard& card) { return card.key == key; }); };
    for (size_t index = 0; index < before.size(); ++index) {
        const HandCard& card = before[index];
        if (!card.isChosen) continue;
        if (card.shown() && card.shown()->category == "miracles" && keepsMiracles) {
            const auto own = at(card.key);
            own->isChosen = false;
            own->chosenOrder = 0;
            if (!own->used) {
                own->used = true;
                std::rotate(own, own + 1, hand_.end());
            }
            if (static_cast<int>(hand_.size()) >= rules_.maxItems) continue;
        } else {
            hand_.erase(at(card.key));
            // Discarded and sold cards leave no empty place behind.
            if (ability == "discard" || (ability == "sell" && card.id != commandCardId)) continue;
        }
        HandCard empty;
        empty.key = nextKey_++;
        hand_.insert(hand_.begin() + std::min(index, hand_.size()), empty);
    }
}

} // namespace gf

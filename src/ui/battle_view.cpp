#include "ui/battle_view.hpp"
#include <algorithm>
#include <cmath>
#include "game/rules_engine.hpp"

// The numbers are those of the style sheets of the web client, in modern/src/battle.
namespace gf {

static float easeOut(float t) { t = 1 - std::clamp(t, 0.0f, 1.0f); return 1 - t * t; }
static float easeIn(float t) { t = std::clamp(t, 0.0f, 1.0f); return t * t; }
static float mix(float from, float to, float t) { return from + (to - from) * t; }
static uint32_t nameColor(const Fighter& fighter) { return fighter.userId.empty() ? color::indigo : fighter.alias.empty() ? color::brand : color::brandBlue; }
/** Numbers of more than two digits get smaller to keep their place. */
static float digitSize(float size, int value) { return size * std::min(1.0f, 2.3f / static_cast<float>(std::to_string(value).size())); }

void BattleView::reset() {
    table = Table::Stats;
    handMotions_.clear();
    boardMotions_.clear();
    openingMs_.clear();
    fadingMs_.clear();
    fogAlpha_ = darkAlpha_ = -1;
    wasOwnTurn_ = false;
    alertMs_ = 0;
    preview_ = nullptr;
}

/** Where something is now that belongs to this place. It slides there when the place changes. */
std::pair<float, float> BattleView::move(std::map<int, Motion>& motions, int key, float x, float y, float takes) {
    const auto [found, isNew] = motions.try_emplace(key);
    Motion& motion = found->second;
    motion.isSeen = true;
    if (isNew) motion = {x, y, x, y, 0, 0, true};
    motion.ms += ui_.dt();
    const auto now = [&] {
        const float t = motion.takes > 0 ? easeOut(motion.ms / motion.takes) : 1;
        return std::pair{mix(motion.fromX, motion.toX, t), mix(motion.fromY, motion.toY, t)};
    };
    if (motion.toX != x || motion.toY != y) {
        const auto [fromX, fromY] = now();
        motion = {fromX, fromY, x, y, 0, takes, true};
    }
    return now();
}

void BattleView::drawBackdrops(const BattleSession& battle, const std::string& room, const Rect& box) {
    c.cover("screens/" + room, box);
    const float step = ui_.dt() / (500 * battle.pace());
    const auto cover = [&](float& alpha, bool isOn, const char* name) {
        alpha = alpha < 0 ? (isOn ? 1.0f : 0.0f) : std::clamp(alpha + (isOn ? step : -step), 0.0f, 1.0f);
        if (alpha <= 0) return;
        Canvas::Saved saved(c);
        c.fade(easeIn(alpha));
        c.cover(std::string("screens/") + name, box);
    };
    cover(darkAlpha_, battle.isLastJudgment(), "tiebreak");
    cover(fogAlpha_, battle.fogCover() != CoverState::Off, "fog");
}

void BattleView::draw(const Scene& scene) {
    scene_ = &scene;
    battle_ = &scene.battle;
    preview_ = nullptr;
    alertMs_ = std::max(0.0f, alertMs_ - ui_.dt());
    if (!scene.isReplay) useKeys();
    drawBoard();
    {
        Canvas::Saved saved(c);
        c.clip({0, 0, BOARD_W, BOARD_H});
        for (const auto& effect : battle_->effects()) drawEffect(effect);
    }
    drawGauge();
    drawCommand();
    if (scene.drawResult) {
        Canvas::Saved saved(c);
        c.translate(HALF - 340, 0);
        scene.drawResult();
    }
    if (battle_->hasStarted()) {
        drawHand();
        drawRoster();
    }
    if (const auto& trade = battle_->tradeCard(); trade && !scene.isReplay) drawTile(*trade, -1, 10 + (COLUMNS - 1) * 82, 367);
    if (preview_) {
        Canvas::Saved saved(c);
        c.translate(955, 420); // beside the hand
        preview_();
    }
    scene_ = nullptr;
}

// Commands

void BattleView::useKeys() {
    const bool isOwnTurn = battle_->isOwnTurn();
    if (isOwnTurn && !wasOwnTurn_ && ui_.isByKeys()) {
        // The turn begins at the hand, and an offer at its answer.
        if (battle_->command().phase == CommandPhase::Purchase) ui_.focus("buy");
        else if (ui_.focused().rfind("card ", 0) != 0) {
            const int count = static_cast<int>(battle_->hand().size());
            for (int i = 0; i < count; ++i) if (battle_->canChooseHandCard(i)) {
                ui_.focus("card " + std::to_string(battle_->hand()[i].key));
                break;
            }
        }
    }
    wasOwnTurn_ = isOwnTurn && ui_.isByKeys(); // also when the player takes up the buttons in the middle of it
    if (!isOwnTurn) return;
    const auto& command = battle_->command();
    if (command.phase == CommandPhase::Purchase) {
        ui_.hint(KEY_CANCEL, "close");
        if (ui_.take(KEY_CANCEL)) answer(false);
        return;
    }
    ui_.hint(KEY_TRIANGLE, "send");
    if (ui_.take(KEY_TRIANGLE)) submit();
    if (!command.chosenIndices.empty()) {
        ui_.hint(KEY_SQUARE, "close");
        // Without the first card nothing holds the others, except in a defense.
        if (ui_.take(KEY_SQUARE)) while (!command.chosenIndices.empty()) {
            const size_t before = command.chosenIndices.size();
            battle_->toggleHandCard(command.phase == CommandPhase::Attack ? command.chosenIndices.front() : command.chosenIndices.back());
            if (command.chosenIndices.size() >= before) break;
        }
    }
    const auto targets = battle_->aimTargets();
    if (command.phase != CommandPhase::Attack || targets.empty()) return;
    ui_.hint(KEY_R, "target");
    ui_.hint(KEY_L, "target");
    const int step = ui_.take(KEY_R, true) ? 1 : ui_.take(KEY_L, true) ? -1 : 0;
    if (!step) return;
    const int count = static_cast<int>(targets.size());
    int at = step > 0 ? -1 : count;
    for (int i = 0; i < count; ++i) if (targets[i]->id == command.aimPlayerId) at = i;
    battle_->aimAt(targets[(at + step + count) % count]->id);
}

void BattleView::submit() {
    if (!battle_->isOwnTurn() || !scene_->submit) return;
    std::string alert;
    if (const auto command = battle_->buildSubmitCommand(alert)) scene_->submit(*command);
    else if (!alert.empty()) {
        alert_ = alert;
        alertMs_ = 1500;
    }
}

void BattleView::answer(bool isBuying) {
    if (battle_->isOwnTurn() && scene_->submit) scene_->submit(battle_->buildPurchaseCommand(isBuying));
}

/** Everything that is pressed during the own turn, apart from the cards and names. */
void BattleView::drawCommand() {
    if (scene_->isReplay) return;
    const auto& board = battle_->board();
    Ui::Options options;
    options.radius = 10;
    options.sound = nullptr;
    if (isChoosing()) {
        const Side side = battle_->command().phase == CommandPhase::Attack ? board.attackSide() : board.targetSide();
        const Rect box{15 + sideX(side), 55, 310, 300};
        if (ui_.button("command", box, options, [] {})) submit();
    }
    if (battle_->isOwnTurn() && battle_->command().exchange) drawExchange();
    if (isTurnOf(CommandPhase::Purchase)) {
        const float x = 20 + sideX(board.attackSide());
        for (const bool isBuying : {true, false}) {
            Kit::Look look{color::rose, color::cream, 50, 20};
            look.frameInset = 5, look.frameWidth = 2, look.frameRadius = 15, look.padding = 15;
            const std::string id = isBuying ? "buy" : "decline";
            if (kit_.button(id, {x, isBuying ? 60.0f : 260.0f, 300, 90}, i18n_.game(isBuying ? "doBuy" : "doNotBuy"), look, true, nullptr, isBuying)) answer(isBuying);
        }
    }
    if (alertMs_ > 0) {
        const bool isDark = battle_->isDark();
        c.round({15, 180, BOARD_W - 30, 50}, 10, isDark ? color::ink : color::red);
        c.fit(i18n_.alert(alert_), {25, 180, BOARD_W - 50, 50}, {30, isDark ? color::neutral : color::roseWhisper, true});
    }
}

void BattleView::drawExchange() {
    const StatValues values = *battle_->command().exchange;
    const float left = HALF - 140;
    drawStatBar(battle_->self() ? battle_->self()->team : 0, values, left, 180);
    static constexpr struct { int amount; float y; } steps[] = {{10, 60}, {1, 120}, {-1, 240}, {-10, 300}};
    const Rules& rules = battle_->rules();
    for (const bool isMp : {true, false}) for (const auto& [amount, y] : steps) {
        const Rect box{left + (isMp ? 180 : 320), y, 120, 50};
        const bool isEnabled = isStatTransferEnabled(values.hp, isMp ? values.mp : values.cp, amount, rules.maxHp, isMp ? rules.maxMp : rules.maxCp);
        Kit::Look look{color::oliveBright, color::amberPale, 35, 10};
        look.frameInset = 4, look.frameWidth = 2, look.frameRadius = 7, look.padding = 10;
        const std::string label = (amount > 0 ? "+" : "") + std::to_string(amount);
        const auto state = kit_.button((isMp ? "mp " : "cp ") + label, box, label, look, isEnabled, nullptr);
        if (!isEnabled) c.round(box, 10, rgb(0, 128));
        else if (state) battle_->changeExchange(isMp, amount);
    }
}

void BattleView::drawGauge() {
    if (!battle_->isOwnTurn() || scene_->isReplay) return;
    const float total = battle_->turnTotalMs(), part = total > 0 ? std::clamp(battle_->turnRemainingMs() / total, 0.0f, 1.0f) : 1.0f;
    Canvas::Saved saved(c);
    constexpr float w = BOARD_W - 20;
    c.clip({0, 420, w, 20});
    c.slide(-w * (1 - part), 0);
    c.round({0, 420, w, 20}, {0, 5, 5, 0}, battle_->isTurnAlarming() ? color::red : ui_.theme.brand);
}

// The board

/** All cards share the room below the first one. */
float BattleView::cardOffset(int count, int index) { return static_cast<float>(count <= 3 ? index * 100 : index * 200 / (count - 1)); }

void BattleView::drawNameBadge(const Rect& box, const Fighter& fighter) {
    const TeamColors team = teamColors(fighter.team);
    const float radius = std::min(15.0f, box.h / 2);
    c.round(box, radius, team.ground);
    c.border(box, radius, 1, team.line);
    kit_.teamIcon(fighter.team, {box.x + 7, box.cy() - 10, 20, 20}, team.line);
    c.fit(fighter.shownName(), {box.x + 30, box.y, 220, box.h}, {20, nameColor(fighter), true});
}

void BattleView::drawBoard() {
    const auto& board = battle_->board();
    Canvas::Saved saved(c);
    c.clip({0, 0, BOARD_W, BOARD_H});
    for (const Side side : {Side::Left, Side::Right}) {
        const auto& badge = board.badges[static_cast<int>(side)];
        if (!badge) continue;
        const Rect box{30 + sideX(side), 15, 280, 30};
        if (badge->cover != CardCover::None) c.round(box, 15, faded(color::violet, 0.65f));
        if (badge->cover != CardCover::Closed) if (const auto* fighter = battle_->findFighter(badge->fighterId)) drawNameBadge(box, *fighter);
    }
    if (!board.guardian.empty()) kit_.guardianIcon(board.guardian, "large", {20 + sideX(board.attackSide()), 55, 300, 300});
    if (board.flash) {
        const Rect box{20 + sideX(*board.flash), 160, 300, 190};
        c.round(box, 10, rgb(0xc5c500));
        c.fit(i18n_.game("flash"), {box.x + 20, box.y + 45, 260, 100}, {70, color::cream, true});
    }

    struct Placed { const BoardCard* card; Side side; float y; };
    std::vector<Placed> cards;
    for (const Side side : {Side::Left, Side::Right}) {
        const auto& own = board.cards[static_cast<int>(side)];
        for (size_t i = 0; i < own.size(); ++i) cards.push_back({&own[i], side, 60 + cardOffset(static_cast<int>(own.size()), static_cast<int>(i))});
    }
    std::stable_sort(cards.begin(), cards.end(), [](const Placed& a, const Placed& b) { return a.card->key < b.card->key; });
    for (auto& [key, motion] : boardMotions_) motion.isSeen = false;
    for (const auto& [card, side, top] : cards) {
        // An attack that turns around takes longer.
        const auto known = boardMotions_.find(card->key);
        const float left = 20 + sideX(side), takes = (known != boardMotions_.end() && known->second.toX != left ? 750 : 500) * battle_->pace();
        const auto [x, y] = move(boardMotions_, card->key, left, top, takes);
        drawBoardCard(*card, side, x, y);
    }
    std::erase_if(boardMotions_, [](const auto& entry) { return !entry.second.isSeen; });

    if (board.attackPanel) drawPanel(lookOfAttackPanel(*board.attackPanel, i18n_), board.attackSide());
    if (board.defensePanel) drawPanel(lookOfDefensePanel(*board.defensePanel, i18n_), board.targetSide());
    if (board.target) kit_.icon("target", {HALF - 30, 0, 60, 60}, battle_->isDark() ? color::ink : color::hotPink, *board.target == Side::Left ? 180 : 0);
    drawBanners();
}

void BattleView::drawBoardCard(const BoardCard& card, Side side, float x, float y) {
    const auto& board = battle_->board();
    const Rect box{x, y, Kit::BUBBLE_W, Kit::BUBBLE_H};
    if (card.cover != CardCover::None) c.round(box, 5, faded(color::violet, 0.65f));
    if (card.model && card.cover != CardCover::Closed) {
        ItemDisplay display;
        display.damage = card.damage;
        display.hitRate = card.hitRate;
        display.mpBoost = card.mpBoost;
        display.cpTaken = card.cpTaken;
        display.counterCurse = card.counterCurse;
        display.isAttack = side == board.attackSide();
        if (display.isAttack && display.damage == 0 && board.attackPanel) display.damage = board.attackPanel->attack;
        Canvas::Saved saved(c);
        if (card.cover == CardCover::Opening) c.fade(easeIn(card.coverMs / (500 * battle_->pace())));
        kit_.itemBubble(x, y, *card.model, display, card.disguised);
    }
    if (const float t = card.formerMs / (750 * battle_->pace()); card.former && t < 1) {
        Canvas::Saved saved(c);
        c.fade(1 - easeIn(t));
        kit_.itemBubble(x, y, *card.former, {}, true);
    }
    if (card.glow != CardGlow::None) {
        const bool isPulse = card.glow == CardGlow::Pulse;
        const float t = card.glowMs / ((isPulse ? 1000 : 500) * battle_->pace());
        if (t < 1) c.round(box, 5, faded(isPulse && card.model ? itemColor(*card.model) : ui_.theme.page, 1 - std::fabs(2 * t - 1)));
    }
}

/** The sum of an attack or a defense under its cards. */
void BattleView::drawPanel(const PanelLook& look, Side side) {
    if (!look.valid) return;
    const Rect box{40 + sideX(side), 365, 260, 40};
    c.round(box, 10, look.bgColor);
    if (look.isFramed) c.border(box, 10, 4, elementColorRGBA(look.element));
    if (!look.element.empty()) kit_.elementIcon(look.element, {box.x + 10, box.y + 10, 20, 20});
    c.fit(look.text, {box.x + 5, box.y, 250, 40}, {28, look.fgColor, true});
}

void BattleView::drawBanners() {
    const auto& board = battle_->board();
    if (board.banner == "opening") {
        const Rect box{20, 110, BOARD_W - 40, 200};
        c.round(box, 25, ui_.theme.brand);
        c.fitRich(i18n_.game("opening"), {box.x, box.y + 30, box.w, 150}, {48, ui_.theme.mint, true}, 75);
    } else if (board.banner == "apocalypse") {
        const Rect box{20, 135, BOARD_W - 40, 150};
        c.round(box, 25, color::ink);
        c.fit(i18n_.game("tiebreak"), {box.x + 10, box.y + 15, box.w - 20, 60}, {48, color::orangeDark, true});
        c.fit(i18n_.game("tiebreakBody"), {box.x + 10, box.y + 75, box.w - 20, 60}, {48, color::pinkLight, true});
    }
    if (!board.isOver) return;
    const bool isDraw = board.winnerIds.empty();
    const Rect box{20, isDraw ? 150.0f : 60.0f, BOARD_W - 40, 100};
    c.round(box, 25, isDraw ? color::purpleBright : color::hotPink);
    if (battle_->isLastJudgment()) c.border(box, 25, 2, color::ink);
    c.fit(i18n_.game(isDraw ? "endingDraw" : "endingWin"), box.inset(10, 0), {60, isDraw ? color::lavender : color::roseWhisper, true});
    // The names move closer together when there are many.
    const float count = static_cast<float>(board.winnerIds.size()), h = std::min(30.0f, (BOARD_H - box.bottom() - 25 - 5 * count) / std::max(1.0f, count));
    float y = box.bottom() + 30;
    for (const int id : board.winnerIds) {
        if (const auto* winner = battle_->findFighter(id)) drawNameBadge({HALF - 140, y, 280, h}, *winner);
        y += h + 5;
    }
}

// Pictures over the board

void BattleView::drawCurseCard(const std::string& curse, float x, float y) {
    c.round({x, y, 280, 150}, 25, curseColor(curse));
    kit_.curseIcon(curse, "medium", {x + 110, y + 20, 60, 32});
    c.outlined(i18n_.curseName(curse), {x + 10, y + 60, 260, 80}, {60, color::text, true}, color::neutral, 1);
}

void BattleView::drawCoins(int amount, float x, float y) {
    const Rect box{x, y, 160, 160};
    c.round(box, 80, color::yellowPale);
    c.border(box, 80, 4, color::khaki);
    c.fit(fillField(i18n_.effect("cp"), "cp", std::to_string(amount)), box.inset(5, 0), {70, color::text, true});
}

/** HP, MP and CP in the colour of a team, as Exchange shows them. */
void BattleView::drawStatBar(int team, const StatValues& values, float x, float y) {
    const TeamColors colors = teamColors(team);
    const Rect box{x, y, 440, 50};
    c.round(box, {25, 0, 0, 25}, colors.ground);
    c.round(box, {25, 0, 0, 25}, colors.line);
    c.round(box.inset(1), {24, 0, 0, 24}, colors.ground);
    const struct { const char* name; int value; float label, number; } stats[] = {{"hp", values.hp, 10, 70}, {"mp", values.mp, 150, 205}, {"cp", values.cp, 280, 340}};
    for (const auto& stat : stats) {
        c.text(i18n_.game(stat.name), {x + stat.label, y, 60, 50}, {30, color::slate, true, Align::Right});
        c.text(std::to_string(stat.value), {x + stat.number, y, 70, 50}, {digitSize(40, stat.value), color::text, true, Align::Right});
    }
}

void BattleView::drawEffect(const PlayingEffect& effect) {
    // The times are those of the original, and a mod can make all of them shorter.
    const float ms = effect.elapsedMs / battle_->pace(), delay = effect.delayMs / battle_->pace(), side = sideX(effect.side), x = 30 + side;
    const auto word = [&](const std::string& key) { return i18n_.effect(key); };
    const std::string& kind = effect.kind;
    Canvas::Saved saved(c);
    c.slide(0, 0); // what moves does not snap to whole pixels

    if (kind == "outcome") {
        const bool isHit = effect.text == "hit", isDark = effect.text == "darkcloud";
        const float left = 30 + sideX(Side::Right);
        c.clip({left, 55, 280, 100});
        const Rect box{left, 55 + (isHit || isDark ? -50 : 50) * (1 - easeOut(ms / 250)), 280, 100};
        const uint32_t ink = isHit ? color::redDark : isDark ? rgb(0xffeeff) : color::text;
        c.round(box, 25, isHit ? rgb(0xffcccc) : isDark ? rgb(0xaa55cc) : color::yellowWhisper);
        if (!isDark) c.border(box, 25, 2, ink);
        c.fit(word(effect.text), box.inset(10, 0), {70, ink, true});
    } else if (kind == "word") {
        uint32_t ground = rgb(0x008888), ink = rgb(0xddeeee);
        const std::string& name = effect.text;
        const bool isPoor = name == "poor", isFramed = isPoor || name == "safe";
        if (name == "bounce") ground = rgb(0xeebb00), ink = color::cream;
        else if (name == "reflect") ground = rgb(0xff3399), ink = rgb(0xffeeff);
        else if (name == "block") ground = color::green, ink = color::mint;
        else if (name == "safe") ground = color::mint, ink = color::green;
        else if (isPoor) ground = color::cream, ink = color::rose;
        const float top = isPoor ? 200 : 130, start = isPoor ? 150 : 180;
        const Rect box{x, mix(start, top, easeOut(ms / 250)), 280, 150};
        c.round(box, 25, ground);
        if (isFramed) c.border(box, 25, 5, ink);
        c.fit(word(name), box.inset(10, 0), {80, ink, true});
    } else if (kind == "damage") {
        c.clip({x, 130, 280, 150});
        const float y = 130 - 150 * (1 - easeOut(ms / (effect.isDark ? 500 : 150)));
        c.round({x, y, 280, 150}, 25, effect.isDark ? rgb(0xaa55cc) : color::text);
        c.outlined(std::to_string(effect.amount), {x, y, 280, 120}, {100, color::redDark, true}, color::neutral, 1);
        c.outlined(word("damage"), {x + 20, y + 100, 240, 50}, {32, color::redDark, true, Align::Right}, color::neutral, 1);
    } else if (kind == "stat") {
        const float y = mix(130, 80, easeOut(ms / 1000));
        if (effect.text == "cp") drawCoins(effect.amount, x + 60, y);
        else {
            const bool isHp = effect.text == "hp";
            c.round({x, y, 280, 150}, 25, isHp ? color::greenBright : color::periwinkle);
            c.fit(fillField(word(effect.text), effect.text, std::to_string(effect.amount)), {x + 10, y, 260, 150}, {80, isHp ? color::mint : color::lavender, true});
        }
    } else if (kind == "coins" || kind == "item") {
        // An item and its price pass each other. Without another prophet they only move up or down.
        const bool isItem = kind == "item", isStill = effect.fromSide == effect.toSide;
        const float start = isItem ? (effect.isAlone ? 260 : 160) : (effect.isAlone ? 125 : 225);
        const float end = !isStill ? start : isItem ? (effect.isAlone ? 160 : 260) : effect.isAlone ? 125 : 100;
        const float t = easeOut(ms / 750), left = mix(sideX(effect.fromSide), sideX(effect.toSide), t), y = mix(start, end, t);
        if (!isItem) drawCoins(effect.amount, 90 + left, y);
        else if (effect.model) kit_.itemBubble(20 + left, y, *effect.model);
    } else if (kind == "exchange") {
        // The values before, an arrow, and the values after
        drawStatBar(effect.team, effect.before, HALF - 140, 180);
        if (ms >= 500) c.sprite("icons/swap", {HALF + 10, 230, 140, 70}, color::oliveBright);
        if (ms >= 1000) drawStatBar(effect.team, effect.after, HALF - 140, 300);
    } else if (kind == "purchase") {
        const Rect box{20 + side, effect.isBought ? 60.0f : 260.0f, 300, 90};
        c.round(box, 20, color::rose);
        kit_.frame(box, 20, 5, 2, color::cream);
        c.fit(i18n_.game(effect.isBought ? "doBuy" : "doNotBuy"), box.inset(15, 0), {50, color::cream, true});
    } else if (kind == "removal") {
        const int count = static_cast<int>(effect.models.size());
        const float fall = 90 * easeIn(ms / 500) * (effect.isOffering ? -1 : 1);
        for (int i = 0; i < count; ++i) if (effect.models[i]) {
            Canvas::Saved window(c);
            const Rect box{20 + side, 60 + cardOffset(count, i), 300, 90};
            c.clip(box);
            if (std::fabs(fall) < 89) kit_.itemBubble(box.x, box.y + fall, *effect.models[i]);
        }
    } else if (kind == "curse") {
        c.clip({x, 80, 280, 200});
        const float t = ms / 750;
        drawCurseCard(effect.curse, x, 80 + (t < 2 / 3.0f ? mix(-150, 50, easeOut(t * 1.5f)) : mix(50, 0, easeIn((t - 2 / 3.0f) * 3))));
    } else if (kind == "disease") {
        drawCurseCard(effect.curse, x, mix(80, 130, easeIn(ms / 750)));
    } else if (kind == "disease-worse") {
        // The next stage pushes the old one down.
        c.clip({x, 130, 280, 150});
        const float t = ms < delay ? 0 : easeOut((ms - delay) / 500);
        drawCurseCard(effect.curse, x, 130 + 150 * t);
        if (t > 0) drawCurseCard(effect.curse2, x, 130 - 150 * (1 - t));
    } else if (kind == "heaven") {
        // The curse opens like a gate, with the ascension behind it.
        c.clip({x, 130, 280, 150});
        const float t = ms < delay ? 0 : std::min(1.0f, (ms - delay) / 750);
        if (t > 0) {
            c.round({x + 2, 132, 276, 146}, 25, color::redBright);
            c.fit(word("upgradeHeaven"), {x + 12, 130, 256, 150}, {80, color::roseWhisper, true});
        }
        for (const bool isLower : {false, true}) if (t < 1) {
            Canvas::Saved half(c);
            const float move = (isLower ? 75 : -75) * t;
            c.clip({x, 130 + (isLower ? 75.0f : 0.0f) + move, 280, 75});
            drawCurseCard(effect.curse, x, 130 + move);
        }
    } else if (kind == "curses-removed") {
        c.clip({x, 55, 280, 280});
        for (size_t i = 0; i < effect.curses.size(); ++i) {
            const float t = (ms - static_cast<float>(i) * 500) / 1500;
            if (t >= 0 && t < 1) drawCurseCard(effect.curses[i], x, 55 + mix(130, -150, easeIn(t)));
        }
    } else if (kind == "guardian") {
        const Rect box{20 + side, 55, 300, 300};
        c.clip(box);
        const float dy = effect.move == "arrives" ? 300 * (1 - easeOut(ms / 2000)) : effect.move == "leaves" ? 300 * easeIn(ms / 1000) : 0;
        const float dx = effect.move == "attacks" ? -300 * (1 - easeOut(ms / 500)) : 0;
        kit_.guardianIcon(effect.guardian, "large", box.moved(dx, dy));
    } else if (kind == "confusion") {
        const float t = ms / 1000, quarter = std::clamp(t, 0.0f, 1.0f) * 4;
        const float y = quarter < 1 ? mix(130, 60, easeOut(quarter)) : quarter < 2 ? mix(60, 130, easeIn(quarter - 1)) : quarter < 3 ? mix(130, 200, easeOut(quarter - 2)) : mix(200, 130, easeIn(quarter - 3));
        const Rect box{x, y, 280, 150};
        c.round(box, 25, color::orange);
        c.border(box.inset(10), 15, 10, color::peach);
        c.border(box.inset(30), 10, 10, color::peach);
        c.border(box.inset(50), 5, 10, color::peach);
        c.outlined(word("confusion"), box.inset(10, 0), {80, color::text, true}, color::peach, 1);
    } else if (kind == "redraw") {
        const Rect box{x, 105, 280, 200};
        const float open = easeIn(ms / 1000);
        c.clip({x, box.cy() - 100 * open, 280, 200 * open});
        c.round(box, 25, color::peach);
        c.border(box, 25, 10, color::orange);
        c.outlined(word("redraw"), box.inset(10, 0), {60, color::cream, true}, color::orange, 1);
    } else if (kind == "death") {
        c.clip({20 + side, 55, 300, 300});
        const float y = 55 + mix(100, -200, easeIn(ms / 2500));
        c.round({20 + side, y, 300, 200}, 25, color::redBright);
        c.outlined(word("die"), {30 + side, y, 280, 200}, {100, color::roseWhisper, true}, color::text, 1);
    } else if (kind == "cup-game") {
        // Which game of a tournament begins: its round, and how often each of the two has won
        const Rect box{20, 135, BOARD_W - 40, 150};
        const int matches = 1 << std::clamp(effect.round - 1, 0, 10);
        const auto words = [&](const char* key) { return i18n_.text("mod:tournament", key); };
        c.round(box, 25, ui_.theme.brand);
        float y = box.cy() - (effect.isAlone ? 69 : 46);
        c.fit(words(matches == 1 ? "final" : matches == 2 ? "semiFinals" : matches == 4 ? "quarterFinals" : "firstRound"), {30, y, BOARD_W - 60, 46}, {40, ui_.theme.mint, true});
        const RichLine score{{effect.names[0] + " ", ui_.theme.mint, true}, {std::to_string(effect.amount), color::yellowPale, true}, {" : ", ui_.theme.mint, true},
            {std::to_string(effect.amount2), color::yellowPale, true}, {" " + effect.names[1], ui_.theme.mint, true}};
        float size = 40;
        while (size > 11 && c.width(score, size, true) >= BOARD_W - 60) size -= 1;
        c.rich(score, {30, y + 46, BOARD_W - 60, 46}, {size, ui_.theme.mint, true});
        if (effect.isAlone) c.fit(words("switched"), {30, y + 92, BOARD_W - 60, 46}, {40, ui_.theme.mint, true});
    }
}

// The hand

/** The words under a card. During the own turn they tell what the card would do now. */
std::optional<BattleView::Label> BattleView::labelOf(const HandCard& card, bool isTrade) const {
    const ItemDefinition& item = *card.shown();
    const auto& command = battle_->command();
    const auto& hand = battle_->hand();
    std::vector<const ItemDefinition*> chosen;
    for (const int index : command.chosenIndices) {
        const HandCard* other = index == -1 ? (battle_->tradeCard() ? &*battle_->tradeCard() : nullptr) : index < static_cast<int>(hand.size()) ? &hand[index] : nullptr;
        if (other && other->shown()) chosen.push_back(other->shown());
    }
    const uint32_t ink = itemColor(item);
    const auto fill = [&](const char* key, const char* field, int value) { return fillField(i18n_.game(key), field, std::to_string(value)); };
    const auto plain = [&](std::string text) { return Label{std::move(text), ink, color::mintPale, 0}; };

    if (isChoosing() && !chosen.empty() && chosen[0]->ability == "sell") {
        if (item.price <= 0) return std::nullopt;
        return Label{fill("priceCP", "price", item.price), color::text, color::yellowPale, color::khaki};
    }
    if (item.ability == "cutCost" && getCommandDiscardMode(isChoosing(), chosen) && chosen[0] != &item) return Label{i18n_.game("cutCost"), color::lavender, color::periwinkle, 0};

    const bool isPlain = item.category == "weapons" || item.category == "miracles";
    if (isChoosing() && battle_->canChooseHandCard(isTrade ? -1 : static_cast<int>(&card - hand.data()))) {
        if (command.phase == CommandPhase::Defense) {
            if (command.incoming && !command.incoming->items.empty()) {
                const DefensePanel answer = makeDefensePanel({&item}, *command.incoming);
                if (!answer.response.empty()) {
                    const PanelLook look = lookOfDefensePanel(answer, i18n_);
                    return Label{look.text, look.fgColor, look.bgColor, 0};
                }
            }
            if (isPlain && item.defense > 0) return plain(fill("def", "def", item.defense));
        } else if ((item.category == "armor" || item.category == "sundries") && item.attack > 0 && battle_->board().attackPanel && battle_->board().attackPanel->canHurt()) {
            return plain(i18n_.formatAttackSummary(item.attack, 0, item.isPlusAttack)); // armour that adds to the attack
        }
    }
    if (isPlain) {
        if (item.attack <= 0) return std::nullopt;
        return plain(i18n_.formatAttackSummary(item.attack, item.hitRate, item.isPlusAttack));
    }
    if (item.category != "armor" || item.defense <= 0) return std::nullopt;
    return plain(fill("def", "def", item.defense));
}

/** The two flaps over an empty place. They move out of it when a gift arrives. */
void BattleView::drawGift(float x, float y, float open) {
    Canvas::Saved saved(c);
    c.clip({x, y, 80, 80});
    for (const bool isLower : {false, true}) {
        const Rect flap{x, y + (isLower ? 40 + 40 * open : -40 * open), 80, 40};
        c.rect(flap, ui_.theme.page);
        c.border(flap.inset(2), 0, 1, color::mintPale);
    }
}

void BattleView::drawTile(const HandCard& card, int slot, float x, float y) {
    const bool isTrade = slot < 0;
    if (!card.model) return drawGift(x, y, 0);
    const ItemDefinition& shown = *card.shown();
    const bool canChoose = isChoosing() && !scene_->isReplay && battle_->canChooseHandCard(slot), isDisabled = isChoosing() && !scene_->isReplay && !canChoose;
    if (card.cover == CardCover::None) if (const auto label = labelOf(card, isTrade)) {
        const Rect box{x, y + 78, 80, 22};
        c.round(box, {0, 0, 8, 8}, label->ground);
        if (label->edge) {
            c.round(box, {0, 0, 8, 8}, label->edge);
            c.round(box.inset(1), {0, 0, 7, 7}, label->ground);
        }
        c.fit(label->text, {x + 1, y + 81, 78, 21}, {18, label->color, true});
    }
    const Rect face{x, y, 80, 80};
    Ui::Options options;
    options.sound = nullptr;
    options.isReading = true;
    options.isTinted = canChoose;
    options.isPreferred = canChoose;
    const auto state = ui_.button(isTrade ? "trade" : "card " + std::to_string(card.key), face, options, [&] {
        kit_.itemArt(*card.model, face);
        if (card.fake) {
            float& ms = fadingMs_[card.key];
            ms = card.isWaking ? ms + ui_.dt() : 0;
            const float seen = 1 - easeIn(ms / (500 * battle_->pace()));
            kit_.itemArt(*card.fake, face, seen);
            c.sprite("items/fake", face, faded(color::white, 0.5f * seen));
        }
        if (card.used) {
            const Rect mark{x + 58, y + 2, 20, 20};
            c.round(mark, 5, ui_.theme.page);
            kit_.icon("selection", mark, color::mintPale);
        }
        if (card.isChosen) c.border(face, 0, 5, color::mintPale);
        if (isDisabled) c.rect(face, rgb(0, 128));
    });
    if (state && canChoose) battle_->toggleHandCard(slot);
    if (state.isOver && canChoose) ui_.hint(KEY_CONFIRM, card.isChosen ? "close" : "selection");
    if (card.cover != CardCover::Closed) {
        const auto* self = battle_->self();
        const ItemDefinition* item = (self && self->dead) || battle_->isOver() ? card.model : &shown;
        explain(state, [this, item] { kit_.itemBubble(0, 0, *item); });
    }
    if (card.cover == CardCover::None) openingMs_.erase(card.key);
    else drawGift(x, y, card.cover == CardCover::Opening ? easeOut((openingMs_[card.key] += ui_.dt()) / (250 * battle_->pace())) : 0);
}

void BattleView::drawHand() {
    const auto& hand = battle_->hand();
    const int count = static_cast<int>(hand.size());
    // A hand of more than two full rows gets smaller cards, and so more in a row.
    int rows = 2, columns = COLUMNS;
    while (columns * rows < count) columns = COLUMNS * ++rows / 2;
    const int used = static_cast<int>(std::count_if(hand.begin(), hand.end(), [](const HandCard& card) { return card.used; }));

    struct Placed { int slot; float x, y, lift; };
    std::vector<Placed> cards;
    for (auto& [key, motion] : handMotions_) motion.isSeen = false;
    int usedBefore = 0;
    for (int i = 0; i < count; ++i) {
        // Used miracles fill the last places, whatever the size of the hand.
        const int place = hand[i].used ? rows * columns - used + usedBefore++ : i;
        const float left = static_cast<float>(place % columns) * 82, top = static_cast<float>(place / columns) * 102;
        const auto [x, y] = move(handMotions_, hand[i].key, left, top, 500);
        cards.push_back({i, x, y, std::fabs(x - left) + std::fabs(y - top)});
    }
    std::erase_if(handMotions_, [](const auto& entry) { return !entry.second.isSeen; });
    // Cards pass over empty places, and moving cards over those that stay.
    std::stable_sort(cards.begin(), cards.end(), [&](const Placed& a, const Placed& b) {
        const bool isFilledA = hand[a.slot].model != nullptr, isFilledB = hand[b.slot].model != nullptr;
        return isFilledA != isFilledB ? isFilledB : a.lift < b.lift;
    });
    Canvas::Saved saved(c);
    c.clip({10, 367, COLUMNS * 82, 293});
    c.translate(10, 455);
    if (rows > 2) c.resize(2.0f / static_cast<float>(rows));
    for (const auto& card : cards) drawTile(hand[card.slot], card.slot, card.x, card.y);
}

// The prophets

void BattleView::drawRoster() {
    const auto& fighters = battle_->fighters();
    const float count = static_cast<float>(fighters.size());
    if (count > 0) {
        // Up to nine rows keep their size, and more share the same height.
        const float unit = std::min(1.0f, 360 / (40 * count)), gap = std::max(0.0f, std::trunc((360 - 40 * unit * count) / (count + 1)));
        float y = gap;
        for (const auto& fighter : fighters) {
            Canvas::Saved saved(c);
            c.translate(BOARD_W, 0);
            drawFighter(fighter, y, unit);
            y += 40 * unit + gap;
        }
    }
    const Rect box{955, 360, 300, 40};
    Ui::Options options;
    options.radius = 10;
    if (ui_.button("miracles", box, options, [&] {
        c.round(box, 10, color::neutral);
        c.border(box, 10, 2, color::slate);
        kit_.icon("miracles", {box.x + 10, box.y + 5, 30, 30}, color::slate);
        c.fit(i18n_.game("usedMiracles"), {box.x + 50, box.y, 240, 40}, {30, color::slate, false, Align::Left});
    })) toggleTable(Table::Miracles);
}

void BattleView::drawFighterName(const Fighter& fighter, float unit, float width, bool hasRealName) {
    const TeamColors team = teamColors(fighter.team);
    const Rect box{0, 0, width * unit, 40 * unit};
    const std::array<float, 4> outer{20 * unit, 0, 0, 20 * unit}, inner{20 * unit - 1, 0, 0, 20 * unit - 1};
    c.round(box, outer, team.line);
    c.round(box.inset(1), inner, team.ground);
    kit_.teamIcon(fighter.team, {7 * unit, 10 * unit, 20 * unit, 20 * unit}, team.line);
    const std::string& name = hasRealName ? fighter.name : fighter.shownName();
    uint32_t ink = hasRealName ? color::brand : nameColor(fighter);
    if (fighter.dead && !hasRealName) ink = faded(color::text, 0.4f);
    const Rect place{30 * unit, 0, NAME_W * unit, 40 * unit};
    const float size = c.fitted(name, 25 * unit, true, place.w);
    Canvas::Saved saved(c);
    c.clip(place);
    c.text(name, place, {size, ink, true});
    // A computer plays for somebody who left.
    if (fighter.isBot && !fighter.dead && !fighter.userId.empty()) {
        const float w = std::min(place.w, c.width(name, size, true));
        c.rect({place.cx() - w / 2, place.cy() + size * 0.46f, w, std::max(1.0f, size * 0.07f)}, color::red);
    }
}

/** Every curse has its own place under the values. The stages of the disease share the first, and curses of mods lie before it. */
static int cursePlace(const std::string& curse, const Fighter& fighter, const std::string& disease) {
    static const std::vector<std::string> places{"fog", "flash", "dream", "darkcloud"};
    if (curse == disease) return 0;
    const auto known = std::find(places.begin(), places.end(), curse);
    if (known != places.end()) return static_cast<int>(known - places.begin()) + 1;
    int added = 0;
    for (const auto& other : fighter.curses) {
        if (other == curse) break;
        if (other != disease && std::find(places.begin(), places.end(), other) == places.end()) ++added;
    }
    return -1 - added;
}

void BattleView::drawFighter(const Fighter& fighter, float y, float u) {
    c.translate(0, y);
    const std::string id = "fighter " + std::to_string(fighter.id) + " ";
    Ui::Options small;
    small.radius = 5;
    small.sound = nullptr;
    small.isTinted = false;
    small.isReading = true;
    if (table == Table::Miracles) {
        drawFighterName(fighter, u, NAME_W + 35, false);
        const auto& miracles = fighter.usedMiracles;
        const float room = 180 * u, count = static_cast<float>(miracles.size());
        for (size_t i = 0; i < miracles.size(); ++i) {
            const float index = static_cast<float>(i), left = (NAME_W + 35) * u + std::min(index * 40 * u, count > 1 ? std::floor(room * index / (count - 1)) : 0);
            const Rect box{left, 0, 40 * u, 40 * u};
            kit_.itemArt(*miracles[i], box);
            explain(ui_.area(id + "miracle " + std::to_string(i), box, small), [this, item = miracles[i]] { kit_.itemBubble(0, 0, *item); });
        }
        return;
    }
    if (table == Table::Rating && fighter.hasRating) {
        // The end of a duel tells who the other prophet really was.
        drawFighterName(fighter, u, ROW_W, true);
        const int gain = fighter.ratingGain;
        c.text(std::to_string(BASE_RATING + fighter.rating), {(NAME_W + 45) * u, 0, 90 * u, 40 * u}, {25 * u, color::blue, true});
        c.text(gain > 0 ? "+" + std::to_string(gain) : gain == 0 ? "±0" : std::to_string(gain), {(NAME_W + 135) * u, 0, 60 * u, 40 * u}, {25 * u, gain > 0 ? color::greenBright : gain < 0 ? color::redDark : color::text, true});
        return;
    }
    const std::array<float, 4> radii{20 * u, 0, 0, 20 * u};
    const Rect row{0, 0, ROW_W * u, 40 * u};
    if (fighter.isHidden()) c.round(row, radii, faded(color::violet, 0.65f));
    if (fighter.fog != FogState::Closed) {
        drawFighterName(fighter, u, ROW_W, false);
        const float seen = fighter.dead ? 0.4f : 1;
        const struct { const char* name; int value; float label, number; } stats[] = {{"hp", fighter.stats.hp, 25, 55}, {"mp", fighter.stats.mp, 85, 115}, {"cp", fighter.stats.cp, 140, 170}};
        for (const auto& stat : stats) {
            c.text(i18n_.game(stat.name), {(NAME_W + stat.label) * u, 0, 30 * u, 26 * u}, {14 * u, color::slate, true, Align::Right});
            c.text(std::to_string(stat.value), {(NAME_W + stat.number) * u, 0, 30 * u, 26 * u}, {digitSize(20, stat.value) * u, faded(color::text, seen), true, Align::Right});
        }
    }
    // Whoever can be aimed at is a button, under what explains itself.
    const bool canAim = isTurnOf(CommandPhase::Attack) && !scene_->isReplay && battle_->canAimAt(fighter);
    if (canAim) {
        Ui::Options options;
        options.radius = 20 * u;
        options.sound = nullptr;
        const auto state = ui_.area(id + "aim", row, options);
        if (state.isOver) c.round(row, radii, rgb(state.isDown ? 0 : 0xffffff, 64));
        if (state.isOver) ui_.hint(KEY_CONFIRM, "target");
        if (state) battle_->aimAt(fighter.id);
    }
    if (fighter.fog == FogState::Closed) return;
    const std::string disease = fighter.disease(battle_->rules());
    for (const auto& curse : fighter.curses) {
        const Rect box{(NAME_W + 59 + 29 * static_cast<float>(cursePlace(curse, fighter, disease))) * u, 24 * u, 30 * u, 16 * u};
        kit_.curseIcon(curse, "small", box);
        explain(ui_.area(id + curse, box, small), [this, curse] { kit_.curseBubble(0, 0, curse); });
    }
    if (!fighter.guardian.empty()) {
        const Rect box{ROW_W * u, 0, 50 * u, 40 * u};
        kit_.guardianIcon(fighter.guardian, "small", box);
        explain(ui_.area(id + "guardian", box, small), [this, guardian = fighter.guardian] { kit_.guardianBubble(0, 0, guardian); });
    }
    if (fighter.confusionCount > 0) {
        c.rect({20 * u, 0, (ROW_W - 20) * u, 3}, color::orange);
        c.rect({20 * u, 40 * u - 3, (ROW_W - 20) * u, 3}, color::orange);
        c.rect({ROW_W * u - 3, 0, 3, 40 * u}, color::orange);
        c.arc(20 * u, 20 * u, 20 * u, 3, 180, 360, color::orange);
    }
}

} // namespace gf

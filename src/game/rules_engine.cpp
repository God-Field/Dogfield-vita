#include "rules_engine.hpp"
#include "content.hpp"
#include <algorithm>
#include <set>
#include <stdexcept>

namespace gf {

// Whether a pattern names a card: its key, everything in a category or mod like "weapons/*", or "*" for all.
static bool matchesCard(const std::string& pattern, const ItemDefinition& card) {
    if (pattern == "*" || pattern == card.key) return true;
    if (!pattern.ends_with("/*")) return false;
    const std::string group = pattern.substr(0, pattern.size() - 2);
    return group == card.category || group == card.shownCategory() || group == card.key.substr(0, card.key.find('/'));
}

std::optional<bool> listsCard(const std::vector<std::string>& patterns, const ItemDefinition& card) {
    std::optional<bool> isListed;
    for (const auto& pattern : patterns) {
        const bool isOut = pattern.starts_with("!");
        if (matchesCard(isOut ? pattern.substr(1) : pattern, card)) isListed = !isOut && isListed.value_or(true);
    }
    return isListed;
}

std::string combineElements(const std::string& left, const std::string& right) {
    if (left == right) return left;
    if (left.empty() || right.empty() || left == "darkness" || right == "darkness") return "";
    if (left == "light") return right;
    if (right == "light") return left;
    return "";
}

std::string getSharedElement(const std::vector<const ItemDefinition*>& items) {
    if (items.empty()) return "";
    std::string elem = items[0]->element;
    for (size_t i = 1; i < items.size(); ++i) {
        elem = combineElements(elem, items[i]->element);
    }
    return elem;
}

std::string getAttackElement(const std::vector<const ItemDefinition*>& items) {
    if (items.empty()) return "";
    std::string elem = items[0]->element;
    for (size_t i = 1; i < items.size(); ++i) {
        const auto* item = items[i];
        if (item->ability == "filterAtkElement") {
            elem = "";
        } else if (item->ability == "setElement") {
            elem = item->element;
        } else if (item->ability == "cutCost") {
            // no-op
        } else {
            elem = combineElements(elem, item->element);
        }
    }
    return elem;
}

int calculateMpCost(const std::vector<const ItemDefinition*>& items) {
    if (items.empty()) return 0;
    const auto& a = items[0]->ability;
    if (a == "discard" || a == "sacrifice" || a == "sell" || a == "addItem") return 0;
    int cost = 0;
    for (size_t i = 0; i < items.size(); ++i) {
        bool nextIsCut = (i + 1 < items.size() && items[i + 1]->ability == "cutCost");
        if (items[i]->category == "miracles" && !nextIsCut) {
            cost += items[i]->cost;
        }
    }
    return cost;
}

int calculateAttackDamage(const std::vector<const ItemDefinition*>& items, int overrideAttack) {
    if (items.empty()) return overrideAttack;
    int attack = overrideAttack > 0 ? overrideAttack : items[0]->attack;
    for (size_t i = 1; i < items.size(); ++i) {
        if (items[i]->ability == "doubleAtk") attack *= 2;
        else if (items[i]->ability != "cutCost") attack += items[i]->attack;
    }
    return attack;
}

int clampStat(int value, int maximum) {
    if (value < 0) return 0;
    if (value > maximum) return maximum;
    return value;
}

int changeHp(int hp, int amount, const Rules& rules) {
    return clampStat(hp + amount, rules.maxHp);
}

void changeMp(int& hp, int& mp, int amount, const Rules& rules) {
    int next = mp + amount;
    if (next < 0) {
        hp = clampStat(hp + next, rules.maxHp);
        mp = 0;
    } else {
        mp = clampStat(next, rules.maxMp);
    }
}

void changeCp(int& hp, int& mp, int& cp, int amount, const Rules& rules) {
    int next = cp + amount;
    if (next < 0) {
        changeMp(hp, mp, next, rules);
        cp = 0;
    } else {
        cp = clampStat(next, rules.maxCp);
    }
}

StatTransfer transferStat(int hp, int target, int amount, int maxHp, int maxTarget) {
    int moved = 0;
    if (amount > 0) {
        moved = std::max(0, std::min({amount, hp, maxTarget - target}));
    } else {
        moved = -std::max(0, std::min({-amount, target, maxHp - hp}));
    }
    return {hp - moved, target + moved};
}

bool isStatTransferEnabled(int hp, int target, int amount, int maxHp, int maxTarget) {
    if (amount > 0 && (hp <= 0 || target >= maxTarget)) return false;
    if (amount < 0 && (target <= 0 || hp >= maxHp)) return false;
    return true;
}

bool isMildCurse(const std::string& curseName) {
    if (const auto* added = findAdded(addedContent().curses, curseName)) return added->isMild;
    return curseName == "cold" || curseName == "fever" || curseName == "fog" || curseName == "flash";
}

bool isVisibleStatusEffect(const std::string& curseName, const Rules& rules) {
    for (const auto& d : rules.diseases) {
        if (d.id == curseName) return true;
    }
    return false;
}

std::string findVisibleStatusEffect(const std::set<std::string>& curses, const Rules& rules) {
    for (const auto& c : curses) {
        if (isVisibleStatusEffect(c, rules)) return c;
    }
    return "";
}

bool isRemovalAction(const std::string& ability) {
    return ability == "discard" || ability == "sacrifice" || ability == "sell";
}

bool hasAttackValue(const std::vector<const ItemDefinition*>& items, int attackOverride) {
    if (items.empty()) return false;
    const auto* firstAttack = items[0];
    return attackOverride > 0 || firstAttack->attack > 0 || firstAttack->category == "weapons";
}

static bool isAttackItem(const ItemDefinition& item) {
    return item.attack > 0 || item.category == "weapons";
}

static std::string aimOf(const ItemDefinition& card) {
    if (card.hitRate > 0) return "enemies";
    if (card.isDirectTargetCommand()) return "target";
    return "self";
}

static bool isAloneItem(const ItemDefinition& item) {
    return item.category == "trade" || item.ability == "callPhenomenon" || item.ability == "addItem";
}

bool goesAlong(const ItemDefinition& first, const ItemDefinition& added) {
    if (isAloneItem(first) || isAloneItem(added)) return false;
    if (isAttackItem(first)) return isAttackItem(added) || added.isPlusAttack;
    return !isAttackItem(added) && added.isItemTargetingCommand() && aimOf(first) == aimOf(added);
}

static bool isNonTargetAction(const std::string& ability) {
    return ability == "revive" || ability == "attractDanger";
}

bool canApplyCommand(
    const std::vector<const ItemDefinition*>& selected,
    const ItemDefinition& candidate,
    const CommandSelectionContext& context)
{
    if (context.mode == CommandMode::Defense) {
        if (context.hasFlashCurse && !selected.empty()) return false;
        if (!selected.empty() && selected.back()->category == "miracles" && candidate.ability == "cutCost") return true;
        if (!context.incomingAttack.has_value() || context.incomingAttack->items.empty()) return false;

        const auto& attacks = context.incomingAttack->items;
        const auto* firstAttack = attacks[0];
        if (candidate.defendsAgainst && !listsCard(*candidate.defendsAgainst, *firstAttack).value_or(false)) return false;

        std::string category = (firstAttack->ability == "categoryWeapons") ? "weapons" : firstAttack->category;
        std::string element = (!selected.empty() && selected[0]->ability == "filterAtkElement")
            ? ""
            : getAttackElement(attacks);

        std::string candidateResp = candidate.getWeaponResponseAction(category, element);
        if (!candidateResp.empty()) {
            return selected.empty() || selected.back()->ability == "filterAtkElement";
        }
        for (const auto* item : selected) {
            if (!item->getWeaponResponseAction(category, element).empty()) {
                return false;
            }
        }
        if (candidate.defendsAgainst) return true;
        if (!context.incomingAttack->hasAttackValue || !(candidate.defense > 0 || candidate.category == "armor")) {
            return false;
        }
        if (candidate.ability == "filterAtkElement") {
            return selected.empty() || selected.back()->ability == "filterAtkElement";
        }
        return candidate.matchesCommandElement(element);
    }

    if (selected.empty()) return candidate.isItemTargetingCommand();
    const auto* initial = selected[0];
    if (initial->ability == "discard" || initial->ability == "sacrifice") {
        return candidate.category != "weapons" && !isNonTargetAction(candidate.ability);
    }
    if (initial->ability == "sell") {
        return selected.size() == 1
            && !context.candidateHasSelectionOverlay
            && candidate.ability != "discard"
            && candidate.ability != "sacrifice";
    }
    bool isPartner = false;
    for (const auto* card : selected) {
        const auto isListed = listsCard(candidate.combinesWith, *card);
        if (isListed == false) return false;
        if (isListed) isPartner = true;
    }
    if (isPartner && goesAlong(*initial, candidate)) return true;
    if (selected.back()->category == "miracles" && candidate.ability == "cutCost") return true;
    return candidate.isPlusAttack && initial->category == "weapons" && initial->hitRate == 0;
}

std::string findDefenseResponse(
    const std::vector<const ItemDefinition*>& selected,
    const std::string& attackCategory,
    const std::string& attackElement)
{
    for (const auto* item : selected) {
        std::string resp = item->getWeaponResponseAction(attackCategory, attackElement);
        if (!resp.empty()) return resp;
    }
    return "";
}

bool getCommandDiscardMode(bool hasActionControl, const std::vector<const ItemDefinition*>& selected) {
    if (!hasActionControl || selected.empty() || isRemovalAction(selected[0]->ability)) return false;
    for (const auto* item : selected) {
        if (item->category == "miracles") return true;
    }
    return false;
}

bool isDiscardOrSaleCommand(
    const std::vector<const ItemDefinition*>& selected,
    const ItemDefinition& candidate,
    const CommandSelectionContext& context)
{
    auto trial = selected;
    while (!canApplyCommand(trial, candidate, context)) {
        if (trial.empty()) return false;
        if (trial.size() == 1 && isRemovalAction(trial[0]->ability)) return false;
        trial.pop_back();
    }
    return true;
}

std::string validateItemAction(
    const std::vector<const ItemDefinition*>& models,
    int availableMp,
    CommandMode mode,
    bool hasSpecialItemCommand)
{
    if (availableMp < calculateMpCost(models)) return "miracles";
    if (mode == CommandMode::Normal) {
        if (models.empty()) {
            if (hasSpecialItemCommand) return "pray";
        } else {
            const auto& action = models[0]->ability;
            if ((action == "discard" || action == "sacrifice") && models.size() < 2) return action;
            if (action == "sell" && models.size() != 2) return "sell";
        }
    }
    return "";
}

nlohmann::json createCommandPayload(const CommandPayloadInput& input) {
    nlohmann::json cmd = nlohmann::json::object();
    if (!input.itemIds.empty()) cmd["itemIds"] = input.itemIds;
    if (input.mp.has_value()) cmd["mp"] = *input.mp;
    if (input.cp.has_value()) cmd["cp"] = *input.cp;
    if (input.targetPlayerId.has_value()) cmd["targetPlayerId"] = *input.targetPlayerId;
    if (input.bought.has_value()) cmd["bought"] = *input.bought;
    return cmd;
}

std::string AttackPanel::element() const {
    if (isFiltered || items.empty()) return "";
    return getAttackElement(items);
}

bool AttackPanel::canHurt() const {
    return hasAttackValue(items, attack);
}

AttackPanel makeAttackPanel(const std::vector<const ItemDefinition*>& items, bool isFiltered, int attack, int hitRate) {
    AttackPanel p;
    if (items.size() >= 2 && items[0]->ability == "callPhenomenon") {
        p.items.assign(items.begin() + 1, items.end());
    } else {
        p.items = items;
    }
    p.isFiltered = isFiltered;
    p.attack = attack;
    p.hitRate = hitRate;
    return p;
}

DefensePanel makeDefensePanel(const std::vector<const ItemDefinition*>& items, const AttackPanel& attack) {
    DefensePanel p;
    p.items = items;
    if (!attack.items.empty()) {
        const ItemDefinition* answer = nullptr;
        for (const auto* it : items) {
            if (it->ability != "filterAtkElement") {
                answer = it;
                break;
            }
        }
        if (answer) {
            const auto* first = attack.items[0];
            std::string cat = (first->ability == "categoryWeapons") ? "weapons" : first->category;
            p.response = answer->getWeaponResponseAction(cat, attack.element());
        }
    }
    return p;
}

uint32_t elementColorRGBA(const std::string& elem) {
    // 0xAABBGGRR (matches vita2d and Dogfield palette.ts)
    if (elem == "fire")     return 0xFF6666FF; // #ff6666
    if (elem == "water")    return 0xFFFF6666; // #6666ff
    if (elem == "wood")     return 0xFF0099FF; // #ff9900
    if (elem == "stone")    return 0xFFAA8866; // #6688aa
    if (elem == "light")    return 0xFF00C5C5; // #c5c500
    if (elem == "darkness") return 0xFFCC55AA; // #aa55cc
    if (const auto* added = findAdded(addedContent().elements, elem)) return added->color;
    return 0xFF4F4F4F;                         // #4f4f4f
}

PanelLook lookOfAttackPanel(const AttackPanel& panel, const I18n& i18n) {
    PanelLook look;
    if (panel.items.empty()) {
        look.valid = true;
        look.text = i18n.game("pray");
        look.fgColor = 0xFFEEEEDD;
        look.bgColor = 0xFF888800;
        return look;
    }
    if (!panel.canHurt()) return look;
    look.valid = true;
    look.element = panel.element();
    int dmg = calculateAttackDamage(panel.items, panel.attack);
    int hr = panel.hitRate > 0 ? panel.hitRate : panel.items[0]->hitRate;
    look.text = i18n.formatAttackSummary(dmg, hr);
    look.fgColor = elementColorRGBA(look.element);
    look.bgColor = 0xFFCCFFDD; // #ddffcc
    look.isFramed = true;
    return look;
}

PanelLook lookOfDefensePanel(const DefensePanel& panel, const I18n& i18n) {
    PanelLook look;
    look.valid = true;
    if (panel.items.empty()) {
        look.text = i18n.game("forgive");
        look.fgColor = 0xFFDDDDEE;
        look.bgColor = 0xFF4444AA;
        return look;
    }
    if (!panel.response.empty()) {
        look.text = i18n.game(panel.response);
        // The words are in the light colour, on the strong one.
        if (panel.response == "bounce") {
            look.fgColor = 0xFFEEFFFF; // #ffffee
            look.bgColor = 0xFF00BBEE; // #eebb00
        } else if (panel.response == "reflect") {
            look.fgColor = 0xFFFFEEFF; // #ffeeff
            look.bgColor = 0xFF9933FF; // #ff3399
        } else {
            look.fgColor = 0xFFEEFFEE; // #eeffee
            look.bgColor = 0xFF00AA00; // #00aa00
        }
        return look;
    }
    look.element = getSharedElement(panel.items);
    int totalDef = 0;
    for (const auto* it : panel.items) totalDef += it->defense;
    look.text = I18n::replaceFirst(i18n.game("def"), "{{def}}", std::to_string(totalDef));
    look.fgColor = elementColorRGBA(look.element);
    look.bgColor = 0xFFCCFFDD; // #ddffcc
    look.isFramed = true;
    return look;
}

} // namespace gf

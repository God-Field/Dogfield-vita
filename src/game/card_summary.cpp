#include "card_summary.hpp"

// Follows vendor/Dogfield/modern/src/cards/summary.ts.
namespace gf {

std::string fillField(std::string text, const std::string& field, const std::string& value) {
    const std::string token = "{{" + field + "}}";
    for (size_t at = 0; (at = text.find(token, at)) != std::string::npos; at += value.size()) text.replace(at, token.size(), value);
    return text;
}

static void addAbilityWords(ItemSummary& out, const ItemDefinition& item, const I18n& texts, const ItemDisplay& display) {
    // The text of an ability that a mod adds replaces the one of its base.
    const bool hasOwnText = !item.effect.empty() && texts.has("abilities", item.effect);
    const std::string& action = hasOwnText ? item.effect : item.ability;
    if (action.empty()) return;

    const std::string value = std::to_string(item.abilityValue);
    const std::string curse = item.curse.empty() ? "" : texts.curseName(item.curse);
    auto word = [&](const char* name) { return texts.has("abilities", name) ? texts.abilityText(name) : std::string(); };
    auto fill = [&](const char* name, const char* field, const std::string& with) { return fillField(word(name), field, with); };
    const std::string text = word(action.c_str());
    auto is = [&](std::initializer_list<const char*> names) {
        for (const char* name : names) if (action == name) return true;
        return false;
    };
    // A ring that waits for an attack.
    auto wait = [&](const std::string& secondary) { out.primary = texts.game("counter"); out.secondary = secondary; };

    if (action == "setElement") out.secondary = fillField(text, "element", texts.elementName(item.element));
    else if (action == "danger") out.secondary = word("attackSomebody");
    else if (action == "attackDyingly") {
        if (display.damage > 0) out.primary = texts.formatAttackSummary(display.damage, display.hitRate);
        out.secondary = text;
    } else if (action == "atkBy2xMP") {
        out.primary = display.isAttack ? texts.formatAttackSummary(display.damage, 0) : texts.game(action);
        out.secondary = word("consumeAllMP");
    } else if (action == "dealDamage") out.primary = fillField(text, "damage", value);
    else if (action == "boostHP") out.primary = fillField(text, "hp", value);
    else if (action == "boostMP") out.primary = fillField(text, "mp", value);
    else if (is({"boostCP", "takeCP"})) out.primary = fillField(text, "cp", value);
    else if (action == "boostHPOrDealDamage") {
        out.primary = fill("boostHP", "hp", value);
        out.secondary = fill("orDealDamage", "damage", value);
    } else if (action == "boostMPAndAddCurse") {
        out.primary = fill("boostMP", "mp", value);
        out.secondary = curse;
    } else if (is({"boostCPToEnemy", "boostCPOfEverybody"})) {
        out.primary = fill("boostCP", "cp", value);
        out.secondary = text;
    } else if (is({"revive", "setHPOfEverybody"})) out.markup = fillField(text, "hp", value);
    else if (action == "addCurse") out.primary = curse;
    else if (is({"addCurseOnDamage", "selfCurse", "selfCurseAndRedraw"})) out.secondary = fillField(text, "curse", curse);
    else if (action == "setCurseOfEverybody") out.markup = fillField(text, "curse", curse);
    else if (action == "counterAtk") {
        if (display.damage > 0) out.primary = texts.formatAttackSummary(display.damage, item.hitRate);
        else wait(fillField(texts.game("hitRate"), "hitRate", std::to_string(item.hitRate)) + text);
    } else if (action == "counter2xAtk") {
        if (display.damage > 0) out.primary = texts.formatAttackSummary(display.damage, 0);
        else wait(text);
    } else if (action == "counterBoost2xMP") {
        if (display.mpBoost > 0) out.primary = fill("boostMP", "mp", std::to_string(display.mpBoost));
        else wait(text);
    } else if (action == "counterTakeCP") {
        if (display.cpTaken > 0) out.primary = fill("takeCP", "cp", std::to_string(display.cpTaken));
        else wait(text);
    } else if (action == "counterCurse") {
        if (!display.counterCurse.empty()) out.primary = texts.curseName(display.counterCurse);
        else wait(curse);
    } else if (is({"blockWeapon", "bounceMiracle", "cutCost"})) out.secondary = text;
    else if (action == "boostSomething" || out.primary.empty()) out.markup = fillField(text, "value", value);
    else out.secondary = fillField(text, "value", value);
}

ItemSummary summarizeItem(const ItemDefinition& item, const I18n& texts, const ItemDisplay& display) {
    ItemSummary out;
    if (item.attack > 0) {
        if (item.category == "armor" || item.category == "sundries") out.secondary = texts.formatAttackSummary(item.attack, 0, item.isPlusAttack);
        else out.primary = texts.formatAttackSummary(item.attack, item.hitRate, item.isPlusAttack);
    }
    if (item.defense > 0) {
        const std::string defense = fillField(texts.game("def"), "def", std::to_string(item.defense));
        if (item.category == "weapons") out.secondary = defense;
        else if (item.category == "armor") out.primary = defense;
    }
    addAbilityWords(out, item, texts, display);
    return out;
}

} // namespace gf

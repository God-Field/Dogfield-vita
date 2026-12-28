#pragma once

#include <string>
#include "i18n.hpp"
#include "types.hpp"

namespace gf {

/** The words on an item card: a bold line, a small line, or one text over both. Texts may contain <br>. */
struct ItemSummary {
    std::string primary;
    std::string secondary;
    std::string markup;
};

/** What happened to an item in battle changes some of its words. */
struct ItemDisplay {
    int damage = 0;
    int hitRate = 0;
    int mpBoost = 0;
    int cpTaken = 0;
    std::string counterCurse;
    bool isAttack = false;
};

ItemSummary summarizeItem(const ItemDefinition& item, const I18n& texts, const ItemDisplay& display = {});

/** The text with {{field}} replaced by a value everywhere. */
std::string fillField(std::string text, const std::string& field, const std::string& value);

} // namespace gf

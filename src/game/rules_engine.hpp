#pragma once

#include <optional>
#include <string>
#include <vector>
#include "types.hpp"
#include "i18n.hpp"
#include "json.hpp"

namespace gf {

// Calculations
std::string combineElements(const std::string& left, const std::string& right);
std::string getSharedElement(const std::vector<const ItemDefinition*>& items);
std::string getAttackElement(const std::vector<const ItemDefinition*>& items);
int calculateMpCost(const std::vector<const ItemDefinition*>& items);
int calculateAttackDamage(const std::vector<const ItemDefinition*>& items, int overrideAttack);

// Stats
int clampStat(int value, int maximum);
int changeHp(int hp, int amount, const Rules& rules);
void changeMp(int& hp, int& mp, int amount, const Rules& rules);
void changeCp(int& hp, int& mp, int& cp, int amount, const Rules& rules);

struct StatTransfer {
    int hp = 0;
    int target = 0;
};
StatTransfer transferStat(int hp, int target, int amount, int maxHp, int maxTarget);
bool isStatTransferEnabled(int hp, int target, int amount, int maxHp, int maxTarget);

// Status effects
bool isMildCurse(const std::string& curseName);
bool isVisibleStatusEffect(const std::string& curseName, const Rules& rules);
std::string findVisibleStatusEffect(const std::set<std::string>& curses, const Rules& rules);

// Validation
enum class CommandMode { Normal, Defense };

struct IncomingAttackContext {
    std::vector<const ItemDefinition*> items;
    bool hasAttackValue = false;
};

struct CommandSelectionContext {
    CommandMode mode = CommandMode::Normal;
    bool hasFlashCurse = false;
    std::optional<IncomingAttackContext> incomingAttack;
    bool candidateHasSelectionOverlay = false;
};

bool isRemovalAction(const std::string& ability);
bool hasAttackValue(const std::vector<const ItemDefinition*>& items, int attackOverride = 0);
/** Whether a list has a card, or nothing when it does not mention it. "!" in front of a pattern takes cards out. */
std::optional<bool> listsCard(const std::vector<std::string>& patterns, const ItemDefinition& card);
bool goesAlong(const ItemDefinition& first, const ItemDefinition& added);
bool canApplyCommand(
    const std::vector<const ItemDefinition*>& selected,
    const ItemDefinition& candidate,
    const CommandSelectionContext& context);
std::string findDefenseResponse(
    const std::vector<const ItemDefinition*>& selected,
    const std::string& attackCategory,
    const std::string& attackElement);
bool getCommandDiscardMode(bool hasActionControl, const std::vector<const ItemDefinition*>& selected);
bool isDiscardOrSaleCommand(
    const std::vector<const ItemDefinition*>& selected,
    const ItemDefinition& candidate,
    const CommandSelectionContext& context);
std::string validateItemAction(
    const std::vector<const ItemDefinition*>& models,
    int availableMp,
    CommandMode mode,
    bool hasSpecialItemCommand);

struct CommandPayloadInput {
    std::vector<int> itemIds;
    std::optional<int> mp;
    std::optional<int> cp;
    std::optional<int> targetPlayerId;
    std::optional<bool> bought;
};
nlohmann::json createCommandPayload(const CommandPayloadInput& input);

// Panels
struct AttackPanel {
    std::vector<const ItemDefinition*> items;
    bool isFiltered = false;
    int attack = 0;
    int hitRate = 0;

    std::string element() const;
    bool canHurt() const;
};

struct DefensePanel {
    std::vector<const ItemDefinition*> items;
    std::string response;
};

AttackPanel makeAttackPanel(const std::vector<const ItemDefinition*>& items, bool isFiltered = false, int attack = 0, int hitRate = 0);
DefensePanel makeDefensePanel(const std::vector<const ItemDefinition*>& items, const AttackPanel& attack);

struct PanelLook {
    bool valid = false;
    bool isFramed = false; // sums have a frame in the colour of their element
    std::string text;
    std::string element;
    uint32_t fgColor = 0xFFFFFFFF;
    uint32_t bgColor = 0xFF000000;
};

uint32_t elementColorRGBA(const std::string& elem);
PanelLook lookOfAttackPanel(const AttackPanel& panel, const I18n& i18n);
PanelLook lookOfDefensePanel(const DefensePanel& panel, const I18n& i18n);

} // namespace gf

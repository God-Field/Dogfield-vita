#include "catalog.hpp"
#include "content.hpp"
#include <algorithm>
#include <set>
#include <stdexcept>
#include <unordered_map>

namespace gf {

Rules Rules::defaults() {
    return Rules{};
}

Rules Rules::forMode(const std::string& modeKey) {
    Rules r = defaults();
    if (modeKey == "duel") {
        r.turnSeconds = DUEL_TURN_TIMEOUT_MS / 1000;
    }
    return r;
}

Rules Rules::with(const nlohmann::json& changes) const {
    Rules next = *this;
    if (!changes.is_object()) return next;
    const auto read = [&](const char* name, int& value) {
        const auto it = changes.find(name);
        if (it != changes.end() && it->is_number_integer()) value = it->get<int>();
    };
    read("startingHp", next.startingHp);
    read("startingMp", next.startingMp);
    read("startingCp", next.startingCp);
    read("maxHp", next.maxHp);
    read("maxMp", next.maxMp);
    read("maxCp", next.maxCp);
    read("initialItems", next.initialItems);
    read("maxItems", next.maxItems);
    read("minPlayers", next.minPlayers);
    read("maxPlayers", next.maxPlayers);
    read("maxTeams", next.maxTeams);
    read("turnSeconds", next.turnSeconds);
    read("confusionTurns", next.confusionTurns);
    read("mpAttackMultiplier", next.mpAttackMultiplier);
    read("doubleAttackStrikes", next.doubleAttackStrikes);
    read("counterMultiplier", next.counterMultiplier);
    read("dyingAttack", next.dyingAttack);
    read("dyingHitRate", next.dyingHitRate);
    if (const auto it = changes.find("diseases"); it != changes.end() && it->is_array()) {
        next.diseases.clear();
        for (const auto& disease : *it) {
            if (disease.is_object() && disease.contains("id") && disease["id"].is_string()) next.diseases.push_back({disease["id"].get<std::string>(), disease.value("damage", 0)});
        }
    }
    return next;
}

static const std::set<std::string> kNonTargetingSundryAbilities = {
    "cutCost", "revive", "attractDanger"
};

static const std::set<std::string> kResponseAbilities = {
    "bounceWeapon", "reflectWeapon", "blockWeapon", "reflectAnything",
    "bounceMiracle", "reflectMiracle", "blockMiracle"
};

static const std::set<std::string> kDirectTargetAbilities = {
    "sell", "buy", "boostCPToEnemy", "takeCP", "addCurse", "removeItems", "removeUsedMiracles"
};

static const std::unordered_map<std::string, std::string> kWeaponResponses = {
    {"bounceWeapon", "bounce"},
    {"reflectWeapon", "reflect"},
    {"blockWeapon", "block"}
};

static const std::unordered_map<std::string, std::string> kMiracleResponses = {
    {"bounceMiracle", "bounce"},
    {"reflectMiracle", "reflect"},
    {"blockMiracle", "block"}
};

bool ItemDefinition::isItemTargetingCommand() const {
    if (category == "trade" || category == "weapons") {
        return true;
    }
    if (category == "sundries") {
        if (isPlusAttack) return false;
        return !isPassive && kNonTargetingSundryAbilities.find(ability) == kNonTargetingSundryAbilities.end();
    }
    if (category == "miracles") {
        if (isPlusAttack && attack == 0) return false;
        return !isPassive && kResponseAbilities.find(ability) == kResponseAbilities.end();
    }
    return false;
}

bool ItemDefinition::isDirectTargetCommand(bool isGuardian) const {
    if (hitRate > 0) return false;
    if (attack > 0 || (!isGuardian && category == "weapons")) return true;
    return targeted || kDirectTargetAbilities.find(ability) != kDirectTargetAbilities.end();
}

std::string ItemDefinition::getWeaponResponseAction(const std::string& itemCategory, const std::string& filterElement) const {
    if (ability == "reflectAnything") return "reflect";
    if (itemCategory == "weapons" && filterElement.empty()) {
        auto it = kWeaponResponses.find(ability);
        if (it != kWeaponResponses.end()) return it->second;
    }
    if (itemCategory == "miracles") {
        auto it = kMiracleResponses.find(ability);
        if (it != kMiracleResponses.end()) return it->second;
    }
    return "";
}

std::string ItemDefinition::imageKey() const {
    if (imageName.empty() || imageName[0] != '/') return "items/" + shownCategory() + "/" + imageName;
    // Mods can use pictures that the game already has.
    static const std::string folder = "/images/", ending = ".webp";
    if (imageName.starts_with(folder) && imageName.ends_with(ending)) return imageName.substr(folder.size(), imageName.size() - folder.size() - ending.size());
    return imageName;
}

bool ItemDefinition::matchesCommandElement(const std::string& elem) const {
    const auto lists = [](const std::vector<std::string>& ids, const std::string& id) { return std::find(ids.begin(), ids.end(), id) != ids.end(); };
    if (const auto* own = findAdded(addedContent().elements, element); own && lists(own->defends, elem)) return true;
    if (const auto* attack = findAdded(addedContent().elements, elem); attack && attack->defendedBy) return lists(*attack->defendedBy, element);
    if (elem == "fire") return element == "water" || element == "light";
    if (elem == "water") return element == "fire" || element == "light";
    if (elem == "wood") return element == "stone" || element == "light";
    if (elem == "stone") return element == "wood" || element == "light";
    if (elem == "light") return false;
    return true;
}

void ItemCatalog::clear() {
    cards_.clear();
    models_.clear();
    totalGiftRate_ = 0;
}

/** Changes only the fields that are there. */
static void setFields(ItemDefinition& card, const CardFields& fields) {
    if (!fields.is_object()) return;
    const auto text = [&](const char* name, auto take) {
        const auto found = fields.find(name);
        if (found != fields.end()) take(found->is_string() ? found->get<std::string>() : std::string());
    };
    const auto number = [&](const char* name, int& value) {
        const auto found = fields.find(name);
        if (found != fields.end()) value = found->is_number_integer() ? found->get<int>() : 0;
    };
    const auto cards = [&](const char* name) {
        std::optional<std::vector<std::string>> patterns;
        const auto found = fields.find(name);
        if (found == fields.end()) return patterns;
        patterns.emplace();
        if (found->is_array()) for (const auto& pattern : *found) if (pattern.is_string()) patterns->push_back(pattern.get<std::string>());
        return patterns;
    };
    text("name", [&](const std::string& value) { card.name = value; });
    text("imageName", [&](const std::string& value) { card.imageName = value; });
    text("category", [&](const std::string& value) {
        const auto* added = findAdded(addedContent().categories, value);
        card.category = added ? added->base : value;
        card.group = added ? value : "";
    });
    text("ability", [&](const std::string& value) {
        const auto added = addedContent().abilities.find(value);
        const bool isAdded = added != addedContent().abilities.end();
        card.ability = isAdded && !added->second.base.empty() ? added->second.base : value;
        card.effect = isAdded ? value : "";
        card.isPassive = isAdded && added->second.isPassive;
    });
    text("element", [&](const std::string& value) { card.element = value; });
    text("curse", [&](const std::string& value) { card.curse = value; });
    text("guardian", [&](const std::string& value) { card.guardian = value; });
    number("atk", card.attack);
    if (const auto plus = fields.find("isPlusAtk"); plus != fields.end()) card.isPlusAttack = !plus->is_null() && *plus != false;
    number("hitRate", card.hitRate);
    number("def", card.defense);
    number("abilityValue", card.abilityValue);
    number("price", card.price);
    number("cost", card.cost);
    number("giftRate", card.giftRate);
    number("appearanceRate", card.appearanceRate);
    number(fields.contains("guardianAttackRate") ? "guardianAttackRate" : "guardianActionRate", card.guardianAttackRate);
    if (const auto targeted = fields.find("targeted"); targeted != fields.end()) card.targeted = *targeted == true;
    if (auto patterns = cards("combinesWith")) card.combinesWith = std::move(*patterns);
    if (auto patterns = cards("defendsAgainst")) card.defendsAgainst = std::move(patterns);
}

void ItemCatalog::loadFromJson(const nlohmann::json& itemsArray) {
    clear();
    if (!itemsArray.is_array()) return;
    for (const auto& row : itemsArray) {
        if (!row.is_object()) continue;
        ItemDefinition card;
        card.id = static_cast<int>(cards_.size()) + 1;
        setFields(card, row);
        card.key = card.category + "/" + card.imageName;
        cards_.push_back(std::move(card));
    }
    apply({});
}

void ItemCatalog::addCards(const std::vector<std::pair<std::string, CardFields>>& cards) {
    std::erase_if(cards_, [](const ItemDefinition& card) { return card.isAdded; });
    for (const auto& [key, fields] : cards) {
        ItemDefinition card;
        card.id = static_cast<int>(cards_.size()) + 1;
        card.key = key;
        card.isAdded = true;
        card.name = card.imageName = key.substr(key.find('/') + 1);
        setFields(card, fields);
        cards_.push_back(std::move(card));
    }
    apply({});
}

void ItemCatalog::apply(const RoomSetup& setup, const std::map<std::string, std::string>& names) {
    models_ = cards_;
    const auto find = [this](const std::string& key) { return std::find_if(models_.begin(), models_.end(), [&](const ItemDefinition& card) { return card.key == key; }); };
    for (const auto& [key, fields] : setup.patches) if (const auto card = find(key); card != models_.end()) setFields(*card, fields);
    for (const auto& [key, name] : names) if (const auto card = find(key); card != models_.end()) card->name = name;
    totalGiftRate_ = 0;
    for (auto& card : models_) {
        card.isHidden = setup.hiddenCards.contains(card.key);
        if (!card.isHidden) totalGiftRate_ += card.giftRate;
    }
}

const ItemDefinition* ItemCatalog::findById(int id) const {
    return id >= 1 && id <= static_cast<int>(models_.size()) ? &models_[id - 1] : nullptr;
}

const ItemDefinition* ItemCatalog::findByKey(const std::string& key) const {
    for (const auto& card : models_) if (card.key == key) return &card;
    return nullptr;
}

const ItemDefinition& ItemCatalog::requireModel(int id) const {
    const auto* m = findById(id);
    if (!m) throw std::out_of_range("Invalid item model id: " + std::to_string(id));
    return *m;
}

} // namespace gf

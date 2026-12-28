#pragma once

#include <map>
#include <string>
#include <utility>
#include <vector>
#include "types.hpp"
#include "json.hpp"

namespace gf {

/** A field of a card and its new value, as in the files of the game. */
using CardFields = nlohmann::json;

class ItemCatalog {
public:
    void clear();
    /** The original cards. */
    void loadFromJson(const nlohmann::json& itemsArray);
    /** Adds the cards of mods after them, by key. The server counts them in the same order. */
    void addCards(const std::vector<std::pair<std::string, CardFields>>& cards);
    /** Starts from the loaded cards again and changes them for a room. `names` are for this language, by key. */
    void apply(const RoomSetup& setup, const std::map<std::string, std::string>& names = {});

    /** All of them, also those that the room does not have. */
    const std::vector<ItemDefinition>& models() const { return models_; }
    size_t size() const { return models_.size(); }
    int totalGiftRate() const { return totalGiftRate_; }

    const ItemDefinition* findById(int id) const;
    const ItemDefinition* findByKey(const std::string& key) const;
    const ItemDefinition& requireModel(int id) const;

private:
    std::vector<ItemDefinition> cards_;  // before a room changes them
    std::vector<ItemDefinition> models_;
    int totalGiftRate_ = 0;
};

} // namespace gf

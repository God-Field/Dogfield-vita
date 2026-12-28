#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>
#include "json.hpp"

namespace gf {

/** What the mods of a server add besides cards, by ID. Colours are 0xAABBGGRR. */
struct AddedContent {
    struct Category { std::string id, mod, base; };                    // its cards follow the rules of `base`
    struct Curse { std::string id, mod; std::optional<uint32_t> color; bool isMild = false; };
    struct Element {
        std::string id, mod;
        uint32_t color = 0;
        std::optional<std::vector<std::string>> defendedBy;            // everything stops it when it is not set
        std::vector<std::string> defends;
    };
    struct Guardian { std::string id, mod; uint32_t color = 0; };
    struct Ability { std::string base; bool isPassive = false; };      // passive ones work from the hand

    std::vector<Category> categories;
    std::vector<Curse> curses;
    std::vector<Element> elements;
    std::vector<Guardian> guardians;
    std::map<std::string, Ability> abilities;

    /** From `/mods.json`. Leaves out what the game already has, and what it cannot read. */
    static AddedContent read(const nlohmann::json& content);
};

/** What the server of this app adds. Only the thread of the screens may ask or change it. */
const AddedContent& addedContent();
void setAddedContent(AddedContent content);

template <typename Entry>
const Entry* findAdded(const std::vector<Entry>& entries, const std::string& id) {
    for (const auto& entry : entries) if (entry.id == id) return &entry;
    return nullptr;
}

} // namespace gf

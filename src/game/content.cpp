#include "content.hpp"
#include <algorithm>
#include <cstdlib>
#include "types.hpp"

namespace gf {

using nlohmann::json;

static std::string textOf(const json& entry, const char* key) {
    const auto found = entry.find(key);
    return found != entry.end() && found->is_string() ? found->get<std::string>() : "";
}

static std::optional<std::vector<std::string>> textsOf(const json& entry, const char* key) {
    const auto found = entry.find(key);
    if (found == entry.end() || !found->is_array()) return std::nullopt;
    std::vector<std::string> texts;
    for (const auto& text : *found) if (text.is_string()) texts.push_back(text.get<std::string>());
    return texts;
}

static bool flagOf(const json& entry, const char* key) {
    const auto found = entry.find(key);
    return found != entry.end() && *found == true;
}

/** "#rrggbb" */
static std::optional<uint32_t> colorOf(const json& entry) {
    const std::string text = textOf(entry, "color");
    if (text.size() != 7 || text[0] != '#' || text.find_first_not_of("0123456789abcdefABCDEF", 1) != std::string::npos) return std::nullopt;
    const uint32_t rgb = std::strtoul(text.c_str() + 1, nullptr, 16);
    return 0xFF000000 | (rgb & 0xFF) << 16 | (rgb & 0xFF00) | rgb >> 16;
}

AddedContent AddedContent::read(const json& content) {
    constexpr uint32_t PLAIN = 0xFF4F4F4F;
    AddedContent added;
    const auto each = [&](const char* kind, const std::vector<std::string>& originals, auto take) {
        if (!content.is_object()) return;
        const auto entries = content.find(kind);
        if (entries == content.end() || !entries->is_object()) return;
        for (const auto& [id, entry] : entries->items()) {
            if (entry.is_object() && std::find(originals.begin(), originals.end(), id) == originals.end()) take(id, entry);
        }
    };
    each("categories", allCategories(), [&](const std::string& id, const json& entry) {
        const std::string base = textOf(entry, "base");
        if (std::find(allCategories().begin(), allCategories().end(), base) != allCategories().end()) added.categories.push_back({id, textOf(entry, "mod"), base});
    });
    each("curses", allCurses(), [&](const std::string& id, const json& entry) {
        added.curses.push_back({id, textOf(entry, "mod"), colorOf(entry), flagOf(entry, "mild")});
    });
    each("elements", allElements(), [&](const std::string& id, const json& entry) {
        added.elements.push_back({id, textOf(entry, "mod"), colorOf(entry).value_or(PLAIN), textsOf(entry, "defendedBy"), textsOf(entry, "defends").value_or(std::vector<std::string>{})});
    });
    each("guardians", allGuardians(), [&](const std::string& id, const json& entry) {
        added.guardians.push_back({id, textOf(entry, "mod"), colorOf(entry).value_or(PLAIN)});
    });
    each("abilities", {}, [&](const std::string& id, const json& entry) {
        added.abilities[id] = {textOf(entry, "base"), flagOf(entry, "passive")};
    });
    return added;
}

static AddedContent current;
const AddedContent& addedContent() { return current; }
void setAddedContent(AddedContent content) { current = std::move(content); }

} // namespace gf

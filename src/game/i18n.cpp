#include "i18n.hpp"
#include <algorithm>

namespace gf {

bool I18n::loadFromJson(const nlohmann::json& enJson, const nlohmann::json& activeJson) {
    if (enJson.contains("texts") && enJson["texts"].is_object()) {
        fallbackTexts_ = enJson["texts"];
    } else if (enJson.is_object()) {
        fallbackTexts_ = enJson;
    }
    if (activeJson.contains("texts") && activeJson["texts"].is_object()) {
        activeTexts_ = activeJson["texts"];
    } else if (activeJson.is_object()) {
        activeTexts_ = activeJson;
    } else {
        activeTexts_ = fallbackTexts_;
    }
    return true;
}

static std::string lookupSectionKey(const nlohmann::json& root, const std::string& section, const std::string& key) {
    auto sit = root.find(section);
    if (sit == root.end() || !sit->is_object()) return "";
    auto kit = sit->find(key);
    if (kit == sit->end() || !kit->is_string()) return "";
    return kit->get<std::string>();
}

bool I18n::isModOn(const std::string& id) const { return std::find(modsOn_.begin(), modsOn_.end(), id) != modsOn_.end(); }

const nlohmann::json* I18n::modSection(const std::string& mod, const std::string& language, const std::string& section) const {
    const nlohmann::json* at = &modTexts_;
    for (const std::string* key : {&mod, &language, &section}) {
        const auto next = at->find(*key);
        if (next == at->end() || !next->is_object()) return nullptr;
        at = &*next;
    }
    return at;
}

std::string I18n::modText(bool isOn, const std::string& section, const std::string& key) const {
    if (isOn && modsOn_.empty()) return "";
    static const std::string english = "en";
    for (const std::string* language : {&langKey_, &english}) {
        for (auto id = modIds_.rbegin(); id != modIds_.rend(); ++id) {
            if (isModOn(*id) != isOn) continue;
            const auto* texts = modSection(*id, *language, section);
            if (!texts) continue;
            const auto found = texts->find(key);
            if (found != texts->end() && found->is_string() && !found->get_ref<const std::string&>().empty()) return found->get<std::string>();
        }
    }
    return "";
}

std::string I18n::find(const std::string& section, const std::string& key) const {
    std::string found = modText(true, section, key);
    if (found.empty()) found = lookupSectionKey(activeTexts_, section, key);
    if (found.empty()) found = lookupSectionKey(fallbackTexts_, section, key);
    if (found.empty()) found = modText(false, section, key);
    return found;
}

bool I18n::has(const std::string& section, const std::string& key) const { return !find(section, key).empty(); }

std::string I18n::text(const std::string& section, const std::string& key) const {
    const std::string found = find(section, key);
    return found.empty() ? key : found;
}

std::map<std::string, std::string> I18n::cardNames() const {
    std::map<std::string, std::string> names;
    for (const std::string& language : {std::string("en"), langKey_}) {
        for (const auto& id : modIds_) {
            const auto* cards = isModOn(id) ? modSection(id, language, "cards") : nullptr;
            if (cards) for (const auto& [key, name] : cards->items()) if (name.is_string()) names[key] = name.get<std::string>();
        }
    }
    return names;
}

std::string I18n::replaceFirst(const std::string& src, const std::string& token, const std::string& val) {
    size_t pos = src.find(token);
    if (pos == std::string::npos) return src;
    std::string out = src;
    out.replace(pos, token.size(), val);
    return out;
}

std::string I18n::formatAttackSummary(int atk, int hitRate, bool isPlus) const {
    if (isPlus) return replaceFirst(game("plusAtk"), "{{atk}}", std::to_string(atk));
    const std::string damage = replaceFirst(game("atk"), "{{atk}}", std::to_string(atk));
    return hitRate == 0 ? damage : replaceFirst(game("hitRate"), "{{hitRate}}", std::to_string(hitRate)) + damage;
}

} // namespace gf

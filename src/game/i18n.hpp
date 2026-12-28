#pragma once

#include <map>
#include <string>
#include <vector>
#include "json.hpp"

namespace gf {

class I18n {
public:
    bool loadFromJson(const nlohmann::json& enJson, const nlohmann::json& activeJson);

    /**
     * Texts of the mods of a server, by mod and language, and the mods in the order they load. Those that are on
     * can replace texts of the game, and the others only add some, like the names of their modes.
     */
    void setMods(nlohmann::json locales, std::vector<std::string> ids) {
        modTexts_ = std::move(locales);
        modIds_ = std::move(ids);
        modsOn_.clear();
    }
    void setModsOn(std::vector<std::string> ids) { modsOn_ = std::move(ids); }
    /** Names that mods have for cards in this language, by key. */
    std::map<std::string, std::string> cardNames() const;

    const std::string& languageKey() const { return langKey_; }
    void setLanguageKey(const std::string& key) { langKey_ = key; }

    bool has(const std::string& section, const std::string& key) const;
    std::string text(const std::string& section, const std::string& key) const;
    std::string app(const std::string& key) const { return text("app", key); }
    std::string home(const std::string& key) const { return text("home", key); }
    std::string menu(const std::string& key) const { return text("menu", key); }
    std::string duel(const std::string& key) const { return text("duel", key); }
    std::string training(const std::string& key) const { return text("training", key); }
    std::string privateRoom(const std::string& key) const { return text("private", key); }
    std::string game(const std::string& key) const { return text("game", key); }
    std::string settings(const std::string& key) const { return text("settings", key); }
    std::string reference(const std::string& key) const { return text("reference", key); }
    std::string alert(const std::string& key) const { return text("alerts", key); }
    std::string effect(const std::string& key) const { return text("effects", key); }

    std::string modeName(const std::string& key) const { return text("modeNames", key); }
    std::string modeDesc(const std::string& key) const { return text("modeDescriptions", key); }
    std::string curseName(const std::string& key) const { return text("curseNames", key); }
    std::string curseDesc(const std::string& key) const { return text("curseDescriptions", key); }
    std::string elementName(const std::string& key) const { return text("elementNames", key); }
    std::string elementDesc(const std::string& key) const { return text("elementDescriptions", key); }
    std::string guardianName(const std::string& key) const { return text("guardianNames", key); }
    std::string guardianDesc(const std::string& key) const { return text("guardianDescriptions", key); }
    std::string abilityText(const std::string& key) const { return text("abilities", key); }
    std::string langName(const std::string& key) const { return text("langNames", key); }

    std::string formatAttackSummary(int atk, int hitRate, bool isPlus = false) const;
    static std::string replaceFirst(const std::string& src, const std::string& token, const std::string& val);

private:
    std::string langKey_ = "en";
    nlohmann::json fallbackTexts_;
    nlohmann::json activeTexts_;
    nlohmann::json modTexts_ = nlohmann::json::object();
    std::vector<std::string> modIds_, modsOn_;

    const nlohmann::json* modSection(const std::string& mod, const std::string& language, const std::string& section) const;
    std::string find(const std::string& section, const std::string& key) const;
    /** Of the last mod that has it, first in this language and then in English. */
    std::string modText(bool isOn, const std::string& section, const std::string& key) const;
    bool isModOn(const std::string& id) const;
};

} // namespace gf

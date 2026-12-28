#include <algorithm>
#include <cmath>
#include "ui/app.hpp"

// What can be chosen of the mods of a server: for a room by its owner, and for the menu by the player. Sizes are those of the web client.
namespace gf {

static constexpr float BORDER = 2, SWITCH_ROW = 46, OPTION_WIDTH = 488, DIALOG_WIDTH = 1100, OPTION_GAP = 40;

/** The colours of the menu and of the G.F., in turn. */
App::ModLook App::modLook(int index) const {
    const auto& theme = ui_.theme;
    const ModLook looks[] = {{color::lavender, theme.brandBlue}, {color::roseWhisper, color::pink}, {theme.cream, theme.orangeDark}, {theme.mint, theme.brand}};
    return looks[index % 4];
}

std::string App::modText(const ModInfo& mod, const std::string& key, const std::string& fallback) const {
    return i18n_.has("mod:" + mod.id, key) ? i18n_.text("mod:" + mod.id, key) : fallback;
}

/** A knob in a pill, which is filled when it is on. */
static void drawSwitch(Canvas& c, const Rect& box, bool isOn, uint32_t ink, uint32_t knob) {
    if (isOn) c.round(box, box.h / 2, ink);
    else c.border(box, box.h / 2, 2, ink);
    const float size = box.h - 12;
    c.round({isOn ? box.right() - 6 - size : box.x + 6, box.y + 6, size, size}, size / 2, isOn ? knob : ink);
}

std::pair<float, bool> App::drawChoice(const std::string& id, const Rect& place, const std::string& name, const std::string& about, bool isOn, bool isEnabled, const ModLook& look,
    float optionsHeight, const std::function<void(float)>& options) {
    const float inner = place.w - 2 * BORDER;
    const auto words = about.empty() ? std::vector<RichLine>{} : c.wrap(Canvas::parse(about), inner - 36, 20, false);
    const float aboutHeight = words.empty() ? 0 : words.size() * 26.0f + (isOn ? 20 : 10);
    const float h = 2 * BORDER + SWITCH_ROW + aboutHeight + (isOn && optionsHeight > 0 ? optionsHeight + 4 : 0);
    const Rect box{place.x, place.y, place.w, h};
    if (isOn) c.round(box, 18, look.ground);
    else c.border(box, 18, BORDER, look.ground);
    const Rect row{box.x + BORDER, box.y + BORDER, inner, SWITCH_ROW};
    const bool isPlain = !isOn || (words.empty() && optionsHeight <= 0);
    Ui::Options area;
    area.radius = 16;
    area.isEnabled = isEnabled;
    const auto state = ui_.button(id, row, area, [&] {
        const float below = isPlain && isOn ? 16.0f : 0.0f;
        if (isOn) c.round(row, {16, 16, below, below}, look.ink);
        c.fit(name, {row.x + 18, row.y, inner - 110, SWITCH_ROW}, {26, look.ground, true, Align::Left});
        drawSwitch(c, {row.right() - 70, row.y + 9, 52, 28}, isOn, look.ground, look.ink);
    });
    const float top = row.bottom() + (isOn ? 10 : 0);
    if (!words.empty()) c.paragraph(words, {row.x + 18, top, inner - 36, words.size() * 26.0f}, {20, isOn ? color::text : ui_.theme.mint, false, Align::Left}, 26);
    if (isOn && options) options(row.bottom() + aboutHeight);
    return {h, state.isClicked};
}

float App::settingHeight(const std::string& name) const {
    const auto lines = c.wrap({{Span{name}}}, OPTION_WIDTH - 160, 20, false);
    return std::max(50.0f, lines.size() * 26.0f + 13);
}

std::optional<nlohmann::json> App::drawSetting(const std::string& id, const Rect& row, const std::string& name, const ModInfo& mod, const ModSetting& setting, const nlohmann::json& value,
    bool isFixed, const ModLook& look) {
    std::optional<nlohmann::json> result;
    c.rect({row.x, row.y, row.w, 1}, faded(look.ink, 0.35f));
    const auto lines = c.wrap({{Span{name}}}, row.w - 160, 20, false);
    c.paragraph(lines, {row.x, row.cy() - lines.size() * 13.0f, row.w - 160, lines.size() * 26.0f}, {20, color::text, false, Align::Left}, 26);
    Ui::Options area;
    area.isEnabled = !isFixed;
    if (setting.initial.is_boolean()) {
        const bool isOn = value.is_boolean() && value.get<bool>();
        const Rect box{row.right() - 52, row.cy() - 14, 52, 28};
        area.radius = 14;
        if (ui_.button(id, box, area, [&] { drawSwitch(c, box, isOn, look.ink, look.ground); })) result = !isOn;
        return result;
    }
    if (!setting.options.empty()) {
        const std::string current = value.is_string() ? value.get<std::string>() : value.dump();
        const Rect box{row.right() - 148, row.cy() - 18, 148, 36};
        area.radius = 5;
        if (ui_.button(id, box, area, [&] {
            c.round(box, 5, ui_.theme.input);
            c.border(box, 5, 2, look.ink);
            c.fit(modText(mod, "settings." + setting.key + "." + current, current), {box.x + 8, box.y, box.w - 34, box.h}, {20, color::text, false, Align::Left});
            const float x = box.right() - 16, y = box.cy();
            c.shape({{x - 7, y - 4}, {x + 7, y - 4}, {x, y + 5}}, look.ink);
        })) {
            // Each press takes the next one.
            const auto& options = setting.options;
            const auto at = std::find(options.begin(), options.end(), current);
            result = at == options.end() || at + 1 == options.end() ? options.front() : *(at + 1);
        }
        return result;
    }
    const int number = value.is_number() ? value.get<int>() : 0;
    const float x = row.right() - 148, y = row.cy() - 18;
    const Rect field{x + 40, y, 68, 36};
    area.radius = 5;
    if (ui_.button(id, field, area, [&] {
        c.round(field, 5, ui_.theme.input);
        c.border(field, 5, 2, look.ink);
        c.fit(std::to_string(number), field.inset(4, 0), {20, color::text});
    })) askText(name, std::to_string(number), 6, [this, modId = mod.id, setting](const std::string& text) {
        if (!modChoice_) return;
        const int typed = std::clamp(static_cast<int>(std::strtol(text.c_str(), nullptr, 10)), setting.min, setting.max);
        modChoice_->settings[modId][setting.key] = typed;
    });
    if (isFixed) return result;
    for (const int by : {-1, 1}) {
        const Rect box{by < 0 ? x : x + 112, y, 36, 36};
        Ui::Options step;
        step.radius = 18;
        step.repeats = true;
        step.isEnabled = by > 0 ? number < setting.max : number > setting.min;
        if (ui_.button(id + (by > 0 ? " more" : " less"), box, step, [&] {
            const uint32_t ground = faded(look.ink, step.isEnabled ? 1 : 0.35f);
            c.round(box, 18, ground);
            c.rect({box.x + 11, box.cy() - 1.5f, 14, 3}, look.ground);
            if (by > 0) c.rect({box.cx() - 1.5f, box.y + 11, 3, 14}, look.ground);
        })) result = std::clamp(number + by, setting.min, setting.max);
    }
    return result;
}

void App::openModsDialog() {
    modChoice_ = RoomChoice{setup_.mods, setup_.settings};
    modsHeight_ = 0;
    openDialog({"mods", [this] { drawModsDialog(); }, true});
}

/** What the owner of a room chooses, and everybody else can look at. */
void App::drawModsDialog() {
    const bool isFixed = !isOwner() || room_.game.has_value();
    if (!modChoice_ || isFixed) modChoice_ = RoomChoice{setup_.mods, setup_.settings};
    RoomChoice& choice = *modChoice_;
    const float chrome = 14 + 48 + 15 + (isFixed ? 20 : 15 + 76 + 20) + 2 * BORDER;
    const float h = std::min(STAGE_H * 0.94f, chrome + std::max(60.0f, modsHeight_));
    const Rect box{(PAGE_W - DIALOG_WIDTH) / 2, (STAGE_H - h) / 2, DIALOG_WIDTH, h};
    c.round(box, 20, ui_.theme.brand);
    c.border(box, 20, BORDER, ui_.theme.mint);
    c.text("Mods", {box.x, box.y + 16, box.w, 48}, {40, ui_.theme.mint, true});

    // The mod of the mode comes first, and then the headings with the mods under each. A single heading says nothing.
    struct Group { std::string title; std::vector<const ModInfo*> mods; };
    std::vector<Group> groups;
    Group own;
    size_t others = 0;
    for (const auto* mod : roomMods()) if (mod->chosenBy == "mode") own.mods.push_back(mod);
    if (!own.mods.empty()) groups.push_back(own);
    for (const std::string category : {"cards", "rules", "players", "other"}) {
        Group group{ownTextIn(category), {}};
        for (const auto* mod : roomMods()) {
            const bool isKnown = mod->category == "cards" || mod->category == "rules" || mod->category == "players";
            if (mod->chosenBy != "mode" && (isKnown ? mod->category : "other") == category) group.mods.push_back(mod);
        }
        if (group.mods.empty()) continue;
        ++others;
        groups.push_back(std::move(group));
    }
    if (others < 2) for (auto& group : groups) group.title.clear();

    const std::vector<std::string> nobody;
    const auto required = mods_->enabledFor(roomMode_, &nobody);
    const Rect view{box.x + BORDER + 20, box.y + 16 + 48 + 15, box.w - 44, h - chrome};
    const float offset = ui_.beginScroll("mods", {view.x, view.y, view.w + 14, view.h}, modsHeight_);
    float y = view.y;
    int index = 0;
    bool isFirst = true;
    for (const auto& group : groups) {
        if (!group.title.empty()) {
            if (!isFirst) y += 14;
            c.text(group.title, {view.x, y, view.w, 34}, {28, ui_.theme.mint, true, Align::Left});
            y += 40;
        }
        bool isFirstMod = true;
        for (const auto* mod : group.mods) {
            if (!isFirstMod) y += 12;
            isFirstMod = isFirst = false;
            const ModLook look = modLook(index++);
            const bool isOn = choice.has(mod->id);
            const nlohmann::json values = mods_->settingValues(choice.settings);
            // Two columns of settings, row by row
            struct Placed { const ModSetting* setting; std::string name; float x, y, h; };
            std::vector<Placed> places;
            float optionsHeight = 0;
            if (isOn) for (size_t i = 0; i < mod->settings.size(); i += 2) {
                float rowHeight = 0;
                for (size_t k = i; k < std::min(i + 2, mod->settings.size()); ++k) {
                    const auto& setting = mod->settings[k];
                    const std::string name = modText(*mod, "settings." + setting.key, setting.key);
                    rowHeight = std::max(rowHeight, settingHeight(name));
                    places.push_back({&setting, name, view.x + 20 + static_cast<float>(k - i) * (OPTION_WIDTH + OPTION_GAP), optionsHeight, 0});
                }
                for (auto& place : places) if (place.y == optionsHeight) place.h = rowHeight;
                optionsHeight += rowHeight;
            }
            const bool isRequired = std::find(required.begin(), required.end(), mod->id) != required.end();
            const auto [height, isPressed] = drawChoice("mod " + mod->id, {view.x, y, view.w, 0}, modText(*mod, "name", mod->name), modText(*mod, "description", mod->description), isOn,
                !isFixed && !isRequired, look, optionsHeight, [&](float top) {
                for (const auto& place : places) {
                    nlohmann::json value = place.setting->initial;
                    if (values.contains(mod->id) && values[mod->id].contains(place.setting->key)) value = values[mod->id][place.setting->key];
                    if (const auto next = drawSetting("set " + mod->id + " " + place.setting->key, {place.x, top + place.y, OPTION_WIDTH, place.h}, place.name, *mod, *place.setting, value, isFixed, look)) {
                        choice.settings[mod->id][place.setting->key] = *next;
                    }
                }
            });
            if (isPressed) {
                if (isOn) std::erase(choice.mods, mod->id);
                else choice.mods.push_back(mod->id);
            }
            y += height;
        }
    }
    modsHeight_ = y - view.y;
    (void)offset;
    ui_.endScroll();
    if (isFixed) return;
    const Rect update{view.x, box.bottom() - BORDER - 20 - 76, view.w, 76};
    const std::string label = isWaiting_ ? std::string(1 + static_cast<int>(timeMs_ / 400) % 3, '.') : i18n_.home("update");
    if (mainAction("update mods", update, label, !isWaiting_, 36)) later([this] {
        if (!modChoice_ || isWaiting_) return;
        isWaiting_ = true;
        sendRoomAction("set-mods", {{"mods", modChoice_->mods}, {"settings", modChoice_->settings}});
        if (setModsTag_ == 0) isWaiting_ = false;
    });
}

/** The modes of mods that the player has in the menu. Returns the height that it needs. */
float App::drawMenuModes(float y) {
    std::vector<const ModeInfo*> modes;
    for (const auto& mode : modes_) if (mods_->modOfMode.contains(mode.key)) modes.push_back(&mode);
    if (modes.empty()) return 0;
    static float listHeight = 0; // of the last frame
    const Rect box{(PAGE_W - 700) / 2, y, 700, 16 + 48 + 15 + listHeight + 22};
    c.round(box, 20, ui_.theme.brand);
    c.border(box, 20, BORDER, ui_.theme.mint);
    c.fit(own("modes"), {box.x + 20, box.y + 16, box.w - 40, 48}, {40, ui_.theme.mint, true});
    const auto shown = menuModes();
    const float start = box.y + 16 + 48 + 15;
    float at = start;
    int index = 0;
    for (const auto* mode : modes) {
        if (index > 0) at += 12;
        const bool isShown = std::any_of(shown.begin(), shown.end(), [&](const ModeInfo& other) { return other.key == mode->key; });
        const std::string about = i18n_.has("modeDescriptions", mode->key) ? i18n_.modeDesc(mode->key) : "";
        const auto [height, isPressed] = drawChoice("show " + mode->key, {box.x + 22, at, box.w - 44, 0}, i18n_.modeName(mode->key), about, isShown, true, modLook(index++), 0, nullptr);
        if (isPressed) later([this, key = mode->key, isShown] { chooseMenuMode(key, !isShown); });
        at += height;
    }
    listHeight = at - start;
    return box.h + 40;
}

} // namespace gf

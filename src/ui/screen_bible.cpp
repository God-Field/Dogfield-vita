#include <algorithm>
#include <cmath>
#include "game/content.hpp"
#include "game/rules_engine.hpp"
#include "ui/app.hpp"

// The Bible: an index, and beside it two pages of explanations and one for each kind of card.
namespace gf {

static constexpr float LEFT = 290, TOP = 15, WIDTH = STAGE_W - 20 - LEFT, NOTE = 930, TILES_TOP = TOP + 100, TILES_HEIGHT = 530, TILE = 80, STEP = 85;
static constexpr int TILES_PER_ROW = 11;

template <typename Entry>
static std::vector<std::string> withAdded(std::vector<std::string> ids, const std::vector<Entry>& added, const std::vector<std::string>& mods) {
    for (const auto& entry : added) if (std::find(mods.begin(), mods.end(), entry.mod) != mods.end()) ids.push_back(entry.id);
    return ids;
}

/** Those that a mod adds only have a page when they have cards here. */
std::vector<std::string> App::bibleCategories() const {
    auto categories = withAdded(allCategories(), addedContent().categories, setup_.mods);
    std::erase_if(categories, [&](const std::string& category) {
        if (std::find(allCategories().begin(), allCategories().end(), category) != allCategories().end()) return false;
        return std::none_of(catalog_.models().begin(), catalog_.models().end(), [&](const ItemDefinition& item) { return !item.isHidden && item.shownCategory() == category; });
    });
    return categories;
}

/** Texts name elements as {{fire}}; they get the colour of the element. */
std::string App::colorElements(std::string text) const {
    for (const auto& element : withAdded(allElements(), addedContent().elements, setup_.mods)) {
        const uint32_t color = elementColorRGBA(element);
        char start[48];
        snprintf(start, sizeof start, "<span style=\"color: #%02x%02x%02x\">", static_cast<unsigned>(color & 0xFF), static_cast<unsigned>(color >> 8 & 0xFF), static_cast<unsigned>(color >> 16 & 0xFF));
        text = fillField(text, element, start + i18n_.elementName(element) + "</span>");
    }
    return text;
}

/** A note with the chances of this room. */
std::string App::bibleNote(const std::string& key) const {
    std::string text = colorElements(i18n_.reference(key));
    static const struct { const char* key; int Rules::*rule; } chances[] = {{"diseasesNote", &Rules::diseaseWorsenPercent}, {"devilsNote", &Rules::devilPercent},
        {"guardianAttackNote", &Rules::guardianActionPercent}, {"guardiansNote", &Rules::guardianLeavePercent}};
    const Rules usual = Rules::defaults(), here = usual.with(setup_.rules);
    for (const auto& chance : chances) if (key == chance.key && here.*chance.rule != usual.*chance.rule) {
        const size_t from = text.find_first_of("0123456789");
        if (from == std::string::npos) continue;
        const size_t to = text.find_first_not_of("0123456789", from);
        text.replace(from, to == std::string::npos ? to : to - from, std::to_string(here.*chance.rule));
    }
    return text;
}

/** How often a card comes: what that is about, and the number. */
std::vector<std::string> App::bibleRate(const ItemDefinition& item) const {
    const auto percent = [&](float rate) {
        char text[16];
        snprintf(text, sizeof text, "%g", std::round(rate * 10) / 10);
        return fillField(i18n_.reference("ratePercent"), "rate", text);
    };
    float total = 0;
    if (item.category == "devils") {
        for (const auto& other : catalog_.models()) if (!other.isHidden) total += other.appearanceRate;
        if (total <= 0) return {};
        return {i18n_.reference("appearanceRate"), percent(item.appearanceRate / total * Rules::defaults().with(setup_.rules).devilPercent)};
    }
    if (item.category == "guardians") {
        if (item.guardianAttackRate <= 0) return {};
        for (const auto& other : catalog_.models()) if (!other.isHidden && other.category == "guardians" && other.guardian == item.guardian) total += other.guardianAttackRate;
        return {i18n_.reference("guardianAttackRate"), percent(item.guardianAttackRate / total * 100)};
    }
    if (item.giftRate <= 0) return {};
    return {i18n_.reference("giftRate"), std::to_string(item.giftRate) + "/" + std::to_string(catalog_.totalGiftRate())};
}

void App::drawBlock(const std::string& markup, const Rect& box, float size, float lineHeight) {
    const auto lines = Canvas::parse(markup);
    auto wrapped = c.wrap(lines, box.w, size, false);
    while (size > 9 && wrapped.size() * lineHeight > box.h + 1) wrapped = c.wrap(lines, box.w, --size, false);
    c.paragraph(wrapped, box, {size, color::text, false, Align::Left}, lineHeight);
}

void App::drawNote(const std::string& markup, const Rect& box, float lineHeight) {
    c.round(box, 5, color::noteGreen);
    c.border(box, 5, 1, ui_.theme.brand);
    drawBlock(markup, {box.x + 10, box.y + 1, box.w - 12, box.h - 2}, 16, lineHeight);
}

void App::drawBible() {
    c.rect({0, 0, STAGE_W, STAGE_H}, color::chatGreen);
    c.rect({0, 0, 10, STAGE_H}, ui_.theme.brand);
    c.rect({STAGE_W - 10, 0, 10, STAGE_H}, ui_.theme.brand);

    std::vector<std::string> pages{"elements", "curses"};
    for (auto& category : bibleCategories()) pages.push_back(std::move(category));
    const int count = static_cast<int>(pages.size());
    bibleCategory_ = std::clamp(bibleCategory_, 0, count - 1);
    const auto select = [this](int index) {
        ui_.play("reference");
        bibleCategory_ = index;
        bibleItem_ = 0;
        bibleGuardian_.clear();
        ui_.scrollTo("cards", 0);
        ui_.scrollTo("guardians", 0);
    };

    // The index leaves more room before some of its parts.
    const auto roomBefore = [&](int index) {
        const std::string& key = pages[index];
        return index == 2 ? 15.0f : key == "devils" || key == "guardians" || key == "phenomena" ? 10.0f : 0.0f;
    };
    float height = -5;
    for (int i = 0; i < count; ++i) height += roomBefore(i) + (i < 2 ? 75.0f : 55.0f);
    const Rect index{20, TOP, 250, STAGE_H - 2 * TOP};
    ui_.beginScroll("index", {index.x, index.y, index.w + 14, index.h}, height);
    float y = TOP;
    for (int i = 0; i < count; ++i) {
        y += roomBefore(i);
        const float h = i < 2 ? 70 : 50;
        const bool isCurrent = i == bibleCategory_;
        Kit::Look look{isCurrent ? color::blueLight : color::blue, color::lavender, i < 2 ? 40.0f : 30.0f, 5};
        look.frameInset = 2, look.frameWidth = 1, look.frameRadius = 5, look.isBold = false;
        if (kit_.button("page " + pages[i], {index.x, y, index.w, h}, i18n_.reference(pages[i]), look, true, nullptr, isCurrent) && !isCurrent) later([select, i] { select(i); });
        y += h + 5;
    }
    ui_.endScroll();
    ui_.hint(KEY_R, "next");
    ui_.hint(KEY_L, "previous");
    const int step = ui_.take(KEY_R, true) ? 1 : ui_.take(KEY_L, true) ? -1 : 0;
    if (step) later([this, select, count, step] {
        select((bibleCategory_ + step + count) % count);
        ui_.enter("bible page"); // the focus goes along with the page
    });

    const std::string page = pages[bibleCategory_];
    if (bibleCategory_ == 0) drawBibleElements();
    else if (bibleCategory_ == 1) drawBibleCurses();
    else if (page == "guardians") drawBibleGuardians();
    else drawBibleCards(page);
}

void App::drawBibleElements() {
    auto elements = withAdded(allElements(), addedContent().elements, setup_.mods);
    elements.insert(elements.begin(), "");
    const float added = static_cast<float>(elements.size()) - 7; // those of mods need the room above
    float y = TOP + 100 - std::clamp(added * 35, 0.0f, 90.0f);
    const auto heightOf = [](const std::string& element) { return element == "darkness" ? 65.0f : 36.0f; };
    float total = 1;
    for (const auto& element : elements) total += heightOf(element) - 1;
    const Rect table{LEFT, y, NOTE, total};
    c.round(table, 5, color::noteGreen);
    for (size_t i = 0; i < elements.size(); ++i) {
        const Rect row{LEFT, y, NOTE, heightOf(elements[i])};
        if (i > 0) c.rect({row.x, row.y, row.w, 1.4f}, ui_.theme.brand);
        if (!elements[i].empty()) kit_.elementIcon(elements[i], {row.x + 8, row.y + 8, 20, 20});
        drawBlock(colorElements(i18n_.elementDesc(elements[i])), {row.x + 34, row.y + 3, NOTE - 36, row.h - 4}, 18, 30);
        y += row.h - 1;
    }
    c.border(table, 5, 1, ui_.theme.brand);
    y += 51;
    for (const char* key : {"elementsNote", "lightNote"}) {
        drawNote(bibleNote(key), {LEFT, y, NOTE, 30});
        y += 40;
    }
}

void App::drawBibleCurses() {
    // The stages of the disease, then the others
    std::vector<std::string> stages, others;
    const Rules usual = Rules::defaults(), here = usual.with(setup_.rules);
    for (const auto& disease : here.diseases) stages.push_back(disease.id);
    const auto has = [](const auto& diseases, const std::string& id) { return std::any_of(diseases.begin(), diseases.end(), [&](const auto& disease) { return disease.id == id; }); };
    for (const auto& curse : withAdded(allCurses(), addedContent().curses, setup_.mods)) if (!has(here.diseases, curse) && !has(usual.diseases, curse)) others.push_back(curse);
    const size_t rows = std::max(stages.size(), others.size());
    // More than four rows start higher, and the last ones scroll.
    const Rect view{LEFT, TOP, WIDTH, STAGE_H - 2 * TOP};
    const float start = rows <= 4 ? TILES_TOP : TOP, notes = start + rows * 100.0f + 5;
    ui_.beginScroll("curses", view, notes + 120 - TOP);
    for (size_t i = 0; i < stages.size(); ++i) kit_.curseBubble(LEFT, start + i * 100.0f, stages[i]);
    for (size_t i = 0; i < others.size(); ++i) kit_.curseBubble(LEFT + NOTE / 2, start + i * 100.0f, others[i]);
    float y = notes;
    for (const char* key : {"diseasesNote", "diseaseUpgradeNote", "fogNote"}) {
        drawNote(bibleNote(key), {LEFT, y, NOTE, 30});
        y += 40;
    }
    ui_.endScroll();
}

/** The card and how often it comes, above the pictures. */
void App::drawBiblePreview(const ItemDefinition& item) {
    kit_.itemBubble(LEFT, TOP, item);
    if (const auto rate = bibleRate(item); !rate.empty()) drawNote(rate[0] + ": " + rate[1], {LEFT + 330, TOP + 54, 380, 30});
}

/** Shows its card as soon as the focus or a finger is on it. */
void App::drawBibleTile(const std::string& id, float x, float y, const ItemDefinition& item) {
    const Rect box{x, y, TILE, TILE};
    Ui::Options options;
    options.sound = nullptr;
    options.isTinted = false;
    const auto state = ui_.button(id, box, options, [&] { kit_.itemArt(item, box); });
    if (!state.isOver) return;
    bibleItem_ = item.id;
    bibleGuardian_ = item.guardian;
}

/** Whether the next card starts a new row that stands apart (2) or not (1). */
static int breakAfter(const ItemDefinition& item) {
    const std::string& category = item.category;
    if (category == "trade") return item.ability == "sacrifice" ? 2 : 0;
    if (category == "weapons") return item.ability == "atkBy2xMP" || item.ability == "danger" ? 2 : 0;
    if (category == "armor") return item.defense == 30 || item.guardian == "venus" ? 2 : 0;
    if (category == "sundries") return item.abilityValue == 20 || item.ability == "removeAllCurses" || item.ability == "callPhenomenon" ? 2 : 0;
    if (category == "miracles") return item.attack == 25 || item.curse == "darkcloud" || item.attack == 30 ? 2 : 0;
    if (category == "devils") return item.abilityValue == 30 ? 2 : 0;
    if (category == "phenomena") return item.element == "darkness" ? 1 : 0;
    return 0;
}

void App::drawBibleCards(const std::string& category) {
    // First the places, because the page needs its height
    struct Tile { const ItemDefinition* item; float x, y; };
    std::vector<Tile> tiles;
    float y = 0;
    int column = 0, pending = 0;
    bool hasAdded = false;
    for (const auto& item : catalog_.models()) {
        if (item.shownCategory() != category) continue;
        if (item.isAdded && !hasAdded) hasAdded = true, pending = 2; // those of mods stand apart
        if (!item.isHidden) {
            if (column > 0 && (pending || column == TILES_PER_ROW)) y += STEP + (pending == 2 ? 10 : 0), column = 0;
            pending = 0;
            tiles.push_back({&item, LEFT + static_cast<float>(column++) * STEP, y});
        }
        if (!item.isAdded) pending = std::max(pending, breakAfter(item));
    }
    static const std::unordered_map<std::string, std::vector<const char*>> allNotes = {
        {"trade", {"discardNote", "sacrificeNote"}}, {"armor", {"bounceNote"}}, {"miracles", {"miraclesNote", "usedMiraclesNote"}}, {"devils", {"devilsNote"}}};
    const auto notes = allNotes.find(category);
    const float end = tiles.empty() ? 0 : tiles.back().y + TILE;
    const float notesTop = notes == allNotes.end() ? 0 : end + 20;
    const float height = notes == allNotes.end() ? end : notesTop + notes->second.size() * 40.0f - 10;
    const Rect view{LEFT - 6, TILES_TOP, WIDTH + 6, TILES_HEIGHT};
    const float offset = ui_.beginScroll("cards", view, height);
    for (const auto& tile : tiles) {
        if (tile.y + TILE < offset - 2 * STEP || tile.y > offset + TILES_HEIGHT + 2 * STEP) continue; // near ones stay for the focus
        drawBibleTile("item " + std::to_string(tile.item->id), tile.x, TILES_TOP + tile.y, *tile.item);
    }
    if (notes != allNotes.end()) {
        float top = TILES_TOP + notesTop;
        for (const char* key : notes->second) {
            drawNote(bibleNote(key), {LEFT, top, NOTE, 30});
            top += 40;
        }
    }
    ui_.endScroll();
    if (const auto* item = catalog_.findById(bibleItem_); item && item->shownCategory() == category) drawBiblePreview(*item);
}

/** A row for each guardian, with its attacks. */
void App::drawBibleGuardians() {
    const auto guardians = withAdded(allGuardians(), addedContent().guardians, setup_.mods);
    const float notesTop = guardians.size() * STEP + 5;
    const Rect view{LEFT - 6, TILES_TOP, WIDTH + 6, TILES_HEIGHT};
    ui_.beginScroll("guardians", view, notesTop + 70);
    float y = TILES_TOP;
    for (const auto& guardian : guardians) {
        float x = LEFT;
        for (const auto& item : catalog_.models()) if (item.category == "guardians" && item.guardian == guardian && !item.isHidden) {
            drawBibleTile("item " + std::to_string(item.id), x, y, item);
            x += STEP;
        }
        if (i18n_.has("reference", guardian + "Note")) drawNote(bibleNote(guardian + "Note"), {x, y + 10, 335, 60}, 29);
        y += STEP;
    }
    y = TILES_TOP + notesTop;
    for (const char* key : {"guardianAttackNote", "guardiansNote"}) {
        drawNote(bibleNote(key), {LEFT, y, NOTE, 30});
        y += 40;
    }
    ui_.endScroll();
    const auto* item = catalog_.findById(bibleItem_);
    if (!item || item->category != "guardians" || bibleGuardian_.empty()) return;
    kit_.guardianIcon(bibleGuardian_, "large", {780, 115, 380, 380});
    kit_.guardianBubble(820, 505, bibleGuardian_);
    drawBiblePreview(*item);
}

} // namespace gf

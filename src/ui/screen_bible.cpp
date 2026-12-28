#include <algorithm>
#include <cmath>
#include "game/content.hpp"
#include "game/rules_engine.hpp"
#include "ui/app.hpp"

// The Bible: two pages of explanations and one for each kind of card, which L and R turn. What a card does stands beside the pictures.
namespace gf {

static constexpr float LEFT = 12, HEAD = 62, TILE = 98, STEP = 103, SIDE_X = 650, SIDE_W = 300;
static constexpr int TILES_PER_ROW = 6;
static constexpr float GRID_W = SIDE_X - LEFT - 8;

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

float App::drawNote(const std::string& markup, float x, float y, float w, float size) {
    const auto lines = c.wrap(Canvas::parse(markup), w - 24, size, false);
    const float lineHeight = std::round(size * 1.45f), h = static_cast<float>(lines.size()) * lineHeight + 14;
    c.round({x, y, w, h}, 10, color::noteGreen);
    c.border({x, y, w, h}, 10, 1, ui_.theme.brand);
    c.paragraph(lines, {x + 12, y + 7, w - 24, h - 14}, {size, color::text, false, Align::Left}, lineHeight);
    return h;
}

std::vector<std::string> App::biblePages() const {
    std::vector<std::string> pages{"elements", "curses"};
    for (auto& category : bibleCategories()) pages.push_back(std::move(category));
    return pages;
}

void App::selectBiblePage(int index) {
    ui_.play("reference");
    bibleCategory_ = index;
    bibleItem_ = 0;
    bibleGuardian_.clear();
    areBiblePagesOpen_ = false;
    for (const char* scroll : {"cards", "guardians", "elements", "curses", "side"}) ui_.scrollTo(scroll, 0);
    ui_.enter("bible page"); // the focus goes along with the page
}

void App::drawBible() {
    c.rect({0, 0, STAGE_W, stageH()}, color::chatGreen);
    const auto pages = biblePages();
    const int count = static_cast<int>(pages.size());
    bibleCategory_ = std::clamp(bibleCategory_, 0, count - 1);
    const std::string page = pages[bibleCategory_];

    // Which page it is. Pressing that shows all of them.
    int step = 0;
    if (!areBiblePagesOpen_) step = ui_.take(KEY_R, true) ? 1 : ui_.take(KEY_L, true) ? -1 : 0;
    Ui::Options options;
    options.radius = 14;
    options.sound = nullptr;
    options.isFocusable = false; // L and R do the same
    for (const bool isNext : {false, true}) {
        const Rect box{isNext ? LEFT + GRID_W - 80 : LEFT, 7, 74, 48};
        if (ui_.button(isNext ? "next page" : "previous page", box, options, [&] {
            c.round(box, 14, color::blue);
            const float x = box.cx(), y = box.cy(), side = isNext ? 1.0f : -1.0f;
            if (isNext) c.shape({{x - 9 * side, y - 13}, {x + 12 * side, y}, {x - 9 * side, y + 13}}, color::lavender);
            else c.shape({{x - 9 * side, y - 13}, {x - 9 * side, y + 13}, {x + 12 * side, y}}, color::lavender);
        })) step = isNext ? 1 : -1;
    }
    if (step) later([this, to = (bibleCategory_ + step + count) % count] { selectBiblePage(to); });
    const Rect title{LEFT + 82, 7, GRID_W - 170, 48};
    options.isFocusable = true;
    options.sound = "click";
    if (ui_.button("pages", title, options, [&] {
        c.round(title, 14, color::blue);
        c.fit(i18n_.reference(page), {title.x + 60, title.y, title.w - 120, title.h}, {30, color::lavender, true});
        c.fit(std::to_string(bibleCategory_ + 1) + "/" + std::to_string(count), {title.right() - 64, title.y, 54, title.h}, {19, color::lavender});
    })) later([this] { areBiblePagesOpen_ = true; });
    ui_.hint(KEY_L, "previous");
    ui_.hint(KEY_R, "next");

    if (bibleCategory_ == 0) drawBibleElements();
    else if (bibleCategory_ == 1) drawBibleCurses();
    else if (page == "guardians") drawBibleGuardians();
    else drawBibleCards(page);
    if (areBiblePagesOpen_) drawBiblePages(pages);
}

void App::drawBiblePages(const std::vector<std::string>& pages) {
    ui_.beginLayer();
    c.rect({0, 0, STAGE_W, stageH()}, color::dim);
    Ui::Options outside;
    outside.isFocusable = outside.isTinted = false;
    outside.sound = nullptr;
    if (ui_.area("outside", {0, 0, STAGE_W, stageH()}, outside)) later([this] { areBiblePagesOpen_ = false; });
    const int count = static_cast<int>(pages.size()), rows = (count + 2) / 3;
    const float h = std::min(76.0f, (stageH() - 50) / static_cast<float>(rows) - 10);
    const Rect box = dialogBox(900, static_cast<float>(rows) * (h + 10) + 30);
    c.round(box, 24, ui_.theme.mint);
    for (int i = 0; i < count; ++i) {
        const Rect place{box.x + 20 + static_cast<float>(i % 3) * 290, box.y + 20 + static_cast<float>(i / 3) * (h + 10), 280, h};
        const bool isCurrent = i == bibleCategory_;
        Kit::Look look{isCurrent ? color::blueLight : color::blue, color::lavender, 27, 14};
        if (kit_.button("page " + pages[i], place, i18n_.reference(pages[i]), look, true, nullptr, isCurrent)) later([this, i] { selectBiblePage(i); });
    }
}

void App::drawBibleElements() {
    auto elements = withAdded(allElements(), addedContent().elements, setup_.mods);
    elements.insert(elements.begin(), "");
    static float height = 0; // of the last frame
    const Rect view{0, HEAD, STAGE_W, stageH() - HEAD};
    ui_.beginScroll("elements", view, height);
    const float w = STAGE_W - 2 * LEFT;
    float y = view.y;
    for (const auto& element : elements) {
        const auto lines = c.wrap(Canvas::parse(colorElements(i18n_.elementDesc(element))), w - 80, 20, false);
        const float h = static_cast<float>(lines.size()) * 27 + 13;
        c.round({LEFT, y, w, h}, 10, color::noteGreen);
        if (!element.empty()) kit_.elementIcon(element, {LEFT + 14, y + h / 2 - 14, 28, 28});
        c.paragraph(lines, {LEFT + 58, y + 6, w - 70, h}, {20, color::text, false, Align::Left}, 27);
        y += h + 5;
    }
    y += 6;
    for (const char* key : {"elementsNote", "lightNote"}) y += drawNote(bibleNote(key), LEFT, y, w, 18) + 6;
    height = y - view.y;
    ui_.endScroll();
}

void App::drawBibleCurses() {
    // The stages of the disease, then the others
    std::vector<std::string> stages, others;
    const Rules usual = Rules::defaults(), here = usual.with(setup_.rules);
    for (const auto& disease : here.diseases) stages.push_back(disease.id);
    const auto has = [](const auto& diseases, const std::string& id) { return std::any_of(diseases.begin(), diseases.end(), [&](const auto& disease) { return disease.id == id; }); };
    for (const auto& curse : withAdded(allCurses(), addedContent().curses, setup_.mods)) if (!has(here.diseases, curse) && !has(usual.diseases, curse)) others.push_back(curse);
    const Rect view{LEFT, HEAD, GRID_W, stageH() - HEAD};
    ui_.beginScroll("curses", view, std::max(stages.size(), others.size()) * 100.0f);
    for (size_t i = 0; i < stages.size(); ++i) kit_.curseBubble(LEFT, view.y + i * 100.0f, stages[i]);
    for (size_t i = 0; i < others.size(); ++i) kit_.curseBubble(LEFT + 312, view.y + i * 100.0f, others[i]);
    ui_.endScroll();
    drawBibleSide(nullptr, {"diseasesNote", "diseaseUpgradeNote", "fogNote"});
}

void App::drawBibleSide(const ItemDefinition* item, const std::vector<const char*>& notes) {
    const Rect view{SIDE_X, 8, STAGE_W - SIDE_X, stageH() - 8};
    c.rect({SIDE_X - 6, 0, STAGE_W - SIDE_X + 6, stageH()}, faded(ui_.theme.brand, 0.22f));
    ui_.beginScroll("side", view, bibleSideH_);
    float y = view.y;
    if (item) {
        kit_.itemBubble(SIDE_X, y, *item);
        y += Kit::BUBBLE_H + 6;
        if (const auto rate = bibleRate(*item); !rate.empty()) y += drawNote(rate[0] + ": " + rate[1], SIDE_X, y, SIDE_W) + 6;
        if (item->category == "guardians") {
            kit_.guardianIcon(item->guardian, "large", {SIDE_X + 45, y, 210, 210});
            kit_.guardianBubble(SIDE_X, y + 214, item->guardian);
            y += 214 + Kit::BUBBLE_H + 6;
            if (i18n_.has("reference", item->guardian + "Note")) y += drawNote(bibleNote(item->guardian + "Note"), SIDE_X, y, SIDE_W) + 6;
        }
    }
    for (const char* key : notes) y += drawNote(bibleNote(key), SIDE_X, y, SIDE_W) + 6;
    bibleSideH_ = y - view.y;
    ui_.endScroll();
}

/** Shows its card as soon as the focus or a finger is on it. */
void App::drawBibleTile(const std::string& id, float x, float y, const ItemDefinition& item) {
    const Rect box{x, y, TILE, TILE};
    if (bibleItem_ == 0) bibleItem_ = item.id, bibleGuardian_ = item.guardian;
    Ui::Options options;
    options.sound = nullptr;
    options.isTinted = false;
    options.isPreferred = bibleItem_ == item.id;
    const auto state = ui_.button(id, box, options, [&] { kit_.itemArt(item, box); });
    if (bibleItem_ == item.id) c.border(box, 0, 4, color::orange);
    if (!state.isOver || bibleItem_ == item.id) return;
    bibleItem_ = item.id;
    bibleGuardian_ = item.guardian;
    ui_.scrollTo("side", 0);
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
            if (column > 0 && (pending || column == TILES_PER_ROW)) y += STEP + (pending == 2 ? 8 : 0), column = 0;
            pending = 0;
            tiles.push_back({&item, LEFT + static_cast<float>(column++) * STEP, y});
        }
        if (!item.isAdded) pending = std::max(pending, breakAfter(item));
    }
    static const std::unordered_map<std::string, std::vector<const char*>> allNotes = {
        {"trade", {"discardNote", "sacrificeNote"}}, {"armor", {"bounceNote"}}, {"miracles", {"miraclesNote", "usedMiraclesNote"}}, {"devils", {"devilsNote"}}};
    const auto notes = allNotes.find(category);
    const Rect view{LEFT - 5, HEAD, GRID_W + 5, stageH() - HEAD};
    const float offset = ui_.beginScroll("cards", view, tiles.empty() ? 0 : tiles.back().y + TILE + 10);
    for (const auto& tile : tiles) {
        if (tile.y + TILE < offset - 2 * STEP || tile.y > offset + view.h + 2 * STEP) continue; // near ones stay for the focus
        drawBibleTile("item " + std::to_string(tile.item->id), tile.x, view.y + 4 + tile.y, *tile.item);
    }
    ui_.endScroll();
    const auto* item = catalog_.findById(bibleItem_);
    drawBibleSide(item && item->shownCategory() == category ? item : nullptr, notes == allNotes.end() ? std::vector<const char*>{} : notes->second);
}

/** A row for each guardian, with its attacks. */
void App::drawBibleGuardians() {
    static float height = 0; // of the last frame
    const Rect view{LEFT - 5, HEAD, GRID_W + 5, stageH() - HEAD};
    ui_.beginScroll("guardians", view, height);
    float y = view.y + 4;
    for (const auto& guardian : withAdded(allGuardians(), addedContent().guardians, setup_.mods)) {
        int column = 0;
        for (const auto& item : catalog_.models()) if (item.category == "guardians" && item.guardian == guardian && !item.isHidden) {
            if (column == TILES_PER_ROW) column = 0, y += STEP;
            drawBibleTile("item " + std::to_string(item.id), LEFT + static_cast<float>(column++) * STEP, y, item);
        }
        y += STEP;
    }
    height = y - view.y + 6;
    ui_.endScroll();
    const auto* item = catalog_.findById(bibleItem_);
    drawBibleSide(item && item->category == "guardians" ? item : nullptr, {"guardianAttackNote", "guardiansNote"});
}

} // namespace gf

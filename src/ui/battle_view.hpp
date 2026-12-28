#pragma once

#include <functional>
#include <map>
#include <optional>
#include <string>
#include "game/battle_director.hpp"
#include "ui/kit.hpp"

namespace gf {

/** A battle on the page between the bars, for those who play or watch it and for replays. */
class BattleView {
public:
    explicit BattleView(Kit& kit) : kit_(kit), ui_(kit.ui), c(kit.c), i18n_(kit.i18n) {}

    struct Scene {
        BattleSession& battle;
        bool isReplay = false;
        std::function<void(const nlohmann::json&)> submit;
        std::function<void()> drawResult; // what comes after the battle
    };
    /** Another battle. */
    void reset();
    /** The pictures behind the page and its bars. */
    void drawBackdrops(const BattleSession& battle, const std::string& room, const Rect& box);
    /** `height` is that of the page, whose width is the screen. */
    void draw(const Scene& scene, float height);

    enum class Table { Stats, Miracles, Rating };
    Table table = Table::Stats;
    void toggleTable(Table next) { table = table == next ? Table::Stats : next; }

private:
    Kit& kit_;
    Ui& ui_;
    Canvas& c;
    const I18n& i18n_;
    BattleSession* battle_ = nullptr;
    const Scene* scene_ = nullptr;

    /** Where something lies, and on its way there where it comes from. */
    struct Motion { float fromX = 0, fromY = 0, toX = 0, toY = 0, ms = 0, takes = 0; bool isSeen = false; };
    std::map<int, Motion> handMotions_, boardMotions_;
    std::map<int, float> openingMs_; // how long the gifts of the hand have been opening
    std::map<int, float> fadingMs_;  // the same for dreams that end
    std::pair<float, float> move(std::map<int, Motion>& motions, int key, float x, float y, float takes);
    float fogAlpha_ = -1, darkAlpha_ = -1; // below 0 before the first frame, which shows them at once
    bool wasOwnTurn_ = false;
    std::string alert_;
    float alertMs_ = 0;

    std::function<void(const Rect&)> preview_; // the card that explains what has the focus

    struct Label { std::string text; uint32_t color = 0, ground = 0, edge = 0; };
    std::optional<Label> labelOf(const HandCard& card, bool isTrade) const;

    void explain(const Ui::State& state, std::function<void(const Rect&)> draw) { if (state.isOver) preview_ = std::move(draw); }
    bool isTurnOf(CommandPhase phase) const { return battle_->isOwnTurn() && battle_->command().phase == phase; }
    /** Whether the player puts a command together. */
    bool isChoosing() const { return isTurnOf(CommandPhase::Attack) || isTurnOf(CommandPhase::Defense); }
    static float sideX(Side side) { return side == Side::Right ? HALF : 0; }

    static constexpr float TILE = 88, SMALL_TILE = 67, LIFT = 9, ROSTER_W = 330;
    /** How the cards of the hand stand: in one row with their labels below, or when there are many in two rows with the labels on them. */
    struct HandLook { int columns = 1, rows = 1; float tile = TILE, step = TILE + 6, height = TILE + LIFT + 26; };
    void drawBoard();
    void drawNameBadge(const Rect& box, const Fighter& fighter);
    void drawBoardCard(const BoardCard& card, Side side, float x, float y);
    void drawPanel(const PanelLook& look, Side side);
    void drawBanners();
    void drawEffect(const PlayingEffect& effect);
    void drawCurseCard(const std::string& curse, float x, float y);
    void drawCoins(int amount, float x, float y);
    void drawStatBar(int team, const StatValues& values, float x, float y);
    void drawGauge(const Rect& box);
    void drawSendButton(const Rect& box, float x);
    void drawCommand();
    void drawExchange();
    void drawHand(const Rect& box, const HandLook& look);
    void drawTile(const HandCard& card, int slot, const Rect& face, bool hasLabelInside);
    void drawGift(const Rect& face, float open);
    void drawRoster(const Rect& box);
    void drawFighter(const Fighter& fighter, const Rect& box);
    struct CursesLook { int columns = 0, rows = 0; float icon = 0, w = 0; };
    CursesLook cursesLook(const Fighter& fighter, const Rect& box, float line) const;
    void drawFighterBody(const Fighter& fighter, const Rect& box, float line);
    void submit();
    void answer(bool isBuying);
    void useKeys();
    static float cardOffset(int count, int index);

    /**
     * The board keeps the places of the web client, 340 pixels for each side, and is made as large as fits. The names stand beside it
     * and the hand below, both in the pixels of the screen.
     */
    static constexpr float BOARD_W = 680, BOARD_H = 405, HALF = BOARD_W / 2;
    HandLook handLook(int count, float width) const;
};

} // namespace gf

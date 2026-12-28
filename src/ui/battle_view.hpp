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
    void draw(const Scene& scene);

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

    std::function<void()> preview_; // the card that explains what has the focus

    struct Label { std::string text; uint32_t color = 0, ground = 0, edge = 0; };
    std::optional<Label> labelOf(const HandCard& card, bool isTrade) const;

    void explain(const Ui::State& state, std::function<void()> draw) { if (state.isOver) preview_ = std::move(draw); }
    bool isTurnOf(CommandPhase phase) const { return battle_->isOwnTurn() && battle_->command().phase == phase; }
    /** Whether the player puts a command together. */
    bool isChoosing() const { return isTurnOf(CommandPhase::Attack) || isTurnOf(CommandPhase::Defense); }
    static float sideX(Side side) { return PAD + (side == Side::Right ? HALF : 0); }

    void drawBoard();
    void drawNameBadge(const Rect& box, const Fighter& fighter);
    void drawBoardCard(const BoardCard& card, Side side, float x, float y);
    void drawPanel(const PanelLook& look, Side side);
    void drawBanners();
    void drawEffect(const PlayingEffect& effect);
    void drawCurseCard(const std::string& curse, float x, float y);
    void drawCoins(int amount, float x, float y);
    void drawStatBar(int team, const StatValues& values, float x, float y);
    void drawGauge();
    void drawCommand();
    void drawExchange();
    void drawHand();
    void drawTile(const HandCard& card, int slot, float x, float y);
    void drawGift(float x, float y, float open);
    void drawRoster();
    void drawFighter(const Fighter& fighter, float y, float unit);
    void drawFighterName(const Fighter& fighter, float unit, float width, bool hasRealName);
    void submit();
    void answer(bool isBuying);
    void useKeys();
    static float cardOffset(int count, int index);

    /** The screen is wider than the page of the web client. The board, the names and the hand share that. Each side of the board has 340 pixels there. */
    static constexpr float BOARD_W = 800, BOARD_H = 405, HALF = BOARD_W / 2, PAD = (HALF - 340) / 2, NAME_W = 205, ROW_W = NAME_W + 205;
    static constexpr int COLUMNS = 11; // of the hand, instead of 9
};

} // namespace gf

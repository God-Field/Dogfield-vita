#pragma once

#include <memory>
#include "battle_director.hpp"
#include "recording.hpp"

namespace gf {

/** Plays a recording, from any moment and through the eyes of any prophet. */
class Replay {
public:
    /** `viewer` is the number of the player whose hand is open, or 0. The catalog has to have the cards of the recording. */
    Replay(const ItemCatalog& catalog, const Rules& rules, bool isDuel, std::shared_ptr<const Recording> recording, int viewer);

    void update(float dtMs);

    /** It is another one after every jump. */
    const std::shared_ptr<BattleSession>& battle() const { return battle_; }
    const Recording& recording() const { return *recording_; }
    /** The update that is on screen or being played. Before the first one it is -1. */
    int position() const { return position_; }
    int end() const { return recording_->count() - 1; }
    bool isPlaying() const { return isPlaying_; }
    int speed() const { return speed_; }
    int viewer() const { return viewer_; }

    /** Shows the moment after an update, and goes on from there unless it is paused. */
    void seek(int position);
    /** While an update is played, one step ends it, and one step back starts it again. */
    void step(int by);
    void toggle();
    void nextSpeed() { speed_ = speed_ >= 4 ? 1 : speed_ * 2; }
    void watchAs(int viewer);

private:
    const ItemCatalog& catalog_;
    Rules rules_;
    bool isDuel_;
    std::shared_ptr<const Recording> recording_;
    std::shared_ptr<BattleSession> battle_;
    std::optional<GameState> played_; // what the battle has to come to
    int lastCount_ = 0; // of the update on screen
    int position_ = -1, speed_ = 1, viewer_ = 0;
    bool isPlaying_ = true;
    float waitMs_ = 0;
};

} // namespace gf

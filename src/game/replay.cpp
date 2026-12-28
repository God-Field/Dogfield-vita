#include "replay.hpp"
#include <algorithm>

namespace gf {

static constexpr float BETWEEN_MS = 500;

Replay::Replay(const ItemCatalog& catalog, const Rules& rules, bool isDuel, std::shared_ptr<const Recording> recording, int viewer)
    : catalog_(catalog), rules_(rules), isDuel_(isDuel), recording_(std::move(recording)), viewer_(viewer)
{
    seek(-1);
}

void Replay::seek(int position) {
    position_ = std::clamp(position, -1, end());
    battle_ = std::make_shared<BattleSession>(catalog_, rules_, "", isDuel_);
    battle_->watchAs(viewer_);
    played_.reset();
    waitMs_ = BETWEEN_MS;
    lastCount_ = 0;
    if (position_ < 0) return;
    // Without its events there is nothing to play.
    GameState state = recording_->update(position_);
    state.events.clear();
    lastCount_ = state.updateCount;
    battle_->receive(state);
    if (position_ == end()) isPlaying_ = false;
}

void Replay::step(int by) {
    seek(position_ + (by > 0 && battle_->isPlaying() ? 0 : by));
}

void Replay::toggle() {
    const bool isAtEnd = position_ == end() && !battle_->isPlaying();
    isPlaying_ = !isPlaying_;
    if (isAtEnd && isPlaying_) seek(-1);
}

void Replay::watchAs(int viewer) {
    const int position = position_ - (battle_->isPlaying() ? 1 : 0);
    viewer_ = viewer;
    seek(position);
}

void Replay::update(float dtMs) {
    if (!isPlaying_) return;
    const float ms = dtMs * static_cast<float>(speed_);
    battle_->update(ms);
    if (battle_->isPlaying()) return;
    if (played_) {
        battle_->correct(*played_);
        played_.reset();
        waitMs_ = BETWEEN_MS;
        if (position_ == end()) {
            isPlaying_ = false;
            return;
        }
    }
    waitMs_ -= ms;
    if (waitMs_ > 0 || position_ >= end()) return;
    GameState next = recording_->update(++position_);
    const int before = lastCount_;
    lastCount_ = next.updateCount;
    // After a gap the events do not lead there.
    if (position_ > 0 && next.updateCount != before + 1) return seek(position_);
    battle_->receive(next);
    // Whatever has no events is there at once.
    played_ = std::move(next);
}

} // namespace gf

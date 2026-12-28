#include "ui.hpp"
#include <algorithm>
#include <cmath>

namespace gf {

static constexpr float DRAG = 10, READ_MS = 400;

void Ui::begin(float dtMs) {
    timeMs_ += dtMs;
    dtMs_ = dtMs;
    taken = 0;
    layer_ = 0;
    isInBar_ = false;
    hints.clear();
    if (in.touchDown) isByKeys_ = false;
    else if (in.down) isByKeys_ = true;
    isKeyPress_ = isByKeys_ && in.pressed(KEY_CONFIRM);
    isKeyRepeat_ = isByKeys_ && in.repeated(KEY_CONFIRM);

    // The finger. It presses what it came down on, unless it scrolls or leaves.
    const auto under = [this](float x, float y) -> const Area* {
        for (auto area = lastAreas_.rbegin(); area != lastAreas_.rend(); ++area) {
            if ((area->layer == topLayer_ || area->isInBar) && area->box.contains(x, y) && area->clip.contains(x, y)) return &*area;
        }
        return nullptr;
    };
    if (in.touchDown) {
        const Area* area = under(in.touchX, in.touchY);
        pressId_ = area ? area->id : "";
        pressMs_ = 0;
        startX_ = in.touchX, startY_ = lastY_ = in.touchY;
        isDragging_ = false;
        for (auto& [id, scroll] : scrolls_) scroll.isTouched = scroll.isSeen && scroll.view.contains(in.touchX, in.touchY);
    }
    if (in.touchHeld) {
        pressMs_ += dtMs;
        const float moved = in.touchY - lastY_;
        lastY_ = in.touchY;
        for (auto& [id, scroll] : scrolls_) {
            if (!scroll.isTouched || scroll.most <= 0) continue;
            if (!isDragging_ && std::fabs(in.touchY - startY_) > DRAG) isDragging_ = true;
            if (!isDragging_) continue;
            const float by = -moved;
            scroll.offset = scroll.target = std::clamp(scroll.offset + by, 0.0f, scroll.most);
            scroll.speed = scroll.speed * 0.5f + by / std::max(dtMs, 1.0f) * 0.5f;
        }
        const Area* area = isDragging_ ? nullptr : under(in.touchX, in.touchY);
        overId_ = area ? area->id : "";
    } else if (!in.touchUp) {
        overId_.clear();
        pressId_.clear();
        for (auto& [id, scroll] : scrolls_) scroll.isTouched = false;
    }

    if (isByKeys_) {
        const int dx = in.repeated(KEY_RIGHT) - in.repeated(KEY_LEFT), dy = in.repeated(KEY_DOWN) - in.repeated(KEY_UP);
        sideways_ = 0;
        if (dx && !dy) {
            settleFocus();
            const auto own = std::find_if(lastAreas_.begin(), lastAreas_.end(), [this](const Area& area) { return area.id == focusId_; });
            if (hasFocus_ && own != lastAreas_.end() && own->hasSides) sideways_ = dx;
            else moveFocus(dx, 0, in.pressed(KEY_LEFT | KEY_RIGHT));
        } else if (dy) moveFocus(0, dy);
    }
    for (auto& [id, scroll] : scrolls_) scroll.isSeen = false; // until it is drawn again
}

void Ui::moveFocus(int dx, int dy, bool canWrap) {
    settleFocus();
    if (!hasFocus_) return;
    const Rect& from = focusBox_;
    const Area* best = nullptr;
    float bestScore = 0;
    for (const auto& area : lastAreas_) {
        if (!area.isFocusable || (area.layer != topLayer_ && !area.isInBar) || area.id == focusId_) continue;
        const Rect& to = area.box;
        // How far it is ahead, and how far beside
        const float ahead = dx > 0 ? to.x - from.right() : dx < 0 ? from.x - to.right() : dy > 0 ? to.y - from.bottom() : from.y - to.bottom();
        const float middle = dx ? (to.cx() - from.cx()) * static_cast<float>(dx) : (to.cy() - from.cy()) * static_cast<float>(dy);
        if (middle <= 1 || ahead < -0.5f * std::min(dx ? from.w : from.h, dx ? to.w : to.h)) continue;
        const float beside = dx ? std::max({0.0f, to.y - from.bottom(), from.y - to.bottom()}) : std::max({0.0f, to.x - from.right(), from.x - to.right()});
        const float offCenter = dx ? std::fabs(to.cy() - from.cy()) : std::fabs(to.cx() - from.cx());
        // Sideways it stays in its row if there is one.
        const float score = std::max(0.0f, ahead) + beside * (dx ? 6.0f : 3.0f) + offCenter * 0.3f;
        if (!best || score < bestScore) best = &area, bestScore = score;
    }
    // From the end of a row it goes on at the other end, but not while the button is only held.
    if (!best && dx && canWrap) for (const auto& area : lastAreas_) {
        if (!area.isFocusable || area.isInBar || area.layer != topLayer_ || area.id == focusId_) continue;
        const Rect& to = area.box;
        if (to.cy() < from.y || to.cy() > from.bottom()) continue;
        const float score = to.cx() * static_cast<float>(dx);
        if (score < from.cx() * static_cast<float>(dx) && (!best || score < bestScore)) best = &area, bestScore = score;
    }
    if (best) {
        focusId_ = best->id;
        focusBox_ = best->box;
        const auto scroll = scrolls_.find(best->scroll);
        if (scroll != scrolls_.end() && !best->scroll.empty()) {
            const float room = 30;
            const Rect& view = scroll->second.view;
            const float above = view.y - best->box.y + room, below = best->box.bottom() - view.bottom() + room;
            if (above > 0) scroll->second.target = std::max(0.0f, scroll->second.offset - above);
            else if (below > 0) scroll->second.target = std::min(scroll->second.most, scroll->second.offset + below);
        }
        return;
    }
    // Nothing more to reach: what is there can still be more than the screen shows.
    if (dy) for (auto& [id, scroll] : scrolls_) if (scroll.isSeen) scroll.target = std::clamp(scroll.target + static_cast<float>(dy) * 90, 0.0f, scroll.most);
}

/** Gives the focus to something that is there. */
void Ui::settleFocus() {
    const Area* found = nullptr;
    const auto isOpen = [this](const Area& area) { return area.isFocusable && (area.layer == topLayer_ || area.isInBar); };
    if (hasFocus_) for (const auto& area : lastAreas_) if (area.id == focusId_ && isOpen(area)) found = &area;
    if (!hasFocus_ && topLayer_ == 0) for (const auto& area : lastAreas_) if (isOpen(area) && area.id == returnId_) found = &area;
    if (!found) for (const auto& area : lastAreas_) if (isOpen(area) && area.isPreferred && !found) found = &area;
    if (!found) {
        // What is nearest to where it was, and on a new screen the first one that is not in a bar
        float nearest = 0;
        for (const auto& area : lastAreas_) {
            if (!isOpen(area) || (area.isInBar && !hasFocus_)) continue;
            const float distance = hasFocus_ ? std::hypot(area.box.cx() - focusBox_.cx(), area.box.cy() - focusBox_.cy()) : area.box.cy() * 4 + area.box.cx();
            if (!found || distance < nearest) found = &area, nearest = distance;
        }
        if (!found) for (const auto& area : lastAreas_) if (isOpen(area) && !found) found = &area;
    }
    if (found) {
        focusId_ = found->id;
        focusBox_ = found->box;
        hasFocus_ = true;
        returnId_.clear();
    } else hasFocus_ = false;
}

void Ui::enter(const std::string& screen) {
    if (screen == screen_) return;
    if (hasFocus_ && isByKeys_) focusOf_[screen_] = focusBelow_.empty() ? focusId_ : focusBelow_.front();
    screen_ = screen;
    const auto known = focusOf_.find(screen);
    returnId_ = known == focusOf_.end() ? "" : known->second;
    hasFocus_ = false;
    focusBelow_.clear();
    pressId_.clear();
    std::erase_if(scrolls_, [](const auto& entry) { return !entry.second.isTouched; });
}

void Ui::beginLayer() { ++layer_; }

Ui::State Ui::area(const std::string& id, const Rect& box, const Options& options) {
    State state;
    if (!options.isEnabled) return state;
    const Rect onScreen = c.onScreen(box);
    areas_.push_back({id, scroll_, onScreen, c.clipped(), options.radius, layer_, isInBar_, options.isFocusable, options.isPreferred, options.hasSides});
    if (!isActive()) return state;
    const bool isFocus = isByKeys_ && hasFocus_ && focusId_ == id && options.isFocusable;
    const bool isFinger = !isByKeys_ && overId_ == id;
    state.isOver = isFocus || isFinger;
    state.isDown = (isFocus && (in.held & KEY_CONFIRM) && !(taken & KEY_CONFIRM)) || (isFinger && in.touchHeld && pressId_ == id);
    if (isFocus && !(taken & KEY_CONFIRM) && (isKeyPress_ || (options.repeats && isKeyRepeat_))) {
        taken |= KEY_CONFIRM;
        state.isClicked = true;
    } else if (isFinger && pressId_ == id && !isDragging_ && in.touchUp && !(options.isReading && pressMs_ > READ_MS)) {
        state.isClicked = true;
        pressId_.clear();
    } else if (isFinger && options.repeats && pressId_ == id && in.touchHeld && pressMs_ > 350) {
        pressMs_ -= 90;
        state.isClicked = true;
    }
    if (state.isClicked && options.sound) audio.play(options.sound);
    return state;
}

void Ui::tint(const Rect& box, float radius, const State& state) {
    if (state.isDown) c.round(box, radius, rgb(0, 64));
    else if (state.isOver) c.round(box, radius, rgb(0xffffff, 64));
}

Ui::State Ui::button(const std::string& id, const Rect& box, const Options& options, const std::function<void()>& draw) {
    const State state = area(id, box, options);
    draw();
    if (options.isTinted) tint(box, options.radius, state);
    return state;
}

bool Ui::take(uint32_t key, bool repeats) {
    if (!isActive() || (taken & key) || !((repeats ? in.repeats : in.down) & key)) return false;
    taken |= key;
    return true;
}

float Ui::beginScroll(const std::string& id, const Rect& view, float contentHeight) {
    Scroll& scroll = scrolls_[id];
    scroll.isSeen = true;
    scroll.view = c.onScreen(view);
    scroll.most = std::max(0.0f, contentHeight - view.h);
    if (layer_ == topLayer_ && in.rightY != 0) scroll.offset = scroll.target = scroll.offset + in.rightY * dtMs_ * 1.2f;
    if (!in.touchHeld && std::fabs(scroll.speed) > 0.01f) { // goes on for a while
        scroll.target = scroll.offset = scroll.offset + scroll.speed * dtMs_;
        scroll.speed *= std::exp(-dtMs_ / 260);
    } else if (!in.touchHeld) scroll.speed = 0;
    scroll.target = std::clamp(scroll.target, 0.0f, scroll.most);
    scroll.offset = std::clamp(scroll.offset, 0.0f, scroll.most);
    scroll.offset += (scroll.target - scroll.offset) * (1 - std::exp(-dtMs_ / 50));
    if (std::fabs(scroll.target - scroll.offset) < 0.5f) scroll.offset = scroll.target;
    saved_.push_back(new Canvas::Saved(c));
    c.clip(view);
    const float offset = std::round(scroll.offset);
    c.translate(0, -offset);
    scroll_ = id;
    return offset;
}

void Ui::endScroll() {
    delete saved_.back();
    saved_.pop_back();
    const auto found = scrolls_.find(scroll_);
    scroll_.clear();
    if (found == scrolls_.end() || found->second.most <= 0) return;
    // Where the page is, as a browser shows it
    const Scroll& scroll = found->second;
    Canvas::Saved saved(c);
    const float x = scroll.view.right() - 5, h = scroll.view.h, part = std::max(24.0f, h * h / (h + scroll.most));
    const auto m = c.onScreen({0, 0, 1, 1}); // back to the pixels of the screen
    const auto toDesign = [&](const Rect& r) { return Rect{(r.x - m.x) / m.w, (r.y - m.y) / m.h, r.w / m.w, r.h / m.h}; };
    c.round(toDesign({x, scroll.view.y + (h - part) * scroll.offset / scroll.most, 4, part}), 3, rgb(0, 90));
}

void Ui::scrollTo(const std::string& id, float offset) { scrolls_[id].target = scrolls_[id].offset = offset; }

void Ui::end() {
    const int top = layer_;
    if (top > topLayer_) { // a dialog has opened, and what is under it gets the focus back later
        focusBelow_.resize(static_cast<size_t>(top));
        focusBelow_[static_cast<size_t>(topLayer_)] = hasFocus_ ? focusId_ : "";
        hasFocus_ = false;
    } else if (top < topLayer_ && static_cast<size_t>(top) < focusBelow_.size()) {
        if (!focusBelow_[static_cast<size_t>(top)].empty()) focusId_ = focusBelow_[static_cast<size_t>(top)];
        else hasFocus_ = false;
        focusBelow_.resize(static_cast<size_t>(top));
    }
    topLayer_ = top;
    lastAreas_ = std::move(areas_);
    areas_.clear();
    settleFocus();
    if (isByKeys_ && hasFocus_) drawFocus();
    if (in.touchUp) overId_.clear();
}

/** A ring that can be seen on every colour. */
void Ui::drawFocus() {
    for (const auto& area : lastAreas_) {
        if (area.id != focusId_) continue;
        Canvas::Saved saved(c);
        const auto m = c.onScreen({0, 0, 1, 1});
        const auto toDesign = [&](const Rect& r) { return Rect{(r.x - m.x) / m.w, (r.y - m.y) / m.h, r.w / m.w, r.h / m.h}; };
        Rect clip = area.clip;
        if (clip.w < SCREEN_W) clip = clip.inset(-4);
        c.clip(toDesign(clip));
        const float pulse = 0.8f + 0.2f * std::sin(timeMs_ / 180);
        const Rect box = toDesign(area.box);
        c.border(box.inset(-4), area.radius + 4, 5, rgb(0xffffff, 230));
        c.border(box.inset(-3), area.radius + 3, 3, faded(color::orange, pulse));
        return;
    }
}

} // namespace gf

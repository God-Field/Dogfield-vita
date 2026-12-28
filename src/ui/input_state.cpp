#include "input.hpp"

namespace gf {

static constexpr float REPEAT_DELAY_MS = 350.0f, REPEAT_MS = 90.0f;

void InputState::apply(uint32_t keys, bool isTouched, float x, float y, float dtMs) {
    down = keys & ~held;
    up = held & ~keys;
    held = keys;
    repeats = down;
    if (down) {
        untilRepeatMs_ = REPEAT_DELAY_MS;
    } else if (held && (untilRepeatMs_ -= dtMs) <= 0.0f) {
        repeats = held;
        untilRepeatMs_ = REPEAT_MS;
    }
    touchDown = isTouched && !touchHeld;
    touchUp = !isTouched && touchHeld;
    touchHeld = isTouched;
    if (isTouched) touchX = x, touchY = y;
}

} // namespace gf

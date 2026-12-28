#pragma once

#include <cstdint>
#include <string>

namespace gf {

/** The buttons by what they do, because Japanese consoles confirm with Circle and the others with Cross. */
enum Key : uint32_t {
    KEY_CONFIRM = 1 << 0, KEY_CANCEL = 1 << 1, KEY_TRIANGLE = 1 << 2, KEY_SQUARE = 1 << 3,
    KEY_UP = 1 << 4, KEY_DOWN = 1 << 5, KEY_LEFT = 1 << 6, KEY_RIGHT = 1 << 7, // D-pad or left stick
    KEY_L = 1 << 8, KEY_R = 1 << 9, KEY_START = 1 << 10, KEY_SELECT = 1 << 11,
};

struct InputState {
    uint32_t down = 0;
    uint32_t held = 0;
    uint32_t up = 0;
    uint32_t repeats = 0; // like down, and again and again while a button is held

    // The front screen, in pixels of 960x544. The place stays that of the last touch.
    bool touchDown = false, touchHeld = false, touchUp = false;
    float touchX = 0.0f, touchY = 0.0f;

    // Sticks from -1 to 1, and 0 near the middle
    float leftX = 0.0f, leftY = 0.0f, rightX = 0.0f, rightY = 0.0f;

    void init();
    void update(float dtMs);
    bool pressed(uint32_t key) const { return (down & key) != 0; }
    bool repeated(uint32_t key) const { return (repeats & key) != 0; }

    /** On Japanese consoles. */
    bool isCircleConfirm = false;

private:
    float untilRepeatMs_ = 0.0f;
    uint32_t stickKey_ = 0; // the direction of the left stick
    /** Finds what changed since the last frame. */
    void apply(uint32_t keys, bool isTouched, float x, float y, float dtMs);
};

/** The Vita's keyboard; src/platform has it, and src/host has one for the PC. It lies over the game while the frames go on, so it is asked again in each. */
class Keyboard {
public:
    enum class Result { None, Open, Done, Cancelled };
    bool open(const std::string& title, const std::string& initial, int maxLength);
    Result update();
    bool isOpen() const { return isOpen_; }
    const std::string& text() const { return text_; }

private:
    bool isOpen_ = false;
    std::string text_;
    char16_t title_[64]{}, initial_[512]{}, written_[513]{};
};

} // namespace gf

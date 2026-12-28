#pragma once

#include <functional>
#include <string>
#include <unordered_map>
#include <vector>
#include "audio/audio_manager.hpp"
#include "gfx/canvas.hpp"
#include "ui/input.hpp"

namespace gf {

/** How the web client draws its colours, by the names of its tokens.css. */
namespace color {
inline constexpr uint32_t page = rgb(0x55bb99), brand = rgb(0x008f6f), brandBlue = rgb(0x006f8f), mint = rgb(0xeeffee), cream = rgb(0xffffee), input = rgb(0xeeffaa),
    olive = rgb(0x889955), leaf = rgb(0x77bb33), lavender = rgb(0xeeeeff), roseWhisper = rgb(0xffeeee), pink = rgb(0xdd6699), red = rgb(0xdd4444), text = rgb(0x4f4f4f),
    yellowWhisper = rgb(0xffffdd), blue = rgb(0x1177bb), creamYellow = rgb(0xffeebb), tan = rgb(0xccbb88), orangeDark = rgb(0xcc6644), pinkLight = rgb(0xdd7799), gray = rgb(0xaaaaaa),
    chatGreen = rgb(0xeeffbf), periwinkle = rgb(0x7777ff), blueLight = rgb(0x88aaff), noteGreen = rgb(0xf4ffdd), mintPale = rgb(0xddffcc), yellowPale = rgb(0xffffaa), khaki = rgb(0xdddd88),
    slate = rgb(0x668888), neutral = rgb(0xeeeeee), violet = rgb(0x6666ff), indigo = rgb(0x4444dd), ink = rgb(0x111111), hotPink = rgb(0xff6699), purpleBright = rgb(0x9966ff),
    rose = rgb(0xee99bb), peach = rgb(0xffddaa), orange = rgb(0xff9900), oliveBright = rgb(0xccbb44), amberPale = rgb(0xffeeaa), green = rgb(0x00aa00), greenBright = rgb(0x00cc77),
    redDark = rgb(0xaa0000), redBright = rgb(0xff0000), white = 0xFFFFFFFF, black = 0xFF000000, dim = rgb(0, 191);
}

/** The colours of the interface that a mod may change, like the Tournament for its rooms. */
struct Theme {
    uint32_t page = color::page, brand = color::brand, brandBlue = color::brandBlue, mint = color::mint, cream = color::cream, input = color::input, leaf = color::leaf, olive = color::olive,
        orangeDark = color::orangeDark;
};

/**
 * What can be pressed. Everything that a screen draws as pressable also gets the focus of the buttons, so there is
 * nothing that only a finger can reach. The focus and a finger that rests do what the mouse does on the web page when it is
 * over something: a light tint, and the preview of a card.
 */
class Ui {
public:
    Ui(Canvas& canvas, const InputState& input, AudioManager& audio) : c(canvas), in(input), audio(audio) {}
    Canvas& c;
    const InputState& in;
    AudioManager& audio;
    Theme theme;

    struct Options {
        float radius = 0;
        const char* sound = "click"; // nothing for actions that play their own
        bool isEnabled = true;
        bool isTinted = true;
        bool isFocusable = true;
        bool repeats = false; // while the button is held
        bool isReading = false; // resting a finger on it shows something and does not press it
        bool isPreferred = false; // has the focus first
        bool hasSides = false; // left and right change it instead of moving the focus, see `sideways`
    };
    struct State {
        bool isClicked = false;
        bool isOver = false; // has the focus or a finger
        bool isDown = false;
        explicit operator bool() const { return isClicked; }
    };

    void begin(float dtMs);
    void end();

    /** Everything under it cannot be pressed, except what is in a bar. */
    void beginLayer();
    /** From here on it is part of the bars, which stay usable under dialogs. */
    void setInBar(bool isInBar) { isInBar_ = isInBar; }
    /** Whether what is drawn now can be used, and not only seen under a dialog. */
    bool isActive() const { return layer_ == topLayer_ || isInBar_; }
    /** Another screen. The focus starts anew. */
    void enter(const std::string& screen);
    const std::string& screen() const { return screen_; }
    void focus(const std::string& id) { focusId_ = id; hasFocus_ = true; }
    const std::string& focused() const { return focusId_; }
    /** Whether the player used the buttons last, and not the screen. */
    bool isByKeys() const { return isByKeys_; }
    bool isFocused(const std::string& id) const { return isByKeys_ && focusId_ == id; }

    State area(const std::string& id, const Rect& box, const Options& options);
    State area(const std::string& id, const Rect& box) { return area(id, box, Options{}); }
    /** The tint over something that has the focus or a finger. Draw it after the thing. */
    void tint(const Rect& box, float radius, const State& state);
    /** All of it. `draw` gets the colours right for the state. */
    State button(const std::string& id, const Rect& box, const Options& options, const std::function<void()>& draw);

    /** -1 or 1 when left or right was pressed while this has the focus. */
    int sideways(const std::string& id) const { return isFocused(id) && isActive() ? sideways_ : 0; }
    /** The finger does something else than to press what it is on. */
    void cancelPress() { pressId_.clear(); overId_.clear(); }

    /** Whether a button of the console was pressed, which only one place gets to know. */
    bool take(uint32_t key, bool repeats = false);
    uint32_t taken = 0;

    /** Moves everything until endScroll up, by a finger, the right stick or the focus. Returns how far. */
    float beginScroll(const std::string& id, const Rect& view, float contentHeight);
    void endScroll();
    void scrollTo(const std::string& id, float offset);

    /** What a button of the console does here, for the margin of the screen. */
    void hint(uint32_t key, const std::string& text) { if (isActive()) hints.emplace_back(key, text); }
    std::vector<std::pair<uint32_t, std::string>> hints;

    void play(const char* sound) { audio.play(sound); }
    float time() const { return timeMs_; }
    float dt() const { return dtMs_; }

    // For the tests on the PC
    struct Area {
        std::string id, scroll;
        Rect box, clip; // on the screen
        float radius = 0;
        int layer = 0;
        bool isInBar = false, isFocusable = true, isPreferred = false, hasSides = false;
    };
    const std::vector<Area>& areas() const { return lastAreas_; }

private:
    struct Scroll { float offset = 0, target = 0, speed = 0, most = 0; Rect view; bool isTouched = false, isSeen = false; };
    float timeMs_ = 0, dtMs_ = 0;
    std::vector<Area> areas_, lastAreas_;
    int layer_ = 0, topLayer_ = 0;
    bool isInBar_ = false;
    std::string screen_;

    std::string focusId_;
    bool hasFocus_ = false, isByKeys_ = false, isKeyPress_ = false, isKeyRepeat_ = false;
    Rect focusBox_;
    int sideways_ = 0;
    std::unordered_map<std::string, std::string> focusOf_; // where it was on the other screens
    std::string returnId_; // what gets it on this one if it is still there
    std::vector<std::string> focusBelow_; // of the layers under this one

    std::string pressId_; // under the finger since it came down
    std::string overId_;
    float pressMs_ = 0, startX_ = 0, startY_ = 0, lastY_ = 0;
    bool isDragging_ = false;

    std::unordered_map<std::string, Scroll> scrolls_;
    std::string scroll_;
    std::vector<Canvas::Saved*> saved_;

    void moveFocus(int dx, int dy, bool canWrap = false);
    void settleFocus();
    void drawFocus();
};

} // namespace gf

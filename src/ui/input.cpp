#include "input.hpp"
#include <cmath>
#include <algorithm>
#include <psp2/apputil.h>
#include <psp2/common_dialog.h>
#include <psp2/ctrl.h>
#include <psp2/ime_dialog.h>
#include <psp2/sysmodule.h>
#include <psp2/system_param.h>
#include <psp2/touch.h>
#include "platform/log.hpp"

namespace gf {

static constexpr float REPEAT_DELAY_MS = 350.0f, REPEAT_MS = 90.0f;

void InputState::init() {
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
    sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);
    int button = SCE_SYSTEM_PARAM_ENTER_BUTTON_CROSS;
    sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_ENTER_BUTTON, &button);
    isCircleConfirm_ = button == SCE_SYSTEM_PARAM_ENTER_BUTTON_CIRCLE;
}

static float stick(uint8_t value) {
    const float amount = (static_cast<float>(value) - 127.5f) / 127.5f;
    return std::fabs(amount) < 0.25f ? 0.0f : amount;
}

void InputState::update(float dtMs) {
    SceCtrlData pad{};
    sceCtrlPeekBufferPositive(0, &pad, 1);
    leftX = stick(pad.lx);
    leftY = stick(pad.ly);
    rightX = stick(pad.rx);
    rightY = stick(pad.ry);

    const auto key = [&pad](uint32_t button, Key meaning) -> uint32_t { return pad.buttons & button ? meaning : 0u; };
    uint32_t now = key(SCE_CTRL_CROSS, isCircleConfirm_ ? KEY_CANCEL : KEY_CONFIRM) | key(SCE_CTRL_CIRCLE, isCircleConfirm_ ? KEY_CONFIRM : KEY_CANCEL)
        | key(SCE_CTRL_TRIANGLE, KEY_TRIANGLE) | key(SCE_CTRL_SQUARE, KEY_SQUARE)
        | key(SCE_CTRL_UP, KEY_UP) | key(SCE_CTRL_DOWN, KEY_DOWN) | key(SCE_CTRL_LEFT, KEY_LEFT) | key(SCE_CTRL_RIGHT, KEY_RIGHT)
        | key(SCE_CTRL_LTRIGGER, KEY_L) | key(SCE_CTRL_RTRIGGER, KEY_R) | key(SCE_CTRL_START, KEY_START) | key(SCE_CTRL_SELECT, KEY_SELECT);
    if (leftX < -0.5f) now |= KEY_LEFT;
    if (leftX > 0.5f) now |= KEY_RIGHT;
    if (leftY < -0.5f) now |= KEY_UP;
    if (leftY > 0.5f) now |= KEY_DOWN;
    down = now & ~held;
    up = held & ~now;
    held = now;
    repeats = down;
    if (down) {
        untilRepeatMs_ = REPEAT_DELAY_MS;
    } else if (held && (untilRepeatMs_ -= dtMs) <= 0.0f) {
        repeats = held;
        untilRepeatMs_ = REPEAT_MS;
    }

    SceTouchData touch{};
    sceTouchPeek(SCE_TOUCH_PORT_FRONT, &touch, 1);
    const bool isTouched = touch.reportNum > 0;
    touchDown = isTouched && !touchHeld;
    touchUp = !isTouched && touchHeld;
    touchHeld = isTouched;
    dragDy = 0.0f;
    if (isTouched) {
        // The panel counts in half pixels.
        const float x = static_cast<float>(touch.report[0].x) / 2.0f, y = static_cast<float>(touch.report[0].y) / 2.0f;
        if (!touchDown) dragDy = y - touchY;
        touchX = lastTouchX = x;
        touchY = lastTouchY = y;
    }
}

bool InputState::tapped(float x, float y, float w, float h) const {
    return touchDown && touchX >= x && touchX < x + w && touchY >= y && touchY < y + h;
}

static void toUtf16(const std::string& text, char16_t* out, size_t size) {
    size_t count = 0;
    for (size_t at = 0; at < text.size();) {
        const auto first = static_cast<unsigned char>(text[at++]);
        const int more = first >= 0xF0 ? 3 : first >= 0xE0 ? 2 : first >= 0xC0 ? 1 : 0;
        char32_t letter = more ? first & (0x3F >> more) : first;
        for (int i = 0; i < more && at < text.size(); ++i) letter = (letter << 6) | (static_cast<unsigned char>(text[at++]) & 0x3F);
        if (count + (letter > 0xFFFF ? 2 : 1) >= size) break;
        if (letter > 0xFFFF) {
            out[count++] = static_cast<char16_t>(0xD800 + ((letter - 0x10000) >> 10));
            letter = 0xDC00 + ((letter - 0x10000) & 0x3FF);
        }
        out[count++] = static_cast<char16_t>(letter);
    }
    out[count] = 0;
}

static std::string toUtf8(const char16_t* text) {
    std::string out;
    while (*text) {
        char32_t letter = *text++;
        if (letter >= 0xD800 && letter < 0xDC00 && *text >= 0xDC00 && *text < 0xE000) letter = 0x10000 + ((letter - 0xD800) << 10) + (*text++ - 0xDC00);
        const int more = letter >= 0x10000 ? 3 : letter >= 0x800 ? 2 : letter >= 0x80 ? 1 : 0;
        out += static_cast<char>(more ? (0xF00 >> more & 0xFF) | (letter >> (6 * more)) : letter);
        for (int i = more - 1; i >= 0; --i) out += static_cast<char>(0x80 | (letter >> (6 * i) & 0x3F));
    }
    return out;
}

bool Keyboard::open(const std::string& title, const std::string& initial, int maxLength) {
    if (isOpen_) return false;
    toUtf16(title, title_, std::size(title_));
    toUtf16(initial, initial_, std::size(initial_));
    std::fill(std::begin(written_), std::end(written_), 0);
    SceImeDialogParam settings;
    sceImeDialogParamInit(&settings);
    settings.supportedLanguages = 0;
    settings.languagesForced = SCE_FALSE;
    settings.type = SCE_IME_TYPE_DEFAULT;
    settings.title = reinterpret_cast<const SceWChar16*>(title_);
    settings.maxTextLength = static_cast<SceUInt32>(std::clamp(maxLength, 1, 512));
    settings.initialText = reinterpret_cast<SceWChar16*>(initial_);
    settings.inputTextBuffer = reinterpret_cast<SceWChar16*>(written_);
    const int result = sceImeDialogInit(&settings);
    if (result < 0) logLine("sceImeDialogInit failed: 0x%08x", result);
    return isOpen_ = result >= 0;
}

Keyboard::Result Keyboard::update() {
    if (!isOpen_) return Result::None;
    if (sceImeDialogGetStatus() != SCE_COMMON_DIALOG_STATUS_FINISHED) return Result::Open;
    SceImeDialogResult result{};
    sceImeDialogGetResult(&result);
    sceImeDialogTerm();
    isOpen_ = false;
    if (result.button != SCE_IME_DIALOG_BUTTON_ENTER) return Result::Cancelled;
    text_ = toUtf8(written_);
    return Result::Done;
}

} // namespace gf

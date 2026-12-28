#include "audio/audio_manager.hpp"
#include "host/controls.hpp"
#include "platform/system.hpp"
#include "platform/log.hpp"
#include "ui/input.hpp"

namespace gf {

host::Controls& host::controls() {
    static Controls all;
    return all;
}

void InputState::init() {}
void InputState::update(float dtMs) {
    const auto& all = host::controls();
    rightX = all.rightX, rightY = all.rightY;
    apply(all.keys, all.isTouched, all.x, all.y, dtMs);
}

bool Keyboard::open(const std::string& title, const std::string& initial, int) {
    if (isOpen_) return false;
    host::controls().keyboardTitle = title;
    host::controls().keyboardInitial = initial;
    return isOpen_ = true;
}
Keyboard::Result Keyboard::update() {
    if (!isOpen_) return Result::None;
    auto& texts = host::controls().texts;
    if (texts.empty()) return Result::Open;
    text_ = texts.front();
    texts.pop_front();
    isOpen_ = false;
    return text_ == "<cancel>" ? Result::Cancelled : Result::Done;
}

void openWebPage(const std::string& url) { host::controls().sounds.push_back(url); }
long zoneSeconds() { return 0; }
void keepAwake() {}

bool AudioManager::init() { return true; }
void AudioManager::shutdown() {}
void AudioManager::play(const std::string& name) { host::controls().sounds.push_back(name); }

} // namespace gf

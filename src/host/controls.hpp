#pragma once

#include <cstdint>
#include <deque>
#include <string>
#include <vector>

/** What the tests on the PC press, instead of the hands of a player. */
namespace gf::host {

struct Controls {
    uint32_t keys = 0;
    bool isTouched = false;
    float x = 0, y = 0, rightX = 0, rightY = 0;
    std::deque<std::string> texts;       // for the next times that the keyboard opens
    std::string keyboardTitle, keyboardInitial;
    std::vector<std::string> sounds;     // that were played
};
Controls& controls();

} // namespace gf::host

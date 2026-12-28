#pragma once

#include <atomic>
#include <string>

namespace gf {

/**
 * Saves a small file in the background. Making or emptying a file can take over 6 seconds on the SD card of a console, as it
 * looks for free space, so this writes over the old one and fills it up with spaces, which JSON allows.
 */
void saveFile(const std::string& path, const std::string& text);

/** Waits until everything is on the card. */
void finishSaves();

extern std::atomic<int> longestSaveMs; // since it was last set to 0

} // namespace gf

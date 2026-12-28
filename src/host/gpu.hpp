#pragma once

#include <string>

namespace gf::gpu {

/** Saves the last frame as a PNG. */
bool saveFrame(const std::string& path);
/** Without it frames cost next to nothing, until a picture is wanted. */
extern bool isPainting;

} // namespace gf::gpu

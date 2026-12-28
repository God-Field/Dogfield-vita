#pragma once

namespace gf {

/** Writes a line to ux0:data/godfield-vita/log.txt and to the debug output, which Vita3K shows. */
void logLine(const char* format, ...) __attribute__((format(printf, 1, 2)));

} // namespace gf

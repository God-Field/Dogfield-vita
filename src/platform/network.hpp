#pragma once

namespace gf {

/** Starts the Vita's network. False when it cannot; the game still runs then. */
bool startNetwork();
void stopNetwork();
bool isOnline();

} // namespace gf

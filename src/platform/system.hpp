#pragma once

#include <string>

namespace gf {

/** Opens the browser of the console. */
void openWebPage(const std::string& url);
/** How far the clock of this console is east of UTC. */
long zoneSeconds();
/** The screen stays on for a while longer. */
void keepAwake();

} // namespace gf

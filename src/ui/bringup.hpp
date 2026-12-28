#pragma once

#include <string>
#include "audio/audio_manager.hpp"
#include "game/catalog.hpp"
#include "game/i18n.hpp"
#include "gfx/painter.hpp"
#include "net/net_manager.hpp"
#include "ui/input.hpp"

namespace gf {

/**
 * The first screen of the port: it uses every part below the interface once, to see that they work on a console.
 * The screens of the game replace it (docs/PORTING.md).
 */
class BringUp {
public:
    BringUp(Painter& painter, AudioManager& audio) : painter_(painter), audio_(audio), net_(config_, accounts_) {}
    void init();
    void shutdown();
    void update(const InputState& input, float dtMs);
    void render(const InputState& input);

private:
    Painter& painter_;
    AudioManager& audio_;
    AppConfig config_;
    AccountStore accounts_;
    NetManager net_;
    I18n texts_;
    ItemCatalog catalog_;
    Keyboard keyboard_;
    int language_ = 0;
    int card_ = 0;
    float time_ = 0.0f, frameMs_ = 16.7f;
    std::string status_ = "Not connected";

    void loadLanguage();
    void connect();
};

} // namespace gf

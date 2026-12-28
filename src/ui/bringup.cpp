#include "bringup.hpp"
#include <algorithm>
#include <cmath>
#include "net/read_file.hpp"
#include "platform/log.hpp"
#include "platform/network.hpp"

namespace gf {

static const char* const LANGUAGES[] = {"en", "ja", "ko", "zh-hans", "zh-hant", "fr", "es", "pt", "ru", "tr"};
static constexpr int LANGUAGE_COUNT = static_cast<int>(std::size(LANGUAGES));
static constexpr float CARD = 80.0f, CARD_STEP = 88.0f, CARDS_X = 40.0f, CARDS_Y = 206.0f;
static constexpr int CARDS_SHOWN = 10;

static nlohmann::json readTexts(const std::string& language) {
    return nlohmann::json::parse(readFile(GODFIELD_ASSETS "i18n/" + language + ".json"), nullptr, false);
}

void BringUp::init() {
    config_.serverProfile = "dogfield"; // until there is a choice, only a server of one's own
    const bool isFirstStart = !config_.load();
    config_.serverProfile = "dogfield";
    accounts_.load();
    if (isFirstStart) config_.save();
    audio_.setVolume(config_.volume);
    audio_.setMuted(config_.muted);
    for (int i = 0; i < LANGUAGE_COUNT; ++i) if (config_.language == LANGUAGES[i]) language_ = i;
    loadLanguage();
    net_.init();
    logLine("%u cards, server %s", static_cast<unsigned>(catalog_.size()), config_.dogfieldUrl.c_str());
}

void BringUp::shutdown() {
    net_.shutdown();
}

void BringUp::loadLanguage() {
    const auto english = readTexts("en"), active = readTexts(LANGUAGES[language_]);
    painter_.setLanguage(LANGUAGES[language_]);
    texts_.setLanguageKey(LANGUAGES[language_]);
    texts_.loadFromJson(english, active);
    catalog_.clear();
    catalog_.loadFromJson(active["items"]);
}

void BringUp::connect() {
    status_ = isOnline() ? "Connecting to " + config_.dogfieldUrl + " ..." : "The Wi-Fi is not connected";
    logLine("%s", status_.c_str());
    if (!isOnline()) return;
    net_.rebuildBackend();
    net_.signInAsync();
}

void BringUp::update(const InputState& input, float dtMs) {
    time_ += dtMs;
    frameMs_ += (dtMs - frameMs_) * 0.05f;

    NetEvent event;
    while (net_.pollEvent(event)) {
        if (event.type == NetEventType::SignInResult) {
            status_ = event.ok ? "Signed in as " + net_.userId() : "Sign-in failed: " + event.error;
            if (event.ok) net_.startWatch(0, "status/user_count");
        } else if (event.type == NetEventType::WatchSnapshot) {
            status_ = "Live updates work: " + event.data.dump().substr(0, 120);
        }
        logLine("%s", status_.c_str());
    }

    if (keyboard_.isOpen()) { // it takes the buttons
        if (keyboard_.update() == Keyboard::Result::Done && !keyboard_.text().empty()) {
            config_.dogfieldUrl = keyboard_.text();
            config_.save();
            connect();
        }
        return;
    }
    const int count = static_cast<int>(catalog_.size());
    if (!count) return;
    const int before = card_;
    if (input.repeated(KEY_LEFT)) card_ = (card_ + count - 1) % count;
    if (input.repeated(KEY_RIGHT)) card_ = (card_ + 1) % count;
    for (int i = 0; i < CARDS_SHOWN; ++i) {
        if (input.tapped(CARDS_X + static_cast<float>(i) * CARD_STEP, CARDS_Y, CARD, CARD)) card_ = (card_ / CARDS_SHOWN * CARDS_SHOWN + i) % count;
    }
    if (card_ != before) audio_.play("select-item");
    if (input.pressed(KEY_CONFIRM)) audio_.play("attack-dyingly");
    if (input.pressed(KEY_L | KEY_R)) {
        language_ = (language_ + (input.pressed(KEY_R) ? 1 : LANGUAGE_COUNT - 1)) % LANGUAGE_COUNT;
        config_.language = LANGUAGES[language_];
        config_.save();
        loadLanguage();
    }
    if (input.pressed(KEY_TRIANGLE)) connect();
    if (input.pressed(KEY_SQUARE)) keyboard_.open("Dogfield server", config_.dogfieldUrl, 200);
}

void BringUp::render(const InputState& input) {
    const auto& p = painter_;
    p.sprite("screens/home", 0, 0, SCREEN_W, SCREEN_H);
    p.sprite("logo", 40, 24, 354, 114);
    p.round(620, 24, 300, 114, 16, rgb(0xffffee, 235));
    p.text(texts_.langName(LANGUAGES[language_]), 636, 32, 268, 34, {24, rgb(0x008f6f), true, Align::Center});
    p.text(texts_.modeName("duel"), 636, 66, 268, 30, {20, rgb(0x4f4f4f), false, Align::Center});
    char frames[48];
    snprintf(frames, sizeof(frames), "%.1f fps", static_cast<double>(1000.0f / std::max(1.0f, frameMs_)));
    p.text(frames, 636, 98, 268, 30, {18, rgb(0x668888), false, Align::Center});

    p.round(24, 190, 912, 112, 16, rgb(0x000000, 90));
    const auto& cards = catalog_.models();
    const int first = card_ / CARDS_SHOWN * CARDS_SHOWN;
    for (int i = 0; i < CARDS_SHOWN && first + i < static_cast<int>(cards.size()); ++i) {
        const auto& item = cards[static_cast<size_t>(first + i)];
        const float x = CARDS_X + static_cast<float>(i) * CARD_STEP;
        const bool isChosen = first + i == card_;
        p.round(x - 3, CARDS_Y - 3, CARD + 6, CARD + 6, 8, isChosen ? rgb(0xff9900) : rgb(0xffffee));
        p.sprite(item.imageKey(), x, CARDS_Y, CARD, CARD);
    }

    p.round(24, 318, 912, 202, 16, rgb(0xffffee, 235));
    if (card_ < static_cast<int>(cards.size())) {
        const auto& item = cards[static_cast<size_t>(card_)];
        p.turned(item.imageKey(), 112, 394, 112, 112, std::sin(time_ / 700.0f) * 8.0f);
        p.text(item.name, 200, 334, 700, 40, {30, rgb(0x4f4f4f), true});
    }
    p.text(status_, 200, 376, 700, 30, {18, rgb(0x1177bb)});
    p.text("Server: " + config_.dogfieldUrl, 200, 404, 700, 30, {18});
    char state[96];
    snprintf(state, sizeof(state), "Buttons %03x   Sticks %.1f %.1f  %.1f %.1f   Touch %.0f %.0f", static_cast<unsigned>(input.held), static_cast<double>(input.leftX),
        static_cast<double>(input.leftY), static_cast<double>(input.rightX), static_cast<double>(input.rightY), static_cast<double>(input.touchX), static_cast<double>(input.touchY));
    p.text(state, 200, 432, 700, 30, {18});
    p.text("Left/Right or touch: card    Confirm: sound    L/R: language    Triangle: connect    Square: server    Start: quit", 40, 476, 880, 32, {18, rgb(0x668888)});
    if (input.touchHeld) p.round(input.touchX - 24, input.touchY - 24, 48, 48, 24, rgb(0xff6699, 140));
}

} // namespace gf

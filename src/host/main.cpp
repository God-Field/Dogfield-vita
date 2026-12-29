#include <algorithm>
#include <chrono>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <thread>
#include "audio/audio_manager.hpp"
#include "gfx/gpu.hpp"
#include "host/controls.hpp"
#include "host/gpu.hpp"
#include "net/http_client.hpp"
#include "ui/app.hpp"

/*
 * The whole game on the PC. It reads commands, one in each line, and answers each with a line of JSON:
 *   key NAME[+NAME] [MS]   press buttons: up down left right cross circle triangle square l r start select
 *   tap ID | touch X Y [MS]   the middle of something that can be pressed, or a place on the screen of 960x544
 *   drag X Y X2 Y2 MS   stick Y MS   text WORDS   (for the next time that the keyboard opens)
 *   wait MS   until PATH VALUE MS   (a JSON pointer into `state`)   speed N   sleep MS
 *   bench FRAMES   how long the processor takes for one, without drawing the pixels
 *   state   areas   sounds   shot FILE   quit
 */
namespace {

using Clock = std::chrono::steady_clock;
using nlohmann::json;

struct Player {
    gf::Canvas canvas;
    gf::AudioManager audio;
    std::unique_ptr<gf::App> app;
    gf::InputState input;
    Clock::time_point last = Clock::now();
    float speed = 1, worstMs = 0;

    /** One frame, as long after the last one as on the console. */
    void frame() {
        constexpr auto length = std::chrono::microseconds(16667);
        std::this_thread::sleep_until(last + length);
        const auto now = Clock::now();
        const float dt = std::min(100.0f, std::chrono::duration<float, std::milli>(now - last).count()) * speed;
        last = now;
        input.update(dt);
        app->frame(input, dt);
        worstMs = std::max(worstMs, std::chrono::duration<float, std::milli>(Clock::now() - now).count());
    }
    void run(float ms) {
        const auto end = Clock::now() + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<float, std::milli>(ms));
        do frame(); while (Clock::now() < end);
    }
};

const std::map<std::string, uint32_t> KEYS = {{"up", gf::KEY_UP}, {"down", gf::KEY_DOWN}, {"left", gf::KEY_LEFT}, {"right", gf::KEY_RIGHT}, {"cross", gf::KEY_CONFIRM}, {"circle", gf::KEY_CANCEL},
    {"triangle", gf::KEY_TRIANGLE}, {"square", gf::KEY_SQUARE}, {"l", gf::KEY_L}, {"r", gf::KEY_R}, {"start", gf::KEY_START}, {"select", gf::KEY_SELECT}};

json run(Player& player, const std::string& name, std::istringstream& words) {
    auto& controls = gf::host::controls();
    const auto touch = [&](float x, float y, float ms) {
        controls.isTouched = true;
        controls.x = x, controls.y = y;
        player.run(ms);
        controls.isTouched = false;
        player.frame();
        player.frame();
    };
    if (name == "key") {
        std::string names, one;
        float ms = 20;
        words >> names >> ms;
        std::istringstream all(names);
        while (std::getline(all, one, '+')) {
            if (!KEYS.contains(one)) return {{"error", "no key " + one}};
            controls.keys |= KEYS.at(one);
        }
        player.run(ms);
        controls.keys = 0;
        player.frame();
        player.frame();
        return {{"focus", player.app->ui().focused()}};
    }
    if (name == "tap") {
        std::string id;
        std::getline(words >> std::ws, id);
        for (const auto& area : player.app->ui().areas()) if (area.id == id) {
            touch(area.box.cx(), area.box.cy(), 40);
            return {{"ok", true}};
        }
        return {{"error", "nothing is called " + id}};
    }
    if (name == "touch") {
        float x = 0, y = 0, ms = 40;
        words >> x >> y >> ms;
        touch(x, y, ms);
        return {{"ok", true}};
    }
    if (name == "drag") {
        float x = 0, y = 0, toX = 0, toY = 0, ms = 300;
        words >> x >> y >> toX >> toY >> ms;
        controls.isTouched = true;
        for (float at = 0; at <= ms; at += 16.7f) {
            controls.x = x + (toX - x) * at / ms, controls.y = y + (toY - y) * at / ms;
            player.frame();
        }
        controls.isTouched = false;
        player.frame();
        return {{"ok", true}};
    }
    if (name == "stick") {
        float ms = 300;
        words >> controls.rightY >> ms;
        player.run(ms);
        controls.rightY = 0;
        return {{"ok", true}};
    }
    if (name == "text") {
        std::string text;
        std::getline(words >> std::ws, text);
        controls.texts.push_back(text);
        return {{"ok", true}};
    }
    if (name == "wait") {
        float ms = 0;
        words >> ms;
        player.run(ms);
        return {{"ok", true}};
    }
    if (name == "until") {
        std::string path, value;
        float ms = 5000;
        words >> path >> std::ws;
        std::getline(words, value); // which can have spaces
        const size_t gap = value.rfind(' ');
        if (gap == std::string::npos) return {{"error", "until PATH VALUE MS"}};
        ms = std::stof(value.substr(gap));
        value.resize(gap);
        const json wanted = json::parse(value, nullptr, false);
        const json::json_pointer pointer(path);
        const auto end = Clock::now() + std::chrono::milliseconds(static_cast<int>(ms));
        do {
            player.frame();
            const json state = player.app->describe();
            if (state.contains(pointer) && (wanted.is_discarded() ? state[pointer] == value : state[pointer] == wanted)) return {{"ok", true}};
        } while (Clock::now() < end);
        const json state = player.app->describe();
        return {{"error", path + " is " + (state.contains(pointer) ? state[pointer].dump() : "not there") + " and not " + value}, {"status", state["status"]}};
    }
    if (name == "sleep") { // nothing happens here for a while, as when the console sleeps
        float ms = 0;
        words >> ms;
        std::this_thread::sleep_for(std::chrono::milliseconds(static_cast<int>(ms)));
        player.app->reconnect();
        return {{"ok", true}};
    }
    if (name == "speed") {
        words >> player.speed;
        return {{"ok", true}};
    }
    if (name == "bench") {
        int frames = 300;
        words >> frames;
        const auto start = Clock::now();
        for (int i = 0; i < frames; ++i) {
            player.input.update(1);
            player.app->frame(player.input, 1);
        }
        return {{"us", std::chrono::duration<double, std::micro>(Clock::now() - start).count() / frames}};
    }
    if (name == "state") return player.app->describe();
    if (name == "areas") {
        json all = json::array();
        for (const auto& area : player.app->ui().areas()) all.push_back({{"id", area.id}, {"box", {area.box.x, area.box.y, area.box.w, area.box.h}}, {"layer", area.layer}, {"isInBar", area.isInBar}, {"isFocusable", area.isFocusable}});
        return all;
    }
    if (name == "sounds") return std::exchange(controls.sounds, {});
    if (name == "shot") {
        std::string file;
        words >> file;
        player.canvas.waitForSheets();
        gf::gpu::isPainting = true;
        player.frame();
        gf::gpu::isPainting = false;
        return {{"ok", gf::gpu::saveFrame(file)}, {"worstMs", std::exchange(player.worstMs, 0)}};
    }
    return {{"error", "no command " + name}};
}

} // namespace

int main() {
    gf::HttpClient::initGlobal();
    {
        Player player;
        if (!gf::gpu::init() || !player.canvas.init()) return 1;
        gf::gpu::isPainting = false;
        player.app = std::make_unique<gf::App>(player.canvas, player.audio);
        player.app->init();
        player.run(50);
        for (std::string line; std::getline(std::cin, line);) {
            std::istringstream words(line);
            std::string name;
            if (!(words >> name)) continue;
            if (name == "quit") break;
            // The time between commands does not count.
            player.last = Clock::now();
            std::cout << run(player, name, words).dump(-1, ' ', false, json::error_handler_t::replace) << std::endl;
        }
        player.app.reset();
        player.canvas.shutdown();
        gf::gpu::shutdown();
    }
    gf::HttpClient::cleanupGlobal();
    return 0;
}

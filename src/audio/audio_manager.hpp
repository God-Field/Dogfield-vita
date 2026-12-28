#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>
#include "platform/worker.hpp"

namespace gf {

/** Mixes the sounds of assets/audio, which are 48 kHz mono, on a thread of its own. */
class AudioManager {
public:
    bool init();
    void shutdown();

    bool isAvailable() const { return port_ >= 0; }
    void setVolume(int vol0to100) { volume_ = vol0to100; }
    void setMuted(bool muted) { muted_ = muted; }
    void play(const std::string& name);

private:
    static constexpr int VOICES = 16, GRAIN = 512;
    struct Voice {
        const std::vector<int16_t>* sound = nullptr;
        size_t at = 0;
    };

    int port_ = -1;
    std::atomic<bool> isRunning_{false}, muted_{false};
    std::atomic<int> volume_{80};
    std::mutex lock_;
    Voice voices_[VOICES];
    int nextVoice_ = 0;
    std::unordered_map<std::string, std::vector<int16_t>> sounds_; // its elements never move
    Worker thread_, loader_;

    void mix();
    void loadAll();
    const std::vector<int16_t>& load(const std::string& name);
};

} // namespace gf

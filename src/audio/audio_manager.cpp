#include "audio_manager.hpp"
#include <algorithm>
#include <cstring>
#include <psp2/audioout.h>
#include "net/read_file.hpp"
#include "platform/log.hpp"
#include "platform/paths.hpp"

namespace gf {

bool AudioManager::init() {
    port_ = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, GRAIN, 48000, SCE_AUDIO_OUT_MODE_STEREO);
    if (port_ < 0) {
        logLine("sceAudioOutOpenPort failed: 0x%08x", port_);
        return false;
    }
    isRunning_ = true;
    return thread_.start([this] { mix(); }, 64 * 1024);
}

void AudioManager::shutdown() {
    isRunning_ = false;
    thread_.join();
    if (port_ >= 0) sceAudioOutReleasePort(port_);
    port_ = -1;
}

void AudioManager::play(const std::string& name) {
    if (port_ < 0 || muted_) return;
    auto found = sounds_.find(name);
    if (found == sounds_.end()) {
        const std::string data = readFile(GODFIELD_ASSETS "audio/" + name + ".pcm");
        if (data.empty()) logLine("No sound %s", name.c_str());
        std::vector<int16_t> samples(data.size() / 2);
        memcpy(samples.data(), data.data(), samples.size() * 2);
        found = sounds_.emplace(name, std::move(samples)).first;
    }
    std::lock_guard<std::mutex> guard(lock_);
    voices_[nextVoice_] = {&found->second, 0};
    nextVoice_ = (nextVoice_ + 1) % VOICES;
}

void AudioManager::mix() {
    static int16_t buffers[2][GRAIN * 2]; // one plays while the other is filled
    for (int turn = 0; isRunning_; turn ^= 1) {
        int sum[GRAIN]{};
        {
            std::lock_guard<std::mutex> guard(lock_);
            for (auto& voice : voices_) {
                if (!voice.sound) continue;
                const size_t count = std::min<size_t>(GRAIN, voice.sound->size() - voice.at);
                for (size_t i = 0; i < count; ++i) sum[i] += (*voice.sound)[voice.at + i];
                voice.at += count;
                if (voice.at >= voice.sound->size()) voice.sound = nullptr;
            }
        }
        const int volume = muted_ ? 0 : volume_.load();
        for (int i = 0; i < GRAIN; ++i) {
            const auto sample = static_cast<int16_t>(std::clamp(sum[i] * volume / 100, -32768, 32767));
            buffers[turn][i * 2] = buffers[turn][i * 2 + 1] = sample;
        }
        sceAudioOutOutput(port_, buffers[turn]); // waits until the one before it was played
    }
    sceAudioOutOutput(port_, nullptr);
}

} // namespace gf

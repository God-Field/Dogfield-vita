#include "audio/audio_manager.hpp"
#include <algorithm>
#include <cstring>
#include <dirent.h>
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
    loader_.start([this] { loadAll(); }, 64 * 1024);
    return thread_.start([this] { mix(); }, 64 * 1024, Worker::Priority::High);
}

void AudioManager::shutdown() {
    isRunning_ = false;
    loader_.join();
    thread_.join();
    if (port_ >= 0) sceAudioOutReleasePort(port_);
    port_ = -1;
}

const std::vector<int16_t>& AudioManager::load(const std::string& name) {
    {
        std::lock_guard<std::mutex> guard(lock_);
        if (const auto found = sounds_.find(name); found != sounds_.end()) return found->second;
    }
    const std::string data = readFile(GODFIELD_ASSETS "audio/" + name + ".pcm");
    if (data.empty()) logLine("No sound %s", name.c_str());
    std::vector<int16_t> samples(data.size() / 2);
    memcpy(samples.data(), data.data(), samples.size() * 2);
    std::lock_guard<std::mutex> guard(lock_);
    return sounds_.try_emplace(name, std::move(samples)).first->second; // the other thread can have been faster
}

/** All 7 MB in the background, because reading one takes longer than a frame. */
void AudioManager::loadAll() {
    std::vector<std::string> names;
    if (DIR* folder = opendir(GODFIELD_ASSETS "audio")) {
        while (const dirent* entry = readdir(folder)) {
            const std::string name = entry->d_name;
            if (name.ends_with(".pcm")) names.push_back(name.substr(0, name.size() - 4));
        }
        closedir(folder);
    }
    for (const auto& name : names) {
        if (!isRunning_) return;
        load(name);
    }
}

void AudioManager::play(const std::string& name) {
    if (port_ < 0 || muted_) return;
    const auto& sound = load(name);
    std::lock_guard<std::mutex> guard(lock_);
    voices_[nextVoice_] = {&sound, 0};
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

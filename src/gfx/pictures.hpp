#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include "gfx/gpu.hpp"
#include "gfx/image_decode.hpp"
#include "platform/worker.hpp"

namespace gf {

/**
 * Pictures of mods, which only the server has. A thread fetches those that the screens ask for, and only the latest stay
 * in memory.
 */
class Pictures {
public:
    ~Pictures() { shutdown(); }
    /** Whose pictures these are, without a slash at the end, or empty for a server without mods. Forgets all others. */
    void setServer(const std::string& url);
    /** Nothing while it is on its way or when there is none. */
    const Texture* get(const std::string& key);
    /** Between two frames. */
    void update();
    void shutdown();

private:
    struct Picture {
        enum State { Wanted, Loading, Ready, Missing } state = Wanted;
        uint32_t usedAt = 0; // frame
        Pixels pixels;       // from the thread, until they are a texture
        bool hasPixels = false;
        Texture* texture = nullptr;
    };

    std::mutex lock_;
    std::condition_variable wake_;
    std::atomic<bool> isOver_{false};
    std::string server_;
    uint32_t generation_ = 0, frame_ = 0;
    std::unordered_map<std::string, Picture> pictures_;
    Worker thread_;

    void forgetAll();
    void run();
};

} // namespace gf

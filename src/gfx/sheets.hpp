#pragma once

#include <atomic>
#include <deque>
#include <string>
#include <vector>
#include "gfx/gpu.hpp"
#include "platform/worker.hpp"

namespace gf {

/** The pictures of the game. Two threads read them, so that the first page does not wait for all of them. */
class Sheets {
public:
    struct Sheet {
        std::string path;
        Texture* texture = nullptr;
        int width = 0, height = 0;
        std::atomic<bool> isReady{false}, isOver{false};
    };

    /** Only makes room for it, if the file is there. The first ones are read first. */
    const Sheet* add(const std::string& path);
    void start();
    /** Until this one is there, or cannot be read. */
    void waitFor(const Sheet* sheet) const;
    void shutdown();

private:
    std::deque<Sheet> sheets_; // they never move
    std::atomic<size_t> next_{0};
    std::atomic<bool> isStopped_{false};
    Worker workers_[2];
    void run();
};

} // namespace gf

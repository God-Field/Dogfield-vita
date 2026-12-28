#pragma once

#include <cstddef>
#include <functional>
#include <pthread.h>

namespace gf {

/** A thread with a stack of a chosen size: a TLS handshake needs more than std::thread gives on the Vita. */
class Worker {
public:
    Worker() = default;
    Worker(const Worker&) = delete;
    Worker& operator=(const Worker&) = delete;
    ~Worker() { join(); }

    bool start(std::function<void()> work, size_t stackBytes = 256 * 1024) {
        join();
        work_ = std::move(work);
        pthread_attr_t attributes;
        pthread_attr_init(&attributes);
        pthread_attr_setstacksize(&attributes, stackBytes);
        isStarted_ = pthread_create(&thread_, &attributes, run, this) == 0;
        pthread_attr_destroy(&attributes);
        return isStarted_;
    }
    bool isStarted() const { return isStarted_; }
    void join() {
        if (isStarted_) pthread_join(thread_, nullptr);
        isStarted_ = false;
    }

private:
    static void* run(void* self) {
        static_cast<Worker*>(self)->work_();
        return nullptr;
    }

    std::function<void()> work_;
    pthread_t thread_{};
    bool isStarted_ = false;
};

} // namespace gf

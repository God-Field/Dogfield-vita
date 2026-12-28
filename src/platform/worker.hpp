#pragma once

#include <cstddef>
#include <functional>
#include <pthread.h>
#ifdef __vita__
#include <psp2/kernel/threadmgr.h>
#endif

namespace gf {

/** A thread with a stack of a chosen size: a TLS handshake needs more than std::thread gives on the Vita. */
class Worker {
public:
    Worker() = default;
    Worker(const Worker&) = delete;
    Worker& operator=(const Worker&) = delete;
    ~Worker() { join(); }

    enum class Priority { Low, High };
    bool start(std::function<void()> work, size_t stackBytes = 256 * 1024, Priority priority = Priority::Low) {
        join();
        priority_ = priority;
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
        auto* worker = static_cast<Worker*>(self);
#ifdef __vita__
        // The first core belongs to the pages. Whatever else goes on must not hold up a frame.
        const SceUID id = sceKernelGetThreadId();
        sceKernelChangeThreadCpuAffinityMask(id, SCE_KERNEL_CPU_MASK_USER_1 | SCE_KERNEL_CPU_MASK_USER_2);
        sceKernelChangeThreadPriority(id, worker->priority_ == Priority::High ? 0x10000100 - 32 : 0x10000100 + 16);
#endif
        worker->work_();
        return nullptr;
    }

    std::function<void()> work_;
    Priority priority_ = Priority::Low;
    pthread_t thread_{};
    bool isStarted_ = false;
};

} // namespace gf

#include "kernel_objects.hpp"
#include <atomic>
#include <psp2/kernel/threadmgr.h>

// CMakeLists.txt sends every use of these functions here, those of the libraries included.
static std::atomic<int> alive{0}, refused{0};

/** What the kernel said, counted. A test build refuses as many as a real console, which emulators do not. */
template <typename Create> static SceUID counted(Create create) {
#ifdef GODFIELD_KERNEL_LIMIT
    if (alive >= GODFIELD_KERNEL_LIMIT) {
        ++refused;
        return static_cast<SceUID>(0x8002450D); // UID_RL_OVERFLOW
    }
#endif
    const SceUID id = create();
    ++(id < 0 ? refused : alive);
    return id;
}
static int dropped(int result) {
    if (result >= 0) --alive;
    return result;
}

extern "C" {

SceUID __real_sceKernelCreateSema(const char*, SceUInt, int, int, SceKernelSemaOptParam*);
SceUID __real_sceKernelCreateMutex(const char*, SceUInt, int, SceKernelMutexOptParam*);
SceUID __real_sceKernelCreateEventFlag(const char*, int, int, SceKernelEventFlagOptParam*);
int __real_sceKernelDeleteSema(SceUID);
int __real_sceKernelDeleteMutex(SceUID);
int __real_sceKernelDeleteEventFlag(int);

SceUID __wrap_sceKernelCreateSema(const char* name, SceUInt attr, int value, int most, SceKernelSemaOptParam* option) {
    return counted([&] { return __real_sceKernelCreateSema(name, attr, value, most, option); });
}
SceUID __wrap_sceKernelCreateMutex(const char* name, SceUInt attr, int count, SceKernelMutexOptParam* option) {
    return counted([&] { return __real_sceKernelCreateMutex(name, attr, count, option); });
}
SceUID __wrap_sceKernelCreateEventFlag(const char* name, int attr, int bits, SceKernelEventFlagOptParam* option) {
    return counted([&] { return __real_sceKernelCreateEventFlag(name, attr, bits, option); });
}
int __wrap_sceKernelDeleteSema(SceUID id) { return dropped(__real_sceKernelDeleteSema(id)); }
int __wrap_sceKernelDeleteMutex(SceUID id) { return dropped(__real_sceKernelDeleteMutex(id)); }
int __wrap_sceKernelDeleteEventFlag(int id) { return dropped(__real_sceKernelDeleteEventFlag(id)); }

}

namespace gf {

KernelObjects kernelObjects() {
    return {alive, refused};
}

} // namespace gf

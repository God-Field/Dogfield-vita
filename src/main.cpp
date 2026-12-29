#include <algorithm>
#include <atomic>
#include <ctime>
#include <memory>
#include <utility>
#include <psp2/apputil.h>
#include <psp2/common_dialog.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/power.h>
#include "audio/audio_manager.hpp"
#include "gfx/canvas.hpp"
#include "net/http_client.hpp"
#include "net/save_file.hpp"
#include "platform/kernel_objects.hpp"
#include "platform/log.hpp"
#include "platform/network.hpp"
#include "platform/system.hpp"
#include "ui/app.hpp"

// newlib and the main thread take their sizes from these. The rest of the memory stays for the GPU.
extern "C" {
unsigned int _newlib_heap_size_user = 128 * 1024 * 1024;
unsigned int sceUserMainThreadStackSize = 1024 * 1024;
}

/** Set after the console slept, when every connection is dead. */
static std::atomic<bool> hasSlept{false};

static int onPower(int, int, int flags, void*) {
    if (flags & (SCE_POWER_CB_SYSTEM_RESUME | SCE_POWER_CB_APP_RESUME)) hasSlept = true;
    return 0;
}

int main() {
    gf::logLine("Start");
    // A game starts at three quarters of what the console can do.
    scePowerSetArmClockFrequency(444);
    scePowerSetBusClockFrequency(222);
    scePowerSetGpuClockFrequency(222);
    scePowerSetGpuXbarClockFrequency(166);
    sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(), SCE_KERNEL_CPU_MASK_USER_0);
    SceAppUtilInitParam utilInit{};
    SceAppUtilBootParam utilBoot{};
    sceAppUtilInit(&utilInit, &utilBoot);
    SceCommonDialogConfigParam dialogs;
    sceCommonDialogConfigParamInit(&dialogs); // the language and the button that confirms are those of the console
    sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_LANG, reinterpret_cast<int*>(&dialogs.language));
    sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_ENTER_BUTTON, reinterpret_cast<int*>(&dialogs.enterButtonAssign));
    sceCommonDialogSetConfigParam(&dialogs);
    const SceUID power = sceKernelCreateCallback("power", 0, onPower, nullptr);
    scePowerRegisterCallback(power);

    gf::startNetwork();
    gf::HttpClient::initGlobal();
    gf::logLine("%d locks after the network", gf::kernelObjects().alive);
    gf::Canvas canvas;
    const bool isReady = gf::gpu::init() && canvas.init();
    gf::AudioManager audio;
    audio.init();
    gf::InputState input;
    input.init();
    if (isReady) {
        const auto app = std::make_unique<gf::App>(canvas, audio);
        app->init();
        gf::logLine("Ready after %llu ms", static_cast<unsigned long long>(sceKernelGetProcessTimeWide() / 1000));
        uint64_t last = sceKernelGetProcessTimeWide(), awakeAt = 0;
        uint64_t since = last, busy = 0, worst = 0;
        int frames = 0, slow = 0;
        std::string worstPage;
        std::time_t seen = std::time(nullptr);
        // The game ends when the player closes it with the PS button, as everything on this console.
        while (true) {
            sceKernelCheckCallback(); // calls onPower
            // On the home screen the game stands still too, which no callback tells.
            const std::time_t before = std::exchange(seen, std::time(nullptr));
            if (hasSlept.exchange(false) || seen - before > 2) {
                gf::logLine("Back after %lld s", static_cast<long long>(seen - before));
                app->reconnect();
            }
            const uint64_t now = sceKernelGetProcessTimeWide();
            const float dtMs = std::min(static_cast<float>(now - last) / 1000.0f, 100.0f);
            last = now;
            // Nobody presses anything while the others play.
            if (app->isBusy() && now - awakeAt > 5000000) {
                gf::keepAwake();
                awakeAt = now;
            }
            input.update(dtMs);
            app->frame(input, dtMs);
            // What a frame took without waiting for the screen. More than 16 ms are seen as a jerk.
            const uint64_t took = sceKernelGetProcessTimeWide() - now - static_cast<uint64_t>(gf::gpu::waitedMs() * 1000);
            busy += took, ++frames;
            if (took > 16000) ++slow;
            if (took > worst) worst = took, worstPage = app->ui().screen();
            if (now - since > 10000000) {
                const auto locks = gf::kernelObjects();
                gf::logLine("%.1f frames a second, %.1f ms each, %d slow, worst %.1f ms on page %s, %d locks, %d refused", frames * 1e6 / static_cast<double>(now - since), static_cast<double>(busy) / frames / 1000, slow, static_cast<double>(worst) / 1000, worstPage.c_str(), locks.alive, locks.refused);
                since = now, busy = worst = 0, frames = slow = 0;
            }
        }
    }
    gf::finishSaves();
    audio.shutdown();
    canvas.shutdown();
    gf::gpu::shutdown();
    gf::HttpClient::cleanupGlobal();
    gf::stopNetwork();
    sceKernelExitProcess(0);
    return 0;
}

#include <algorithm>
#include <psp2/apputil.h>
#include <psp2/common_dialog.h>
#include <psp2/kernel/processmgr.h>
#include "audio/audio_manager.hpp"
#include "gfx/painter.hpp"
#include "net/http_client.hpp"
#include "net/save_file.hpp"
#include "platform/log.hpp"
#include "platform/network.hpp"
#include "ui/bringup.hpp"
#include "ui/input.hpp"

// newlib and the main thread take their sizes from these. The rest of the memory stays for the GPU.
extern "C" {
unsigned int _newlib_heap_size_user = 128 * 1024 * 1024;
unsigned int sceUserMainThreadStackSize = 1024 * 1024;
}

int main() {
    gf::logLine("Start");
    SceAppUtilInitParam utilInit{};
    SceAppUtilBootParam utilBoot{};
    sceAppUtilInit(&utilInit, &utilBoot);
    SceCommonDialogConfigParam dialogs;
    sceCommonDialogConfigParamInit(&dialogs); // the language and the button that confirms are those of the console
    sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_LANG, reinterpret_cast<int*>(&dialogs.language));
    sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_ENTER_BUTTON, reinterpret_cast<int*>(&dialogs.enterButtonAssign));
    sceCommonDialogSetConfigParam(&dialogs);

    gf::startNetwork();
    gf::HttpClient::initGlobal();
    gf::Painter painter;
    const bool isReady = painter.init();
    gf::AudioManager audio;
    audio.init();
    gf::InputState input;
    input.init();
    {
        gf::BringUp screen(painter, audio);
        screen.init();
        gf::logLine("Ready after %llu ms", static_cast<unsigned long long>(sceKernelGetProcessTimeWide() / 1000));
        uint64_t last = sceKernelGetProcessTimeWide();
        while (isReady && !input.pressed(gf::KEY_START)) {
            const uint64_t now = sceKernelGetProcessTimeWide();
            const float dtMs = std::min(static_cast<float>(now - last) / 1000.0f, 100.0f);
            last = now;
            input.update(dtMs);
            screen.update(input, dtMs);
            painter.beginFrame();
            screen.render(input);
            painter.endFrame();
        }
        screen.shutdown();
    }
    gf::finishSaves();
    audio.shutdown();
    painter.shutdown();
    gf::HttpClient::cleanupGlobal();
    gf::stopNetwork();
    sceKernelExitProcess(0);
    return 0;
}

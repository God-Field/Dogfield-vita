#include "network.hpp"
#include <cstdlib>
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <psp2/sysmodule.h>
#include "log.hpp"

namespace gf {

static void* memory = nullptr;

bool startNetwork() {
    sceSysmoduleLoadModule(SCE_SYSMODULE_NET);
    constexpr int SIZE = 1024 * 1024;
    memory = malloc(SIZE);
    SceNetInitParam settings{memory, SIZE, 0};
    int result = sceNetInit(&settings);
    if (result < 0) {
        logLine("sceNetInit failed: 0x%08x", result);
        return false;
    }
    result = sceNetCtlInit();
    if (result < 0) logLine("sceNetCtlInit: 0x%08x", result);
    return true;
}

void stopNetwork() {
    sceNetCtlTerm();
    sceNetTerm();
    free(memory);
    memory = nullptr;
}

bool isOnline() {
    int state = 0;
    return sceNetCtlInetGetState(&state) >= 0 && state == SCE_NETCTL_STATE_CONNECTED;
}

} // namespace gf

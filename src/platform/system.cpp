#include "system.hpp"
#include <psp2/apputil.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/rtc.h>

namespace gf {

void openWebPage(const std::string& url) {
    SceAppUtilWebBrowserParam param{};
    param.str = url.c_str();
    param.strlen = static_cast<SceSize>(url.size());
    sceAppUtilLaunchWebBrowser(&param);
}

long zoneSeconds() {
    SceRtcTick now, local;
    if (sceRtcGetCurrentTick(&now) < 0 || sceRtcConvertUtcToLocalTime(&now, &local) < 0) return 0;
    return static_cast<long>((static_cast<int64_t>(local.tick) - static_cast<int64_t>(now.tick)) / 1000000);
}

void keepAwake() { sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DISABLE_AUTO_SUSPEND); sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DISABLE_OLED_OFF); }

} // namespace gf

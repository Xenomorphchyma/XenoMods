#include "xeno_plugin_api.h"
#include "xeno_settings_v1.h"

namespace xr {
struct Setting {
    const wchar_t *modern, *classic, *key;
    int lo, hi, modernValue, classicValue;
};
constexpr Setting settings[] = {
#include "balance.inc"
};
constexpr int count = static_cast<int>(_countof(settings));
struct Profile {
    int original = 0;
    int values[2][count]{};
    constexpr Profile() {
        for (int i=0; i<count; ++i) {
            values[0][i]=settings[i].modernValue;
            values[1][i]=settings[i].classicValue;
        }
    }
};
Profile current;

template<class Visit>
bool Each(Profile& data, Visit visit) {
    if (visit(L"Balance", L"OriginalBalance", data.original, 0, 1)) return true;
    for (int bank=0; bank<2; ++bank) {
        for (int i=0; i<count; ++i) {
            const auto& s=settings[i];
            if (visit(bank?s.classic:s.modern, s.key, data.values[bank][i], s.lo, s.hi)) return true;
        }
    }
    return false;
}
}

// The game calls this from Mod_ZelRangers on its main thread.
extern "C" int __cdecl XenoRangers_GetConfigInt(int key) {
    if (key<0 || key>=xr::count) return -1;
    const auto& values=xr::current.values[xr::current.original];
    // IDs 13..22 are paired min/max values for ShipImproveItems.
    if (key>=14 && key<=22 && key%2==0 && values[key]<values[key-1]) return values[key-1];
    return values[key];
}

extern "C" BOOL WINAPI XenoPlugin_Query(XenoPluginInfoV1* info) {
    if (!info || info->size<XENO_PLUGIN_INFO_V1_BASE_SIZE) return FALSE;
    info->requiredHostApi=XENO_NATIVE_HOST_API_V1;
    lstrcpynW(info->id,L"XenoRangers",_countof(info->id));
    lstrcpynW(info->version,L"1.3.0",_countof(info->version));
    lstrcpynW(info->description,L"Ranger recruitment and upgrade profiles",_countof(info->description));
    if (info->size>=sizeof(*info)) info->exclusiveCapabilities=0;
    return TRUE;
}

extern "C" DWORD WINAPI XenoPlugin_Initialize(const XenoPluginHostV1* host) {
    if (!host || host->size<sizeof(*host) || host->apiVersion<XENO_NATIVE_HOST_API_V1 ||
        !host->configGetInt || !host->configPath) return 1;
    xr::Profile next;
    xr::Each(next,[&](auto section,auto key,int& value,int lo,int hi) {
        value=host->configGetInt(host->configPath,section,key,value,lo,hi);
        return false;
    });
    xr::current=next;
    return 0;
}

extern "C" DWORD WINAPI XenoPlugin_SettingsV1(XenoSettingsV1* request) {
    using S=XenoSettingsV1;
    static XenoDraftV1<xr::Profile> draft;
    return draft.Run(request,xr::current,[](S& r,xr::Profile& p) -> DWORD {
        return xr::Each(p,[&](auto section,auto key,int& value,int lo,int hi) {
            return r.Bind(section,key,value,lo,hi);
        }) ? S::Live : S::Restart;
    });
}

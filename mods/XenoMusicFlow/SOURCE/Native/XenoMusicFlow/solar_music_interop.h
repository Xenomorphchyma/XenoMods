#pragma once
#include <windows.h>

// SolEngine music extension V1. Optional: use GetModuleHandle, never load a second DLL.
//
// Solar hooks TMusicControl.PlayCategory to swap in faction categories. A mod that
// schedules music (holds a track, crossfades) registers one play filter instead of
// patching that function a second time. Solar calls it with the final category:
//   return 1 -> Solar plays it now;
//   return 0 -> the client keeps the request and plays it later itself through
//               SolEngine_PlayMusicOriginalV1 (the vanilla PlayCategory: no
//               substitution, no filter).
// The filter runs on the game's main thread, is cdecl and must not throw or unwind
// through Solar. Copy `category` if it is needed after returning.
using SolMusicFilterV1 = int (__cdecl*)(void* musicControl, const wchar_t* category, void* context);

// owner: nonempty zero-terminated ID of at most 63 bytes. filter=nullptr releases
// THIS owner's filter. Result: 0 success/idempotent, 1 invalid ID, 2 another owner
// holds the filter, 3 Solar's PlayCategory hook is not installed (then hook the game
// yourself, as without Solar).
using SolEngineSetMusicFilterV1 = int (__cdecl*)(const char* owner, SolMusicFilterV1 filter, void* context);
// Result: 0 played, 1 nil argument, 3 Solar's PlayCategory hook is not installed.
using SolEnginePlayMusicOriginalV1 = int (__cdecl*)(void* musicControl, const wchar_t* category);

struct SolarMusicApiV1
{
    SolEngineSetMusicFilterV1 setFilter = nullptr;
    SolEnginePlayMusicOriginalV1 playOriginal = nullptr;
};

inline SolarMusicApiV1 FindSolarMusicApi()
{
    SolarMusicApiV1 api;
    HMODULE engine = GetModuleHandleW(L"SolEngine.XenoPlugin.dll");
    if (!engine) return api;
    api.setFilter = reinterpret_cast<SolEngineSetMusicFilterV1>(
        GetProcAddress(engine, "SolEngine_SetMusicFilterV1"));
    api.playOriginal = reinterpret_cast<SolEnginePlayMusicOriginalV1>(
        GetProcAddress(engine, "SolEngine_PlayMusicOriginalV1"));
    if (!api.setFilter || !api.playOriginal) api = {};
    return api;
}

// In the music mod's Initialize, AFTER its other hooks are installed:
//   auto api = FindSolarMusicApi();
//   if (api.setFilter && api.setFilter("YourMusicMod", &Filter, nullptr) == 0) {
//       /* do not hook PlayCategory; replay held requests with api.playOriginal */
//   }
// If initialization later fails, api.setFilter("YourMusicMod", nullptr, nullptr).

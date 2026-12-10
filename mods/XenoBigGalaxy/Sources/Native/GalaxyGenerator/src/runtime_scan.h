#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <string>

#include "../include/xeno_plugin_api.h"

namespace xgg
{
    struct RuntimePoints
    {
        // "legacy" ($O- release builds) or "optimized" ($O+ 2026-10 prerelease).
        const wchar_t* profile = L"";
        unsigned char* sector = nullptr;
        // The optimized TGalaxy.Create keeps Self in EBX instead of EAX.
        bool sectorInEbx = false;
        // EBP-relative GenerateGalaxyLayout locals used by the stubs.
        int frameSelf = -0x04;
        int frameStarIndex = -0x0C;
        int frameSector = -0x64;
        int frameRetryCount = -0xB0;
        unsigned char* contour = nullptr;
        unsigned char* contourRemove = nullptr;
        unsigned char* contourOriginalTarget = nullptr;
        unsigned char* distribution = nullptr;
        unsigned char* distributionComplete = nullptr;
        unsigned char* retry = nullptr;
        unsigned char* geometryCall = nullptr;
        unsigned char* geometryOriginalTarget = nullptr;
        unsigned char* fullGenerator = nullptr;
        bool fullGeneratorForeign = false;
        unsigned char* solarGeneratorEntry = nullptr;
        void* solarNativeRequest = nullptr; // optional public SolEngine interop V1
        unsigned char* solarChoiceCall = nullptr;
        void* solarChoiceTarget = nullptr;
        void*** configRootSlot = nullptr;
        int** mapWidthSlot = nullptr;
        int** mapHeightSlot = nullptr;
        void* parCount = nullptr;
        void* parGet = nullptr;
    };

    struct RuntimeBaseSchedulerPoint
    {
        unsigned char* call = nullptr;
        unsigned char* originalTarget = nullptr;
    };

    bool DiscoverRuntimePoints(
        void* imageBase,
        RuntimePoints& points,
        std::wstring& error,
        const XenoPluginHostV1* host = nullptr);

    bool DiscoverRuntimeBaseSchedulerPoint(
        void* imageBase,
        RuntimeBaseSchedulerPoint& point,
        std::wstring& error);

    bool InstallSolGeneratorBridge(const XenoPluginHostV1* host,
        const RuntimePoints& points, std::wstring& error);
}

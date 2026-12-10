#pragma once

#include "xeno_plugin_api.h"
#include <cstdint>
#include <string>

namespace xmf
{
    // Public SolHook v1 ABI prefix (gh_types.pas). No private Solar globals.
    struct SolHookSpecV1
    {
        std::uint32_t size;
        const char* name;
        const char* owner;
        std::uint32_t kind;
        std::uintptr_t address;
        std::uintptr_t expected;
        const unsigned char* expectedBytes;
        std::uint32_t expectedLength;
        void* replacement;
        void** original;
    };

    struct SolHookApiV1
    {
        std::uint32_t size;
        std::uint32_t version;
        std::int32_t (__cdecl* install)(const SolHookSpecV1*);
        std::int32_t (__cdecl* owner)(std::uintptr_t, char*, std::int32_t);
        void* log;
        void* report;
        std::uintptr_t (__cdecl* resolve)(const char*);
        void* buildExact;
    };

    const SolHookApiV1* FindSolHookApi(const XenoPluginHostV1* host);
    bool SolEngineOwnsMusic(const SolHookApiV1* api, const unsigned char* entry);
    bool InstallSolHookMusic(const SolHookApiV1* api, unsigned char* body,
        void* replacement, std::uintptr_t& original, std::wstring& error);
}

#include "music_sol_hook.h"
#include <cstring>

namespace xmf
{
    static_assert(sizeof(SolHookSpecV1) == 40, "SolHook x86 spec ABI changed");
    static_assert(sizeof(SolHookApiV1) == 32, "SolHook x86 API ABI changed");

    namespace
    {
        bool ValidApi(const SolHookApiV1* api)
        {
            return api && api->size >= sizeof(SolHookApiV1) && api->version >= 1 &&
                api->install && api->owner && api->resolve;
        }
    }

    const SolHookApiV1* FindSolHookApi(const XenoPluginHostV1* host)
    {
        const HMODULE module = GetModuleHandleW(L"SolHook.XenoPlugin.dll");
        if (!module || !host) return nullptr;
        using EnsureFn = std::int32_t (__cdecl*)(const XenoPluginHostV1*);
        using ApiFn = const SolHookApiV1* (__cdecl*)();
        const auto ensure = reinterpret_cast<EnsureFn>(GetProcAddress(module, "SolHook_EnsureInit"));
        const auto getApi = reinterpret_cast<ApiFn>(GetProcAddress(module, "SolHook_GetApi"));
        if (!ensure || !getApi || ensure(host) != 0) return nullptr;
        const auto* api = getApi();
        return ValidApi(api) ? api : nullptr;
    }

    bool SolEngineOwnsMusic(const SolHookApiV1* api, const unsigned char* entry)
    {
        if (!ValidApi(api) || !entry || entry[0] != 0xE9 ||
            api->resolve("TMusicControl.PlayCategory") != reinterpret_cast<std::uintptr_t>(entry))
        {
            return false;
        }
        char owner[64] = {};
        return api->owner(reinterpret_cast<std::uintptr_t>(entry), owner, sizeof(owner)) == 1 &&
            std::memcmp(owner, "SolEngine", sizeof("SolEngine")) == 0;
    }

    bool InstallSolHookMusic(const SolHookApiV1* api, unsigned char* body,
        void* replacement, std::uintptr_t& original, std::wstring& error)
    {
        // Both supported Delphi profiles have five PUSH ECX instructions
        // immediately after push ebp / mov ebp,esp / xor ecx,ecx (five bytes).
        static const unsigned char expected[] = { 0x51, 0x51, 0x51, 0x51, 0x51 };
        if (!ValidApi(api) || !body || !replacement ||
            std::memcmp(body, expected, sizeof(expected)) != 0)
        {
            error = L"SolHook music body validation failed";
            return false;
        }
        // SolHook turns a hook off after an access violation in the module of
        // its replacement, also one that module catches itself. The sampler
        // reads stream fields that may be freed under __try, so the replacement
        // is a jump outside this DLL: a handled fault leaves the hook on.
        auto* relay = static_cast<unsigned char*>(
            VirtualAlloc(nullptr, 5, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
        if (!relay)
        {
            error = L"VirtualAlloc failed: " + std::to_wstring(GetLastError());
            return false;
        }
        const std::int32_t jump = static_cast<std::int32_t>(
            static_cast<unsigned char*>(replacement) - (relay + 5));
        relay[0] = 0xE9;
        std::memcpy(relay + 1, &jump, sizeof(jump));
        FlushInstructionCache(GetCurrentProcess(), relay, 5);
        void* trampoline = nullptr;
        SolHookSpecV1 spec = {};
        spec.size = sizeof(spec);
        spec.name = "XenoMusicFlow.PlayCategoryBody";
        spec.owner = "XenoMusicFlow";
        spec.kind = 3; // GH_KIND_DETOUR, fixed whole position-independent instructions.
        spec.address = reinterpret_cast<std::uintptr_t>(body);
        spec.expectedBytes = expected;
        spec.expectedLength = sizeof(expected);
        spec.replacement = relay;
        spec.original = &trampoline;
        const auto result = api->install(&spec);
        if (result != 0 || !trampoline)
        {
            VirtualFree(relay, 0, MEM_RELEASE);
            error = L"SolHook music bridge refused result=" + std::to_wstring(result);
            return false;
        }
        original = reinterpret_cast<std::uintptr_t>(trampoline);
        return true;
    }
}

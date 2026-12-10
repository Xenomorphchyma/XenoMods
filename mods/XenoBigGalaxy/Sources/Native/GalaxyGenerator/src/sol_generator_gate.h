#pragma once

#include "sol_hook_bridge.h"

namespace xgg
{
    namespace sol_bridge
    {
        struct GeneratorGate
        {
            unsigned char* call = nullptr;
            void* choice = nullptr;
            void* original = nullptr;
        };

        inline bool ReadablePointer(std::uintptr_t address)
        {
            MEMORY_BASIC_INFORMATION region = {};
            if (!VirtualQuery(reinterpret_cast<void*>(address), &region, sizeof(region)) ||
                region.State != MEM_COMMIT || (region.Protect & (PAGE_GUARD | PAGE_NOACCESS)) ||
                !(region.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY |
                    PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY))) return false;
            const auto end = reinterpret_cast<std::uintptr_t>(region.BaseAddress) + region.RegionSize;
            return address <= end && end - address >= sizeof(std::uint32_t);
        }

        // generator.pas GenEntryHook. Resolve it through the verified public
        // entry detour, rather than scanning/patching an arbitrary Solar function.
        inline GeneratorGate FindGeneratorGate(const unsigned char* entry,
            const ModuleRange& solHook, const ModuleRange& solEngine)
        {
            if (!IsSolEngineDetour(entry, solHook, solEngine)) return {};
            auto target = JumpTarget(entry);
            std::uintptr_t guardedOriginal = 0;
            if (!solEngine.Contains(target))
            {
                guardedOriginal = JumpTarget(reinterpret_cast<const unsigned char*>(target) + 33);
                target = JumpTarget(reinterpret_cast<const unsigned char*>(target) + 27);
            }
            const auto* code = reinterpret_cast<const unsigned char*>(target);
            if (!solEngine.Contains(target, 35) || !ReadableExecutable(code, 35)) return {};
            // Save EAX/EDX/ECX; call GenUsePort; test AL; restore arguments;
            // false: jmp [gOrigGen]; true: GenHookBody(gal,race); ret.
            const int pattern[] = {
                0x50, 0x52, 0x51, 0xE8, -1, -1, -1, -1,
                0x84, 0xC0, 0x59, 0x5A, 0x58, 0x75, 0x06,
                0xFF, 0x25, -1, -1, -1, -1,
                0x0F, 0xB6, 0xD2, 0x52, 0x50, 0xE8, -1, -1, -1, -1,
                0x83, 0xC4, 0x08, 0xC3
            };
            for (size_t i = 0; i < _countof(pattern); ++i)
                if (pattern[i] >= 0 && code[i] != pattern[i]) return {};
            const auto choice = JumpTarget(code + 3); // E8 has the same rel32 encoding.
            const auto port = JumpTarget(code + 26);
            const auto slot = Read32(code + 17);
            if (!solEngine.Contains(choice) || !solEngine.Contains(port) ||
                !ReadableExecutable(reinterpret_cast<void*>(choice), 1) ||
                !ReadableExecutable(reinterpret_cast<void*>(port), 1) ||
                !solEngine.Contains(slot, 4) || !ReadablePointer(slot)) return {};
            const auto* original = reinterpret_cast<const unsigned char*>(Read32(
                reinterpret_cast<const unsigned char*>(slot)));
            if (guardedOriginal && guardedOriginal != reinterpret_cast<std::uintptr_t>(original)) return {};
            if (!ReadableExecutable(original, 14) || !ReadableExecutable(entry, 14)) return {};
            // SolHook displaced nine bytes of whole instructions, not a callable
            // copy of another E9. Its trampoline must resume at this exact entry +9.
            const unsigned char prefix[] = { 0x55, 0x8B, 0xEC, 0x81, 0xC4 };
            const unsigned char suffix[] = { 0x53, 0x56, 0x57, 0x33, 0xC9 };
            std::int32_t frame = 0;
            std::memcpy(&frame, original + 5, sizeof(frame));
            if (std::memcmp(original, prefix, sizeof(prefix)) != 0 ||
                frame >= 0 || frame < -4096 || (frame & 3) || original[9] != 0xE9 ||
                JumpTarget(original + 9) != reinterpret_cast<std::uintptr_t>(entry + 9) ||
                std::memcmp(entry + 9, suffix, sizeof(suffix)) != 0) return {};
            return { const_cast<unsigned char*>(code + 3), reinterpret_cast<void*>(choice),
                const_cast<unsigned char*>(original) };
        }

        // Public SolHook specification, through v4. Keeping the optional tail
        // zeroed also makes SolHook's diagnostic record copies well-defined.
        struct HookSpec
        {
            std::uint32_t size;
            const char* name;
            const char* owner;
            std::uint32_t kind;
            std::uintptr_t address;
            std::uintptr_t expected;
            const unsigned char* bytes;
            std::uint32_t length;
            void* replacement;
            void** original;
            std::uint32_t flags;
            const unsigned char* mask;
            void* gate;
            std::uint32_t registers;
            std::uintptr_t alternate;
        };
        static_assert(sizeof(HookSpec) == 60, "SolHook x86 spec ABI changed");

        inline int __cdecl UseNativeGenerator() { return 0; }
    }
}

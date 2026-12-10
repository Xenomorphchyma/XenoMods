#pragma once

#include <windows.h>
#include <cstdint>
#include <cstring>

namespace xgg
{
    namespace sol_bridge
    {
        struct ModuleRange
        {
            std::uintptr_t base = 0;
            size_t size = 0;

            bool Contains(std::uintptr_t address, size_t length = 1) const
            {
                return base && address >= base && length <= size &&
                    address - base <= size - length;
            }
        };

        inline bool ReadableExecutable(const void* address, size_t length)
        {
            auto cursor = reinterpret_cast<std::uintptr_t>(address);
            if (!cursor || !length || cursor + length < cursor)
            {
                return false;
            }
            const auto end = cursor + length;
            while (cursor < end)
            {
                MEMORY_BASIC_INFORMATION region = {};
                if (!VirtualQuery(reinterpret_cast<const void*>(cursor), &region, sizeof(region)) ||
                    region.State != MEM_COMMIT ||
                    (region.Protect & (PAGE_GUARD | PAGE_NOACCESS)) ||
                    !(region.Protect &
                        (PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)))
                {
                    return false;
                }
                const auto next = reinterpret_cast<std::uintptr_t>(region.BaseAddress) + region.RegionSize;
                if (next <= cursor)
                {
                    return false;
                }
                cursor = next;
            }
            return true;
        }

        inline std::uint32_t Read32(const unsigned char* address)
        {
            std::uint32_t value = 0;
            std::memcpy(&value, address, sizeof(value));
            return value;
        }

        inline std::uintptr_t JumpTarget(const unsigned char* jump)
        {
            std::int32_t relative = 0;
            std::memcpy(&relative, jump + 1, sizeof(relative));
            return reinterpret_cast<std::uintptr_t>(jump) + 5 + relative;
        }

        // SolHook's GuardThunk (gh_core.pas) preserves flags on both paths.
        // Accept precisely that wrapper, not an arbitrary chain of jumps.
        inline bool IsSolEngineDetour(
            const unsigned char* entry,
            const ModuleRange& solHook,
            const ModuleRange& solEngine)
        {
            if (!ReadableExecutable(entry, 5) || entry[0] != 0xE9)
            {
                return false;
            }
            const auto target = JumpTarget(entry);
            if (solEngine.Contains(target))
            {
                return ReadableExecutable(reinterpret_cast<const void*>(target), 1);
            }
            const auto* guard = reinterpret_cast<const unsigned char*>(target);
            MEMORY_BASIC_INFORMATION region = {};
            if (!ReadableExecutable(guard, 38) ||
                !VirtualQuery(guard, &region, sizeof(region)) || region.Type != MEM_PRIVATE)
            {
                return false;
            }
            if (guard[0] != 0x9C || guard[1] != 0xFF || guard[2] != 0x05 ||
                guard[7] != 0xC7 || guard[8] != 0x05 ||
                guard[17] != 0x80 || guard[18] != 0x3D || guard[23] != 0 ||
                guard[24] != 0x75 || guard[25] != 0x06 || guard[26] != 0x9D ||
                guard[27] != 0xE9 || guard[32] != 0x9D || guard[33] != 0xE9 ||
                !solHook.Contains(Read32(guard + 3), 4) ||
                !solHook.Contains(Read32(guard + 9), 4) ||
                !solHook.Contains(Read32(guard + 19), 1) ||
                Read32(guard + 13) == 0 || Read32(guard + 13) > 512)
            {
                return false;
            }
            const auto replacement = JumpTarget(guard + 27);
            const auto original = JumpTarget(guard + 33);
            return solEngine.Contains(replacement) &&
                ReadableExecutable(reinterpret_cast<const void*>(replacement), 1) &&
                original != target && original != reinterpret_cast<std::uintptr_t>(entry) &&
                ReadableExecutable(reinterpret_cast<const void*>(original), 1);
        }
    }
}

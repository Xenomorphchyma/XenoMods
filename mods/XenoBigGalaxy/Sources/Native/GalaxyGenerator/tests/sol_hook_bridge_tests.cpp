#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

// Substitute module/export lookup only. Exercise the production scanner without
// loading Solar DLLs, executing game code or exposing a test API in the plugin.
HMODULE WINAPI TestGetModuleHandleW(LPCWSTR name);
FARPROC WINAPI TestGetProcAddress(HMODULE module, LPCSTR name);
#define GetModuleHandleW TestGetModuleHandleW
#define GetProcAddress TestGetProcAddress
#include "../src/runtime_scan.cpp"
#undef GetModuleHandleW
#undef GetProcAddress
#include "../src/xeno_galaxy_generator.cpp"

namespace
{
    unsigned char* gSolHook = nullptr;
    unsigned char* gSolEngine = nullptr;
    unsigned char* gResolved = nullptr;
    const char* gOwner = "SolEngine";
    int gInstallResult = 0;
    int gInstallCount = 0;
    bool gPublicApi = false;
    int gPublicResult = 0, gPublicRequests = 0;

    void Require(bool condition, const char* message)
    {
        if (!condition) throw std::runtime_error(message);
    }

    struct Allocation
    {
        unsigned char* data;
        explicit Allocation(size_t size) : data(static_cast<unsigned char*>(
            VirtualAlloc(nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE)))
        {
            Require(data != nullptr, "VirtualAlloc failed");
        }
        ~Allocation() { VirtualFree(data, 0, MEM_RELEASE); }
        Allocation(const Allocation&) = delete;
        Allocation& operator=(const Allocation&) = delete;
    };

    void Write32(unsigned char* address, std::uint32_t value)
    {
        std::memcpy(address, &value, sizeof(value));
    }

    void Jump(unsigned char* from, const unsigned char* to)
    {
        from[0] = 0xE9;
        Write32(from + 1, static_cast<std::uint32_t>(
            reinterpret_cast<std::uintptr_t>(to) - reinterpret_cast<std::uintptr_t>(from + 5)));
    }

    void ModuleHeader(unsigned char* image)
    {
        auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(image);
        dos->e_magic = IMAGE_DOS_SIGNATURE;
        dos->e_lfanew = 0x80;
        auto* nt = reinterpret_cast<IMAGE_NT_HEADERS32*>(image + 0x80);
        nt->Signature = IMAGE_NT_SIGNATURE;
        nt->OptionalHeader.SizeOfImage = 4096;
    }

    void Guard(unsigned char* guard, const unsigned char* original)
    {
        const unsigned char code[38] = {
            0x9C, 0xFF, 0x05, 0, 0, 0, 0,
            0xC7, 0x05, 0, 0, 0, 0, 1, 0, 0, 0,
            0x80, 0x3D, 0, 0, 0, 0, 0,
            0x75, 0x06, 0x9D, 0xE9, 0, 0, 0, 0,
            0x9D, 0xE9, 0, 0, 0, 0
        };
        std::memcpy(guard, code, sizeof(code));
        Write32(guard + 3, reinterpret_cast<std::uintptr_t>(gSolHook + 0x800));
        Write32(guard + 9, reinterpret_cast<std::uintptr_t>(gSolHook + 0x804));
        Write32(guard + 19, reinterpret_cast<std::uintptr_t>(gSolHook + 0x808));
        Jump(guard + 27, gSolEngine + 0x800);
        Jump(guard + 33, original);
    }

    void GeneratorDispatch(unsigned char* original)
    {
        auto* code = gSolEngine + 0x800;
        const unsigned char dispatch[] = {
            0x50, 0x52, 0x51, 0xE8, 0, 0, 0, 0, 0x84, 0xC0, 0x59, 0x5A, 0x58,
            0x75, 0x06, 0xFF, 0x25, 0, 0, 0, 0,
            0x0F, 0xB6, 0xD2, 0x52, 0x50, 0xE8, 0, 0, 0, 0, 0x83, 0xC4, 0x08, 0xC3
        };
        std::memcpy(code, dispatch, sizeof(dispatch));
        Jump(code + 3, gSolEngine + 0xA00);
        code[3] = 0xE8;
        Jump(code + 26, gSolEngine + 0xB00);
        code[26] = 0xE8;
        Write32(code + 17, reinterpret_cast<std::uintptr_t>(gSolEngine + 0x900));
        Write32(gSolEngine + 0x900, reinterpret_cast<std::uintptr_t>(original));
        const unsigned char prologue[] = { 0x55, 0x8B, 0xEC, 0x81, 0xC4, 0x88, 0xFE, 0xFF, 0xFF };
        std::memcpy(original, prologue, sizeof(prologue));
        Jump(original + 9, gResolved + 9);
        std::memset(gResolved + 5, 0x90, 4);
        const unsigned char suffix[] = { 0x53, 0x56, 0x57, 0x33, 0xC9 };
        std::memcpy(gResolved + 9, suffix, sizeof(suffix));
        // Model GenUsePort=True (custom/fast generator requested).
        const unsigned char usePort[] = { 0xB8, 1, 0, 0, 0, 0xC3 };
        std::memcpy(gSolEngine + 0xA00, usePort, sizeof(usePort));
        gSolEngine[0xB00] = 0xC3;
    }

    void TestDetours()
    {
        Allocation memory(5 * 4096);
        gSolHook = memory.data;
        gSolEngine = memory.data + 4096;
        auto* guard = memory.data + 8192;
        auto* entry = memory.data + 12288;
        auto* original = memory.data + 16384;
        const xgg::sol_bridge::ModuleRange hook = { reinterpret_cast<std::uintptr_t>(gSolHook), 4096 };
        const xgg::sol_bridge::ModuleRange engine = { reinterpret_cast<std::uintptr_t>(gSolEngine), 4096 };
        const auto accepted = [&]() { return xgg::sol_bridge::IsSolEngineDetour(entry, hook, engine); };
        Jump(entry, gSolEngine + 0x800);
        Require(accepted(), "direct SolEngine detour rejected");
        Jump(entry, guard);
        Guard(guard, original);
        Require(accepted(), "guarded SolEngine detour rejected (startup regression)");
        for (const size_t offset : { 0u, 1u, 2u, 7u, 8u, 17u, 18u, 23u, 24u, 25u, 26u, 27u, 32u, 33u })
        {
            guard[offset] ^= 0xFF;
            Require(!accepted(), "corrupted guard accepted");
            guard[offset] ^= 0xFF;
        }
        for (const size_t offset : { 3u, 9u, 19u })
        {
            Write32(guard + offset, reinterpret_cast<std::uintptr_t>(original));
            Require(!accepted(), "foreign guard data accepted");
            Guard(guard, original);
        }
        Write32(guard + 13, 0);
        Require(!accepted(), "zero guard slot accepted");
        Write32(guard + 13, 513);
        Require(!accepted(), "invalid guard slot accepted");
        Guard(guard, original);
        Jump(guard + 27, original);
        Require(!accepted(), "foreign replacement accepted");
        Guard(guard, entry);
        Require(!accepted(), "recursive guard fallback accepted");
        Jump(entry, entry);
        Require(!accepted(), "self jump accepted");
        Jump(entry, guard);
        Jump(guard, gSolEngine + 0x800);
        Require(!accepted(), "unknown jump wrapper accepted");
        Guard(guard, original);
        DWORD oldProtect = 0;
        Require(VirtualProtect(guard, 4096, PAGE_NOACCESS, &oldProtect) != FALSE, "VirtualProtect failed");
        Require(!accepted(), "unreadable guard accepted");
        Require(VirtualProtect(guard, 4096, oldProtect, &oldProtect) != FALSE, "VirtualProtect restore failed");
        Require(VirtualProtect(guard, 4096, PAGE_READWRITE, &oldProtect) != FALSE, "VirtualProtect failed");
        Require(!accepted(), "non-executable guard accepted");
        Require(VirtualProtect(guard, 4096, oldProtect, &oldProtect) != FALSE, "VirtualProtect restore failed");
        Require(accepted(), "restored guard rejected");
        Require(!xgg::sol_bridge::IsSolEngineDetour(nullptr, hook, engine), "null entry accepted");
        std::cout << "sol_hook_detour_tests=ok\n";
    }

    std::int32_t __cdecl Ensure(const XenoPluginHostV1*) { return 0; }
    std::uintptr_t __cdecl Resolve(const char* name)
    {
        return std::strcmp(name, "ADDR_GenerateConstellationsAndStars") == 0
            ? reinterpret_cast<std::uintptr_t>(gResolved) : 0;
    }
    std::int32_t __cdecl Owner(std::uintptr_t address, char* out, std::int32_t cap)
    {
        if (address != reinterpret_cast<std::uintptr_t>(gResolved) || !gOwner) return 0;
        if (cap > 0) strncpy_s(out, static_cast<size_t>(cap), gOwner, _TRUNCATE);
        return 1;
    }
    std::int32_t __cdecl Install(const xgg::sol_bridge::HookSpec* spec)
    {
        ++gInstallCount;
        Require(spec && spec->size == 60 && spec->kind == 2, "invalid SolHook callsite ABI");
        Require(std::strcmp(spec->name, "XenoBigGalaxy.UseNativeGenerator") == 0,
            "wrong native provider registration name");
        Require(spec->address == reinterpret_cast<std::uintptr_t>(gSolEngine + 0x803) &&
            spec->expected == reinterpret_cast<std::uintptr_t>(gSolEngine + 0xA00),
            "bridge attempted to replace the wrong call");
        if (gInstallResult) return gInstallResult;
        auto* call = reinterpret_cast<unsigned char*>(spec->address);
        Require(call[0] == 0xE8 && xgg::sol_bridge::JumpTarget(call) == spec->expected,
            "SolHook callsite expectation mismatch");
        *spec->original = reinterpret_cast<void*>(spec->expected);
        Jump(call, static_cast<unsigned char*>(spec->replacement));
        call[0] = 0xE8;
        return 0;
    }
    int __cdecl PublicNativeRequest(const char* owner, int enabled)
    {
        Require(std::strcmp(owner, "XenoGalaxyGenerator") == 0 && enabled == 1,
            "public native request ABI mismatch");
        ++gPublicRequests;
        return gPublicResult;
    }
    const xgg::SolHookApiBridgeV1* __cdecl GetApi()
    {
        static const xgg::SolHookApiBridgeV1 api = {
            sizeof(xgg::SolHookApiBridgeV1), 8, reinterpret_cast<void*>(&Install), reinterpret_cast<void*>(&Owner),
            nullptr, nullptr, reinterpret_cast<void*>(&Resolve), nullptr
        };
        return &api;
    }

    int gNativeCalls = 0, gPortCalls = 0;
    void* gSeenGalaxy = nullptr;
    unsigned gSeenRace = 0, gSeenEcx = 0;
    void __cdecl PortBody(void* galaxy, int race)
    {
        ++gPortCalls;
        gSeenGalaxy = galaxy;
        gSeenRace = static_cast<unsigned>(race);
    }
    __declspec(naked) void NativeBody()
    {
        __asm {
            inc gNativeCalls
            mov gSeenGalaxy, eax
            mov gSeenRace, edx
            mov gSeenEcx, ecx
            ret
        }
    }
    void InvokeGenerator(void* entry)
    {
        unsigned before = 0, after = 0;
        __asm {
            mov before, esp
            mov eax, 12345678h
            mov edx, 4
            mov ecx, 3456789Ah
            call entry
            mov after, esp
        }
        Require(before == after, "Solar generator dispatch corrupted stack");
        Require(gSeenGalaxy == reinterpret_cast<void*>(0x12345678) && gSeenRace == 4,
            "generator dispatch lost Galaxy/player race");
    }

    void TestDispatchRouting()
    {
        Allocation memory(5 * 4096);
        gSolHook = memory.data;
        gSolEngine = memory.data + 4096;
        auto* guard = memory.data + 8192;
        gResolved = memory.data + 12288;
        auto* original = memory.data + 16384;
        const xgg::sol_bridge::ModuleRange hook = { reinterpret_cast<std::uintptr_t>(gSolHook), 4096 };
        const xgg::sol_bridge::ModuleRange engine = { reinterpret_cast<std::uintptr_t>(gSolEngine), 4096 };
        for (bool guarded : { false, true })
        {
            Jump(gResolved, guarded ? guard : gSolEngine + 0x800);
            Guard(guard, original);
            GeneratorDispatch(original);
            const auto gate = xgg::sol_bridge::FindGeneratorGate(gResolved, hook, engine);
            Require(gate.call != nullptr, "known generator dispatch was not verified");
            // After inspecting the original-trampoline shape, substitute our
            // synthetic bodies. No code from Rangers or Solar is executed.
            Write32(gSolEngine + 0x900, reinterpret_cast<std::uintptr_t>(&NativeBody));
            Jump(gSolEngine + 0xB00, reinterpret_cast<unsigned char*>(&PortBody));
            gNativeCalls = gPortCalls = 0;
            FlushInstructionCache(GetCurrentProcess(), memory.data, 5 * 4096);
            InvokeGenerator(gResolved);
            Require(gPortCalls == 1 && gNativeCalls == 0,
                "baseline did not reproduce Solar bypassing native stages");
            xgg::RuntimePoints points;
            points.solarGeneratorEntry = gResolved;
            points.solarChoiceCall = gate.call;
            points.solarChoiceTarget = gate.choice;
            XenoPluginHostV1 host = {};
            std::wstring error;
            Require(xgg::InstallSolGeneratorBridge(&host, points, error), "dispatch bridge install failed");
            gNativeCalls = gPortCalls = 0;
            FlushInstructionCache(GetCurrentProcess(), memory.data, 5 * 4096);
            InvokeGenerator(gResolved);
            Require(gNativeCalls == 1 && gPortCalls == 0 && gSeenEcx == 0x3456789A,
                "patched Solar dispatch did not execute native generator exclusively");
        }
        std::cout << "solar_native_routing=ok guard=on/off port_requested=true native_calls=1 port_calls=0\n";
    }

    void TestScanner(const wchar_t* path)
    {
        std::ifstream stream(path, std::ios::binary);
        Require(static_cast<bool>(stream), "cannot read test PE");
        std::vector<unsigned char> file((std::istreambuf_iterator<char>(stream)), {});
        Require(file.size() >= sizeof(IMAGE_DOS_HEADER), "test PE too small");
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(file.data());
        Require(dos->e_magic == IMAGE_DOS_SIGNATURE && dos->e_lfanew > 0 &&
            static_cast<size_t>(dos->e_lfanew) + sizeof(IMAGE_NT_HEADERS32) <= file.size(), "bad test PE");
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(file.data() + dos->e_lfanew);
        Require(nt->Signature == IMAGE_NT_SIGNATURE && nt->FileHeader.Machine == IMAGE_FILE_MACHINE_I386, "bad x86 PE");
        Allocation image(nt->OptionalHeader.SizeOfImage);
        Require(nt->OptionalHeader.SizeOfHeaders <= file.size(), "bad headers");
        std::memcpy(image.data, file.data(), nt->OptionalHeader.SizeOfHeaders);
        const auto* sections = IMAGE_FIRST_SECTION(nt);
        for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i)
        {
            Require(sections[i].PointerToRawData <= file.size() &&
                sections[i].SizeOfRawData <= file.size() - sections[i].PointerToRawData &&
                sections[i].VirtualAddress <= nt->OptionalHeader.SizeOfImage &&
                sections[i].SizeOfRawData <= nt->OptionalHeader.SizeOfImage - sections[i].VirtualAddress, "bad section");
            std::memcpy(image.data + sections[i].VirtualAddress,
                file.data() + sections[i].PointerToRawData, sections[i].SizeOfRawData);
        }
        Allocation modules(4 * 4096);
        gSolHook = modules.data;
        gSolEngine = modules.data + 4096;
        ModuleHeader(gSolHook);
        ModuleHeader(gSolEngine);
        auto* guard = modules.data + 8192;
        auto* original = modules.data + 12288;
        xgg::RuntimePoints clean;
        std::wstring error;
        Require(xgg::DiscoverRuntimePoints(image.data, clean, error), "pristine scanner failed");
        // Stand in for the address resolved by SolHook, within the game image.
        // It is never invoked; the scanner must keep it marked as foreign.
        gResolved = clean.fullGenerator + 0x100;
        Jump(gResolved, guard);
        Guard(guard, original);
        GeneratorDispatch(original);
        XenoPluginHostV1 host = {};
        host.size = sizeof(host);
        host.apiVersion = XENO_NATIVE_HOST_API_V1;
        host.gameModule = reinterpret_cast<HMODULE>(image.data);
        xgg::RuntimePoints points;
        Require(xgg::DiscoverRuntimePoints(image.data, points, error, &host) &&
            points.solarChoiceCall == gSolEngine + 0x803 && !points.fullGeneratorForeign,
            "Solar generator bypassed recognition when thread signature survived");
        // Solar NewGame.StageSet overwrites offset +37 in this 81-byte signature.
        Jump(clean.fullGenerator + 37, guard);
        Require(xgg::DiscoverRuntimePoints(image.data, points, error, &host), "guarded Solar scanner regression");
        Require(points.fullGeneratorForeign && points.fullGenerator == gResolved, "foreign generator lost stages-only status");
        Jump(gResolved, gSolEngine + 0x800);
        Require(xgg::DiscoverRuntimePoints(image.data, points, error, &host), "direct Solar scanner regression");
        auto* call = points.solarChoiceCall;
        const std::vector<unsigned char> savedCall(call, call + 5);
        const std::vector<unsigned char> savedEntry(gResolved, gResolved + 14);
        gInstallResult = 7;
        Require(!xgg::InstallSolGeneratorBridge(&host, points, error), "SolHook refusal ignored");
        Require(std::memcmp(call, savedCall.data(), 5) == 0, "refused registration modified dispatch");
        gInstallResult = 0;
        Require(xgg::InstallSolGeneratorBridge(&host, points, error), "native generator bridge install failed");
        Require(std::memcmp(gResolved, savedEntry.data(), savedEntry.size()) == 0,
            "native generator bridge overwrote Solar entry");
        Require(reinterpret_cast<int (__cdecl*)()>(xgg::sol_bridge::JumpTarget(call))() == 0,
            "native generator not selected");
        std::memcpy(call, savedCall.data(), 5);
        const std::vector<unsigned char> savedImage(image.data, image.data + nt->OptionalHeader.SizeOfImage);
        gInstallResult = 7;
        Require(XenoPlugin_Initialize(&host) == 4, "initializer ignored provider registration refusal");
        Require(std::memcmp(image.data, savedImage.data(), savedImage.size()) == 0,
            "refused provider registration left partial Xeno patches in the game image");
        gInstallResult = 0;
        Require(XenoPlugin_Initialize(&host) == 0, "Solar-compatible initialization failed");
        Require(g_points.sector[0] == 0xE9 && g_points.distribution[0] == 0xE9 &&
            g_points.retry[0] == 0xE9 &&
            xgg::sol_bridge::JumpTarget(call) != reinterpret_cast<std::uintptr_t>(gSolEngine + 0xA00),
            "Xeno stage hooks or provider selection were not installed");
        Require(std::memcmp(gResolved, savedEntry.data(), savedEntry.size()) == 0,
            "initializer replaced Solar's generator entry");
        RestoreHook(g_runtimeBaseSchedulerHook);
        RestoreHook(g_geometryHook);
        for (size_t i = g_runtimeHooks.size(); i > 0; --i) RestoreHook(g_runtimeHooks[i - 1]);
        std::memcpy(call, savedCall.data(), 5);
        Require(std::memcmp(image.data, savedImage.data(), savedImage.size()) == 0,
            "test did not restore the private game image");
        // New Solar exposes a stable API. It must work without parsing the
        // private dispatcher, and must not patch ANY byte of the Solar image.
        Jump(gSolEngine + 0xC00, reinterpret_cast<unsigned char*>(&PublicNativeRequest));
        gPublicApi = true;
        gSolEngine[0x815] ^= 1;
        const std::vector<unsigned char> publicEngine(gSolEngine, gSolEngine + 4096);
        const int installsBeforePublic = gInstallCount;
        Require(xgg::DiscoverRuntimePoints(image.data, points, error, &host) &&
            points.solarNativeRequest && !points.solarChoiceCall,
            "public interop still requires private Solar dispatcher layout");
        gPublicResult = 2;
        Require(XenoPlugin_Initialize(&host) == 4, "public API refusal ignored");
        Require(std::memcmp(image.data, savedImage.data(), savedImage.size()) == 0,
            "public API refusal left partial native hooks");
        gPublicResult = 0;
        Require(XenoPlugin_Initialize(&host) == 0, "public interop initialization failed");
        Require(gInstallCount == installsBeforePublic &&
            std::memcmp(gSolEngine, publicEngine.data(), publicEngine.size()) == 0,
            "public interop patched private Solar code");
        RestoreHook(g_runtimeBaseSchedulerHook);
        RestoreHook(g_geometryHook);
        for (size_t i = g_runtimeHooks.size(); i > 0; --i) RestoreHook(g_runtimeHooks[i - 1]);
        gPublicApi = false;
        gSolEngine[0x815] ^= 1;
        gSolEngine[0x815] ^= 1;
        Require(!xgg::DiscoverRuntimePoints(image.data, points, error, &host), "unknown generator dispatch accepted");
        gSolEngine[0x815] ^= 1;
        gOwner = "AnotherMod";
        Require(!xgg::DiscoverRuntimePoints(image.data, points, error, &host), "foreign owner accepted");
        gOwner = nullptr;
        Require(!xgg::DiscoverRuntimePoints(image.data, points, error, &host), "unregistered hook accepted");
        gOwner = "SolEngine";
        Jump(gResolved, guard);
        guard[25] = 0x07;
        Require(!xgg::DiscoverRuntimePoints(image.data, points, error, &host), "unknown guard accepted by scanner");
        std::wcout << L"sol_hook_scanner_tests=ok file=" << path << L"\n";
    }
}

HMODULE WINAPI TestGetModuleHandleW(LPCWSTR name)
{
    if (std::wcscmp(name, L"SolHook.XenoPlugin.dll") == 0) return reinterpret_cast<HMODULE>(gSolHook);
    if (std::wcscmp(name, L"SolEngine.XenoPlugin.dll") == 0) return reinterpret_cast<HMODULE>(gSolEngine);
    return nullptr;
}

FARPROC WINAPI TestGetProcAddress(HMODULE module, LPCSTR name)
{
    if (gPublicApi && module == reinterpret_cast<HMODULE>(gSolEngine) &&
        std::strcmp(name, "SolEngine_RequireNativeGalaxyV1") == 0)
        return reinterpret_cast<FARPROC>(gSolEngine + 0xC00);
    if (module != reinterpret_cast<HMODULE>(gSolHook)) return nullptr;
    if (std::strcmp(name, "SolHook_EnsureInit") == 0) return reinterpret_cast<FARPROC>(&Ensure);
    if (std::strcmp(name, "SolHook_GetApi") == 0) return reinterpret_cast<FARPROC>(&GetApi);
    return nullptr;
}

int wmain(int argc, wchar_t** argv)
{
    try
    {
        TestDetours();
        TestDispatchRouting();
        for (int i = 1; i < argc; ++i) TestScanner(argv[i]);
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "sol_hook_bridge_tests=failed " << error.what() << "\n";
        return 1;
    }
}

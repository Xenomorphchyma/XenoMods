// Exercise the real stubs/installer with synthetic SolHook and game objects.
// No plugin DLL is loaded, Query is not called, and game code is never run.
#include "../XenoMusicFlow/XenoMusicFlow.cpp"

#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <vector>

namespace
{
    unsigned char* g_resolved = nullptr;
    const char* g_owner = "SolEngine";
    int g_installResult = 0;
    int g_installs = 0;

    void Require(bool condition, const char* message)
    {
        if (!condition) throw std::runtime_error(message);
    }

    struct Memory
    {
        unsigned char* data;
        explicit Memory(size_t size) : data(static_cast<unsigned char*>(VirtualAlloc(
            nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE)))
        {
            Require(data != nullptr, "allocation failed");
        }
        ~Memory() { VirtualFree(data, 0, MEM_RELEASE); }
        Memory(const Memory&) = delete;
        Memory& operator=(const Memory&) = delete;
    };

    std::uintptr_t __cdecl Resolve(const char* name)
    {
        return std::strcmp(name, "TMusicControl.PlayCategory") == 0
            ? reinterpret_cast<std::uintptr_t>(g_resolved) : 0;
    }
    std::int32_t __cdecl Owner(std::uintptr_t address, char* out, std::int32_t cap)
    {
        if (address != reinterpret_cast<std::uintptr_t>(g_resolved) || !g_owner) return 0;
        strncpy_s(out, static_cast<size_t>(cap), g_owner, _TRUNCATE);
        return 1;
    }
    std::int32_t __cdecl Install(const xmf::SolHookSpecV1* spec)
    {
        ++g_installs;
        Require(spec && spec->size == 40 && spec->kind == 3, "SolHook spec ABI mismatch");
        Require(std::strcmp(spec->name, "XenoMusicFlow.PlayCategoryBody") == 0 &&
            std::strcmp(spec->owner, "XenoMusicFlow") == 0, "SolHook registration identity");
        Require(spec->address == reinterpret_cast<std::uintptr_t>(g_resolved + 5) &&
            spec->expectedLength == 5 && spec->original, "Solar entry would be overwritten");
        if (g_installResult) return g_installResult;
        Require(std::memcmp(reinterpret_cast<void*>(spec->address), spec->expectedBytes, 5) == 0,
            "SolHook expected bytes mismatch");
        std::wstring error;
        uintptr_t original = 0;
        Require(InstallHook(reinterpret_cast<unsigned char*>(spec->address), 5,
            spec->replacement, original, error), "synthetic SolHook install failed");
        *spec->original = reinterpret_cast<void*>(original);
        return 0;
    }
    xmf::SolHookApiV1 Api()
    {
        return { sizeof(xmf::SolHookApiV1), 8, &Install, &Owner, nullptr, nullptr, &Resolve, nullptr };
    }

    // SolEngine music API test double.
    int g_filterResult = 0;
    int g_filterCalls = 0;
    SolMusicFilterV1 g_filter = nullptr;
    void* g_playedManager = nullptr;
    std::wstring g_playedCategory;
    int g_plays = 0;
    int __cdecl SetFilter(const char* owner, SolMusicFilterV1 filter, void* context)
    {
        ++g_filterCalls;
        Require(owner && std::strcmp(owner, "XenoMusicFlow") == 0 && !context, "music filter identity");
        if (g_filterResult) return g_filterResult;
        g_filter = filter;
        return 0;
    }
    int __cdecl PlayOriginal(void* manager, const wchar_t* category)
    {
        ++g_plays;
        g_playedManager = manager;
        g_playedCategory = category ? category : L"";
        return 0;
    }

    bool JumpsTo(const void* from, const void* target)
    {
        const auto* code = static_cast<const unsigned char*>(from);
        std::int32_t relative = 0;
        std::memcpy(&relative, code + 1, sizeof(relative));
        return code[0] == 0xE9 && code + 5 + relative == target;
    }

    void UndoTestHooks()
    {
        RestoreHook(g_points.playHook, g_points.playLength, g_playTrampoline);
        RestoreHook(g_points.requestFadeOut, g_points.fadeLength, g_fadeTrampoline);
        RestoreHook(g_points.stopImmediately, g_points.stopLength, g_stopTrampoline);
        RestoreHook(g_points.volumeRamp, g_points.rampLength, g_rampTrampoline);
    }

    void TestFile(const wchar_t* path)
    {
        std::ifstream stream(path, std::ios::binary);
        Require(static_cast<bool>(stream), "cannot read test EXE");
        std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(stream)), {});
        Require(bytes.size() >= sizeof(IMAGE_DOS_HEADER), "short PE");
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(bytes.data());
        Require(dos->e_magic == IMAGE_DOS_SIGNATURE && dos->e_lfanew > 0 &&
            static_cast<size_t>(dos->e_lfanew) + sizeof(IMAGE_NT_HEADERS32) <= bytes.size(), "invalid DOS header");
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(bytes.data() + dos->e_lfanew);
        Require(nt->Signature == IMAGE_NT_SIGNATURE && nt->FileHeader.Machine == IMAGE_FILE_MACHINE_I386,
            "invalid x86 PE");
        Memory image(nt->OptionalHeader.SizeOfImage);
        Require(nt->OptionalHeader.SizeOfHeaders <= bytes.size(), "bad header size");
        std::memcpy(image.data, bytes.data(), nt->OptionalHeader.SizeOfHeaders);
        const auto* sections = IMAGE_FIRST_SECTION(nt);
        for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i)
        {
            const auto& s = sections[i];
            Require(s.PointerToRawData <= bytes.size() && s.SizeOfRawData <= bytes.size() - s.PointerToRawData &&
                s.VirtualAddress <= nt->OptionalHeader.SizeOfImage &&
                s.SizeOfRawData <= nt->OptionalHeader.SizeOfImage - s.VirtualAddress, "bad section");
            std::memcpy(image.data + s.VirtualAddress, bytes.data() + s.PointerToRawData, s.SizeOfRawData);
        }
        xmf::MusicPoints clean, points;
        std::wstring error;
        auto api = Api();
        Require(xmf::FindMusicPoints(image.data, clean, error), "standalone signature failed");
        Require(!clean.playHasFrame && clean.playHook == clean.playCategory, "standalone route changed");
        Require(xmf::FindMusicPoints(image.data, points, error, &api) && !points.playHasFrame,
            "SolHook without music hook changed standalone route");

        // Model Solar's five-byte entry detour. The target is not invoked:
        // resolution/ownership are provided by the public API test double.
        g_resolved = clean.playCategory;
        const unsigned char jump[] = { 0xE9, 0, 0, 0, 0 };
        std::memcpy(g_resolved, jump, sizeof(jump));
        Require(!xmf::FindMusicPoints(image.data, points, error), "unowned detour accepted without API");
        Require(xmf::FindMusicPoints(image.data, points, error, &api), "Solar signature fallback failed");
        Require(points.playHasFrame && points.playHook == g_resolved + 5 && points.playLength == 5 &&
            points.getFileName == clean.getFileName && points.chooseMusicFile == clean.chooseMusicFile &&
            points.placeFades.size() == clean.placeFades.size(), "Solar music points differ unexpectedly");
        g_owner = "AnotherPlugin";
        Require(!xmf::FindMusicPoints(image.data, points, error, &api), "unknown owner accepted");
        g_owner = nullptr;
        Require(!xmf::FindMusicPoints(image.data, points, error, &api), "unregistered detour accepted");
        g_owner = "SolEngine";
        api.size = 28;
        Require(!xmf::FindMusicPoints(image.data, points, error, &api), "short SolHook API accepted");
        api = Api();
        g_resolved += 1;
        Require(!xmf::FindMusicPoints(image.data, points, error, &api), "wrong resolved symbol accepted");
        --g_resolved;
        g_resolved[6] ^= 1;
        Require(!xmf::FindMusicPoints(image.data, points, error, &api), "altered music body accepted");
        g_resolved[6] ^= 1;
        Require(xmf::FindMusicPoints(image.data, g_points, error, &api), "restored Solar route rejected");

        const std::vector<unsigned char> before(image.data, image.data + nt->OptionalHeader.SizeOfImage);
        g_installResult = 7; // SolHook config/policy refusal.
        g_installs = 0;
        Require(!InstallMusicHooks(&api, error) && g_installs == 1, "SolHook refusal ignored");
        Require(std::memcmp(before.data(), image.data, before.size()) == 0,
            "failed bridge left partial game patches");
        Require(!g_playTrampoline && !g_stopTrampoline && !g_fadeTrampoline && !g_rampTrampoline,
            "failed bridge left local trampolines");
        g_installResult = 0;
        Require(InstallMusicHooks(&api, error), "Solar hook installation failed");
        Require(std::memcmp(g_resolved, jump, sizeof(jump)) == 0, "Solar entry detour changed");
        Require(g_points.playHook[0] == 0xE9 && g_playTrampoline != 0, "SolHook body bridge missing");
        std::int32_t relative = 0;
        std::memcpy(&relative, g_points.playHook + 1, sizeof(relative));
        const unsigned char* relay = g_points.playHook + 5 + relative;
        Require(JumpsTo(relay, &PlayCategoryBodyStub), "bridge replacement is not a relay to the body stub");
        MEMORY_BASIC_INFORMATION region = {};
        Require(VirtualQuery(relay, &region, sizeof(region)) && region.Type == MEM_PRIVATE,
            "bridge relay lives inside a module (SolHook would blame it for handled faults)");
        UndoTestHooks();
        Require(std::memcmp(before.data(), image.data, before.size()) == 0, "test rollback mismatch");

        // SolEngine with the music API: a filter replaces the body bridge.
        g_solarMusic = { &SetFilter, &PlayOriginal };
        g_filterResult = 2; // Another owner holds the filter.
        g_filterCalls = 0;
        g_installs = 0;
        Require(!InstallMusicHooks(&api, error) && g_filterCalls == 1 && g_installs == 0 && !g_solarFilter,
            "music filter refusal ignored");
        Require(std::memcmp(before.data(), image.data, before.size()) == 0,
            "refused music filter left partial game patches");
        Require(!g_stopTrampoline && !g_fadeTrampoline && !g_rampTrampoline,
            "refused music filter left local trampolines");
        g_filterResult = 0;
        Require(InstallMusicHooks(&api, error) && g_solarFilter && g_filter == &SolarPlayFilter && g_installs == 0,
            "music filter route not taken");
        Require(std::memcmp(g_resolved, before.data() + (g_resolved - image.data), 10) == 0 && !g_playTrampoline,
            "music filter route patched PlayCategory");
        UndoTestHooks();
        Require(std::memcmp(before.data(), image.data, before.size()) == 0, "filter route rollback mismatch");
        g_solarMusic = {};
        g_solarFilter = false;
        g_filter = nullptr;
        std::wprintf(L"solar_scan_install=passed profile=%ls file=%ls\n", clean.profile, path);
    }

    volatile int g_bodyHits = 0;
    unsigned char* g_seenManager = nullptr;
    BSTR g_seenCategory = nullptr;
    DWORD g_seenEcx = 1;

    __declspec(naked) void SyntheticBody()
    {
        __asm {
            mov g_seenManager, eax
            mov g_seenCategory, edx
            mov g_seenEcx, ecx
            inc g_bodyHits
            mov esp, ebp
            pop ebp
            ret
        }
    }
    __declspec(naked) void SyntheticOriginal()
    {
        __asm {
            push ebp
            mov ebp, esp
            xor ecx, ecx
            jmp SyntheticBody
        }
    }
    __declspec(naked) void SyntheticTail()
    {
        __asm {
            push ecx
            push ecx
            push ecx
            push ecx
            push ecx
            jmp SyntheticBody
        }
    }
    __declspec(naked) void SyntheticSolar()
    {
        __asm {
            push ebp
            mov ebp, esp
            xor ecx, ecx
            jmp PlayCategoryBodyStub
        }
    }
    void __stdcall CurrentFile(BSTR* out) { *out = SysAllocString(L"Old.ogg"); }
    void __stdcall NextFile(BSTR* out) { *out = SysAllocString(L"New.ogg"); }
    __declspec(naked) void FileName()
    {
        __asm {
            push edx
            call CurrentFile
            ret
        }
    }
    __declspec(naked) void ChooseFile()
    {
        __asm {
            push ecx
            call NextFile
            ret
        }
    }
    void SetPointer(unsigned char* object, size_t offset, const void* value)
    {
        std::memcpy(object + offset, &value, sizeof(value));
    }
    void Invoke(void* routine, unsigned char* manager, BSTR category)
    {
        DWORD before = 0, after = 0, b = 0, s = 0, d = 0;
        __asm {
            push ebx
            push esi
            push edi
            mov ebx, 12345678h
            mov esi, 23456789h
            mov edi, 3456789Ah
            mov before, esp
            mov eax, manager
            mov edx, category
            call routine
            mov after, esp
            mov b, ebx
            mov s, esi
            mov d, edi
            pop edi
            pop esi
            pop ebx
        }
        Require(before == after, "PlayCategory changed ESP");
        Require(b == 0x12345678 && s == 0x23456789 && d == 0x3456789A, "callee-saved registers changed");
    }

    void TestCalls()
    {
        unsigned char manager[0x80] = {}, current[0x80] = {}, queued[0x80] = {};
        HANDLE playing = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        HANDLE idle = CreateEventW(nullptr, TRUE, TRUE, nullptr);
        Require(playing && idle, "test events failed");
        SetPointer(manager, kCurrentUnit, current);
        SetPointer(manager, kQueuedUnit, queued);
        SetPointer(current, kIdleEvent, playing);
        SetPointer(queued, kIdleEvent, idle);
        g_timer = 1; // No real timer or sampler in this test.
        g_settings.immediatePatterns = xmf::SplitPatterns(L"Battle");
        BSTR immediate = SysAllocString(L"Battle");
        BSTR resolved = SysAllocString(L"Nation.SolarFaction");
        for (bool solar : { false, true })
        {
            g_points = {};
            g_points.playHasFrame = solar;
            g_points.getFileName = &FileName;
            g_points.chooseMusicFile = &ChooseFile;
            g_playTrampoline = reinterpret_cast<uintptr_t>(solar ? &SyntheticTail : &SyntheticOriginal);
            void* entry = solar ? reinterpret_cast<void*>(&SyntheticSolar) : reinterpret_cast<void*>(&PlayCategoryStub);
            ClearPending();
            g_bodyHits = 0;
            Invoke(entry, manager, immediate);
            Require(g_bodyHits == 1 && g_seenManager == manager && g_seenCategory == immediate && g_seenEcx == 0,
                "forwarded music call lost parameters/prologue");
            g_originDeferrable = true;
            g_bodyHits = 0;
            Invoke(entry, manager, resolved);
            Require(g_bodyHits == 0 && g_pending == L"Nation.SolarFaction",
                "deferred call lost Solar's resolved faction category");
            Require(CallOriginalPlayCategory(manager, resolved), "delayed replay failed");
            Require(g_bodyHits == 1 && g_seenManager == manager && g_seenCategory == resolved && g_seenEcx == 0,
                "delayed replay lost parameters/prologue");
        }
        // Filter route: Solar calls the filter with its resolved category and
        // replays a held request through SolEngine_PlayMusicOriginalV1.
        g_points = {};
        g_points.playHasFrame = true;
        g_points.getFileName = &FileName;
        g_points.chooseMusicFile = &ChooseFile;
        g_playTrampoline = 0;
        g_solarMusic = { &SetFilter, &PlayOriginal };
        g_solarFilter = true;
        ClearPending();
        g_originDeferrable = false;
        Require(SolarPlayFilter(manager, immediate, nullptr) == 1, "filter held an immediate category");
        g_originDeferrable = true;
        Require(SolarPlayFilter(manager, resolved, nullptr) == 0 && g_pending == L"Nation.SolarFaction",
            "filter did not hold Solar's resolved faction category");
        g_plays = 0;
        Require(CallOriginalPlayCategory(manager, resolved) && g_plays == 1 && g_playedManager == manager &&
            g_playedCategory == L"Nation.SolarFaction", "filter replay did not go through Solar's vanilla call");
        g_solarMusic = {};
        g_solarFilter = false;

        ClearPending();
        g_manager = nullptr;
        g_timer = 0;
        g_playTrampoline = 0;
        CloseHandle(playing);
        CloseHandle(idle);
        SysFreeString(immediate);
        SysFreeString(resolved);
        std::printf("standalone_solar_abi=passed (forward, defer, replay; bridge and filter)\n");
    }
}

int wmain(int argc, wchar_t** argv)
{
    try
    {
        TestCalls();
        for (int i = 1; i < argc; ++i) TestFile(argv[i]);
        std::printf("sol_hook_tests=passed probes=%d\n", argc - 1);
        return 0;
    }
    catch (const std::exception& error)
    {
        std::fprintf(stderr, "sol_hook_tests=failed %s\n", error.what());
        return 1;
    }
}

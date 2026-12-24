#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "../include/xeno_plugin_api.h"
#include "../include/xeno_settings_v1.h"
#include <utility>

#include <array>
#include <sstream>
#include <string>

namespace
{
#ifdef CSL_PLUGIN_TEST
    const wchar_t* kPluginId = L"XenoCoalitionSupplyLinesEarthTest";
    const wchar_t* kPluginDescription = L"Editable composition config for CSL EarthTest";
#else
    const wchar_t* kPluginId = L"XenoCoalitionSupplyLines";
    const wchar_t* kPluginDescription = L"Editable composition config for Coalition Supply Lines";
#endif
    const wchar_t* kPluginVersion = L"1.0.84";

    struct BandConfig
    {
        int transportMin;
        int transportMax;
        int escortMin;
        int escortMax;
        int cargoMin;
        int cargoMax;
        int productionBatch;
    };

    constexpr std::array<BandConfig, 7> kDefaults = {{
        {4, 6, 5, 6, 4, 5, 4},
        {3, 5, 4, 6, 3, 5, 3},
        {2, 4, 4, 5, 3, 4, 2},
        {2, 3, 4, 4, 2, 4, 2},
        {2, 3, 3, 4, 2, 3, 1},
        {2, 3, 2, 2, 2, 3, 1},
        {2, 2, 0, 0, 2, 3, 1},
    }};

    constexpr std::array<const wchar_t*, 7> kBandSections = {{
        L"Band80To100",
        L"Band60To79",
        L"Band40To59",
        L"Band20To39",
        L"Band11To19",
        L"BandBelow11",
        L"CrisisBelow3Systems",
    }};

    // Script IDs are stable. Add new entries at the end.
    struct Option { int id; const wchar_t* section; const wchar_t* name; int initial, low, high; };
    constexpr Option options[] = {
        {200, L"Schedule", L"FirstDay", 301, 1, 10000},
        {201, L"Schedule", L"FirstMin", 120, 0, 5000},
        {202, L"Schedule", L"FirstMax", 200, 0, 5000},
        {203, L"Schedule", L"SecondMin", 180, 0, 5000},
        {204, L"Schedule", L"SecondMax", 300, 0, 5000},
        {205, L"Schedule", L"ThirdMin", 240, 0, 5000},
        {206, L"Schedule", L"ThirdMax", 400, 0, 5000},
        {207, L"Schedule", L"BuildMin", 30, 1, 1000},
        {208, L"Schedule", L"BuildMax", 60, 1, 1000},
        {209, L"Schedule", L"ScaleIntervals", 1, 0, 1},
        {210, L"Schedule", L"ScaleBuild", 1, 0, 1},
        {211, L"Schedule", L"RetryDays", 30, 1, 365},
        {212, L"Schedule", L"RouteDays", 5, 1, 60},
        {213, L"Cargo", L"EarlyPurchase", 5, 0, 100},
        {214, L"Cargo", L"LatePurchase", 2, 0, 100},
        {215, L"Cargo", L"CargoSizeMin", 30, 1, 60},
        {216, L"Cargo", L"CargoSizeMax", 60, 1, 60},
        {217, L"Cargo", L"CargoFloor", 1000, 1, 100000},
        {218, L"Cargo", L"CargoPrice", 200, 1, 500},
        {219, L"Cargo", L"DropChance", 65, 0, 100},
        {220, L"Cargo", L"Inflation", 1, 0, 1},
        {221, L"Cargo", L"RangerPrice", 150, 1, 500},
        {222, L"Cargo", L"PiratePrice", 200, 1, 500},
        {223, L"Cargo", L"RangerDays", 60, 1, 1000},
        {224, L"Cargo", L"CrisisTrips", 3, 1, 10},
        {225, L"Ambush", L"AmbushEnabled", 1, 0, 1},
        {226, L"Ambush", L"PelengImmune", 1, 0, 1},
        {227, L"Ambush", L"PelengChance", 5, 0, 100},
        {228, L"Ambush", L"BaseChance", 5, 0, 100},
        {229, L"Ambush", L"PiratesMin", 1, 1, 8},
        {230, L"Ambush", L"PiratesMax", 8, 1, 8},
        {231, L"Ambush", L"PirateSpread", 1, 0, 6},
        {232, L"Ambush", L"PirateDelay", 1, 1, 30},
        {233, L"Ambush", L"PiratePower", 100, 10, 1000},
        {234, L"Ambush", L"PatrolRadius", 900, 200, 3000},
        {235, L"Formation", L"FreighterPower", 100, 10, 1000},
        {236, L"Formation", L"EscortPower", 100, 10, 1000},
        {237, L"Formation", L"ConvoyDefense", 1000, 300, 4000},
        {238, L"Formation", L"EscortDistance", 500, 200, 2000},
        {239, L"Formation", L"TransportDistance", 450, 200, 2000},
        {240, L"Operations", L"PrepareMin", 15, 1, 500},
        {241, L"Operations", L"PrepareMax", 30, 1, 500},
        {242, L"Operations", L"LaunchMin", 25, 1, 500},
        {243, L"Operations", L"LaunchMax", 50, 1, 500},
        {244, L"Operations", L"RetargetDays", 10, 1, 100},
        {245, L"Operations", L"Deadline", 300, 30, 5000},
        {246, L"Operations", L"VolunteerLimit", 6, 0, 6},
        {247, L"Operations", L"DefenseRadius", 1200, 300, 4000},
        {248, L"Operations", L"RallyRadius", 1200, 300, 4000},
        {249, L"Operations", L"AssemblyRadius", 100, 50, 500},
        {250, L"Operations", L"SimplePower", 100, 10, 1000},
        {251, L"Operations", L"EnhancedPower", 1000, 100, 2000},
        {252, L"Operations", L"SkillMin", 5, 1, 6},
        {253, L"Operations", L"SkillMax", 6, 1, 6},
        {254, L"Operations", L"UpgradeLevel", 2, 0, 2},
        {255, L"Rewards", L"ScoreLimit", 20, 1, 20},
        {256, L"Rewards", L"KillPoints", 2, 1, 10},
        {257, L"Rewards", L"AssistPoints", 1, 0, 10},
        {258, L"Rewards", L"BaseReward", 100, 0, 500},
        {259, L"Rewards", L"ScoreReward", 100, 0, 500},
        {260, L"Rewards", L"RelationBase", 3, 0, 100},
        {261, L"Rewards", L"RelationStep", 2, 1, 20},
        {262, L"Rewards", L"RelationLimit", 15, 0, 100},
        {263, L"Rewards", L"OriginShare", 50, 0, 100},
        {264, L"Penalties", L"AttackSeverity", 40, 0, 100},
        {265, L"Penalties", L"TheftSeverity", 70, 0, 100},
        {266, L"Penalties", L"EscortSeverity", 70, 0, 100},
        {267, L"Penalties", L"TransportSeverity", 100, 0, 100},
        {268, L"Penalties", L"MalocLoss", 8, 0, 100},
        {269, L"Penalties", L"PelengLoss", 4, 0, 100},
        {270, L"Penalties", L"PeopleLoss", 10, 0, 100},
        {271, L"Penalties", L"FeiLoss", 6, 0, 100},
        {272, L"Penalties", L"GaalLoss", 10, 0, 100},
        {273, L"Penalties", L"SenderLoss", 15, 0, 100},
        {274, L"Penalties", L"SourceLoss", 70, 0, 100},
        {275, L"Penalties", L"DestinationLoss", 25, 0, 100},
        {276, L"Schedule", L"SafeCount", 5, 1, 100},
        {277, L"Schedule", L"SafetyPercent", 60, 0, 100},
        {278, L"Operations", L"NearestFirst", 0, 0, 1},
        {279, L"Rewards", L"Disqualify", 1, 0, 1},
        {280, L"Cargo", L"ScaleRangerDays", 1, 0, 1},
        {281, L"Ambush", L"OriginChance", 50, 0, 100},
        {282, L"Band80To100", L"Cooldown1Min", 450, 1, 10000},
        {283, L"Band80To100", L"Cooldown1Max", 700, 1, 10000},
        {284, L"Band60To79", L"Cooldown2Min", 550, 1, 10000},
        {285, L"Band60To79", L"Cooldown2Max", 850, 1, 10000},
        {286, L"Band40To59", L"Cooldown3Min", 700, 1, 10000},
        {287, L"Band40To59", L"Cooldown3Max", 1050, 1, 10000},
        {288, L"Band20To39", L"Cooldown4Min", 900, 1, 10000},
        {289, L"Band20To39", L"Cooldown4Max", 1350, 1, 10000},
        {290, L"Band11To19", L"Cooldown5Min", 1200, 1, 10000},
        {291, L"Band11To19", L"Cooldown5Max", 1800, 1, 10000},
        {292, L"BandBelow11", L"Cooldown6Min", 1500, 1, 10000},
        {293, L"BandBelow11", L"Cooldown6Max", 2200, 1, 10000},
        {294, L"CrisisBelow3Systems", L"Cooldown7Min", 1800, 1, 10000},
        {295, L"CrisisBelow3Systems", L"Cooldown7Max", 2600, 1, 10000},
    };
    constexpr size_t optionCount = sizeof(options)/sizeof(options[0]);
    constexpr bool ValidOptions() {
        for (size_t i=0;i<optionCount;++i) {
            const auto& o=options[i];
            if (o.id!=200+int(i) || o.low>o.initial || o.initial>o.high) return false;
        }
        return true;
    }
    static_assert(ValidOptions());

    struct SupplyConfig
    {
        std::array<BandConfig, 7> bands = kDefaults;
        int cargoPerEnhancedShip = 2;
        int remainderCreatesSimpleShip = 1;
        int shipsPerDeliveredEscort = 1;
        int maximumStrikeShips = 21;
        int maxConcurrentConvoys = 3;
        std::array<int,optionCount> tuning{};
        SupplyConfig() {
            for (size_t i=0;i<optionCount;++i) tuning[i]=options[i].initial;
        }
    };
    SupplyConfig g_input, g_effective;

    template<class Visitor> void Visit(SupplyConfig& c,Visitor visit)
    {
        for (size_t i=0;i<c.bands.size();++i)
        {
            auto& b=c.bands[i];
            auto section=kBandSections[i];
            visit(section,L"TransportMin",b.transportMin,1, 6);
            visit(section,L"TransportMax",b.transportMax,1, 6);
            visit(section,L"EscortMin",b.escortMin,0, 6);
            visit(section,L"EscortMax",b.escortMax,0, 6);
            visit(section,L"CargoPerTransportMin",b.cargoMin,1, 5);
            visit(section,L"CargoPerTransportMax",b.cargoMax,1, 5);
            visit(section,L"ProductionBatch",b.productionBatch,1, 4);
        }
        visit(L"StrikeGroup", L"CargoPerEnhancedShip",c.cargoPerEnhancedShip,1, 10);
        visit(L"StrikeGroup", L"RemainderCreatesSimpleShip",c.remainderCreatesSimpleShip,0, 1);
        visit(L"StrikeGroup", L"ShipsPerDeliveredEscort",c.shipsPerDeliveredEscort,0, 3);
        visit(L"StrikeGroup", L"MaximumShips",c.maximumStrikeShips,1, 21);
        visit(L"General", L"MaxConcurrentConvoys",c.maxConcurrentConvoys,1, 3);
        for (size_t i=0;i<optionCount;++i)
        {
            const auto& option=options[i];
            visit(option.section,option.name,c.tuning[i],option.low,option.high);
        }
    }

    volatile LONG g_ready = 0;
    XenoHostLogFn g_log = nullptr;

    int ReadInt(
        const XenoPluginHostV1* host,
        const wchar_t* section,
        const wchar_t* key,
        int fallback,
        int minimum,
        int maximum)
    {
        if (!host || host->size < sizeof(XenoPluginHostV1) || !host->configGetInt)
        {
            return fallback;
        }
        return host->configGetInt(
            host->configPath, section, key, fallback, minimum, maximum);
    }

    void NormalizeBand(BandConfig& band)
    {
        if (band.transportMax < band.transportMin) band.transportMax = band.transportMin;
        if (band.escortMax < band.escortMin) band.escortMax = band.escortMin;
        if (band.cargoMax < band.cargoMin) band.cargoMax = band.cargoMin;
    }

    void UpdateEffective()
    {
        g_effective=g_input;
        for (int first : {201, 203, 205, 207, 215, 229, 240, 242, 252, 282, 284, 286, 288, 290, 292, 294})
        {
            auto& low=g_effective.tuning[first-200];
            auto& high=g_effective.tuning[first-199];
            if (high<low) high=low;
        }
        for (auto& band:g_effective.bands) NormalizeBand(band);
    }

    int BandValue(const BandConfig& band, int field)
    {
        switch (field)
        {
        case 1: return band.transportMin;
        case 2: return band.transportMax;
        case 3: return band.escortMin;
        case 4: return band.escortMax;
        case 5: return band.cargoMin;
        case 6: return band.cargoMax;
        case 7: return band.productionBatch;
        default: return -1;
        }
    }
}

extern "C" BOOL WINAPI XenoPlugin_Query(XenoPluginInfoV1* info)
{
    if (!info || info->size < XENO_PLUGIN_INFO_V1_BASE_SIZE) return FALSE;
    info->requiredHostApi = XENO_NATIVE_HOST_API_V1;
    lstrcpynW(info->id, kPluginId, static_cast<int>(_countof(info->id)));
    lstrcpynW(info->version, kPluginVersion, static_cast<int>(_countof(info->version)));
    lstrcpynW(info->description, kPluginDescription, static_cast<int>(_countof(info->description)));
    if (info->size >= sizeof(XenoPluginInfoV1)) info->exclusiveCapabilities = 0;
    return TRUE;
}

extern "C" DWORD WINAPI XenoPlugin_Initialize(const XenoPluginHostV1* host)
{
    if (!host || host->apiVersion < XENO_NATIVE_HOST_API_V1 ||
        host->size < XENO_PLUGIN_HOST_V1_BASE_SIZE)
    {
        return 1;
    }

    g_log = host->log;
    g_input={};
    Visit(g_input,[&](const wchar_t* s,const wchar_t* k,int& n,int lo,int hi){
        n=ReadInt(host,s,k,n,lo,hi);
    });
    UpdateEffective();

    InterlockedExchange(&g_ready, 1);
    if (g_log)
    {
        std::wostringstream message;
        message << L"config=loaded max_strike=" << g_effective.maximumStrikeShips
                << L" cargo_per_ship=" << g_effective.cargoPerEnhancedShip
                << L" top_batch=" << g_effective.bands[0].productionBatch
                << L" crisis_batch=" << g_effective.bands[6].productionBatch
                << L" max_convoys=" << g_effective.maxConcurrentConvoys;
        g_log(kPluginId, message.str().c_str());
    }
    return 0;
}

extern "C" int __cdecl XenoCoalitionSupplyLines_GetConfigInt(int key)
{
    if (!g_ready) return -1;
    if (key>=200 && size_t(key-200)<optionCount) return g_effective.tuning[key-200];
    if (key >= 11 && key <= 77)
    {
        const int band = key / 10;
        const int field = key - band * 10;
        if (band >= 1 && band <= 7) return BandValue(g_effective.bands[band - 1], field);
    }
    switch (key)
    {
    case 101: return g_effective.cargoPerEnhancedShip;
    case 102: return g_effective.remainderCreatesSimpleShip;
    case 103: return g_effective.shipsPerDeliveredEscort;
    case 104: return g_effective.maximumStrikeShips;
    case 105: return g_effective.maxConcurrentConvoys;
    default: return -1;
    }
}

extern "C" DWORD WINAPI XenoPlugin_SettingsV1(XenoSettingsV1* r)
{
    using S=XenoSettingsV1;
    static XenoDraftV1<SupplyConfig> transaction;
    if (!g_ready) return S::Restart;
    return transaction.Run(r,g_input,[](S& request,auto& draft) {
        bool found=false;
        Visit(draft,[&](const wchar_t* s,const wchar_t* k,int& n,int lo,int hi){
            if (request.Bind(s,k,n,lo,hi)) found=true;
        });
        return found?S::Live:S::Restart;
    },[](const auto&){return true;},[]() noexcept { UpdateEffective(); });
}

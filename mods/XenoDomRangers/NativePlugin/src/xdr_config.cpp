#include "xdr_config.h"

#include <cstddef>

namespace
{
    int ReadInt(
        const XenoPluginHostV1* host,
        const wchar_t* section,
        const wchar_t* key,
        int fallback,
        int minimum,
        int maximum)
    {
        const std::size_t requiredSize =
            offsetof(XenoPluginHostV1, configGetString);
        if (!host || host->size < requiredSize || !host->configGetInt)
        {
            return fallback;
        }
        return host->configGetInt(
            host->configPath, section, key, fallback, minimum, maximum);
    }
}

namespace xdr
{
    void LoadRawConfig(const XenoPluginHostV1* host, UserConfig& config)
    {
        config = {};
        Visit(config,[&](const wchar_t* s,const wchar_t* k,int& n,int lo,int hi){
            n=ReadInt(host,s,k,n,lo,hi);
        });
    }

    void NormalizeConfig(UserConfig& config)
    {
        // Keep the broad normal-flight perimeter outside both the loot safety
        // radius and the retreat point. Invalid combinations are normalized
        // deterministically instead of leaking unsafe geometry into RScript.
        if (config.solarCarefulRadius < config.safeLootStarRadius + 100)
        {
            config.solarCarefulRadius = config.safeLootStarRadius + 100;
        }
        if (config.solarCarefulRadius < config.solarRetreatRadius + 100)
        {
            config.solarCarefulRadius = config.solarRetreatRadius + 100;
        }
    }

    void LoadUserConfig(const XenoPluginHostV1* host, UserConfig& config)
    {
        LoadRawConfig(host,config);
        NormalizeConfig(config);
    }

    int GetUserConfigValue(const UserConfig& config, int key)
    {
        switch (key)
        {
        case 1: return config.recruitmentCheckTurns;
        case 2: return config.recruitmentChancePercent;
        // Older scripts embedded in saves use key 3 and have three slots.
        case 3: return config.maximumSpecialists > 3 ? 3 : config.maximumSpecialists;
        case 7: return config.maximumSpecialists;
        case 4: return config.minimumFreeCargo;
        case 5: return config.maximumRecruitHullDamage;
        case 6: return config.replacementDelayTurns;
        case 10: return config.camouflageCostPercent;
        case 11: return config.camouflageLifetimeTurns;
        case 12: return config.restTurns;
        case 13: return config.maximumSalvageTurns;
        case 14: return config.emptyLootChecks;
        case 15: return config.minimumLootCostPercent;
        case 20: return config.safeLootStarRadius;
        case 21: return config.solarCarefulRadius;
        case 22: return config.solarApproachStep;
        case 23: return config.solarRetreatRadius;
        case 24: return config.solarRetreatHullDamage;
        case 25: return config.solarStallChecks;
        default: return -1;
        }
    }
}

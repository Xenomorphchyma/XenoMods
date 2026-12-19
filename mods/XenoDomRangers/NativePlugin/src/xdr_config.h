#pragma once

#include "../include/xeno_plugin_api.h"

namespace xdr
{
    constexpr int kSpecialistLimit = 7;
    struct UserConfig
    {
        int recruitmentCheckTurns = 100;
        int recruitmentChancePercent = 10;
        int maximumSpecialists = 3;
        int minimumFreeCargo = 20;
        int maximumRecruitHullDamage = 40;
        int replacementDelayTurns = 1000;

        int camouflageCostPercent = 100;
        int camouflageLifetimeTurns = 300;
        int restTurns = 300;
        int maximumSalvageTurns = 20;
        int emptyLootChecks = 3;
        int minimumLootCostPercent = 100;

        int safeLootStarRadius = 400;
        int solarCarefulRadius = 600;
        int solarApproachStep = 100;
        int solarRetreatRadius = 450;
        int solarRetreatHullDamage = 60;
        int solarStallChecks = 3;
    };

    // One key/range list for startup and menu edits.
    template<class Visitor> void Visit(UserConfig& c,Visitor visit)
    {
        visit(L"Recruitment", L"CheckIntervalTurns", c.recruitmentCheckTurns, 10, 1000);
        visit(L"Recruitment", L"ChancePercent", c.recruitmentChancePercent, 0, 100);
        visit(L"Recruitment", L"MaximumSpecialists", c.maximumSpecialists, 0, kSpecialistLimit);
        visit(L"Recruitment", L"MinimumFreeCargo", c.minimumFreeCargo, 0, 500);
        visit(L"Recruitment", L"MaximumHullDamage", c.maximumRecruitHullDamage, 0, 90);
        visit(L"Recruitment", L"ReplacementDelayTurns", c.replacementDelayTurns, 0, 10000);
        visit(L"Mission", L"CamouflageCostPercent", c.camouflageCostPercent, 0, 1000);
        visit(L"Mission", L"CamouflageLifetimeTurns", c.camouflageLifetimeTurns, 10, 3000);
        visit(L"Mission", L"RestTurns", c.restTurns, 1, 3000);
        visit(L"Mission", L"MaximumSalvageTurns", c.maximumSalvageTurns, 1, 100);
        visit(L"Mission", L"EmptyLootChecks", c.emptyLootChecks, 1, 20);
        visit(L"Mission", L"MinimumLootCostPercent", c.minimumLootCostPercent, 0, 1000);
        visit(L"Safety", L"SafeLootStarRadius", c.safeLootStarRadius, 300, 2000);
        visit(L"Safety", L"SolarCarefulRadius", c.solarCarefulRadius, 350, 3000);
        visit(L"Safety", L"SolarApproachStep", c.solarApproachStep, 10, 500);
        visit(L"Safety", L"SolarRetreatRadius", c.solarRetreatRadius, 350, 2000);
        visit(L"Safety", L"SolarRetreatHullDamage", c.solarRetreatHullDamage, 10, 95);
        visit(L"Safety", L"SolarStallChecks", c.solarStallChecks, 1, 20);
    }
    void LoadRawConfig(const XenoPluginHostV1* host, UserConfig& config);
    void NormalizeConfig(UserConfig& config);
    void LoadUserConfig(const XenoPluginHostV1* host, UserConfig& config);
    int GetUserConfigValue(const UserConfig& config, int key);
}

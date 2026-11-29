#pragma once
#include "sexy/SexyTypes.h"
#include <cstdint>
#include <string>
#include <vector>

namespace Game {

struct PlotInit {
    int x = 0;
    int y = 0;
    int buildingType = 0; // 0 = empty, 1..18 = building id
    bool isBroken = false;
    bool isOwned = false;
    int upgradeLevel = 0; // 0..3
};

struct GoalInit {
    int type = 0;       // 0=own bldg, 1=collect rent, 2=upgrade bldg, 3=blueprint(hidden), 4=earn money, 5=repair, ...
    int paramBldg = 0;
    int targetVal = 0;
    int targetCount = 0;
};

struct RoadNodeInit {
    int x = 0;
    int y = 0;
    int neighbors[4] = {-1, -1, -1, -1};
};

struct MapPropInit {
    int propIndex = 0;
    int x = 0;
    int y = 0;
};

struct EconomyConfig {
    std::vector<std::u16string> buildingNames; // 19 entries: [0]=empty, [1..18]=buildings
    std::vector<int> rentBase;                 // 18 entries (slice 0xeb)
    std::vector<int> rentUpgradeStep;          // 18 entries (slice 0xec)
    std::vector<int> rentBonus;                // 18 entries (slice 0xed)
    std::vector<int> buyBuildingPrice;         // 18 entries (slice 0xee)
    std::vector<int> upgradeValueStep;         // 18 entries (slice 0xef)
    std::vector<int> bonusValue;               // 19 entries (slice 0xe5)
    std::vector<int> buildWood;                // 20 entries (slice 0xf0)
    std::vector<int> reinforceWood;            // 6 entries (slice 0xf1)
    std::vector<int> repairWood;               // 18 entries (slice 0xf2)
    std::vector<int> upgradeWood;              // 18 entries (slice 0xf3)
    std::vector<int> protectCost;              // 6 entries (slice 0xf4)
    std::vector<int> uncurseCost;              // 18 entries (slice 0xf5)
    std::vector<int> permitCost;               // 18 entries (slice 0xfa)
    std::vector<int> blueprintCost;            // 18 entries (slice 0xf8)
    std::vector<int> materialPackQty;          // 6 entries (slice 0xf6)
    std::vector<int> materialPackCost;         // 6 entries (slice 0xf9)
    std::vector<int> workerSpellCost;          // 6 entries (slice 0xfb): [0..2]=1..3 workers, [3..5]=spells
    std::vector<int> workersReqDemolish;       // 18 entries (slice 0x100)
    std::vector<int> workersReqBuild;          // 18 entries (slice 0x101)
    std::vector<int> workersReqReinforce;      // 18 entries (slice 0x102)
    std::vector<int> workersReqRepair;         // 18 entries (slice 0x103)
    std::vector<Sexy::Rect> workersReqUpgrade; // 18 entries (slice 0x104)
    std::vector<int> unlockLevelByBldg;        // 18 entries (slice 0xfc)
    std::vector<Sexy::Point> doorOffsets;      // 19 entries (slice 200)
    std::vector<float> plotGraceSec;           // 6 entries (slice 0xca)

    void LoadFromMetaDB();
    Sexy::Point GetDoorOffset(int bldgType) const;
    int GetRent(int bldgType, int stars) const;
    int GetUpgradeWorkers(int bldgType, int currentStars) const;
    int GetUpgradeWood(int bldgType, int currentStars) const;
    int GetBuildWood(int bldgType) const;
    int GetRepairWood(int bldgType) const;
    int GetReinforceWood(int bldgType) const;
    int GetProtectCost(int bldgType) const;
    int GetUncurseCost(int bldgType) const;
    int GetPermitCost(int bldgType) const;
    int GetBuildingValue(int bldgType, int stars, bool hasBonus = false) const;
    int GetBuyPrice(int bldgType, int stars = 0) const;
    int GetSellPrice(int bldgType, int stars = 0) const;
};

struct LevelConfig {
    int levelIdx = 0; // 0..38
    int startMoney = 0;
    int startWood = 0;
    int startWorkers = 0;
    int levelTimeSec = 750;
    int expertTimeSec = 550;
    float breakMinSec = 90.0f;
    float breakMaxSec = 100.0f;
    std::vector<RoadNodeInit> roadNodes;
    std::vector<PlotInit> plots;
    std::vector<GoalInit> goals;
    std::vector<MapPropInit> staticProps;
    bool initialBlueprints[19] = {};

    static LevelConfig Load(int levelIdx);
    static int GetEpisodeForLevel(int levelIdx);
    static std::string GetMusicForLevel(int levelIdx);
};

} // namespace Game

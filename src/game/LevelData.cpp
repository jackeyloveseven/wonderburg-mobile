#include "game/LevelData.h"
#include "game/MetaDB.h"
#include <algorithm>
#include <cstdio>

namespace Game {

static void ReadIntSlice(int sliceIdx, std::vector<int>& out) {
    out.clear();
    const MetaDB& db = MetaDB::Inst();
    int len = db.GetArrayLen(sliceIdx);
    const int32_t* ptr = db.GetIntArray(sliceIdx);
    if (!ptr || len <= 0) return;
    out.assign(ptr, ptr + len);
}

static void ReadRectSlice(int sliceIdx, std::vector<Sexy::Rect>& out) {
    out.clear();
    const MetaDB& db = MetaDB::Inst();
    int len = db.GetArrayLen(sliceIdx);
    const Sexy::Rect* ptr = db.GetRectArray(sliceIdx);
    if (!ptr || len <= 0) return;
    out.assign(ptr, ptr + len);
}

static void ReadFloatSlice(int sliceIdx, std::vector<float>& out) {
    out.clear();
    const MetaDB& db = MetaDB::Inst();
    int len = db.GetArrayLen(sliceIdx);
    const float* ptr = db.GetFloatArray(sliceIdx);
    if (!ptr || len <= 0) return;
    out.assign(ptr, ptr + len);
}

void EconomyConfig::LoadFromMetaDB() {
    const MetaDB& db = MetaDB::Inst();

    buildingNames.clear();
    int nNames = db.GetArrayLen(0x2c7);
    const std::u16string* names = db.GetStrArray(0x2c7);
    if (names && nNames > 0) {
        buildingNames.assign(names, names + nNames);
    }

    ReadIntSlice(0xeb, rentBase);
    ReadIntSlice(0xec, rentUpgradeStep);
    ReadIntSlice(0xed, rentBonus);
    ReadIntSlice(0xee, buyBuildingPrice);
    ReadIntSlice(0xef, upgradeValueStep);
    ReadIntSlice(0xe5, bonusValue);
    ReadIntSlice(0xf0, buildWood);
    ReadIntSlice(0xf1, reinforceWood);
    ReadIntSlice(0xf2, repairWood);
    ReadIntSlice(0xf3, upgradeWood);
    ReadIntSlice(0xf4, protectCost);
    ReadIntSlice(0xf5, uncurseCost);
    ReadIntSlice(0xfa, permitCost);
    ReadIntSlice(0xf8, blueprintCost);
    ReadIntSlice(0xf6, materialPackQty);
    ReadIntSlice(0xf9, materialPackCost);
    ReadIntSlice(0xfb, workerSpellCost);
    ReadIntSlice(0x100, workersReqDemolish);
    ReadIntSlice(0x101, workersReqBuild);
    ReadIntSlice(0x102, workersReqReinforce);
    ReadIntSlice(0x103, workersReqRepair);
    ReadRectSlice(0x104, workersReqUpgrade);
    ReadIntSlice(0xfc, unlockLevelByBldg);
    ReadFloatSlice(0xca, plotGraceSec);

    doorOffsets.clear();
    int nDoors = db.GetArrayLen(200);
    const Sexy::Point* doors = db.GetPointArray(200);
    if (doors && nDoors > 0) {
        doorOffsets.assign(doors, doors + nDoors);
    }
}

Sexy::Point EconomyConfig::GetDoorOffset(int bldgType) const {
    if (doorOffsets.empty()) return {128, 185};
    int idx = std::clamp(bldgType, 0, (int)doorOffsets.size() - 1);
    return doorOffsets[idx];
}

int EconomyConfig::GetRent(int bldgType, int stars) const {
    // Matches FUN_004417f0: only residential buildings 1..6 generate rent
    if (bldgType < 1 || bldgType > 6) return 0;
    int idx = bldgType - 1;
    int base = (idx < (int)rentBase.size()) ? rentBase[idx] : 1000;
    int step = (idx < (int)rentUpgradeStep.size()) ? rentUpgradeStep[idx] : 200;
    int st = std::clamp(stars, 0, 4);
    if (st == 4) {
        int mult4 = MetaDB::Inst().GetInt(0x49);
        if (mult4 <= 0) mult4 = 20;
        return base + mult4 * step;
    }
    int r = base;
    for (int i = 1; i <= st; ++i) r += step * i;
    return r;
}

int EconomyConfig::GetUpgradeWorkers(int bldgType, int currentStars) const {
    if (bldgType <= 0 || bldgType > (int)workersReqUpgrade.size()) return 1;
    const Sexy::Rect& r = workersReqUpgrade[bldgType - 1];
    switch (std::clamp(currentStars, 0, 3)) {
        case 0: return r.mX;
        case 1: return r.mY;
        case 2: return r.mWidth;
        case 3: return r.mHeight;
    }
    return 1;
}

int EconomyConfig::GetUpgradeWood(int bldgType, int currentStars) const {
    if (bldgType <= 0 || bldgType > (int)upgradeWood.size()) return 15;
    return upgradeWood[bldgType - 1] * (currentStars + 1);
}

int EconomyConfig::GetBuildWood(int bldgType) const {
    if (bldgType <= 0 || bldgType > (int)buildWood.size()) return 75;
    return buildWood[bldgType - 1];
}

int EconomyConfig::GetRepairWood(int bldgType) const {
    if (bldgType <= 0 || bldgType > (int)repairWood.size()) return 25;
    return repairWood[bldgType - 1];
}

int EconomyConfig::GetReinforceWood(int bldgType) const {
    if (bldgType > 0 && bldgType <= (int)reinforceWood.size()) return reinforceWood[bldgType - 1];
    return 75;
}

int EconomyConfig::GetProtectCost(int bldgType) const {
    if (bldgType > 0 && bldgType <= (int)protectCost.size()) return protectCost[bldgType - 1];
    return 2600;
}

int EconomyConfig::GetUncurseCost(int bldgType) const {
    if (bldgType > 0 && bldgType <= (int)uncurseCost.size()) return uncurseCost[bldgType - 1];
    return 1300;
}

int EconomyConfig::GetPermitCost(int bldgType) const {
    if (bldgType > 0 && bldgType <= (int)permitCost.size()) return permitCost[bldgType - 1];
    return 13000;
}

int EconomyConfig::GetBuildingValue(int bldgType, int stars, bool hasBonus) const {
    // Matches FUN_004418c0
    if (bldgType <= 0) {
        int v = MetaDB::Inst().GetInt(0x4a);
        return v > 0 ? v : 26000;
    }
    int idx = bldgType - 1;
    int val = (idx < (int)buyBuildingPrice.size()) ? buyBuildingPrice[idx] : 65000;
    int step = (idx < (int)upgradeValueStep.size()) ? upgradeValueStep[idx] : 0;
    int st = std::clamp(stars, 0, 4);
    for (int i = 1; i <= st; ++i) val += step * i;
    if (hasBonus && bldgType < (int)bonusValue.size()) {
        val += bonusValue[bldgType];
    }
    return val;
}

int EconomyConfig::GetBuyPrice(int bldgType, int stars) const {
    return GetBuildingValue(bldgType, stars, false);
}

int EconomyConfig::GetSellPrice(int bldgType, int stars) const {
    return GetBuildingValue(bldgType, stars, false);
}

LevelConfig LevelConfig::Load(int levelIdx) {
    LevelConfig cfg;
    cfg.levelIdx = std::clamp(levelIdx, 0, 38);
    const MetaDB& db = MetaDB::Inst();

    if (const int32_t* arr = db.GetIntArray(0xfe)) {
        if (cfg.levelIdx < db.GetArrayLen(0xfe)) cfg.startMoney = arr[cfg.levelIdx];
    }
    if (const int32_t* arr = db.GetIntArray(0xfd)) {
        if (cfg.levelIdx < db.GetArrayLen(0xfd)) cfg.startWood = arr[cfg.levelIdx];
    }
    if (const int32_t* arr = db.GetIntArray(0xff)) {
        if (cfg.levelIdx < db.GetArrayLen(0xff)) cfg.startWorkers = arr[cfg.levelIdx];
    }
    if (const int32_t* arr = db.GetIntArray(0xcc)) {
        if (cfg.levelIdx < db.GetArrayLen(0xcc)) cfg.levelTimeSec = arr[cfg.levelIdx];
    }
    // Radial clock has 16 segments; Meta_GetInt(0x70)=2 red segments; green is first ~11 segments (~68.75%)
    cfg.expertTimeSec = (cfg.levelTimeSec * 11) / 16;

    if (const int32_t* arr = db.GetIntArray(0xd6)) {
        if (cfg.levelIdx < db.GetArrayLen(0xd6)) cfg.breakMinSec = std::max(10.0f, (float)arr[cfg.levelIdx] / 100.0f);
    }
    if (const int32_t* arr = db.GetIntArray(0xd5)) {
        if (cfg.levelIdx < db.GetArrayLen(0xd5)) cfg.breakMaxSec = std::max(cfg.breakMinSec, (float)arr[cfg.levelIdx] / 100.0f);
    }

    // Road graph: positions at (0x27 + levelIdx), adjacency at (0x4f + levelIdx)
    int roadPtSlice = 0x27 + cfg.levelIdx;
    int roadAdjSlice = 0x4f + cfg.levelIdx;
    int nRoad = db.GetArrayLen(roadPtSlice);
    const Sexy::Point* roadPts = db.GetPointArray(roadPtSlice);
    const Sexy::Rect* roadAdj = db.GetRectArray(roadAdjSlice);
    int nAdj = db.GetArrayLen(roadAdjSlice);
    for (int i = 0; i < nRoad && roadPts; ++i) {
        RoadNodeInit rn;
        rn.x = roadPts[i].x;
        rn.y = roadPts[i].y;
        if (roadAdj && i < nAdj) {
            rn.neighbors[0] = roadAdj[i].mX;
            rn.neighbors[1] = roadAdj[i].mY;
            rn.neighbors[2] = roadAdj[i].mWidth;
            rn.neighbors[3] = roadAdj[i].mHeight;
        }
        cfg.roadNodes.push_back(rn);
    }

    // Plots: positions at (0x78 + levelIdx), initial states at (0xa0 + levelIdx)
    int plotPtSlice = 0x78 + cfg.levelIdx;
    int plotInitSlice = 0xa0 + cfg.levelIdx;
    int nPlots = db.GetArrayLen(plotPtSlice);
    const Sexy::Point* plotPts = db.GetPointArray(plotPtSlice);
    const Sexy::Rect* plotInits = db.GetRectArray(plotInitSlice);
    int nInits = db.GetArrayLen(plotInitSlice);
    for (int i = 0; i < nPlots && plotPts; ++i) {
        PlotInit p;
        p.x = plotPts[i].x;
        p.y = plotPts[i].y;
        if (plotInits && i < nInits) {
            p.buildingType = plotInits[i].mX;
            p.isBroken = (plotInits[i].mY == 1);
            p.isOwned = (plotInits[i].mWidth == 1);
            p.upgradeLevel = plotInits[i].mHeight;
        }
        cfg.plots.push_back(p);
    }

    // Goals: slice (0x11f + levelIdx)
    int goalSlice = 0x11f + cfg.levelIdx;
    int nGoals = db.GetArrayLen(goalSlice);
    const Sexy::Rect* goals = db.GetRectArray(goalSlice);
    for (int i = 0; i < nGoals && goals; ++i) {
        if (goals[i].mX == -1) continue;
        GoalInit g;
        g.type = goals[i].mX;
        g.paramBldg = goals[i].mY;
        g.targetVal = goals[i].mWidth;
        g.targetCount = goals[i].mHeight;
        cfg.goals.push_back(g);
    }

    // Static overlay props: indices (0x1ee + levelIdx), positions (0x1c6 + levelIdx)
    int propIdxSlice = 0x1ee + cfg.levelIdx;
    int propPtSlice = 0x1c6 + cfg.levelIdx;
    int nProps = std::min(db.GetArrayLen(propIdxSlice), db.GetArrayLen(propPtSlice));
    const int32_t* propIdx = db.GetIntArray(propIdxSlice);
    const Sexy::Point* propPts = db.GetPointArray(propPtSlice);
    for (int i = 0; i < nProps && propIdx && propPts; ++i) {
        if (propPts[i].x < 0 && propPts[i].y < 0) continue;
        MapPropInit mp;
        mp.propIndex = propIdx[i];
        mp.x = propPts[i].x;
        mp.y = propPts[i].y;
        cfg.staticProps.push_back(mp);
    }

    // Unlocked blueprints per FUN_004632b0
    if (const int32_t* unlockLv = db.GetIntArray(0xfc)) {
        int nUnlock = db.GetArrayLen(0xfc);
        for (int i = 0; i < nUnlock && i + 1 <= 18; ++i) {
            if (unlockLv[i] <= cfg.levelIdx) {
                cfg.initialBlueprints[i + 1] = true;
            }
        }
    }

    return cfg;
}

int LevelConfig::GetEpisodeForLevel(int levelIdx) {
    if (levelIdx >= 32 && levelIdx <= 38) return levelIdx - 32;
    if (levelIdx < 4) return 0;
    if (levelIdx < 9) return 1;
    if (levelIdx < 14) return 2;
    if (levelIdx < 19) return 3;
    if (levelIdx < 24) return 4;
    if (levelIdx < 29) return 5;
    return 6;
}

std::string LevelConfig::GetMusicForLevel(int levelIdx) {
    int ep = std::clamp(GetEpisodeForLevel(levelIdx) + 1, 1, 7);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "Music/Episode%02d.ogg", ep);
    return std::string(buf);
}

} // namespace Game

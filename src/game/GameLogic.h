#pragma once
#include "game/Entities.h"
#include "game/LevelData.h"
#include "game/RoadGraph.h"
#include <functional>
#include <string>
#include <vector>

namespace Game {

enum class BottomTab {
    GOALS = 0,
    SPELLS = 1,
    MATERIALS = 2,
    BLUEPRINTS = 3,
    PLOT_ROOT = 4,       // Sell / Houses / Functional
    PLOT_HOUSES = 5,     // House types 1..6 + Back
    PLOT_SPECIAL = 6,    // Functional types 7..18 + Back
    PLOT_BUILDING = 7,   // Sell / Upgrade / Repair / Demolish / etc.
};

enum class LevelOutcome {
    PLAYING = 0,
    WON_GOLD = 1,
    WON_SILVER = 2,
    LOST_TIMEOUT = 3,
};

struct TutorialState {
    bool active = false;
    int step = 0; // index into Level 1 tutorial sequence (slice 731 / 0x2db)
    bool waitingClick = false;
    float bounceTime = 0.0f;
    std::u16string text;
};

struct CostRow {
    std::string iconId;
    std::u16string text;
    bool met = true;
};

struct LeftPanelInfo {
    std::u16string title;
    std::vector<std::u16string> descLines;
    std::vector<CostRow> costRows;
    int previewBldgType = -1;
};

class GameLogic {
public:
    EconomyConfig mEcon;
    LevelConfig mConfig;
    RoadGraph mRoad;

    std::vector<PlotState> mPlots;
    std::vector<CharacterAgent> mAgents;
    std::vector<GoalRuntime> mGoals;
    std::vector<FloatingRentEffect> mRentEffects;
    std::vector<BoardDustPuff> mDustPuffs;
    std::vector<VictoryFirework> mFireworks;
    std::function<void(const std::string&)> mPlaySfx;

    int mMoney = 0;
    int mWood = 0;
    int mTotalWorkers = 0;
    int mFreeWorkers = 0;
    int mTotalRentCollected = 0;
    int mTotalRepairs = 0;
    int mTotalUpgrades = 0;
    int mTotalReinforces = 0;
    int mTotalProtects = 0;
    int mTotalUncurses = 0;
    int mTotalSpellsCast = 0;
    int mTotalWorkersHired = 0;
    int mTotalBuiltCount = 0;

    float mElapsedTime = 0.0f;
    float mRentProgress = 0.0f; // 0.0 .. 1.0
    float mRentCycleSec = 10.0f;
    int mRentIncomePerCycle = 0;

    // Active Spells & Chapter Curses
    float mSpeedSpellTimer = 0.0f;
    float mEuphoriaSpellTimer = 0.0f;
    float mCharmSpellTimer = 0.0f;
    float mCurseEventTimer = 22.0f;

    // Pending deliveries
    int mPendingWorkers = 0;
    int mPendingWorkerCost = 0;
    float mWorkerHireTimer = 0.0f;
    float mWorkerHireDuration = 2.0f;

    int mPendingWood = 0;
    int mPendingWoodCost = 0;
    float mWoodDeliveryTimer = 0.0f;
    float mWoodDeliveryDuration = 2.0f;

    int mPendingBlueprint = 0;
    int mPendingBlueprintCost = 0;
    float mBlueprintTimer = 0.0f;
    float mBlueprintDuration = 1.6f;

    // House breakage timers
    float mBreakTimer = 0.0f;
    float mNextBreakInterval = 60.0f;
    float mBrokenReminderTimer = 0.0f;

    // UI / Selection state
    int mSelectedPlot = -1;
    int mHoveredPlot = -1;
    BottomTab mActiveTab = BottomTab::GOALS;
    bool mUnlockedBlueprints[19] = {};
    std::u16string mStatusHint;
    LeftPanelInfo mLeftInfo;
    bool mPaused = false;
    LevelOutcome mOutcome = LevelOutcome::PLAYING;
    float mOutcomeTimer = 0.0f;
    int mNextFireworkStage = 0;

    TutorialState mTutorial;

    float mVillagerSpawnTimer = 0.0f;
    int mNextAgentId = 1;

    static GameLogic& Inst();

    void InitLevel(int levelIdx, bool skipTutorial = false);
    void InitWithConfig(const LevelConfig& cfg, bool skipTutorial = false);
    void Update(float dt);

    // Actions
    void SelectPlot(int plotIdx);
    void SetTab(BottomTab tab);
    bool HireWorkers(int count);        // 1..3
    bool BuyMaterials(int packIdx);     // 0..5
    bool BuyBlueprint(int bldgType);    // 1..18
    void CancelActiveOrder(BottomTab tab);
    bool BuyPlot(int plotIdx);
    bool ToggleForSale(int plotIdx);
    bool AcceptOffer(int plotIdx);
    bool DeclineOffer(int plotIdx);
    bool StartBuild(int plotIdx, int bldgType);
    bool StartUpgrade(int plotIdx);
    bool StartRepair(int plotIdx);
    bool StartDemolish(int plotIdx);
    bool StartReinforce(int plotIdx);
    bool StartProtect(int plotIdx);
    bool StartUncurse(int plotIdx);
    bool StartPermit(int plotIdx);
    bool CastSpell(int spellIdx); // 0=Speed, 1=Euphoria, 2=Charm
    void TriggerCurseOnPlot(int plotIdx);
    void RunCurseEventOnce();   // one chapter-curse tick (QA hook curseev:N reuses it)
    bool TapVillagerAt(int x, int y);
    void SpawnFireworkBurst(float cx, float cy);

    // Tutorial
    void SkipTutorial();
    void AdvanceTutorialClick();
    void SetTutorialArrowTarget(int x, int y) { mTutorialArrowTarget = {x, y}; }
    Sexy::Point mTutorialArrowTarget{-1, -1};
    // 0 = arrow sits above the target pointing down; 1 = arrow sits right of the target
    // pointing left (used for the left-wing journal tab cards).
    int mTutorialArrowDir = 0;

    // Helpers
    int GetTotalRentPerCycle() const;
    int GetOwnedHouseCount() const;
    int GetMaxUpgradeLevel(const PlotState& p) const;
    bool HasSpecialBuilding(int bldgType) const;
    bool IsSpellUnlocked(int spellIdx) const;
    int GetEffectiveWorkerCost(int count) const;
    int GetEffectiveMaterialCost(int packIdx) const;
    int GetEffectiveUncurseCost(int bldgType) const;
    void PlaySfx(const std::string& id) const;
    std::u16string FormatGoalText(const GoalRuntime& g) const;
    std::u16string FormatMoney(int amount) const;

private:
    void SpawnInitialVillagers();
    void UpdateVillagerSpawner(float dt);
    void UpdateAgents(float dt);
    void UpdatePlots(float dt);
    void UpdateBreakage(float dt);
    void UpdateRentCycle(float dt);
    void UpdateDeliveries(float dt);
    void EvaluateGoals();
    void CompletePlotJob(PlotState& p);
    void DispatchWorkersToPlot(PlotState& p, int count);
    void SpawnWorkerAgent(int spawnNode, int targetPlot);
    void SpawnVillagerAgent();
    void UpdateTutorialText();
    void TriggerTutorialEvent(int evt);
};

} // namespace Game

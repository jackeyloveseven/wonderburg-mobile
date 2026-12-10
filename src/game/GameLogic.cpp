#include "game/GameLogic.h"
#include "game/MeowburgTheme.h"
#include "game/MetaDB.h"
#include "game/ProfileMgr.h"
#include "sexy/SexyTypes.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace Game {

namespace {

enum TutorialEvents {
    TEVT_SELECT_EMPTY = 1,
    TEVT_TAB_SPELLS = 2,
    TEVT_HIRE_WORKER = 3,
    TEVT_TAB_MATERIALS = 4,
    TEVT_BUY_WOOD = 5,
    TEVT_TAB_HOUSES = 6,
    TEVT_START_BUILD = 7,
    TEVT_FINISH_BUILD = 8,
    TEVT_SELECT_BROKEN = 9,
    TEVT_START_REPAIR = 10,
    TEVT_FINISH_REPAIR = 11,
    TEVT_START_UPGRADE = 12,
    TEVT_FINISH_UPGRADE = 13,
};

std::u16string AsciiToU16(const std::string& s) {
    std::u16string out;
    out.reserve(s.size());
    for (unsigned char c : s) out.push_back((char16_t)c);
    return out;
}

std::u16string IntToU16(int v) {
    return AsciiToU16(std::to_string(v));
}

std::u16string ReplaceFirst(std::u16string text, const std::u16string& pat, const std::u16string& val) {
    size_t pos = text.find(pat);
    if (pos != std::u16string::npos) {
        text.replace(pos, pat.size(), val);
    }
    return text;
}

} // namespace

GameLogic& GameLogic::Inst() {
    static GameLogic inst;
    return inst;
}

std::u16string GameLogic::FormatMoney(int amount) const {
    bool neg = amount < 0;
    long long v = neg ? -(long long)amount : (long long)amount;
    std::string raw = std::to_string(v);
    std::string grouped;
    int cnt = 0;
    for (int i = (int)raw.size() - 1; i >= 0; --i) {
        if (cnt > 0 && (cnt % 3) == 0) grouped.push_back(',');
        grouped.push_back(raw[i]);
        ++cnt;
    }
    if (neg) grouped.push_back('-');
    std::reverse(grouped.begin(), grouped.end());
    return AsciiToU16(grouped);
}

void GameLogic::InitLevel(int levelIdx, bool skipTutorial) {
    MeowburgTheme::Inst().mIsCustomAILevel = false;
    InitWithConfig(LevelConfig::Load(levelIdx), skipTutorial);
}

void GameLogic::InitWithConfig(const LevelConfig& cfg, bool skipTutorial) {
    mEcon.LoadFromMetaDB();
    if (MeowburgTheme::Inst().mEnabled) {
        MeowburgTheme::Inst().ApplyCatEconomyNames(mEcon);
    }
    mConfig = cfg;
    mRoad.Build(mConfig.roadNodes);

    mMoney = mConfig.startMoney;
    mWood = mConfig.startWood;
    mTotalWorkers = mConfig.startWorkers;
    mFreeWorkers = mConfig.startWorkers;
    mTotalRentCollected = 0;
    mTotalRepairs = 0;
    mTotalUpgrades = 0;
    mTotalReinforces = 0;
    mTotalProtects = 0;
    mTotalUncurses = 0;
    mTotalSpellsCast = 0;
    mTotalWorkersHired = 0;
    mTotalBuiltCount = 0;

    mElapsedTime = 0.0f;
    mRentProgress = 0.0f;
    mRentCycleSec = 10.0f;
    mPendingWorkers = 0;
    mPendingWorkerCost = 0;
    mWorkerHireTimer = 0.0f;
    mPendingWood = 0;
    mPendingWoodCost = 0;
    mWoodDeliveryTimer = 0.0f;
    mPendingBlueprint = 0;
    mPendingBlueprintCost = 0;
    mBlueprintTimer = 0.0f;
    mBreakTimer = 0.0f;
    mBrokenReminderTimer = 0.0f;
    bool hasRepairGoal = false;
    for (const auto& gi : mConfig.goals) {
        if (gi.type == 5) { hasRepairGoal = true; break; }
    }
    if (hasRepairGoal) {
        mNextBreakInterval = 18.0f + (float)(std::rand() % 5);
    } else {
        float span = std::max(1.0f, mConfig.breakMaxSec - mConfig.breakMinSec);
        mNextBreakInterval = mConfig.breakMinSec + (float)(std::rand() % (int)span);
    }
    mSpeedSpellTimer = 0.0f;
    mEuphoriaSpellTimer = 0.0f;
    mCharmSpellTimer = 0.0f;
    mCurseEventTimer = 22.0f;
    mTutorialArrowTarget = {-1, -1};

    mSelectedPlot = -1;
    mHoveredPlot = -1;
    mActiveTab = BottomTab::GOALS;
    mPaused = false;
    mOutcome = LevelOutcome::PLAYING;
    mOutcomeTimer = 0.0f;
    mNextFireworkStage = 0;
    mStatusHint.clear();
    mRentEffects.clear();
    mDustPuffs.clear();
    mFireworks.clear();
    mAgents.clear();
    mNextAgentId = 1;
    mVillagerSpawnTimer = 0.5f;

    for (int i = 0; i < 19; ++i) {
        mUnlockedBlueprints[i] = mConfig.initialBlueprints[i];
    }

    // Init plots: slice[0x78 + levelIdx] stores center of each 256x256 plot (FUN_0042b0f0)
    mPlots.clear();
    for (int i = 0; i < (int)mConfig.plots.size(); ++i) {
        const auto& pi = mConfig.plots[i];
        PlotState ps;
        ps.index = i;
        ps.pos = {(float)pi.x - 128.0f, (float)pi.y - 128.0f};
        ps.buildingType = pi.buildingType;
        Sexy::Point dOff = mEcon.GetDoorOffset(ps.buildingType);
        ps.doorPos = {ps.pos.x + (float)dOff.x, ps.pos.y + (float)dOff.y};
        ps.isOwned = pi.isOwned;
        ps.isBroken = pi.isBroken;
        ps.upgradeLevel = pi.upgradeLevel;
        ps.isForSale = !pi.isOwned;
        ps.graceTimer = hasRepairGoal ? 2.0f : 10.0f;
        mPlots.push_back(ps);
    }

    // Workers remain off-map until dispatched to a job (matching original Wonderburg)

    // Init goals
    mGoals.clear();
    for (const auto& gi : mConfig.goals) {
        GoalRuntime gr;
        gr.type = gi.type;
        gr.paramBldg = gi.paramBldg;
        gr.targetVal = gi.targetVal;
        gr.targetCount = gi.targetCount;
        gr.hidden = (gi.type == 3 || gi.type == 7); // Blueprint / setup-only goals hidden in HUD
        mGoals.push_back(gr);
    }
    mRentIncomePerCycle = GetTotalRentPerCycle();
    EvaluateGoals();

    // Init Level 1 tutorial
    mTutorial = TutorialState{};
    if (mConfig.levelIdx == 0 && !skipTutorial && !MeowburgTheme::Inst().mIsCustomAILevel) {
        mTutorial.active = true;
        mTutorial.step = 0;
        UpdateTutorialText();
    }

    SpawnInitialVillagers();
}

void GameLogic::SpawnInitialVillagers() {
    if (mRoad.IsEmpty()) return;
    const float fracs[5] = {0.12f, 0.30f, 0.50f, 0.70f, 0.88f};
    int nSpawn = std::max(1, (int)mRoad.mEdgeSpawnNodes.size());
    for (int i = 0; i < 5; ++i) {
        int startNode = mRoad.mEdgeSpawnNodes.empty() ? (i % (int)mRoad.mNodes.size()) : mRoad.mEdgeSpawnNodes[i % nSpawn];
        int endNode = mRoad.PickRandomSpawnNode(startNode);
        CharacterAgent v;
        v.id = mNextAgentId++;
        v.kind = AgentKind::VILLAGER;
        v.variant = 2 + (i * 2 + (std::rand() % 2)) % 6;
        v.pos = mRoad.mNodes[startNode];
        v.spawnNode = startNode;
        v.speed = 62.0f + (float)(std::rand() % 18);
        v.path = mRoad.FindRoadPath(v.pos, mRoad.mNodes[endNode]);
        v.pathIdx = 0;
        // Pre-advance along path so initial villagers are spaced across the streets
        if (v.path.size() >= 2) {
            float totalLen = 0.0f;
            for (size_t k = 1; k < v.path.size(); ++k) {
                float dx = v.path[k].x - v.path[k - 1].x;
                float dy = v.path[k].y - v.path[k - 1].y;
                totalLen += std::sqrt(dx * dx + dy * dy);
            }
            float targetDist = totalLen * fracs[i];
            float acc = 0.0f;
            for (size_t k = 1; k < v.path.size(); ++k) {
                float dx = v.path[k].x - v.path[k - 1].x;
                float dy = v.path[k].y - v.path[k - 1].y;
                float seg = std::sqrt(dx * dx + dy * dy);
                if (acc + seg >= targetDist && seg > 0.01f) {
                    float t = (targetDist - acc) / seg;
                    v.pos = {v.path[k - 1].x + dx * t, v.path[k - 1].y + dy * t};
                    v.pathIdx = (int)k;
                    v.dir = (std::fabs(dx) >= std::fabs(dy))
                                ? ((dx >= 0.0f) ? CharDir::RIGHT : CharDir::LEFT)
                                : ((dy >= 0.0f) ? CharDir::BOTTOM : CharDir::TOP);
                    break;
                }
                acc += seg;
            }
        }
        mAgents.push_back(v);
    }
}

void GameLogic::SpawnVillagerAgent() {
    if (mRoad.IsEmpty()) return;
    int startNode = mRoad.PickRandomSpawnNode();
    int endNode = mRoad.PickRandomSpawnNode(startNode);
    CharacterAgent v;
    v.id = mNextAgentId++;
    v.kind = AgentKind::VILLAGER;
    v.variant = 2 + (std::rand() % 6); // C02..C07
    v.pos = mRoad.mNodes[startNode];
    v.spawnNode = startNode;
    v.speed = 62.0f + (float)(std::rand() % 20);
    v.path = mRoad.FindRoadPath(v.pos, mRoad.mNodes[endNode]);
    v.pathIdx = 0;
    mAgents.push_back(v);
}

void GameLogic::SpawnWorkerAgent(int spawnNode, int targetPlot) {
    CharacterAgent w;
    w.id = mNextAgentId++;
    w.kind = AgentKind::WORKER;
    w.variant = 1;
    w.speed = 125.0f;
    w.pos = mRoad.mNodes.empty() ? Vec2f{-20.0f, 231.0f} : mRoad.mNodes[spawnNode];
    w.targetPlotIdx = targetPlot;
    if (targetPlot >= 0 && targetPlot < (int)mPlots.size()) {
        w.state = WorkerState::WALKING_TO_JOB;
        const auto& tp = mPlots[targetPlot];
        Vec2f doorTarget = MeowburgTheme::Inst().mEnabled
            ? MeowburgTheme::Inst().GetPlotDoorWorld(*this, targetPlot)
            : tp.doorPos;
        w.path = mRoad.FindRoadPath(w.pos, doorTarget);
    } else {
        w.state = WorkerState::WALKING_IN;
        int midNode = mRoad.mNodes.size() > 1 ? 1 : 0;
        w.path = mRoad.FindRoadPath(w.pos, mRoad.mNodes[midNode]);
    }
    w.pathIdx = 0;
    mAgents.push_back(w);
}

void GameLogic::Update(float dt) {
    if (mOutcome != LevelOutcome::PLAYING) {
        mOutcomeTimer += dt;
        if (mOutcome == LevelOutcome::WON_GOLD || mOutcome == LevelOutcome::WON_SILVER) {
            if (mNextFireworkStage == 0 && mOutcomeTimer >= 0.30f) {
                SpawnFireworkBurst(310.0f, 210.0f);
                mNextFireworkStage = 1;
            } else if (mNextFireworkStage == 1 && mOutcomeTimer >= 0.65f) {
                SpawnFireworkBurst(720.0f, 190.0f);
                mNextFireworkStage = 2;
            } else if (mNextFireworkStage == 2 && mOutcomeTimer >= 1.05f) {
                SpawnFireworkBurst(512.0f, 150.0f);
                mNextFireworkStage = 3;
            } else if (mNextFireworkStage == 3 && mOutcomeTimer >= 1.65f) {
                SpawnFireworkBurst(260.0f, 260.0f);
                SpawnFireworkBurst(770.0f, 250.0f);
                mNextFireworkStage = 4;
            }
            for (int i = (int)mFireworks.size() - 1; i >= 0; --i) {
                auto& fw = mFireworks[i];
                fw.age += dt;
                fw.x += fw.vx * dt;
                fw.y += fw.vy * dt;
                fw.vy += 180.0f * dt;
                if (fw.age >= fw.life) mFireworks.erase(mFireworks.begin() + i);
            }
        }
        return;
    }
    if (mPaused) {
        if (mTutorial.active) mTutorial.bounceTime += dt;
        return;
    }

    if (mTutorial.active) {
        mTutorial.bounceTime += dt;
    }

    // Advance level clock
    mElapsedTime += dt;
    if (mElapsedTime >= (float)mConfig.levelTimeSec) {
        mElapsedTime = (float)mConfig.levelTimeSec;
        EvaluateGoals();
        if (mOutcome == LevelOutcome::PLAYING) {
            mOutcome = LevelOutcome::LOST_TIMEOUT;
            PlaySfx("SOUND_UI_LEVEL_FAILED");
        }
        return;
    }

    UpdateDeliveries(dt);
    UpdatePlots(dt);
    UpdateBreakage(dt);
    UpdateAgents(dt);
    UpdateVillagerSpawner(dt);
    UpdateRentCycle(dt);

    if (mSpeedSpellTimer > 0.0f) mSpeedSpellTimer = std::max(0.0f, mSpeedSpellTimer - dt);
    if (mEuphoriaSpellTimer > 0.0f) mEuphoriaSpellTimer = std::max(0.0f, mEuphoriaSpellTimer - dt);
    if (mCharmSpellTimer > 0.0f) mCharmSpellTimer = std::max(0.0f, mCharmSpellTimer - dt);

    // Chapter Curses (Episode 2..7)
    int ep = LevelConfig::GetEpisodeForLevel(mConfig.levelIdx);
    if (ep >= 1 && mCharmSpellTimer <= 0.0f) {
        mCurseEventTimer -= dt;
        if (mCurseEventTimer <= 0.0f) {
            mCurseEventTimer = 24.0f + (float)(std::rand() % 12);
            RunCurseEventOnce();
        }
    }

    // Update floating rent effects
    for (int i = (int)mRentEffects.size() - 1; i >= 0; --i) {
        mRentEffects[i].age += dt;
        mRentEffects[i].pos.y -= 28.0f * dt;
        mRentEffects[i].coinFrame += dt * 14.0f;
        if (mRentEffects[i].age >= mRentEffects[i].duration) {
            mRentEffects.erase(mRentEffects.begin() + i);
        }
    }

    // Update construction dust puffs
    for (int i = (int)mDustPuffs.size() - 1; i >= 0; --i) {
        auto& dp = mDustPuffs[i];
        dp.age += dt;
        dp.x += dp.vx * dt;
        dp.y += dp.vy * dt;
        dp.scale += dt * 0.45f;
        if (dp.age >= dp.duration) {
            mDustPuffs.erase(mDustPuffs.begin() + i);
        }
    }

    EvaluateGoals();
}

void GameLogic::UpdateDeliveries(float dt) {
    if (mPendingWorkers > 0) {
        mWorkerHireTimer += dt;
        if (mWorkerHireTimer >= mWorkerHireDuration) {
            int cnt = mPendingWorkers;
            mPendingWorkers = 0;
            mPendingWorkerCost = 0;
            mWorkerHireTimer = 0.0f;
            mTotalWorkers += cnt;
            mFreeWorkers += cnt;
            mTotalWorkersHired += cnt;
            PlaySfx("SOUND_GAME_ORDER_READY");
            if (mTutorial.active && mTutorial.step == 12) {
                mTutorial.step = 13;
                UpdateTutorialText();
            }
        }
    }

    if (mPendingWood > 0) {
        mWoodDeliveryTimer += dt;
        if (mWoodDeliveryTimer >= mWoodDeliveryDuration) {
            mWood += mPendingWood;
            mPendingWood = 0;
            mPendingWoodCost = 0;
            mWoodDeliveryTimer = 0.0f;
            PlaySfx("SOUND_GAME_ORDER_READY");
            if (mTutorial.active && mTutorial.step == 15) {
                mTutorial.step = 16;
                UpdateTutorialText();
            }
        }
    }

    if (mPendingBlueprint > 0) {
        mBlueprintTimer += dt;
        if (mBlueprintTimer >= mBlueprintDuration) {
            int b = mPendingBlueprint;
            mPendingBlueprint = 0;
            mPendingBlueprintCost = 0;
            mBlueprintTimer = 0.0f;
            if (b >= 1 && b <= 18) mUnlockedBlueprints[b] = true;
            PlaySfx("SOUND_GAME_ORDER_READY");
        }
    }
}

void GameLogic::UpdateBreakage(float dt) {
    bool anyBrokenIdle = false;
    std::vector<int> candidates;
    for (auto& p : mPlots) {
        if (p.graceTimer > 0.0f) p.graceTimer = std::max(0.0f, p.graceTimer - dt);
        if (p.isOwned && p.isBroken && p.jobType != PlotJobType::REPAIR) {
            anyBrokenIdle = true;
        }
        if (p.isOwned && p.buildingType >= 1 && p.buildingType <= 6 &&
            !p.isBroken && !p.isCursed && !p.isReinforced && !p.isForSale &&
            p.jobType == PlotJobType::NONE && p.graceTimer <= 0.0f) {
            candidates.push_back(p.index);
        }
    }

    if (anyBrokenIdle) {
        mBrokenReminderTimer += dt;
        if (mBrokenReminderTimer >= 15.0f) {
            mBrokenReminderTimer = 0.0f;
            PlaySfx("SOUND_GAME_HOUSE_NEED_REPAIRING");
        }
    } else {
        mBrokenReminderTimer = 0.0f;
    }

    if (mTutorial.active || candidates.empty()) return;

    mBreakTimer += dt;
    if (mBreakTimer >= mNextBreakInterval) {
        mBreakTimer = 0.0f;
        int pick = candidates[std::rand() % candidates.size()];
        mPlots[pick].isBroken = true;
        mPlots[pick].hasOffer = false;
        PlaySfx("SOUND_GAME_HOUSE_NEED_REPAIRING");

        bool needRepairGoal = false;
        for (const auto& g : mGoals) {
            if (g.type == 5 && !g.completed) { needRepairGoal = true; break; }
        }
        if (needRepairGoal) {
            mNextBreakInterval = 24.0f + (float)(std::rand() % 10);
        } else {
            float span = std::max(1.0f, mConfig.breakMaxSec - mConfig.breakMinSec);
            mNextBreakInterval = mConfig.breakMinSec + (float)(std::rand() % (int)span);
        }
    }
}

void GameLogic::UpdatePlots(float dt) {
    for (auto& p : mPlots) {
        if (p.starPopTimer > 0.0f) {
            p.starPopTimer = std::max(0.0f, p.starPopTimer - dt);
        }
        if (p.isForSale) {
            p.onSaleAnim += dt * 2.5f;
        }
        if (p.isOwned && p.isForSale && p.jobType == PlotJobType::NONE && !p.isBroken) {
            p.saleTimer += dt;
            if (!p.hasOffer && p.saleTimer >= p.saleDuration) {
                p.hasOffer = true;
                p.saleTimer = 0.0f;
                p.saleDuration = 12.0f;
                int baseVal = mEcon.GetBuildingValue(p.buildingType, p.upgradeLevel, false);
                float mult = 0.92f + (float)(std::rand() % 23) * 0.01f; // 92%..114% (FUN_00441950)
                p.offerPrice = std::max(1000, ((int)(baseVal * mult) / 100) * 100);
                PlaySfx("SOUND_GAME_OFFER_AVAILABLE");
            } else if (p.hasOffer && p.saleTimer >= p.saleDuration) {
                p.hasOffer = false;
                p.saleTimer = 0.0f;
                p.saleDuration = 5.0f + (float)(std::rand() % 5);
            }
        }
        if (p.isCursed) {
            p.curseAnim += dt * 4.5f;
        }
        float targetHover = (mHoveredPlot == p.index) ? 1.0f : 0.0f;
        p.hoverAlpha += (targetHover - p.hoverAlpha) * std::min(1.0f, dt * 12.0f);
        float targetSel = (mSelectedPlot == p.index) ? 1.0f : 0.0f;
        p.selectAlpha += (targetSel - p.selectAlpha) * std::min(1.0f, dt * 14.0f);

        if (p.jobType != PlotJobType::NONE && p.arrivedWorkers > 0) {
            float spellMul = (mSpeedSpellTimer > 0.0f) ? 2.0f : 1.0f;
            p.hammerPhase += dt * 7.8f * spellMul;
            p.dustTimer += dt;
            if (p.dustTimer >= 0.16f) {
                p.dustTimer = 0.0f;
                BoardDustPuff dp;
                dp.x = p.pos.x + 88.0f + (float)(std::rand() % 80);
                dp.y = p.doorPos.y - 10.0f - (float)(std::rand() % 28);
                dp.vx = (float)((std::rand() % 34) - 17);
                dp.vy = -22.0f - (float)(std::rand() % 18);
                dp.duration = 0.72f;
                dp.scale = 0.42f + 0.16f * (float)(std::rand() % 3);
                mDustPuffs.push_back(dp);
            }
            float speedMul = (1.0f + 0.35f * (float)std::max(0, p.arrivedWorkers - 1)) * spellMul;
            p.jobProgress += (100.0f / std::max(1.0f, p.jobDuration)) * speedMul * dt;
            if (p.jobProgress >= 100.0f) {
                p.jobProgress = 100.0f;
                CompletePlotJob(p);
            }
        }
    }
    mRentIncomePerCycle = GetTotalRentPerCycle();
}

void GameLogic::CompletePlotJob(PlotState& p) {
    PlotJobType doneJob = p.jobType;
    if (doneJob == PlotJobType::BUILD) {
        p.buildingType = p.targetBuildingType;
        p.upgradeLevel = 0;
        p.isBroken = false;
        p.isCursed = false;
        p.curseKind = 0;
        p.isOwned = true;
        p.isForSale = false;
        p.hasOffer = false;
        p.hasPermit = false;
        if (p.buildingType >= 1 && p.buildingType <= (int)mEcon.plotGraceSec.size()) {
            p.graceTimer = mEcon.plotGraceSec[p.buildingType - 1];
        } else {
            p.graceTimer = 15.0f;
        }
        p.starPopTimer = 0.75f;
        mTotalBuiltCount++;
        if (MeowburgTheme::Inst().mEnabled) {
            MeowburgTheme::Inst().SpawnJuiceBurst(p.pos.x + 128.0f, p.pos.y + 120.0f, 2, 7);
            MeowburgTheme::Inst().SpawnJuiceBurst(p.pos.x + 128.0f, p.pos.y + 138.0f, 0, 6);
            MeowburgTheme::Inst().PlayCozySfx(MeowburgTheme::Inst().mSfxBuildPop, 0.85f, 0.05f);
        }
    } else if (doneJob == PlotJobType::UPGRADE) {
        p.upgradeLevel = std::min(GetMaxUpgradeLevel(p), p.upgradeLevel + 1);
        if (p.upgradeLevel >= 4) p.hasPermit = false;
        p.starPopTimer = 0.75f;
        mTotalUpgrades++;
        if (MeowburgTheme::Inst().mEnabled) {
            MeowburgTheme::Inst().SpawnJuiceBurst(p.pos.x + 128.0f, p.pos.y + 120.0f, 2, 6);
            MeowburgTheme::Inst().PlayCozySfx(MeowburgTheme::Inst().mSfxBuildPop, 0.85f, 0.06f);
        }
    } else if (doneJob == PlotJobType::REPAIR) {
        p.isBroken = false;
        p.repairCount++;
        if (p.buildingType >= 1 && p.buildingType <= (int)mEcon.plotGraceSec.size()) {
            p.graceTimer = mEcon.plotGraceSec[p.buildingType - 1];
        } else {
            p.graceTimer = 15.0f;
        }
        p.starPopTimer = 0.75f;
        mTotalRepairs++;
        if (MeowburgTheme::Inst().mEnabled) {
            MeowburgTheme::Inst().SpawnJuiceBurst(p.pos.x + 128.0f, p.pos.y + 120.0f, 2, 5);
            MeowburgTheme::Inst().PlayCozySfx(MeowburgTheme::Inst().mSfxBuildPop, 0.80f, 0.06f);
        }
    } else if (doneJob == PlotJobType::DEMOLISH) {
        p.buildingType = 0;
        p.upgradeLevel = 0;
        p.isBroken = false;
        p.isCursed = false;
        p.isReinforced = false;
        p.isProtected = false;
        p.hasPermit = false;
        p.isForSale = false;
        p.hasOffer = false;
    } else if (doneJob == PlotJobType::REINFORCE) {
        p.isReinforced = true;
        mTotalReinforces++;
    } else if (doneJob == PlotJobType::PROTECT) {
        p.isProtected = true;
        mTotalProtects++;
    } else if (doneJob == PlotJobType::UNCURSE) {
        p.isCursed = false;
        p.curseKind = 0;
        mTotalUncurses++;
    }

    p.jobType = PlotJobType::NONE;
    p.targetBuildingType = 0;
    p.jobProgress = 0.0f;
    p.arrivedWorkers = 0;
    p.jobStarted = false;
    {
        Sexy::Point dOff = mEcon.GetDoorOffset(p.buildingType);
        p.doorPos = {p.pos.x + (float)dOff.x, p.pos.y + (float)dOff.y};
    }

    // Send assigned workers back out to the road edge to leave the map
    for (auto& a : mAgents) {
        if (a.kind == AgentKind::WORKER && a.targetPlotIdx == p.index) {
            a.targetPlotIdx = -1;
            a.state = WorkerState::WALKING_OUT;
            a.pos = MeowburgTheme::Inst().mEnabled
                ? MeowburgTheme::Inst().GetPlotDoorWorld(*this, p.index)
                : p.doorPos;
            int edgeNode = mRoad.PickRandomSpawnNode();
            a.path = mRoad.FindRoadPath(a.pos, mRoad.mNodes.empty() ? a.pos : mRoad.mNodes[edgeNode]);
            a.pathIdx = 0;
            mFreeWorkers++;
        }
    }
    mFreeWorkers = std::min(mFreeWorkers, mTotalWorkers);

    if (MeowburgTheme::Inst().mEnabled &&
        (doneJob == PlotJobType::BUILD || doneJob == PlotJobType::UPGRADE ||
         doneJob == PlotJobType::REPAIR || doneJob == PlotJobType::UNCURSE)) {
        MeowburgTheme::Inst().OnPlotJobComplete(p.index, doneJob == PlotJobType::UNCURSE);
    }
    if (doneJob == PlotJobType::BUILD) {
        PlaySfx("SOUND_GAME_HOUSE_BUILDING_READY");
        TriggerTutorialEvent(TEVT_FINISH_BUILD);
    }
    if (doneJob == PlotJobType::REPAIR || doneJob == PlotJobType::UNCURSE) {
        PlaySfx("SOUND_GAME_HOUSE_REPAIR_UNCURSE_READY");
        if (doneJob == PlotJobType::REPAIR) TriggerTutorialEvent(TEVT_FINISH_REPAIR);
    }
    if (doneJob == PlotJobType::UPGRADE) {
        PlaySfx("SOUND_GAME_HOUSE_UPGRADE_READY");
        TriggerTutorialEvent(TEVT_FINISH_UPGRADE);
    }
    if (doneJob == PlotJobType::DEMOLISH) {
        PlaySfx("SOUND_GAME_HOUSE_DESTRUCTION_READY");
    }
}

void GameLogic::UpdateAgents(float dt) {
    for (int i = (int)mAgents.size() - 1; i >= 0; --i) {
        auto& a = mAgents[i];
        if (!a.active) {
            mAgents.erase(mAgents.begin() + i);
            continue;
        }
        if (a.tapCooldown > 0.0f) a.tapCooldown = std::max(0.0f, a.tapCooldown - dt);
        if (a.jumpTimer > 0.0f) a.jumpTimer = std::max(0.0f, a.jumpTimer - dt);

        if (a.kind == AgentKind::WORKER && a.state == WorkerState::WORKING) {
            a.hammerTimer += dt;
            continue;
        }
        if (a.kind == AgentKind::VILLAGER && a.idleTimer > 0.0f) {
            a.idleTimer = std::max(0.0f, a.idleTimer - dt);
            continue;
        }

        if (a.pathIdx < (int)a.path.size()) {
            Vec2f tgt = a.path[a.pathIdx];
            float dx = tgt.x - a.pos.x;
            float dy = tgt.y - a.pos.y;
            float dist = std::sqrt(dx * dx + dy * dy);
            if (dist < 2.0f) {
                a.pos = tgt;
                a.pathIdx++;
                if (a.kind == AgentKind::VILLAGER && a.pathIdx < (int)a.path.size() - 1 && (std::rand() % 6) == 0) {
                    a.idleTimer = 0.40f + (float)(std::rand() % 5) * 0.10f;
                }
            } else {
                float wMul = (a.kind == AgentKind::WORKER && mSpeedSpellTimer > 0.0f) ? 2.0f : 1.0f;
                if (a.kind == AgentKind::VILLAGER && MeowburgTheme::Inst().mEnabled &&
                    MeowburgTheme::Inst().GetWeatherFactor(CatWeatherType::DRIZZLE) > 0.45f) {
                    wMul *= 1.22f;
                }
                float step = std::min(dist, a.speed * wMul * dt);
                a.pos.x += (dx / dist) * step;
                a.pos.y += (dy / dist) * step;
                if (std::fabs(dx) >= std::fabs(dy)) {
                    a.dir = (dx >= 0.0f) ? CharDir::RIGHT : CharDir::LEFT;
                } else {
                    a.dir = (dy >= 0.0f) ? CharDir::BOTTOM : CharDir::TOP;
                }
                if (a.kind == AgentKind::WORKER) {
                    a.animFrame = std::fmod(a.animFrame + step * 0.14f, 12.0f);
                } else {
                    a.animFrame = std::fmod(a.animFrame + step * 0.125f, 4.0f);
                }
            }
        } else {
            // Reached end of path
            if (a.kind == AgentKind::VILLAGER) {
                a.active = false;
            } else {
                if (a.state == WorkerState::WALKING_TO_JOB &&
                    a.targetPlotIdx >= 0 && a.targetPlotIdx < (int)mPlots.size()) {
                    a.state = WorkerState::WORKING;
                    a.dir = CharDir::TOP;
                    mPlots[a.targetPlotIdx].arrivedWorkers++;
                } else if (a.state == WorkerState::WALKING_OUT) {
                    a.active = false;
                } else if (a.state == WorkerState::WALKING_IN || a.state == WorkerState::IDLE_ON_ROAD) {
                    a.state = WorkerState::IDLE_ON_ROAD;
                    a.idleTimer -= dt;
                    if (a.idleTimer <= 0.0f && !mRoad.mNodes.empty()) {
                        int nextNode = std::rand() % (int)mRoad.mNodes.size();
                        a.path = mRoad.FindRoadPath(a.pos, mRoad.mNodes[nextNode]);
                        a.pathIdx = 0;
                        a.idleTimer = 1.5f + (float)(std::rand() % 3);
                    }
                }
            }
        }
    }
}

void GameLogic::UpdateVillagerSpawner(float dt) {
    int villagerCount = 0;
    for (const auto& a : mAgents) {
        if (a.kind == AgentKind::VILLAGER && a.active) villagerCount++;
    }
    if (villagerCount < 5) {
        mVillagerSpawnTimer -= dt;
        if (mVillagerSpawnTimer <= 0.0f) {
            SpawnVillagerAgent();
            mVillagerSpawnTimer = 0.8f + (float)(std::rand() % 10) * 0.1f;
        }
    }
}

bool GameLogic::TapVillagerAt(int x, int y) {
    for (auto& a : mAgents) {
        if (a.kind == AgentKind::VILLAGER && a.active && a.tapCooldown <= 0.0f) {
            float dx = (float)x - a.pos.x;
            float dy = (float)y - (a.pos.y - 24.0f);
            if (dx * dx + dy * dy <= 46.0f * 46.0f) {
                a.tapCooldown = 8.0f;
                a.jumpTimer = 0.45f;
                int tip = 50 + (std::rand() % 3) * 50;
                mMoney += tip;
                FloatingRentEffect fx;
                fx.pos = {a.pos.x, a.pos.y - 42.0f};
                fx.amount = tip;
                mRentEffects.push_back(fx);
                PlaySfx("SOUND_GAME_GET_RENT");
                if (MeowburgTheme::Inst().mEnabled) {
                    MeowburgTheme::Inst().OnCatTapped(a.pos.x, a.pos.y, a.variant);
                }
                return true;
            }
        }
    }
    return false;
}

void GameLogic::SpawnFireworkBurst(float cx, float cy) {
    static const uint8_t pal[5][3] = {
        {255, 225, 75}, {255, 110, 95}, {110, 235, 255}, {160, 255, 120}, {255, 145, 245}
    };
    int ci = std::rand() % 5;
    for (int i = 0; i < 18; ++i) {
        float ang = (float)i * (6.2831853f / 18.0f) + (float)(std::rand() % 10) * 0.03f;
        float spd = 95.0f + (float)(std::rand() % 115);
        VictoryFirework fw;
        fw.x = cx;
        fw.y = cy;
        fw.vx = std::cos(ang) * spd;
        fw.vy = std::sin(ang) * spd - 35.0f;
        fw.age = 0.0f;
        fw.life = 0.85f + (float)(std::rand() % 45) * 0.01f;
        fw.scale = 0.55f + (float)(std::rand() % 40) * 0.01f;
        fw.r = pal[(ci + (i % 2)) % 5][0];
        fw.g = pal[(ci + (i % 2)) % 5][1];
        fw.b = pal[(ci + (i % 2)) % 5][2];
        fw.isStar = (i % 3 == 0);
        mFireworks.push_back(fw);
    }
}

void GameLogic::UpdateRentCycle(float dt) {
    mRentProgress += dt / mRentCycleSec;
    if (mRentProgress >= 1.0f) {
        mRentProgress -= 1.0f;
        int collected = 0;
        float mult = 1.0f;
        if (HasSpecialBuilding(10)) mult += 0.15f;
        if (HasSpecialBuilding(11)) mult += 0.20f;
        if (mEuphoriaSpellTimer > 0.0f) mult *= 2.0f;

        for (const auto& p : mPlots) {
            if (p.isOwned && p.buildingType > 0 && !p.isBroken && !p.isCursed && !p.isForSale && p.jobType == PlotJobType::NONE) {
                int r = (int)(mEcon.GetRent(p.buildingType, p.upgradeLevel) * mult);
                if (r > 0) {
                    collected += r;
                    FloatingRentEffect fx;
                    fx.pos = {p.pos.x + 128.0f, p.pos.y + 88.0f};
                    fx.amount = r;
                    mRentEffects.push_back(fx);
                    if (MeowburgTheme::Inst().mEnabled) {
                        MeowburgTheme::Inst().OnRentCollected(p.index);
                    }
                }
            }
        }
        if (collected > 0) {
            mMoney += collected;
            mTotalRentCollected += collected;
            if (MeowburgTheme::Inst().mEnabled && MeowburgTheme::Inst().mSfxCoin >= 0) {
                MeowburgTheme::Inst().PlayCozySfx(MeowburgTheme::Inst().mSfxCoin, 0.78f, 0.06f);
            } else {
                PlaySfx(mEuphoriaSpellTimer > 0.0f ? "SOUND_GAME_GET_RENT_PREMIUM" : "SOUND_GAME_GET_RENT");
            }
        }
    }
}

int GameLogic::GetTotalRentPerCycle() const {
    int sum = 0;
    float mult = 1.0f;
    if (HasSpecialBuilding(10)) mult += 0.15f;
    if (HasSpecialBuilding(11)) mult += 0.20f;
    if (mEuphoriaSpellTimer > 0.0f) mult *= 2.0f;
    for (const auto& p : mPlots) {
        if (p.isOwned && p.buildingType > 0 && !p.isBroken && !p.isCursed && !p.isForSale && p.jobType == PlotJobType::NONE) {
            sum += (int)(mEcon.GetRent(p.buildingType, p.upgradeLevel) * mult);
        }
    }
    return sum;
}

bool GameLogic::HasSpecialBuilding(int bldgType) const {
    for (const auto& p : mPlots) {
        if (p.isOwned && p.buildingType == bldgType && !p.isBroken && !p.isCursed && p.jobType == PlotJobType::NONE) {
            return true;
        }
    }
    return false;
}

bool GameLogic::IsSpellUnlocked(int spellIdx) const {
    if (HasSpecialBuilding(9)) return true; // Magic Tower unlocks all spells
    if (spellIdx == 0) return mConfig.levelIdx >= 4;
    if (spellIdx == 1) return mConfig.levelIdx >= 9;
    if (spellIdx == 2) return mConfig.levelIdx >= 14;
    return false;
}

int GameLogic::GetEffectiveWorkerCost(int count) const {
    int base = (count - 1 < (int)mEcon.workerSpellCost.size()) ? mEcon.workerSpellCost[count - 1] : 65000 * count;
    if (HasSpecialBuilding(7)) base /= 2;
    return base;
}

int GameLogic::GetEffectiveMaterialCost(int packIdx) const {
    if (packIdx < 0 || packIdx >= (int)mEcon.materialPackCost.size()) return 13000;
    int base = mEcon.materialPackCost[packIdx];
    if (HasSpecialBuilding(8)) base /= 2;
    return base;
}

int GameLogic::GetEffectiveUncurseCost(int bldgType) const {
    int base = mEcon.GetUncurseCost(bldgType);
    if (HasSpecialBuilding(9)) base /= 2;
    return base;
}

int GameLogic::GetMaxUpgradeLevel(const PlotState& p) const {
    if (p.buildingType < 1 || p.buildingType > 6) return 0;
    int baseMax = MetaDB::Inst().GetInt(0x38);
    if (baseMax <= 0) baseMax = 3;
    return p.hasPermit ? (baseMax + 1) : baseMax;
}

int GameLogic::GetOwnedHouseCount() const {
    int cnt = 0;
    for (const auto& p : mPlots) {
        if (p.isOwned && p.buildingType > 0 && p.jobType != PlotJobType::BUILD) cnt++;
    }
    return cnt;
}

void GameLogic::PlaySfx(const std::string& id) const {
    if (mPlaySfx) mPlaySfx(id);
}

void GameLogic::EvaluateGoals() {
    bool allDone = !mGoals.empty();
    for (auto& g : mGoals) {
        bool wasDone = g.completed;
        switch (g.type) {
            case 0: { // Own N buildings of type paramBldg
                int cnt = 0;
                for (const auto& p : mPlots) {
                    if (p.isOwned && p.buildingType == g.paramBldg && p.jobType != PlotJobType::BUILD && !p.isBroken) {
                        cnt++;
                    }
                }
                g.currentVal = cnt;
                g.completed = (cnt >= g.targetVal);
                break;
            }
            case 1: { // Collect rent >= targetVal
                g.currentVal = mTotalRentCollected;
                g.completed = (mTotalRentCollected >= g.targetVal);
                break;
            }
            case 2: { // Own targetCount buildings of paramBldg upgraded to >= targetVal stars
                int reqCount = (g.targetCount > 0) ? g.targetCount : 1;
                int reqStars = (g.targetVal > 0) ? g.targetVal : 1;
                int cnt = 0;
                for (const auto& p : mPlots) {
                    if (p.isOwned && p.buildingType == g.paramBldg && p.upgradeLevel >= reqStars && !p.isBroken) {
                        cnt++;
                    }
                }
                g.currentVal = cnt;
                g.completed = (cnt >= reqCount);
                break;
            }
            case 3: { // Blueprint unlocked
                g.completed = (g.paramBldg >= 1 && g.paramBldg <= 18) ? mUnlockedBlueprints[g.paramBldg] : true;
                break;
            }
            case 4: { // Earn money >= targetVal
                g.currentVal = mMoney;
                g.completed = (mMoney >= g.targetVal);
                break;
            }
            case 5: { // Repair house targetCount/targetVal times
                int req = (g.targetCount > 0) ? g.targetCount : std::max(1, g.targetVal);
                g.currentVal = mTotalRepairs;
                g.completed = (mTotalRepairs >= req);
                break;
            }
            case 6: // Build on all plots
            case 9: { // Own all plots
                int owned = 0;
                for (const auto& p : mPlots) {
                    if (p.isOwned && (g.type == 9 || (p.buildingType > 0 && p.jobType != PlotJobType::BUILD))) {
                        owned++;
                    }
                }
                g.currentVal = owned;
                g.completed = (!mPlots.empty() && owned == (int)mPlots.size());
                break;
            }
            case 8: { // Reinforce N houses
                int req = std::max(1, g.targetVal);
                int cnt = 0;
                for (const auto& p : mPlots) if (p.isOwned && p.isReinforced) cnt++;
                g.currentVal = std::max(cnt, mTotalReinforces);
                g.completed = (g.currentVal >= req);
                break;
            }
            case 10: { // Protect N houses
                int req = std::max(1, g.targetVal);
                int cnt = 0;
                for (const auto& p : mPlots) if (p.isOwned && p.isProtected) cnt++;
                g.currentVal = std::max(cnt, mTotalProtects);
                g.completed = (g.currentVal >= req);
                break;
            }
            case 11: { // Own N upgraded/unbroken buildings of paramBldg
                int req = std::max(1, g.targetVal);
                int cnt = 0;
                for (const auto& p : mPlots) {
                    if (p.isOwned && p.buildingType == g.paramBldg && !p.isBroken && !p.isCursed) cnt++;
                }
                g.currentVal = cnt;
                g.completed = (cnt >= req);
                break;
            }
            case 12: { // Hire / have N workers
                int req = std::max(1, g.targetVal);
                g.currentVal = mTotalWorkers;
                g.completed = (mTotalWorkers >= req);
                break;
            }
            case 13:
            case 14: { // Build specific building / special building
                bool built = false;
                for (const auto& p : mPlots) {
                    if (p.isOwned && p.buildingType == g.paramBldg && p.jobType != PlotJobType::BUILD) {
                        built = true;
                        break;
                    }
                }
                g.currentVal = built ? 1 : 0;
                g.completed = built;
                break;
            }
            case 16:
            case 17:
            case 18: { // Uncurse N times
                int req = (g.targetCount > 0) ? g.targetCount : std::max(1, g.targetVal);
                g.currentVal = mTotalUncurses;
                g.completed = (mTotalUncurses >= req);
                break;
            }
            case 15:
            case 19:
            case 20:
            case 21:
            case 22:
            case 23: { // Cast spells / total built / dragon scare
                int req = std::max(1, g.targetVal);
                g.currentVal = std::max(mTotalSpellsCast, mTotalBuiltCount);
                g.completed = (g.currentVal >= req);
                break;
            }
            default:
                g.completed = true;
                break;
        }
        if (!wasDone && g.completed && !g.hidden) {
            PlaySfx("SOUND_GAME_GOAL_EXECUTION");
        }
        if (!g.completed) allDone = false;
    }

    if (allDone && mOutcome == LevelOutcome::PLAYING) {
        mOutcome = (mElapsedTime <= (float)mConfig.expertTimeSec) ? LevelOutcome::WON_GOLD : LevelOutcome::WON_SILVER;
        mOutcomeTimer = 0.0f;
        mNextFireworkStage = 0;
        SpawnFireworkBurst(512.0f, 220.0f);
        PlaySfx("SOUND_UI_LEVEL_COMPLETED");
        int status = (mOutcome == LevelOutcome::WON_GOLD) ? 2 : 1;
        auto& prof = ProfileMgr::Inst();
        if (mConfig.levelIdx >= 0 && mConfig.levelIdx < ProfileMgr::TOTAL_LEVELS) {
            prof.mLevelStatus[mConfig.levelIdx] = std::max(prof.mLevelStatus[mConfig.levelIdx], status);
            prof.mJustCompletedLevel = mConfig.levelIdx;
            prof.Save();
        }
    }
}

void GameLogic::SelectPlot(int plotIdx) {
    mSelectedPlot = plotIdx;
    if (plotIdx < 0 || plotIdx >= (int)mPlots.size()) {
        mActiveTab = BottomTab::GOALS;
        return;
    }
    PlaySfx("SOUND_GAME_CLICK_SLOT");
    const auto& p = mPlots[plotIdx];
    if (!p.isOwned || p.buildingType > 0) {
        mActiveTab = BottomTab::PLOT_BUILDING;
    } else {
        mActiveTab = BottomTab::PLOT_ROOT;
    }
    if (p.isOwned && p.buildingType == 0) TriggerTutorialEvent(TEVT_SELECT_EMPTY);
    if (p.isOwned && p.buildingType > 0 && p.isBroken) TriggerTutorialEvent(TEVT_SELECT_BROKEN);
}

void GameLogic::SetTab(BottomTab tab) {
    mActiveTab = tab;
    if (tab == BottomTab::GOALS || tab == BottomTab::SPELLS || tab == BottomTab::MATERIALS || tab == BottomTab::BLUEPRINTS) {
        mSelectedPlot = -1;
    }
    if (tab == BottomTab::SPELLS) TriggerTutorialEvent(TEVT_TAB_SPELLS);
    if (tab == BottomTab::MATERIALS) TriggerTutorialEvent(TEVT_TAB_MATERIALS);
    if (tab == BottomTab::PLOT_HOUSES) TriggerTutorialEvent(TEVT_TAB_HOUSES);
}

bool GameLogic::HireWorkers(int count) {
    if (count < 1 || count > 3 || mPendingWorkers > 0) {
        PlaySfx("SOUND_UI_CLICK_BUTTON_BLOCKED");
        return false;
    }
    int cost = GetEffectiveWorkerCost(count);
    if (mMoney < cost) {
        PlaySfx("SOUND_UI_CLICK_BUTTON_BLOCKED");
        return false;
    }
    mMoney -= cost;
    mPendingWorkers = count;
    mPendingWorkerCost = cost;
    mWorkerHireTimer = 0.0f;
    mWorkerHireDuration = 1.6f;
    PlaySfx("SOUND_GAME_ORDER_WORKERS");
    TriggerTutorialEvent(TEVT_HIRE_WORKER);
    return true;
}

bool GameLogic::BuyMaterials(int packIdx) {
    if (packIdx < 0 || packIdx >= (int)mEcon.materialPackCost.size() || mPendingWood > 0) {
        PlaySfx("SOUND_UI_CLICK_BUTTON_BLOCKED");
        return false;
    }
    int cost = GetEffectiveMaterialCost(packIdx);
    int qty = mEcon.materialPackQty[packIdx];
    if (mMoney < cost) {
        PlaySfx("SOUND_UI_CLICK_BUTTON_BLOCKED");
        return false;
    }
    mMoney -= cost;
    mPendingWood = qty;
    mPendingWoodCost = cost;
    mWoodDeliveryTimer = 0.0f;
    mWoodDeliveryDuration = 1.6f;
    PlaySfx("SOUND_GAME_ORDER_MATERIALS");
    TriggerTutorialEvent(TEVT_BUY_WOOD);
    return true;
}

bool GameLogic::BuyBlueprint(int bldgType) {
    if (bldgType < 1 || bldgType > 18 || mUnlockedBlueprints[bldgType] || mPendingBlueprint > 0) {
        PlaySfx("SOUND_UI_CLICK_BUTTON_BLOCKED");
        return false;
    }
    int cost = (bldgType - 1 < (int)mEcon.blueprintCost.size()) ? mEcon.blueprintCost[bldgType - 1] : 13000;
    if (mMoney < cost) {
        PlaySfx("SOUND_UI_CLICK_BUTTON_BLOCKED");
        return false;
    }
    mMoney -= cost;
    mPendingBlueprint = bldgType;
    mPendingBlueprintCost = cost;
    mBlueprintTimer = 0.0f;
    mBlueprintDuration = 1.6f;
    PlaySfx("SOUND_GAME_ORDER_BLUEPRINT");
    return true;
}

void GameLogic::CancelActiveOrder(BottomTab tab) {
    if (tab == BottomTab::SPELLS && mPendingWorkers > 0) {
        mMoney += mPendingWorkerCost;
        mPendingWorkers = 0;
        mPendingWorkerCost = 0;
        mWorkerHireTimer = 0.0f;
        PlaySfx("SOUND_UI_CLICK");
    } else if (tab == BottomTab::MATERIALS && mPendingWood > 0) {
        mMoney += mPendingWoodCost;
        mPendingWood = 0;
        mPendingWoodCost = 0;
        mWoodDeliveryTimer = 0.0f;
        PlaySfx("SOUND_UI_CLICK");
    } else if (tab == BottomTab::BLUEPRINTS && mPendingBlueprint > 0) {
        mMoney += mPendingBlueprintCost;
        mPendingBlueprint = 0;
        mPendingBlueprintCost = 0;
        mBlueprintTimer = 0.0f;
        PlaySfx("SOUND_UI_CLICK");
    }
}

bool GameLogic::BuyPlot(int plotIdx) {
    if (plotIdx < 0 || plotIdx >= (int)mPlots.size()) return false;
    auto& p = mPlots[plotIdx];
    if (p.isOwned) return false;
    int price = mEcon.GetBuyPrice(p.buildingType, p.upgradeLevel);
    int uncurseBonus = (p.isCursed && p.buildingType > 0) ? GetEffectiveUncurseCost(p.buildingType) : 0;
    int netCost = std::max(0, price - uncurseBonus);
    if (mMoney < netCost) {
        PlaySfx("SOUND_UI_CLICK_BUTTON_BLOCKED");
        return false;
    }
    mMoney -= netCost;
    p.isOwned = true;
    p.isForSale = false;
    p.hasOffer = false;
    p.graceTimer = 15.0f;
    PlaySfx("SOUND_GAME_HOUSE_BOUGHT");
    EvaluateGoals();
    return true;
}

bool GameLogic::ToggleForSale(int plotIdx) {
    if (plotIdx < 0 || plotIdx >= (int)mPlots.size()) return false;
    auto& p = mPlots[plotIdx];
    if (!p.isOwned || p.jobType != PlotJobType::NONE || p.isBroken) {
        PlaySfx("SOUND_UI_CLICK_BUTTON_BLOCKED");
        return false;
    }
    if (!p.isForSale) {
        p.isForSale = true;
        p.hasOffer = false;
        p.saleTimer = 0.0f;
        p.saleDuration = 5.0f + (float)(std::rand() % 4);
        PlaySfx("SOUND_GAME_HOUSE_FOR_SALE_PLAYER");
    } else {
        p.isForSale = false;
        p.hasOffer = false;
        p.saleTimer = 0.0f;
        PlaySfx("SOUND_GAME_HOUSE_NOT_FOR_SALE");
    }
    EvaluateGoals();
    return true;
}

bool GameLogic::AcceptOffer(int plotIdx) {
    if (plotIdx < 0 || plotIdx >= (int)mPlots.size()) return false;
    auto& p = mPlots[plotIdx];
    if (!p.isOwned || !p.isForSale || !p.hasOffer) {
        PlaySfx("SOUND_UI_CLICK_BUTTON_BLOCKED");
        return false;
    }
    int price = p.offerPrice;
    mMoney += price;
    p.isOwned = false;
    p.isForSale = true;
    p.hasOffer = false;
    p.offerPrice = 0;
    FloatingRentEffect fx;
    fx.pos = {p.pos.x + 128.0f, p.pos.y + 88.0f};
    fx.amount = price;
    mRentEffects.push_back(fx);
    mSelectedPlot = -1;
    mActiveTab = BottomTab::GOALS;
    PlaySfx("SOUND_GAME_HOUSE_SOLD");
    EvaluateGoals();
    return true;
}

bool GameLogic::DeclineOffer(int plotIdx) {
    if (plotIdx < 0 || plotIdx >= (int)mPlots.size()) return false;
    auto& p = mPlots[plotIdx];
    if (!p.isOwned || !p.hasOffer) return false;
    p.hasOffer = false;
    p.saleTimer = 0.0f;
    p.saleDuration = 5.0f + (float)(std::rand() % 4);
    PlaySfx("SOUND_UI_CLICK");
    return true;
}

void GameLogic::DispatchWorkersToPlot(PlotState& p, int count) {
    for (int i = 0; i < count; ++i) {
        SpawnWorkerAgent(mRoad.PickRandomSpawnNode(), p.index);
    }
    mFreeWorkers = std::max(0, mFreeWorkers - count);
}

bool GameLogic::StartBuild(int plotIdx, int bldgType) {
    if (plotIdx < 0 || plotIdx >= (int)mPlots.size()) return false;
    auto& p = mPlots[plotIdx];
    if (!p.isOwned || p.buildingType != 0 || p.jobType != PlotJobType::NONE) return false;
    if (bldgType < 1 || bldgType > 18 || !mUnlockedBlueprints[bldgType]) return false;

    int woodNeed = mEcon.GetBuildWood(bldgType);
    int reqWorkers = (bldgType - 1 < (int)mEcon.workersReqBuild.size()) ? mEcon.workersReqBuild[bldgType - 1] : 1;
    if (mWood < woodNeed || mFreeWorkers < reqWorkers) {
        PlaySfx("SOUND_UI_CLICK_BUTTON_BLOCKED");
        return false;
    }

    mWood -= woodNeed;
    p.jobType = PlotJobType::BUILD;
    p.targetBuildingType = bldgType;
    p.jobProgress = 0.0f;
    p.jobDuration = 4.5f;
    p.workersRequired = reqWorkers;
    p.arrivedWorkers = 0;
    p.jobStarted = true;
    {
        Sexy::Point dOff = mEcon.GetDoorOffset(bldgType);
        p.doorPos = {p.pos.x + (float)dOff.x, p.pos.y + (float)dOff.y};
    }
    DispatchWorkersToPlot(p, reqWorkers);
    PlaySfx("SOUND_GAME_HOUSE_BUILDING");
    TriggerTutorialEvent(TEVT_START_BUILD);
    return true;
}

bool GameLogic::StartRepair(int plotIdx) {
    if (plotIdx < 0 || plotIdx >= (int)mPlots.size()) return false;
    auto& p = mPlots[plotIdx];
    if (!p.isOwned || p.buildingType == 0 || !p.isBroken || p.jobType != PlotJobType::NONE) return false;
    int woodNeed = mEcon.GetRepairWood(p.buildingType);
    int reqWorkers = (p.buildingType - 1 < (int)mEcon.workersReqRepair.size()) ? mEcon.workersReqRepair[p.buildingType - 1] : 1;
    if (mWood < woodNeed || mFreeWorkers < reqWorkers) {
        PlaySfx("SOUND_UI_CLICK_BUTTON_BLOCKED");
        return false;
    }

    mWood -= woodNeed;
    p.jobType = PlotJobType::REPAIR;
    p.jobProgress = 0.0f;
    p.jobDuration = 3.5f;
    p.workersRequired = reqWorkers;
    p.arrivedWorkers = 0;
    p.jobStarted = true;
    DispatchWorkersToPlot(p, reqWorkers);
    PlaySfx("SOUND_GAME_HOUSE_REPAIRING");
    TriggerTutorialEvent(TEVT_START_REPAIR);
    return true;
}

bool GameLogic::StartUpgrade(int plotIdx) {
    if (plotIdx < 0 || plotIdx >= (int)mPlots.size()) return false;
    auto& p = mPlots[plotIdx];
    if (!p.isOwned || p.buildingType < 1 || p.buildingType > 6 || p.isBroken || p.isCursed ||
        p.upgradeLevel >= GetMaxUpgradeLevel(p) || p.jobType != PlotJobType::NONE) {
        PlaySfx("SOUND_UI_CLICK_BUTTON_BLOCKED");
        return false;
    }
    int woodNeed = mEcon.GetUpgradeWood(p.buildingType, p.upgradeLevel);
    int reqWorkers = mEcon.GetUpgradeWorkers(p.buildingType, p.upgradeLevel);
    if (mWood < woodNeed || mFreeWorkers < reqWorkers) {
        PlaySfx("SOUND_UI_CLICK_BUTTON_BLOCKED");
        return false;
    }

    mWood -= woodNeed;
    p.isForSale = false;
    p.hasOffer = false;
    p.jobType = PlotJobType::UPGRADE;
    p.jobProgress = 0.0f;
    p.jobDuration = 4.0f;
    p.workersRequired = reqWorkers;
    p.arrivedWorkers = 0;
    p.jobStarted = true;
    DispatchWorkersToPlot(p, reqWorkers);
    PlaySfx("SOUND_GAME_HOUSE_UPGRADE");
    TriggerTutorialEvent(TEVT_START_UPGRADE);
    return true;
}

bool GameLogic::StartDemolish(int plotIdx) {
    if (plotIdx < 0 || plotIdx >= (int)mPlots.size()) return false;
    auto& p = mPlots[plotIdx];
    if (!p.isOwned || p.buildingType == 0 || p.jobType != PlotJobType::NONE) return false;
    int reqWorkers = (p.buildingType - 1 < (int)mEcon.workersReqDemolish.size()) ? mEcon.workersReqDemolish[p.buildingType - 1] : 1;
    if (mFreeWorkers < reqWorkers) {
        PlaySfx("SOUND_UI_CLICK_BUTTON_BLOCKED");
        return false;
    }

    p.isForSale = false;
    p.hasOffer = false;
    p.jobType = PlotJobType::DEMOLISH;
    p.jobProgress = 0.0f;
    p.jobDuration = 3.0f;
    p.workersRequired = reqWorkers;
    p.arrivedWorkers = 0;
    p.jobStarted = true;
    DispatchWorkersToPlot(p, reqWorkers);
    PlaySfx("SOUND_GAME_HOUSE_DESTRUCTION");
    return true;
}

bool GameLogic::StartReinforce(int plotIdx) {
    if (plotIdx < 0 || plotIdx >= (int)mPlots.size()) return false;
    auto& p = mPlots[plotIdx];
    if (!p.isOwned || p.buildingType < 1 || p.buildingType > 6 || p.isReinforced || p.jobType != PlotJobType::NONE) {
        PlaySfx("SOUND_UI_CLICK_BUTTON_BLOCKED");
        return false;
    }
    int woodNeed = mEcon.GetReinforceWood(p.buildingType);
    int reqW = (p.buildingType - 1 < (int)mEcon.workersReqReinforce.size()) ? mEcon.workersReqReinforce[p.buildingType - 1] : 1;
    if (mWood < woodNeed || mFreeWorkers < reqW) {
        PlaySfx("SOUND_UI_CLICK_BUTTON_BLOCKED");
        return false;
    }
    mWood -= woodNeed;
    p.jobType = PlotJobType::REINFORCE;
    p.jobProgress = 0.0f;
    p.jobDuration = 3.2f;
    p.workersRequired = reqW;
    p.arrivedWorkers = 0;
    p.jobStarted = true;
    DispatchWorkersToPlot(p, reqW);
    PlaySfx("SOUND_GAME_HOUSE_INSPECT");
    return true;
}

bool GameLogic::StartPermit(int plotIdx) {
    if (plotIdx < 0 || plotIdx >= (int)mPlots.size()) return false;
    auto& p = mPlots[plotIdx];
    if (!p.isOwned || p.buildingType < 1 || p.buildingType > 6 || !HasSpecialBuilding(10) ||
        p.upgradeLevel != 3 || p.hasPermit || p.jobType != PlotJobType::NONE) {
        PlaySfx("SOUND_UI_CLICK_BUTTON_BLOCKED");
        return false;
    }
    int cost = mEcon.GetPermitCost(p.buildingType);
    if (mMoney < cost) {
        PlaySfx("SOUND_UI_CLICK_BUTTON_BLOCKED");
        return false;
    }
    mMoney -= cost;
    p.hasPermit = true;
    PlaySfx("SOUND_GAME_HOUSE_PERMIT");
    return true;
}

bool GameLogic::StartProtect(int plotIdx) {
    if (plotIdx < 0 || plotIdx >= (int)mPlots.size()) return false;
    auto& p = mPlots[plotIdx];
    if (!p.isOwned || p.buildingType <= 0 || p.isProtected || p.jobType != PlotJobType::NONE) {
        PlaySfx("SOUND_UI_CLICK_BUTTON_BLOCKED");
        return false;
    }
    int cost = mEcon.GetProtectCost(p.buildingType);
    if (mMoney < cost || mFreeWorkers < 1) {
        PlaySfx("SOUND_UI_CLICK_BUTTON_BLOCKED");
        return false;
    }
    mMoney -= cost;
    p.jobType = PlotJobType::PROTECT;
    p.jobProgress = 0.0f;
    p.jobDuration = 3.0f;
    p.workersRequired = 1;
    p.arrivedWorkers = 0;
    p.jobStarted = true;
    DispatchWorkersToPlot(p, 1);
    PlaySfx("SOUND_GAME_HOUSE_PROTECT");
    return true;
}

bool GameLogic::StartUncurse(int plotIdx) {
    if (plotIdx < 0 || plotIdx >= (int)mPlots.size()) return false;
    auto& p = mPlots[plotIdx];
    if (!p.isOwned || p.buildingType <= 0 || !p.isCursed || p.jobType != PlotJobType::NONE) {
        PlaySfx("SOUND_UI_CLICK_BUTTON_BLOCKED");
        return false;
    }
    int cost = GetEffectiveUncurseCost(p.buildingType);
    if (mMoney < cost || mFreeWorkers < 1) {
        PlaySfx("SOUND_UI_CLICK_BUTTON_BLOCKED");
        return false;
    }
    mMoney -= cost;
    p.jobType = PlotJobType::UNCURSE;
    p.jobProgress = 0.0f;
    p.jobDuration = 3.5f;
    p.workersRequired = 1;
    p.arrivedWorkers = 0;
    p.jobStarted = true;
    DispatchWorkersToPlot(p, 1);
    PlaySfx("SOUND_GAME_HOUSE_UNCURSING");
    return true;
}

bool GameLogic::CastSpell(int spellIdx) {
    if (spellIdx < 0 || spellIdx > 2 || !IsSpellUnlocked(spellIdx)) {
        PlaySfx("SOUND_UI_CLICK_BUTTON_BLOCKED");
        return false;
    }
    int cost = (3 + spellIdx < (int)mEcon.workerSpellCost.size()) ? mEcon.workerSpellCost[3 + spellIdx] : 40000;
    if (mMoney < cost) {
        PlaySfx("SOUND_UI_CLICK_BUTTON_BLOCKED");
        return false;
    }
    mMoney -= cost;
    mTotalSpellsCast++;
    if (spellIdx == 0) {
        mSpeedSpellTimer = 25.0f;
    } else if (spellIdx == 1) {
        mEuphoriaSpellTimer = 25.0f;
    } else if (spellIdx == 2) {
        mCharmSpellTimer = 35.0f;
        for (auto& p : mPlots) {
            if (p.isOwned && p.isCursed) {
                p.isCursed = false;
                p.curseKind = 0;
                mTotalUncurses++;
            }
        }
    }
    PlaySfx("SOUND_GAME_ORDER_SPELL");
    return true;
}

void GameLogic::TriggerCurseOnPlot(int plotIdx) {
    if (plotIdx < 0 || plotIdx >= (int)mPlots.size()) return;
    auto& p = mPlots[plotIdx];
    if (p.buildingType <= 0) return;
    int ep = std::max(1, LevelConfig::GetEpisodeForLevel(mConfig.levelIdx));
    p.isCursed = true;
    p.curseKind = std::clamp(ep, 1, 6);
    p.curseAnim = 0.0f;
    char snd[48];
    std::snprintf(snd, sizeof(snd), "SOUND_GAME_HOUSE_CURSED_EP%d", std::clamp(ep + 1, 2, 7));
    PlaySfx(snd);
    if (MeowburgTheme::Inst().mEnabled) {
        MeowburgTheme::Inst().AddShake(0.60f, 4.0f); // medium tier: house cursed (0.30 s, 4 px peak)
    }
}

void GameLogic::RunCurseEventOnce() {
    std::vector<int> candidates;
    for (const auto& p : mPlots) {
        if (p.isOwned && p.buildingType > 0 && p.buildingType <= 6 &&
            !p.isCursed && !p.isProtected && p.jobType == PlotJobType::NONE) {
            candidates.push_back(p.index);
        }
    }
    // Never curse the town's last income source. With every house cursed the rent drops to zero
    // while uncursing costs cash, which soft-locked both the player and the AI (level 27: three
    // cursed houses, 300 cash left, frozen for 600s).
    int incomeHouses = 0;
    for (const auto& p : mPlots) {
        if (p.isOwned && p.buildingType > 0 && !p.isCursed && !p.isBroken) ++incomeHouses;
    }
    // Experiment note: letting the curse event ignore this guard on levels whose goal is an uncurse
    // count (type 16/17/18) left level 32 at 0/5 all game (its AI never reaches its uncurse step -
    // the town has 70 workers and 93k wood sitting idle while only 3 houses exist), so the guard
    // is back to unconditional and the level is recorded as an AI-unreachable case.
    if (!candidates.empty() && incomeHouses > 1) {
        TriggerCurseOnPlot(candidates[std::rand() % candidates.size()]);
    }
}

std::u16string GameLogic::FormatGoalText(const GoalRuntime& g) const {
    const MetaDB& db = MetaDB::Inst();
    if (g.type == 0) {
        std::u16string bName = (g.paramBldg >= 0 && g.paramBldg < (int)mEcon.buildingNames.size())
                                   ? mEcon.buildingNames[g.paramBldg]
                                   : u"木屋";
        std::u16string tmpl = db.GetStr(0x11); // 拥有%d个%s
        std::u16string res = ReplaceFirst(tmpl, u"%d", IntToU16(g.targetVal));
        res = ReplaceFirst(res, u"%s", bName);
        if (!g.completed) {
            int rem = std::max(0, g.targetVal - g.currentVal);
            std::u16string remStr = ReplaceFirst(db.GetStr(0xd), u"%d", IntToU16(rem)); // (还有%d个)
            res += remStr;
        }
        return res;
    }
    if (g.type == 1) {
        std::u16string tmpl = db.GetStr(0x20); // 收取$%s租金
        std::u16string res = ReplaceFirst(tmpl, u"%s", FormatMoney(g.targetVal));
        if (!g.completed && mTotalRentCollected > 0) {
            res += u" ($" + FormatMoney(mTotalRentCollected) + u")";
        }
        return res;
    }
    if (g.type == 2) {
        std::u16string bName = (g.paramBldg >= 0 && g.paramBldg < (int)mEcon.buildingNames.size())
                                   ? mEcon.buildingNames[g.paramBldg] : u"木屋";
        int reqStars = std::max(1, g.targetVal);
        int reqCnt = std::max(1, g.targetCount);
        std::u16string tmpl = db.GetStr(0x26); // 建造%d级的%d个%s
        std::u16string res = ReplaceFirst(tmpl, u"%d", IntToU16(reqStars));
        res = ReplaceFirst(res, u"%d", IntToU16(reqCnt));
        return ReplaceFirst(res, u"%s", bName);
    }
    if (g.type == 4) {
        std::u16string tmpl = db.GetStr(0x1c); // 赚取$%s金币
        return ReplaceFirst(tmpl, u"%s", FormatMoney(g.targetVal));
    }
    if (g.type == 5) {
        int req = (g.targetCount > 0) ? g.targetCount : std::max(1, g.targetVal);
        std::u16string tmpl = db.GetStr(0x21); // 修理同间住宅%d次
        return ReplaceFirst(tmpl, u"%d", IntToU16(req));
    }
    if (g.type == 6 || g.type == 9) {
        return u"占领并建设全部地块";
    }
    if (g.type == 8) {
        return ReplaceFirst(db.GetStr(0x15), u"%d", IntToU16(std::max(1, g.targetVal)));
    }
    if (g.type == 10) {
        return ReplaceFirst(db.GetStr(0x1f), u"%d", IntToU16(std::max(1, g.targetVal)));
    }
    if (g.type == 11) {
        std::u16string bName = (g.paramBldg >= 0 && g.paramBldg < (int)mEcon.buildingNames.size())
                                   ? mEcon.buildingNames[g.paramBldg] : u"住宅";
        return u"拥有" + IntToU16(std::max(1, g.targetVal)) + u"个完好" + bName;
    }
    if (g.type == 12) {
        return ReplaceFirst(db.GetStr(0x27), u"%d", IntToU16(std::max(1, g.targetVal)));
    }
    if (g.type == 13 || g.type == 14) {
        std::u16string bName = (g.paramBldg >= 0 && g.paramBldg < (int)mEcon.buildingNames.size())
                                   ? mEcon.buildingNames[g.paramBldg] : u"建筑";
        return ReplaceFirst(db.GetStr(0x22), u"%s", bName);
    }
    if (g.type == 16 || g.type == 17 || g.type == 18) {
        int req = (g.targetCount > 0) ? g.targetCount : std::max(1, g.targetVal);
        return ReplaceFirst(db.GetStr(0x25), u"%d", IntToU16(req));
    }
    if (g.type == 15 || (g.type >= 19 && g.type <= 23)) {
        return u"施放法术或建造 (" + IntToU16(g.currentVal) + u"/" + IntToU16(std::max(1, g.targetVal)) + u")";
    }
    return u"";
}

void GameLogic::SkipTutorial() {
    mTutorial.active = false;
}

void GameLogic::AdvanceTutorialClick() {
    if (!mTutorial.active || !mTutorial.waitingClick) return;
    int s = mTutorial.step;
    if (s == 0) mTutorial.step = 1;
    else if (s == 1) mTutorial.step = 2;
    else if (s == 2) mTutorial.step = 3;
    else if (s == 5) mTutorial.step = 10;
    else if (s == 20) {
        if (mPlots.size() > 1) {
            mPlots[1].isBroken = true;
            PlaySfx("SOUND_GAME_HOUSE_NEED_REPAIRING");
        }
        mTutorial.step = 21;
    }
    else if (s == 26) mTutorial.step = 27;
    else if (s == 27) mTutorial.step = 28;
    else if (s == 28) mTutorial.step = 29;
    else if (s == 29) {
        mTutorial.active = false;
        return;
    }
    UpdateTutorialText();
}

void GameLogic::TriggerTutorialEvent(int evt) {
    if (!mTutorial.active) return;
    int s = mTutorial.step;
    if (s == 3 && evt == TEVT_SELECT_EMPTY) mTutorial.step = 4;
    else if (s == 4 && evt == TEVT_TAB_HOUSES) mTutorial.step = 5;
    else if (s == 10 && evt == TEVT_TAB_SPELLS) mTutorial.step = 11;
    else if (s == 11 && evt == TEVT_HIRE_WORKER) mTutorial.step = 12;
    else if (s == 13 && evt == TEVT_TAB_MATERIALS) mTutorial.step = 14;
    else if (s == 14 && evt == TEVT_BUY_WOOD) mTutorial.step = 15;
    else if (s == 16 && evt == TEVT_SELECT_EMPTY) mTutorial.step = 17;
    else if (s == 17 && evt == TEVT_TAB_HOUSES) mTutorial.step = 18;
    else if (s == 18 && evt == TEVT_START_BUILD) mTutorial.step = 19;
    else if (s == 19 && evt == TEVT_FINISH_BUILD) mTutorial.step = 20;
    else if (s == 21 && evt == TEVT_SELECT_BROKEN) mTutorial.step = 22;
    else if (s == 22 && evt == TEVT_START_REPAIR) mTutorial.step = 23;
    else if (s == 23 && evt == TEVT_FINISH_REPAIR) mTutorial.step = 24;
    else if (s == 24 && evt == TEVT_START_UPGRADE) mTutorial.step = 25;
    else if (s == 25 && evt == TEVT_FINISH_UPGRADE) mTutorial.step = 26;
    UpdateTutorialText();
}

void GameLogic::UpdateTutorialText() {
    if (!mTutorial.active) return;
    const MetaDB& db = MetaDB::Inst();
    const std::u16string* arr = db.GetStrArray(0x2db);
    int len = db.GetArrayLen(0x2db);
    if (arr && mTutorial.step >= 0 && mTutorial.step < len) {
        std::u16string msg = arr[mTutorial.step];
        if (mTutorial.step == 0) {
            msg = ReplaceFirst(msg, u"%s", ProfileMgr::Inst().mPlayerName);
        }
        mTutorial.text = msg;
    }
    if (MeowburgTheme::Inst().mEnabled) {
        mTutorial.text = MeowburgTheme::Inst().LocalizeTutorialText(mTutorial.step, mTutorial.text);
    }
    int s = mTutorial.step;
    mTutorial.waitingClick = (s == 0 || s == 1 || s == 2 || s == 5 ||
                              s == 20 || s == 26 || s == 27 || s == 28 || s == 29);
}

} // namespace Game

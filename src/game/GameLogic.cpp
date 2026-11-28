#include "game/GameLogic.h"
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
    mEcon.LoadFromMetaDB();
    mConfig = LevelConfig::Load(levelIdx);
    mRoad.Build(mConfig.roadNodes);

    mMoney = mConfig.startMoney;
    mWood = mConfig.startWood;
    mTotalWorkers = mConfig.startWorkers;
    mFreeWorkers = mConfig.startWorkers;
    mTotalRentCollected = 0;
    mTotalRepairs = 0;
    mTotalUpgrades = 0;

    mElapsedTime = 0.0f;
    mRentProgress = 0.0f;
    mRentCycleSec = 10.0f;
    mPendingWorkers = 0;
    mWorkerHireTimer = 0.0f;
    mPendingWood = 0;
    mWoodDeliveryTimer = 0.0f;

    mSelectedPlot = -1;
    mHoveredPlot = -1;
    mActiveTab = BottomTab::GOALS;
    mPaused = false;
    mOutcome = LevelOutcome::PLAYING;
    mStatusHint.clear();
    mRentEffects.clear();
    mDustPuffs.clear();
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
        mPlots.push_back(ps);
    }

    // Spawn initial workers if startWorkers > 0
    for (int i = 0; i < mTotalWorkers; ++i) {
        int node = mRoad.PickRandomSpawnNode();
        CharacterAgent w;
        w.id = mNextAgentId++;
        w.kind = AgentKind::WORKER;
        w.variant = 1;
        w.state = WorkerState::IDLE_ON_ROAD;
        w.pos = mRoad.mNodes.empty() ? Vec2f{527.0f, 280.0f} : mRoad.mNodes[node];
        w.speed = 110.0f;
        mAgents.push_back(w);
    }

    // Init goals
    mGoals.clear();
    for (const auto& gi : mConfig.goals) {
        GoalRuntime gr;
        gr.type = gi.type;
        gr.paramBldg = gi.paramBldg;
        gr.targetVal = gi.targetVal;
        gr.targetCount = gi.targetCount;
        gr.hidden = (gi.type == 3); // Blueprint hidden goal in HUD per FUN_00451950
        mGoals.push_back(gr);
    }
    mRentIncomePerCycle = GetTotalRentPerCycle();
    EvaluateGoals();

    // Init Level 1 tutorial
    mTutorial = TutorialState{};
    if (mConfig.levelIdx == 0 && !skipTutorial) {
        mTutorial.active = true;
        mTutorial.step = 0;
        UpdateTutorialText();
    }

    SpawnInitialVillagers();
}

void GameLogic::SpawnInitialVillagers() {
    if (mRoad.IsEmpty()) return;
    const float fracs[3] = {0.15f, 0.45f, 0.75f};
    int nSpawn = std::max(1, (int)mRoad.mEdgeSpawnNodes.size());
    for (int i = 0; i < 3; ++i) {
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
        w.path = mRoad.FindRoadPath(w.pos, mPlots[targetPlot].doorPos);
    } else {
        w.state = WorkerState::WALKING_IN;
        int midNode = mRoad.mNodes.size() > 1 ? 1 : 0;
        w.path = mRoad.FindRoadPath(w.pos, mRoad.mNodes[midNode]);
    }
    w.pathIdx = 0;
    mAgents.push_back(w);
}

void GameLogic::Update(float dt) {
    if (mPaused || mOutcome != LevelOutcome::PLAYING) {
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
    UpdateAgents(dt);
    UpdateVillagerSpawner(dt);
    UpdateRentCycle(dt);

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
            mWorkerHireTimer = 0.0f;
            mTotalWorkers += cnt;
            mFreeWorkers += cnt;
            for (int i = 0; i < cnt; ++i) {
                int sNode = mRoad.PickRandomSpawnNode();
                SpawnWorkerAgent(sNode, -1);
            }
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
            mWoodDeliveryTimer = 0.0f;
            PlaySfx("SOUND_GAME_ORDER_READY");
            if (mTutorial.active && mTutorial.step == 15) {
                mTutorial.step = 16;
                UpdateTutorialText();
            }
        }
    }
}

void GameLogic::UpdatePlots(float dt) {
    for (auto& p : mPlots) {
        if (p.isForSale) {
            p.onSaleAnim += dt * 2.5f;
        }
        float targetHover = (mHoveredPlot == p.index) ? 1.0f : 0.0f;
        p.hoverAlpha += (targetHover - p.hoverAlpha) * std::min(1.0f, dt * 12.0f);
        float targetSel = (mSelectedPlot == p.index) ? 1.0f : 0.0f;
        p.selectAlpha += (targetSel - p.selectAlpha) * std::min(1.0f, dt * 14.0f);

        if (p.jobType != PlotJobType::NONE && p.arrivedWorkers > 0) {
            p.hammerPhase += dt * 7.5f;
            p.dustTimer += dt;
            if (p.dustTimer >= 0.22f) {
                p.dustTimer = 0.0f;
                BoardDustPuff dp;
                dp.x = p.pos.x + 88.0f + (float)(std::rand() % 80);
                dp.y = p.doorPos.y - 10.0f - (float)(std::rand() % 28);
                dp.vx = (float)((std::rand() % 30) - 15);
                dp.vy = -18.0f - (float)(std::rand() % 16);
                dp.duration = 0.65f;
                dp.scale = 0.35f + 0.15f * (float)(std::rand() % 3);
                mDustPuffs.push_back(dp);
            }
            float speedMul = 1.0f + 0.35f * (float)std::max(0, p.arrivedWorkers - 1);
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
        p.isOwned = true;
        p.isForSale = false;
    } else if (doneJob == PlotJobType::UPGRADE) {
        p.upgradeLevel = std::min(3, p.upgradeLevel + 1);
        mTotalUpgrades++;
    } else if (doneJob == PlotJobType::REPAIR) {
        p.isBroken = false;
        p.repairCount++;
        mTotalRepairs++;
    } else if (doneJob == PlotJobType::DEMOLISH) {
        p.buildingType = 0;
        p.upgradeLevel = 0;
        p.isBroken = false;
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

    // Release assigned workers back onto the road
    for (auto& a : mAgents) {
        if (a.kind == AgentKind::WORKER && a.targetPlotIdx == p.index) {
            a.targetPlotIdx = -1;
            a.state = WorkerState::IDLE_ON_ROAD;
            int randNode = mRoad.mNodes.empty() ? 0 : (std::rand() % (int)mRoad.mNodes.size());
            a.path = mRoad.FindRoadPath(a.pos, mRoad.mNodes.empty() ? a.pos : mRoad.mNodes[randNode]);
            a.pathIdx = 0;
            mFreeWorkers++;
        }
    }
    mFreeWorkers = std::min(mFreeWorkers, mTotalWorkers);

    if (doneJob == PlotJobType::BUILD) {
        PlaySfx("SOUND_GAME_HOUSE_BUILDING_READY");
        TriggerTutorialEvent(TEVT_FINISH_BUILD);
    }
    if (doneJob == PlotJobType::REPAIR) {
        PlaySfx("SOUND_GAME_HOUSE_REPAIR_UNCURSE_READY");
        TriggerTutorialEvent(TEVT_FINISH_REPAIR);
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

        if (a.kind == AgentKind::WORKER && a.state == WorkerState::WORKING) {
            a.hammerTimer += dt;
            a.animFrame = std::fmod(a.hammerTimer * 10.0f, 12.0f);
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
            } else {
                float step = std::min(dist, a.speed * dt);
                a.pos.x += (dx / dist) * step;
                a.pos.y += (dy / dist) * step;
                if (std::fabs(dx) >= std::fabs(dy)) {
                    a.dir = (dx >= 0.0f) ? CharDir::RIGHT : CharDir::LEFT;
                } else {
                    a.dir = (dy >= 0.0f) ? CharDir::BOTTOM : CharDir::TOP;
                }
                int maxF = (a.kind == AgentKind::WORKER) ? 12 : 8;
                a.animFrame = std::fmod(a.animFrame + dt * (a.kind == AgentKind::WORKER ? 16.0f : 11.0f), (float)maxF);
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
                } else if (a.state == WorkerState::WALKING_IN || a.state == WorkerState::IDLE_ON_ROAD) {
                    a.state = WorkerState::IDLE_ON_ROAD;
                    a.idleTimer -= dt;
                    if (a.idleTimer <= 0.0f && !mRoad.mNodes.empty()) {
                        // Stroll gently between internal road nodes (staying visible on the street!)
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
    if (villagerCount < 4) {
        mVillagerSpawnTimer -= dt;
        if (mVillagerSpawnTimer <= 0.0f) {
            SpawnVillagerAgent();
            mVillagerSpawnTimer = 1.2f + (float)(std::rand() % 15) * 0.1f;
        }
    }
}

void GameLogic::UpdateRentCycle(float dt) {
    mRentProgress += dt / mRentCycleSec;
    if (mRentProgress >= 1.0f) {
        mRentProgress -= 1.0f;
        int collected = 0;
        for (const auto& p : mPlots) {
            if (p.isOwned && p.buildingType > 0 && !p.isBroken && p.jobType == PlotJobType::NONE) {
                int r = mEcon.GetRent(p.buildingType, p.upgradeLevel);
                if (r > 0) {
                    collected += r;
                    FloatingRentEffect fx;
                    fx.pos = {p.pos.x + 128.0f, p.pos.y + 88.0f};
                    fx.amount = r;
                    mRentEffects.push_back(fx);
                }
            }
        }
        if (collected > 0) {
            mMoney += collected;
            mTotalRentCollected += collected;
            PlaySfx("SOUND_GAME_GET_RENT");
        }
    }
}

int GameLogic::GetTotalRentPerCycle() const {
    int sum = 0;
    for (const auto& p : mPlots) {
        if (p.isOwned && p.buildingType > 0 && !p.isBroken && p.jobType == PlotJobType::NONE) {
            sum += mEcon.GetRent(p.buildingType, p.upgradeLevel);
        }
    }
    return sum;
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
            case 3: { // Blueprint (hidden)
                g.completed = (g.paramBldg >= 1 && g.paramBldg <= 18) ? mUnlockedBlueprints[g.paramBldg] : true;
                break;
            }
            case 4: { // Earn money >= targetVal
                g.currentVal = mMoney;
                g.completed = (mMoney >= g.targetVal);
                break;
            }
            case 5: { // Repair house targetCount times
                g.currentVal = mTotalRepairs;
                g.completed = (mTotalRepairs >= g.targetCount);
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
    int cost = (count - 1 < (int)mEcon.workerSpellCost.size()) ? mEcon.workerSpellCost[count - 1] : 65000 * count;
    if (mMoney < cost) {
        PlaySfx("SOUND_UI_CLICK_BUTTON_BLOCKED");
        return false;
    }
    mMoney -= cost;
    mPendingWorkers = count;
    mWorkerHireTimer = 0.0f;
    mWorkerHireDuration = 1.4f;
    PlaySfx("SOUND_GAME_ORDER_WORKERS");
    TriggerTutorialEvent(TEVT_HIRE_WORKER);
    return true;
}

bool GameLogic::BuyMaterials(int packIdx) {
    if (packIdx < 0 || packIdx >= (int)mEcon.materialPackCost.size() || mPendingWood > 0) {
        PlaySfx("SOUND_UI_CLICK_BUTTON_BLOCKED");
        return false;
    }
    int cost = mEcon.materialPackCost[packIdx];
    int qty = mEcon.materialPackQty[packIdx];
    if (mMoney < cost) {
        PlaySfx("SOUND_UI_CLICK_BUTTON_BLOCKED");
        return false;
    }
    mMoney -= cost;
    mPendingWood = qty;
    mWoodDeliveryTimer = 0.0f;
    mWoodDeliveryDuration = 1.4f;
    PlaySfx("SOUND_GAME_ORDER_MATERIALS");
    TriggerTutorialEvent(TEVT_BUY_WOOD);
    return true;
}

bool GameLogic::BuyBlueprint(int bldgType) {
    if (bldgType < 1 || bldgType > 18 || mUnlockedBlueprints[bldgType]) {
        PlaySfx("SOUND_UI_CLICK_BUTTON_BLOCKED");
        return false;
    }
    int cost = (bldgType - 1 < (int)mEcon.blueprintCost.size()) ? mEcon.blueprintCost[bldgType - 1] : 13000;
    if (mMoney < cost) {
        PlaySfx("SOUND_UI_CLICK_BUTTON_BLOCKED");
        return false;
    }
    mMoney -= cost;
    mUnlockedBlueprints[bldgType] = true;
    PlaySfx("SOUND_GAME_ORDER_BLUEPRINT");
    return true;
}

bool GameLogic::BuyPlot(int plotIdx) {
    if (plotIdx < 0 || plotIdx >= (int)mPlots.size()) return false;
    auto& p = mPlots[plotIdx];
    if (p.isOwned) return false;
    int price = mEcon.GetBuyPrice(p.buildingType, false);
    if (mMoney < price) {
        PlaySfx("SOUND_UI_CLICK_BUTTON_BLOCKED");
        return false;
    }
    mMoney -= price;
    p.isOwned = true;
    p.isForSale = false;
    PlaySfx("SOUND_GAME_HOUSE_BOUGHT");
    EvaluateGoals();
    return true;
}

bool GameLogic::SellPlot(int plotIdx) {
    if (plotIdx < 0 || plotIdx >= (int)mPlots.size()) return false;
    auto& p = mPlots[plotIdx];
    if (!p.isOwned || p.jobType != PlotJobType::NONE || p.isBroken) {
        PlaySfx("SOUND_UI_CLICK_BUTTON_BLOCKED");
        return false;
    }
    int price = mEcon.GetSellPrice(p.buildingType, p.upgradeLevel);
    mMoney += price;
    p.isOwned = false;
    p.isForSale = true;
    mSelectedPlot = -1;
    mActiveTab = BottomTab::GOALS;
    PlaySfx("SOUND_GAME_HOUSE_SOLD");
    EvaluateGoals();
    return true;
}

void GameLogic::DispatchWorkersToPlot(PlotState& p, int count) {
    int assigned = 0;
    // Prefer existing idle workers on the road!
    for (auto& a : mAgents) {
        if (assigned >= count) break;
        if (a.kind == AgentKind::WORKER && a.state == WorkerState::IDLE_ON_ROAD) {
            a.state = WorkerState::WALKING_TO_JOB;
            a.targetPlotIdx = p.index;
            a.path = mRoad.FindRoadPath(a.pos, p.doorPos);
            a.pathIdx = 0;
            assigned++;
        }
    }
    // Fallback if any worker wasn't spawned yet
    while (assigned < count) {
        SpawnWorkerAgent(mRoad.PickRandomSpawnNode(), p.index);
        assigned++;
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
    if (!p.isOwned || p.buildingType == 0 || p.isBroken || p.upgradeLevel >= 3 || p.jobType != PlotJobType::NONE) return false;
    int woodNeed = mEcon.GetUpgradeWood(p.buildingType, p.upgradeLevel);
    int reqWorkers = mEcon.GetUpgradeWorkers(p.buildingType, p.upgradeLevel);
    if (mWood < woodNeed || mFreeWorkers < reqWorkers) {
        PlaySfx("SOUND_UI_CLICK_BUTTON_BLOCKED");
        return false;
    }

    mWood -= woodNeed;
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
    if (g.type == 4) {
        std::u16string tmpl = db.GetStr(0x1c); // 赚取$%s金币
        return ReplaceFirst(tmpl, u"%s", FormatMoney(g.targetVal));
    }
    if (g.type == 5) {
        std::u16string tmpl = db.GetStr(0x21); // 修理同间住宅%d次
        return ReplaceFirst(tmpl, u"%d", IntToU16(g.targetCount));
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
    else if (s == 4) mTutorial.step = 5;
    else if (s == 5) mTutorial.step = 10;
    else if (s == 20) {
        // Make plot 1 broken so player repairs it (matching original tutorial!)
        if (mPlots.size() > 1) mPlots[1].isBroken = true;
        mTutorial.step = 21;
    }
    else if (s == 23) mTutorial.step = 24;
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
    int s = mTutorial.step;
    mTutorial.waitingClick = (s == 0 || s == 1 || s == 2 || s == 4 || s == 5 ||
                              s == 20 || s == 23 || s == 26 || s == 27 || s == 28 || s == 29);
}

} // namespace Game

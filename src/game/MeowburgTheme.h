#pragma once
#include "game/GameLogic.h"
#include "sexy/Graphics.h"
#include "sexy/ResourceManager.h"
#include "sexy/SoundManager.h"
#include <string>
#include <vector>

namespace Game {

struct CatBubble {
    float x = 0.0f;
    float y = 0.0f;
    float age = 0.0f;
    float duration = 3.2f;
    std::u16string text;
};

struct CatPawTrail {
    float x = 0.0f;
    float y = 0.0f;
    double rot = 0.0;
    float age = 0.0f;
};

struct JuiceParticle {
    float x = 0.0f;
    float y = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    float age = 0.0f;
    float maxAge = 0.7f;
    float size = 1.0f;
    int kind = 0; // 0=woodchip, 1=coin, 2=sparkle
};

enum class CatWeatherType {
    SUNNY = 0,
    PETAL_BREEZE = 1,
    DRIZZLE = 2,
    MAPLE_WIND = 3,
    SNOWFALL = 4,
    STARLIGHT = 5,
};

struct WeatherParticle {
    float x = 0.0f;
    float y = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    float size = 1.0f;
    float phase = 0.0f;
    float life = 0.0f;
    float maxLife = 6.0f;
    double rot = 0.0;
    float rotSpeed = 0.0f;
    int kind = 0;
};

struct WeatherRipple {
    float x = 0.0f;
    float y = 0.0f;
    float age = 0.0f;
    float maxAge = 0.65f;
};

struct WeatherCloud {
    float x = 0.0f;
    float y = 0.0f;
    float speed = 9.0f;
    float scale = 1.0f;
    int alpha = 210;
};

// [Mission 2] Living-world villager AI: an explicit state machine layered on the existing
// road-graph wander. It only ever writes villager agent fields (speed / idleTimer / path / dir),
// never money, rent, plots, goals or event timers, so the economy is untouched by construction.
enum class CatLifeState {
    WALK = 0,    // 沿路网走向目标节点
    IDLE = 1,    // 在花丛/路灯旁驻足 2-5s（带张望小动作）
    MEET = 2,    // 两猫相遇 <40px：双方停顿 1.2s + 1 个小气泡（爱心/音符）
    SHELTER = 3, // 雨/雪：速度 x1.35、Idle 概率减半、优先走向有遮挡的路段
    GATHER = 4,  // 夜间/星虫：向最近的亮灯 120px 内聚拢，Idle 时长 x1.6
};

struct CatLifeAgent {
    int id = 0;
    CatLifeState state = CatLifeState::WALK;
    float stateTimer = 0.0f;  // seconds left before the next decision / state exit
    float cooldown = 0.0f;    // anti-flicker: no voluntary switch while positive
    float baseSpeed = 62.0f;  // spawn speed; all multipliers derive from it, never compound
    float glancePhase = 0.0f; // idle 张望: drives the small head sway / facing flips
    int partnerId = -1;       // MEET partner (both pause together)
    int meetKind = 0;         // 1 = heart, 2 = music note
    float lifeLeft = 12.0f;   // roaming budget (s): past it the cat walks out as it always did
    int redirectsLeft = 2;    // how many times the machine may re-route this cat before it leaves
    bool firstDecision = true; // first decision follows the cat's habit (variety)
    int variety = 0;          // 0 shelter / 1 gather / 2 seek a neighbour / 3 idle (rotating habit)
};

struct CatMeetBubble {
    float x = 0.0f;
    float y = 0.0f;
    float age = 0.0f;
    float duration = 1.4f; // spec: stay <= 1.5 s
    int kind = 1;          // 1 = heart, 2 = music note
};

struct EaveDrop {
    float x = 0.0f;
    float y = 0.0f;
    float vy = 0.0f;
    float fall = 18.0f; // 12..24 px, matching the spec
    float age = 0.0f;
    float life = 0.2f;
};

struct EaveRipple {
    float x = 0.0f;
    float y = 0.0f;
    float age = 0.0f; // 3 discrete frames, 0.05 s each (total 0.15 s)
};

struct PlotOrientation {
    bool flipX = false;
    int doorRelX = 114;
    int doorRelY = 188;
    int doorSide = -1; // -1 = front-left, +1 = front-right
};

class MeowburgTheme {
public:
    bool mEnabled = true;
    bool mAssetsLoaded = false;
    bool mAIButlerEnabled = false;
    bool mIsCustomAILevel = false;
    std::u16string mCustomLevelTitle;
    std::u16string mAIButlerToast;
    float mAIButlerToastTimer = 0.0f;
    float mButlerStepTimer = 0.0f;
    float mButlerDemolishCooldown = 0.0f;   // 0.45s cadence: stops refit churn (level 30)
    float mBubbleSpawnTimer = 2.0f;
    float mPawSpawnTimer = 0.0f;
    float mBonkCooldown = 0.0f;
    int mAISeedCounter = 1;
    // World -> screen mapping for the current frame (set by Board::Draw) so world-space
    // overlay labels can avoid the fixed HUD columns.
    float mWorldScale = 1.0f;
    float mWorldScreenOffX = 0.0f;
    float mWorldScreenOffY = 0.0f;
    int mHudLeftInset = 0;       // width of the left journal column in screen px
    int mBottomDockCenterX = -1; // Live horizontal center of active bottom action cards
    int mBottomDockLeft = 0;     // Left X of active bottom action button group (or -1 if empty)
    int mBottomDockWidth = 0;    // Width of active bottom action button group

    // Dynamic Backdrop & Party-Animals Weather System
    CatWeatherType mWeather = CatWeatherType::SUNNY;
    CatWeatherType mPrevWeather = CatWeatherType::SUNNY;
    bool mWeatherAuto = true;
    float mWeatherCycleTimer = 26.0f;
    float mWeatherBlend = 1.0f;
    float mWorldAnimTime = 0.0f;
    int mActiveChapterTheme = 0;

    std::vector<CatBubble> mBubbles;
    std::vector<CatPawTrail> mPawTrails;
    std::vector<JuiceParticle> mJuiceParticles;
    std::vector<WeatherParticle> mWeatherParticles;
    std::vector<WeatherRipple> mWeatherRipples;
    std::vector<WeatherCloud> mClouds;

    // --- [Mission 2] living-world eco AI + 2.5D breathing light (visual only) ---
    std::vector<CatLifeAgent> mCatLife;
    std::vector<CatMeetBubble> mMeetBubbles;
    std::vector<EaveDrop> mEaveDrops;
    std::vector<EaveRipple> mEaveRipples;
    std::vector<int> mShelterNodes; // road nodes sitting under a roof eave
    std::vector<int> mLitNodes;     // road nodes within 120 px of a lit window
    uint32_t mCatLifeGeoStamp = 0;  // hash of the level/plot layout the node caches belong to
    uint64_t mCatLifeRng = 0x9E3779B97F4A7C15ull; // own seeded SplitMix64 (never std::rand)
    int mCatLifeTicks = 0;          // 100 Hz theme ticks seen this level (QA cadence)
    int mCatLifeVarietySeq = 0;     // rotating habit id handed to each new cat
    int mCatLifeEntered[5] = {0, 0, 0, 0, 0}; // cumulative entries per state (QA evidence)
    int mCatLifeLive[5] = {0, 0, 0, 0, 0};    // current occupancy per state
    float mEaveSpawnTimer = 0.0f;
    int mEaveNextPlot = 0;

    Sexy::SoundManager* mSoundMgr = nullptr;
    int mSfxMeow = -1;
    int mSfxYip = -1;
    int mSfxBonk = -1;
    int mSfxCoin = -1;
    int mSfxBuildPop = -1;
    int mSfxUiPop = -1;

    static MeowburgTheme& Inst();

    int LoadAssets(Sexy::ResourceManager* res);
    void LoadSounds(Sexy::SoundManager* sm);
    void PlayCozySfx(int sfxId, float vol = 0.9f, float jitter = 0.08f) const;
    void SpawnJuiceBurst(float x, float y, int kind, int count);
    void ApplyCatEconomyNames(EconomyConfig& econ) const;
    std::u16string LocalizeTutorialText(int step, const std::u16string& orig) const;
    Sexy::Image* GetHouseImage(Sexy::ResourceManager* res, int bldgType) const;
    Sexy::Image* GetHouseGlowImage(Sexy::ResourceManager* res, int bldgType) const;
    Sexy::Image* GetPlotImage(Sexy::ResourceManager* res, const PlotState& p) const;

    PlotOrientation GetPlotOrientation(const GameLogic& gl, int plotIdx) const;
    Vec2f GetPlotDoorWorld(const GameLogic& gl, int plotIdx) const;
    void SetWeather(CatWeatherType w, bool keepAuto = false, bool instant = false);
    // Mission 1: season picked by TownGen for the current custom level (-1 = not a generated town).
    int mCustomLevelSeason = -1;
    // Mission 2: pure-visual building lift (px, >0 = up) written by Board for the landing bounce.
    // Zero at rest, so static frames stay pixel-identical; the plot art moves as one block.
    float mPlotLiftPx[32] = {};
    void CycleWeather();
    void WarmupWeather(const GameLogic& gl, float totalSec = 3.0f);
    std::u16string GetWeatherLabel() const;
    float GetWeatherFactor(CatWeatherType w) const;

    void ResetLevelRuntime();
    void OnCatTapped(float x, float y, int variant);
    // Phase-3 game feel: discrete-event juice that never touches the simulation.
    void OnRentCollected(int plotIdx);
    void OnPlotJobComplete(int plotIdx, bool wasUncurse);
    // Tiered trauma shake (game-feel skill, Pattern 1): `amount` is the trauma impulse and
    // `peakPx` the screen-x peak at trigger; offset = amp * trauma^2, amp = peakPx / amount^2.
    // Tiers: 0.30/1.5 (routine finish), 0.60/4.0 (curse), 0.90/7.0 (uncurse) -> 0.15/0.30/0.45 s.
    void AddShake(float amount, float peakPx);
    float GetShakeOffsetX() const;
    float GetShakeOffsetY() const;
    bool mShakeEnabled = true;
    float mShakeTrauma = 0.0f;
    float mShakeTime = 0.0f;
    float mShakeAmpX = 9.0f;   // px per trauma^2, kept in sync with the newest event
    float mShakeAmpY = 6.0f;   // 2/3 of x, preserving the old 9:6 axis ratio
    void Update(GameLogic& gl, float dt);
    bool UpdateAIButler(GameLogic& gl, float dt, bool silent = false);
    LevelConfig GenerateVerifiedAILevel(int seed, std::u16string& outTitle);

    void DrawWorld(Sexy::Graphics* g, Sexy::ResourceManager* res, float animTime);
    void DrawAIButlerToast(Sexy::Graphics* g, Sexy::ResourceManager* res, int canvasW);
    std::u16string BuildCatDiaryLine(const GameLogic& gl) const;

private:
    void UpdateWeather(const GameLogic& gl, float dt);
    // [Mission 2] villager state machine (Post-step: runs right after GameLogic::UpdateAgents).
    void UpdateCatLife(GameLogic& gl, float dt);
    void UpdateEaveDrip(const GameLogic& gl, float dt);
    void EnsureCatLifeGeometry(const GameLogic& gl);
    // 0.90..1.00 slow breathing for window/lamp emission, period 3..6 s hashed from the light's
    // position so neighbouring lights never pulse in lockstep (spec: phase staggered by position).
    float LightBreath(float x, float y, float animTime) const;
    CatLifeAgent* EnsureCatLifeRecord(int id, float baseSpeed);
    const CatLifeAgent* FindCatLife(int id) const;
    void DrawMeetBubbles(Sexy::Graphics* g, Sexy::ResourceManager* res) const;
    void DrawEaveDrip(Sexy::Graphics* g, Sexy::ResourceManager* res) const;
    void DrawChapterBackdrop(Sexy::Graphics* g, Sexy::ResourceManager* res, const GameLogic& gl, float animTime) const;
    void DrawWeatherOverlay(Sexy::Graphics* g, Sexy::ResourceManager* res, const GameLogic& gl, float animTime) const;
    void DrawRoadNetwork(Sexy::Graphics* g, Sexy::ResourceManager* res, const GameLogic& gl) const;
    void DrawBuildingUpgrades(Sexy::Graphics* g, Sexy::ResourceManager* res, const PlotState& p, const PlotOrientation& ori, float animTime) const;
    void DrawCatVillager(Sexy::Graphics* g, Sexy::ResourceManager* res, const CharacterAgent& a, float animTime) const;
    void DrawCatWorker(Sexy::Graphics* g, Sexy::ResourceManager* res, float cx, float cy,
                       bool working, float phase, bool flipLeft, float hopY = 0.0f) const;
    void ComputeExteriorLight(float& outAmbR, float& outAmbG, float& outAmbB, float& outWarmLight) const;
};

// Strict QA parser for the "aiforge[:N]" script command. Returns false and fills outReason for
// malformed seeds instead of silently degrading them (std::atoi used to fold -5/abc/""/"7:9"
// into seed 1/0/7/7). Kept here so the forge seed rule lives next to GenerateVerifiedAILevel.
bool ParseAIForgeSeedCommand(const std::string& cmd, int& outSeed, std::string& outReason);

} // namespace Game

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
    void SetWeather(CatWeatherType w, bool keepAuto = false);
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

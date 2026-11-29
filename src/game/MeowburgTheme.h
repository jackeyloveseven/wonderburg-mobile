#pragma once
#include "game/GameLogic.h"
#include "sexy/Graphics.h"
#include "sexy/ResourceManager.h"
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
    float mBubbleSpawnTimer = 2.0f;
    float mPawSpawnTimer = 0.0f;
    int mAISeedCounter = 1;
    std::vector<CatBubble> mBubbles;
    std::vector<CatPawTrail> mPawTrails;

    static MeowburgTheme& Inst();

    int LoadAssets(Sexy::ResourceManager* res);
    void ApplyCatEconomyNames(EconomyConfig& econ) const;
    std::u16string LocalizeTutorialText(int step, const std::u16string& orig) const;
    Sexy::Image* GetHouseImage(Sexy::ResourceManager* res, int bldgType) const;
    Sexy::Image* GetPlotImage(Sexy::ResourceManager* res, const PlotState& p) const;

    void ResetLevelRuntime();
    void OnCatTapped(float x, float y, int variant);
    void Update(GameLogic& gl, float dt);
    bool UpdateAIButler(GameLogic& gl, float dt, bool silent = false);
    LevelConfig GenerateVerifiedAILevel(int seed, std::u16string& outTitle);

    void DrawWorld(Sexy::Graphics* g, Sexy::ResourceManager* res, float animTime);
    void DrawAIButlerToast(Sexy::Graphics* g, Sexy::ResourceManager* res, int canvasW);
    std::u16string BuildCatDiaryLine(const GameLogic& gl) const;

private:
    void DrawChapterBackdrop(Sexy::Graphics* g, Sexy::ResourceManager* res, const GameLogic& gl) const;
    void DrawRoadNetwork(Sexy::Graphics* g, Sexy::ResourceManager* res, const GameLogic& gl) const;
    void DrawBuildingUpgrades(Sexy::Graphics* g, Sexy::ResourceManager* res, const PlotState& p, float animTime) const;
    void DrawCatVillager(Sexy::Graphics* g, Sexy::ResourceManager* res, const CharacterAgent& a) const;
    void DrawCatWorker(Sexy::Graphics* g, Sexy::ResourceManager* res, float cx, float cy,
                       bool working, float phase, bool flipLeft, float hopY = 0.0f) const;
};

} // namespace Game

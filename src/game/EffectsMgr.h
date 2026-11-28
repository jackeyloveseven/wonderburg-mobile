#pragma once
#include "sexy/Graphics.h"
#include "sexy/ResourceManager.h"
#include <vector>

namespace Game {

struct SmokePuff {
    float x = 0.0f;
    float y = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    float alpha = 255.0f;
    float scale = 0.3f;
    float life = 0.0f;
    float maxLife = 60.0f;
};

struct LogoPiece {
    double x = 0.0;
    double y = 0.0;
    float rot = 0.0f;
    int phaseIdx = 0;
};

class EffectsMgr {
public:
    Sexy::ResourceManager* mRes = nullptr;
    static EffectsMgr& Inst();

    void Init(Sexy::ResourceManager* res) { mRes = res; }
    void InitMainScreenEffects();

    void SpawnMainDragonSmoke(float x, float y);
    void SpawnMouseSparkle(float x, float y);
    void Update(float dtFrac);
    void DrawLayer(Sexy::Graphics* g, int layer);
    void ClearAll();

private:
    std::vector<SmokePuff> mDragonSmoke;
    std::vector<SmokePuff> mChimneySmoke;
    std::vector<SmokePuff> mMouseTrain;
    std::vector<LogoPiece> mLogoPieces;
    float mLogoTime = 0.0f;
    float mChimneyTimer = 0.0f;
};

} // namespace Game

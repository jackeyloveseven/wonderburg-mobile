#pragma once
#include "sexy/Graphics.h"
#include "sexy/ResourceManager.h"

namespace Game {

class Renderer {
public:
    Sexy::ResourceManager* mRes = nullptr;

    // MainScreen state offsets matching Wonderburg.exe Renderer struct
    float mPlankHover[4] = {0, 0, 0, 0};          // +0x528..0x534
    bool mLegendsHighlight = false;               // +0x538
    int mLegendsAlpha = 0;                        // +0x53c
    float mDragonBodyTimer = 0.0f;                // +0x540
    int mDragonState = 0;                         // +0x544
    float mDragonEyeTimer = 0.0f;                 // +0x548
    float mDragonBodyFrame = 0.0f;                // +0x54c
    float mDragonEyeFrame = 0.0f;                 // +0x550
    bool mDragonSmokePending = false;             // +0x554
    float mCloudOffset[3] = {0.0f, 0.0f, 0.0f};   // +0x558..0x560
    int mSwayTick = 0;                            // +0x688

    Sexy::Image* mLogoImages[3] = {nullptr, nullptr, nullptr}; // +0x1e8..0x1f0

    static Renderer& Inst();

    void Init(Sexy::ResourceManager* res);
    void LoadLogos();

    void UpdateMainClouds(float dtFrac);
    void DrawMainClouds(Sexy::Graphics* g);

    void UpdateMainDragon(float dtFrac, bool playHovered);
    void DrawMainDragon(Sexy::Graphics* g);

    void DrawMainSway(Sexy::Graphics* g, bool incTick);
    void DrawMainMenuScene(Sexy::Graphics* g);
    void DrawMainWelcomePanel(Sexy::Graphics* g, float slideParam);
    void DrawMainLogos(Sexy::Graphics* g);
    void DrawCredits(Sexy::Graphics* g, int scrollOffset, int maxScroll);
};

} // namespace Game

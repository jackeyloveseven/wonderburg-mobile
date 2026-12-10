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

    // Map level tooltip state (0x00457630)
    float mTooltipDelay = 0.0f;                   // +0x104c
    float mTooltipAlpha = 0.0f;                   // +0x1050
    bool mTooltipWaiting = false;                 // +0x1054
    bool mTooltipFadeIn = false;                  // +0x1055
    bool mTooltipFadeOut = false;                 // +0x1056
    int mTooltipLastX = 0;                        // +0x1058
    int mTooltipLastY = 0;                        // +0x105c
    int mTooltipLastLevel = -1;                   // +0x1060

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

    void DrawDialogTextBox(Sexy::Graphics* g, const Sexy::Rect& r);
    void DrawMapBG(Sexy::Graphics* g);
    void UpdateMapTooltip(int levelIdx, int mx, int my);
    void DrawMapLevelTooltip(Sexy::Graphics* g);
    void ResetMapTooltip();

    // Board (M3) rendering
    void DrawBoardWorld(Sexy::Graphics* g, float gearAngle);
    void DrawBoardHUD(Sexy::Graphics* g, float gearAngle, float bounceTime, bool hudHidden = false);
    void DrawBoardTopUI(Sexy::Graphics* g);
    void DrawBoardRadialTimer(Sexy::Graphics* g);
    void DrawBoardRentClock(Sexy::Graphics* g);
    void DrawBoardGoals(Sexy::Graphics* g, int startX = 312, int headerY = 648);
    void DrawBoardTutorial(Sexy::Graphics* g, float bounceTime);
    void DrawBoardModal(Sexy::Graphics* g, const std::u16string& title, const std::u16string& body, int medalTier = 0);
};

} // namespace Game

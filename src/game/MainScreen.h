#pragma once
#include "sexy/Widget.h"
#include "sexy/ResourceManager.h"

namespace Game {

class WonderburgApp;

class MainScreen : public Sexy::Widget, public Sexy::ButtonListener {
public:
    WonderburgApp* mApp = nullptr;
    Sexy::ResourceManager* mRes = nullptr;

    Sexy::ButtonWidget* mMenuButtons[4] = {nullptr, nullptr, nullptr, nullptr}; // IDs 1..4
    Sexy::ButtonWidget* mProfileBtn = nullptr;                                  // ID 6
    Sexy::ButtonWidget* mThemeBtn = nullptr;                                    // ID 7

    // State matching 0x0047adb0 / 0x0047cf90 / 0x0047d1c0 / 0x0047d570
    bool mIntroActive = true;
    int mIntroPhase = 0;            // +0x1f8 (0..5)
    double mStoneX = 810.0;         // +0x208
    double mStoneY = -60.0;         // +0x210
    float mStoneRot = -4.71f;       // +0x228
    float mStoneBounceTimer = 0.0f; // +0x22c
    float mStoneScaleY = 1.0f;      // +0x230
    double mStoneVelX = 1.5;        // +0x238
    double mStoneVelY = -4.2;       // +0x240

    struct IntroPlank {
        bool active = false;        // +0x268
        double x = 0.0;             // +0x270
        double y = 0.0;             // +0x278
        float rot = 0.0f;           // +0x290
        float swingTime = 0.0f;     // +0x294
        double vx = 0.0;            // +0x2a0
        double vy = 0.0;            // +0x2a8
        bool landed = false;        // +0x408
        bool bouncing = false;      // +0x40c
        int swingDir = 0;           // +0x410
    };
    IntroPlank mPlanks[4];

    float mIntroElapsed = 0.0f;     // +0x1ec
    int mTextAlpha = 0;             // +0x1e8
    int mLabelAlpha = 255;          // +0x1f0

    float mSlideParam = 80.1f;      // +0xb4
    bool mFadingIn = true;          // +0xb8
    bool mFadingOut = false;        // +0xb9
    int mFadeTick = 0;              // +0xa4
    int mSteadyTick = 0;            // +0xa8
    int mHoverTimer = 0;            // +0xac
    int mPendingAction = -1;        // +0x2c (1=Credits,2=Map,3=Quit,5=Options)
    float mActionDelay = 0.0f;      // +0x2d
    bool mShowingCredits = false;   // +0x7d
    int mCreditsTick = 0;           // +0x2a

    explicit MainScreen(WonderburgApp* app);
    ~MainScreen() override;

    void InitIntro(bool fadeIn, bool playIntro);
    void AddedToManager(Sexy::WidgetManager* wm) override;
    void RemovedFromManager(Sexy::WidgetManager* wm) override;

    void Update() override;
    void UpdateF(float frac) override;
    void Draw(Sexy::Graphics* g) override;
    void DrawOverlay(Sexy::Graphics* g) override;

    void MouseMove(int x, int y) override;
    void ButtonDepress(int id) override;

private:
    void UpdateIntroStone(float dt);
    void UpdateIntroPlanks(float dt);
    void UpdateHoverPlanks();
    void ApplyButtonColors(int alpha);
};

} // namespace Game

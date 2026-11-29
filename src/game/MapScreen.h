#pragma once
#include "sexy/Widget.h"
#include "sexy/ResourceManager.h"

namespace Game {

class WonderburgApp;

class MapScreen : public Sexy::Widget, public Sexy::ButtonListener {
public:
    WonderburgApp* mApp = nullptr;
    Sexy::ResourceManager* mRes = nullptr;

    Sexy::ButtonWidget* mPlayBtn = nullptr; // ID 1
    Sexy::ButtonWidget* mMenuBtn = nullptr; // ID 2
    Sexy::ButtonWidget* mThemeBtn = nullptr; // ID 70
    Sexy::ButtonWidget* mAiForgeBtn = nullptr; // ID 71

    // Modal replay confirm / M3 notice dialog
    bool mShowConfirmDialog = false;
    bool mShowNoticeDialog = false;
    int mPendingReplayLevel = -1;
    std::u16string mNoticeText;
    Sexy::ButtonWidget* mDialogYesBtn = nullptr; // ID 101
    Sexy::ButtonWidget* mDialogNoBtn = nullptr;  // ID 102
    Sexy::ButtonWidget* mDialogOkBtn = nullptr;  // ID 103

    // Hover & animation state matching 8_map_screen.c
    int mMouseX = 0;
    int mMouseY = 0;
    int mHoveredLevel = -1;            // +0x350
    bool mHoverBounceDone = true;      // +0x364
    float mHoverTime = 0.0f;           // +0x31c
    float mActivePinAngle = 0.0f;      // +0x35c
    float mActivePinTime = 0.0f;       // +0x354
    float mPinScaleOff[39] = {};       // +0x434
    int mUnlockedBonuses = 0;          // +0x374

    // Start button glow & stars (0x00482a00)
    int mPlayGlowAlpha = 180;          // +800
    float mPlayGlowDir = 1.0f;
    float mStarAngle[3] = {0.0f, 0.4f, 0.8f};
    float mStarScale[3] = {0.0f, 0.25f, 0.5f};

    // 14 animated map props (0x004850c0 / 0x00485ae0)
    float mWheelFrame = 0.0f;          // +0x4d4
    float mWindFlagFrame = 0.0f;       // +0x4d8
    float mWindFlagWait = 0.0f;        // +0x378
    int mWindFlagPauseIdx = 10;        // +0x37c
    float mBonus04Frame = 0.0f;        // +0x4dc
    float mFlagFrame[3] = {0.0f, 0.0f, 0.0f}; // +0x4e0..0x4e8
    float mSheepFrame[2] = {0.0f, 0.0f};      // +0x4ec..0x4f0
    float mShipTime = 0.0f;            // +0x380
    float mShipAngle = 0.0f;           // +900
    float mSceneTime = 0.0f;           // +0x388
    float mLightAlpha = 0.0f;          // +0x38c
    float mFishFrame[3] = {0.0f, 0.0f, 0.0f}; // +0x4fc..0x504
    float mFishDelay[3] = {250.0f, 310.0f, 370.0f}; // +0x50c..0x514
    int mFishKind[3] = {0, 1, 0};

    // Cheat sequence ("CHEATS")
    int mCheatIdx = 0;
    bool mCheatEnabled = false;

    explicit MapScreen(WonderburgApp* app);
    ~MapScreen() override;

    void RefreshProgress();
    void AddedToManager(Sexy::WidgetManager* wm) override;
    void RemovedFromManager(Sexy::WidgetManager* wm) override;

    void Update() override;
    void UpdateF(float frac) override;
    void Draw(Sexy::Graphics* g) override;
    void DrawOverlay(Sexy::Graphics* g) override;

    void MouseMove(int x, int y) override;
    void MouseDown(int x, int y, int btn) override;
    void KeyDown(int key) override;
    void ButtonDepress(int id) override;

    void OpenConfirmDialog(int levelIdx);
    void OpenNoticeDialog(const std::u16string& msg);
    void CloseDialogs();

private:
    void UpdateHitTest(int x, int y);
    void UpdateAnimations(float frac);
    void DrawStartButtonEffects(Sexy::Graphics* g);
    void DrawBonusLandmarks(Sexy::Graphics* g);
    void DrawPins(Sexy::Graphics* g);
    void DrawPinScaled(Sexy::Graphics* g, int idx);
    void DrawAnimatedProps(Sexy::Graphics* g);
    void DrawModalDialog(Sexy::Graphics* g);
};

} // namespace Game

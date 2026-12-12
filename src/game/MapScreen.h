#pragma once
#include "sexy/Widget.h"
#include "sexy/ResourceManager.h"

namespace Game {

class WonderburgApp;

class MapScreen : public Sexy::Widget, public Sexy::ButtonListener {
public:
    WonderburgApp* mApp = nullptr;
    Sexy::ResourceManager* mRes = nullptr;

    Sexy::ButtonWidget* mPlayBtn = nullptr;    // ID 1
    Sexy::ButtonWidget* mMenuBtn = nullptr;    // ID 2
    Sexy::ButtonWidget* mThemeBtn = nullptr;   // ID 70
    Sexy::ButtonWidget* mAiForgeBtn = nullptr; // ID 71
    Sexy::ButtonWidget* mDailyBtn = nullptr;   // ID 72: 每日喵镇（当日 aiforge 种子）

    // Modal replay confirm / M3 notice dialog
    bool mShowConfirmDialog = false;
    bool mShowNoticeDialog = false;
    int mPendingReplayLevel = -1;
    std::u16string mNoticeText;
    Sexy::ButtonWidget* mDialogYesBtn = nullptr; // ID 101
    Sexy::ButtonWidget* mDialogNoBtn = nullptr;  // ID 102
    Sexy::ButtonWidget* mDialogOkBtn = nullptr;  // ID 103

    // Meowburg Widescreen Chapter Map state
    int mSelectedChapter = 0; // 0..7
    int mSelectedLevel = 0;   // 0..38

    // Classic Hover & animation state matching 8_map_screen.c
    int mMouseX = 0;
    int mMouseY = 0;
    int mHoveredLevel = -1;
    bool mHoverBounceDone = true;
    float mHoverTime = 0.0f;
    float mActivePinAngle = 0.0f;
    float mActivePinTime = 0.0f;
    float mPinScaleOff[39] = {};
    int mUnlockedBonuses = 0;

    int mPlayGlowAlpha = 180;
    float mPlayGlowDir = 1.0f;
    float mStarAngle[3] = {0.0f, 0.4f, 0.8f};
    float mStarScale[3] = {0.0f, 0.25f, 0.5f};

    float mWheelFrame = 0.0f;
    float mWindFlagFrame = 0.0f;
    float mWindFlagWait = 0.0f;
    int mWindFlagPauseIdx = 10;
    float mBonus04Frame = 0.0f;
    float mFlagFrame[3] = {0.0f, 0.0f, 0.0f};
    float mSheepFrame[2] = {0.0f, 0.0f};
    float mShipTime = 0.0f;
    float mShipAngle = 0.0f;
    float mSceneTime = 0.0f;
    float mLightAlpha = 0.0f;
    float mFishFrame[3] = {0.0f, 0.0f, 0.0f};
    float mFishDelay[3] = {250.0f, 310.0f, 370.0f};
    int mFishKind[3] = {0, 1, 0};

    int mCheatIdx = 0;
    bool mCheatEnabled = false;

    explicit MapScreen(WonderburgApp* app);
    ~MapScreen() override;

    void RefreshProgress();
    void OnViewportChanged(int newW);
    void LayoutWidgets();
    void AddedToManager(Sexy::WidgetManager* wm) override;
    void RemovedFromManager(Sexy::WidgetManager* wm) override;

    void Update() override;
    void UpdateF(float frac) override;
    void Draw(Sexy::Graphics* g) override;
    void DrawOverlay(Sexy::Graphics* g) override;

    void MouseMove(int x, int y) override;
    void MouseDown(int x, int y, int btn) override;
    bool KeyDown(int key) override;
    void ButtonDepress(int id) override;

    void OpenConfirmDialog(int levelIdx);
    void OpenNoticeDialog(const std::u16string& msg);
    void CloseDialogs();

private:
    void UpdateHitTest(int x, int y);
    void UpdateAnimations(float frac);
    void DrawStartButtonEffects(Sexy::Graphics* g);
    void DrawBonusLandmarks(Sexy::Graphics* g);
    void DrawPinScaled(Sexy::Graphics* g, int idx);
    void DrawPins(Sexy::Graphics* g);
    void DrawAnimatedProps(Sexy::Graphics* g);
    void DrawModalDialog(Sexy::Graphics* g);
    void DrawMeowburgMap(Sexy::Graphics* g);
};

} // namespace Game

#pragma once
#include "sexy/Widget.h"
#include "game/GameLogic.h"
#include <vector>

namespace Game {

class WonderburgApp;

struct ActionSlotBtn {
    Sexy::ButtonWidget* btn = nullptr;
    int id = 0;
    std::u16string titleLabel;
    std::u16string subLabel;
    std::u16string hintText;
    Sexy::Image* icon = nullptr;
    int iconCel = -1;
    bool locked = false;
    bool affordable = true;
};

class Board : public Sexy::Widget, public Sexy::ButtonListener {
public:
    WonderburgApp* mApp = nullptr;
    float mGearAngle = 0.0f;
    float mBounceTime = 0.0f;

    Sexy::ButtonWidget* mMenuBtn = nullptr;
    Sexy::ButtonWidget* mSkipTutBtn = nullptr;
    Sexy::ButtonWidget* mZoomBtn = nullptr;
    Sexy::ButtonWidget* mSpeedBtn = nullptr;
    Sexy::ButtonWidget* mQuickActBtn = nullptr;
    Sexy::ButtonWidget* mAiButlerBtn = nullptr;
    Sexy::ButtonWidget* mTabBtns[4] = {};

    std::vector<ActionSlotBtn> mActionBtns;
    Sexy::ButtonWidget* mModalBtns[3] = {};
    bool mShowPauseModal = false;
    int mHoveredBtnId = -1;

    // Mobile widescreen camera & zoom state
    int mZoomMode = 0; // 0=Default Smart Fit, 1=Close-Up, 2=Overview
    float mCamZoom = 1.0f;
    float mTargetZoom = 1.0f;
    float mCamX = 0.0f;
    float mCamY = 0.0f;
    float mTargetCamX = 0.0f;
    float mTargetCamY = 0.0f;
    bool mMapPointerDown = false;
    bool mIsDraggingMap = false;
    bool mManualCam = false;
    int mDragStartSX = 0;
    int mDragStartSY = 0;
    float mDragStartCamX = 0.0f;
    float mDragStartCamY = 0.0f;
    int mLastFocusPlot = -2;
    int mLastFocusTutStep = -1;
    bool mIsCustomCfg = false;
    LevelConfig mLaunchConfig;
    std::u16string mLaunchCustomTitle;
    bool mSkipTutorialOnLaunch = false;

    Board(WonderburgApp* app, int levelIdx, bool skipTutorial = false, const LevelConfig* customCfg = nullptr);
    ~Board() override;

    bool IsWideLayout() const { return mWidth >= 1180; }
    int LeftDockW() const { return IsWideLayout() ? 148 : 0; }
    int RightDockW() const { return IsWideLayout() ? 148 : 0; }
    int WorldViewX() const { return LeftDockW(); }
    int WorldViewW() const { return mWidth - LeftDockW() - RightDockW(); }
    int HudTopY() const { return IsWideLayout() ? 608 : 598; }

    void AddedToManager(Sexy::WidgetManager* wm) override;
    void RemovedFromManager(Sexy::WidgetManager* wm) override;
    void UpdateF(float dt) override;
    void Draw(Sexy::Graphics* g) override;
    void DrawOverlay(Sexy::Graphics* g) override;

    void MouseMove(int x, int y) override;
    void MouseDown(int x, int y, int btn) override;
    void MouseUp(int x, int y, int btn) override;
    void KeyDown(int keyCode) override;
    void ButtonDepress(int id) override;

    void SetZoomMode(int mode, bool instant = false);
    void ApplyPinchZoom(float delta);
    void SetManualCamera(float wx, float wy);
    void OnViewportChanged(int newW);
    void LayoutHudWidgets();
    void RebuildActionButtons();
    void UpdateTabPositions();
    void UpdateLeftPanelInfo();
    void RestartCurrentLevel();

private:
    void ClampCamera();
    void FocusWorldPoint(float wx, float wy, bool instant);
    void ScreenToWorld(int sx, int sy, float& wx, float& wy) const;
    void WorldToScreen(float wx, float wy, int& sx, int& sy) const;
    int HitTestPlot(int x, int y) const;
    void UpdateModalButtons();
    void ClearActionButtons();
    ActionSlotBtn& AddActionBtn(int id, const std::u16string& label, const std::u16string& sub,
                                const std::u16string& hint, Sexy::Image* bgNorm, Sexy::Image* bgOver,
                                Sexy::Image* bgDown, Sexy::Image* icon, int iconCel, int x, int y,
                                bool locked = false, bool affordable = true);
};

} // namespace Game

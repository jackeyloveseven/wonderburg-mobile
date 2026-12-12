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

    // 触控防误触 / 惯性 / 边界（手机端镜头手感）
    // 11px 位移迟滞（原来是 18px）：按下后位移 <11px 且在 250ms 内抬起 = 点选地块，否则进入
    // 拖拽；慢按（≥250ms）只要跨 6px 也算拖拽，免得慢速拖图被迟滞吞掉。
    static constexpr float kDragDeadZonePx = 11.0f;
    static constexpr float kSlowDragPx = 6.0f;
    static constexpr float kTapWindowSec = 0.25f;
    // 松手滑行：v *= exp(-k·dt)（k=6/s，落在 4–8 可调区间），屏幕速度 <5px/s 收敛；
    // 撞边界速度 ×0.4，越界部分用同一条 1-exp(-10.5·dt) 指数逼近回弹，不瞬移。
    static constexpr float kGlideDecayK = 6.0f;
    static constexpr float kGlideStopPx = 5.0f;
    static constexpr float kGlideHitDamp = 0.4f;
    float mTouchClock = 0.0f; // ΣrawDt 的确定性时钟（headless 脚本里 1 tick = 0.01s）
    float mPressAt = 0.0f;
    float mLastMoveAt = 0.0f;
    int mLastMoveSX = 0;
    int mLastMoveSY = 0;
    float mFlingVX = 0.0f; // 松手瞬间采样到的屏幕速度 px/s
    float mFlingVY = 0.0f;
    float mGlideVX = 0.0f; // 滑行中的世界速度 px/s
    float mGlideVY = 0.0f;
    bool mGlideHitX = false;
    bool mGlideHitY = false;
    // 双指设定的相机位置停在「硬盒」里（保留锚点），不再被拖拽用的停靠盒往回夹；
    // 一旦手指按下或换视角模式就交还停靠盒。
    bool mPinchHold = false;
    int mLastFocusPlot = -2;
    int mLastFocusTutStep = -1;
    bool mIsCustomCfg = false;
    LevelConfig mLaunchConfig;
    std::u16string mLaunchCustomTitle;
    bool mSkipTutorialOnLaunch = false;

    Board(WonderburgApp* app, int levelIdx, bool skipTutorial = false, const LevelConfig* customCfg = nullptr);
    ~Board() override;

    bool IsWideLayout() const { return mWidth >= 1180; }
    int LeftDockW() const;
    int RightDockW() const;
    int WorldViewX() const { return LeftDockW(); }
    int WorldViewW() const { return mWidth - LeftDockW() - RightDockW(); }
    int HudTopY() const;

    void AddedToManager(Sexy::WidgetManager* wm) override;
    void RemovedFromManager(Sexy::WidgetManager* wm) override;
    void UpdateF(float dt) override;
    void Draw(Sexy::Graphics* g) override;
    void DrawOverlay(Sexy::Graphics* g) override;

    void MouseMove(int x, int y) override;
    void MouseDown(int x, int y, int btn) override;
    void MouseUp(int x, int y, int btn) override;
    bool KeyDown(int keyCode) override;
    void ButtonDepress(int id) override;

    void SetZoomMode(int mode, bool instant = false);
    void ApplyPinchZoom(float delta);
    // 双指锚点缩放：anchorX/anchorY = 两指中点的逻辑屏幕坐标（<0 表示未知 -> 用视野中心）。
    void ApplyPinchZoomAt(int anchorX, int anchorY, float delta);
    void SetZoomAbsolute(float zoom); // QA/极限验收入口：指定缩放比（带「不露黑边」下限）
    float MinZoomNoGap() const;       // 不露黑边的缩放下限（20:9 只有它比 0.88 高）
    void QaProbe(int ax, int ay) const; // 打印锚点下的世界坐标（锚点漂移验收）
    void QaCameraLine() const;          // 打印相机/滑行速度（惯性收敛验收）
    void SetManualCamera(float wx, float wy);
    void OnViewportChanged(int newW);
    void LayoutHudWidgets();
    void RebuildActionButtons();
    void UpdateTabPositions();
    void UpdateLeftPanelInfo();
    void RestartCurrentLevel();

private:
    // mode 0=紧盒（旧行为，取景/选中构图不变） 1=停靠盒（拖拽/滑行的静止范围）
    // 2=硬盒（橡皮筋极限）；1/2 都在背景画布内再留 12 屏幕像素，任何缩放比都不露黑边。
    void CameraBox(float z, int mode, float& loX, float& hiX, float& loY, float& hiY) const;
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

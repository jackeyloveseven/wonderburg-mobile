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
    Sexy::ButtonWidget* mAiQuickBtn = nullptr;                                  // ID 8 (Meowburg AI Quick Town)
    Sexy::ButtonWidget* mUpdateBtn = nullptr;                                   // ID 9 (Manual OTA update check)
    Sexy::ButtonWidget* mCreditsBtn = nullptr;                                  // ID 26 (credits panel CTA)
    Sexy::ButtonWidget* mAtlasBtn = nullptr;                                    // ID 27 (喵镇图鉴 entry)
    Sexy::ButtonWidget* mAtlasCloseBtn = nullptr;                               // ID 28 (图鉴弹窗关闭)

    // Working Options Modal (IDs 21..24)
    bool mShowOptionsModal = false;
    Sexy::ButtonWidget* mOptMusicBtn = nullptr;                                 // ID 21
    Sexy::ButtonWidget* mOptSfxBtn = nullptr;                                   // ID 22
    Sexy::ButtonWidget* mOptSpeedBtn = nullptr;                                 // ID 23
    Sexy::ButtonWidget* mOptShakeBtn = nullptr;                                 // ID 25
    Sexy::ButtonWidget* mOptCloseBtn = nullptr;                                 // ID 24

    // State matching Classic 0x0047adb0 / 0x0047cf90 / 0x0047d1c0 / 0x0047d570
    bool mIntroActive = true;
    int mIntroPhase = 0;
    double mStoneX = 810.0;
    double mStoneY = -60.0;
    float mStoneRot = -4.71f;
    float mStoneBounceTimer = 0.0f;
    float mStoneScaleY = 1.0f;
    double mStoneVelX = 1.5;
    double mStoneVelY = -4.2;

    struct IntroPlank {
        bool active = false;
        double x = 0.0;
        double y = 0.0;
        float rot = 0.0f;
        float swingTime = 0.0f;
        double vx = 0.0;
        double vy = 0.0;
        bool landed = false;
        bool bouncing = false;
        int swingDir = 0;
    };
    IntroPlank mPlanks[4];

    float mIntroElapsed = 0.0f;
    int mTextAlpha = 0;
    int mLabelAlpha = 255;

    float mSlideParam = 80.1f;
    bool mFadingIn = true;
    bool mFadingOut = false;
    int mFadeTick = 0;
    int mSteadyTick = 0;
    int mHoverTimer = 0;
    int mPendingAction = -1;
    float mActionDelay = 0.0f;
    bool mShowingCredits = false;
    int mCreditsTick = 0;
    float mMeowAnimTime = 0.0f;
    int mMayorNameIdx = 0;

    // Meowburg secondary row backing plate (cocoa contour behind "声音与选项" + "制作手账").
    // Filled by LayoutWidgets so Draw() and hit-test geometry never drift apart.
    Sexy::Rect mSecondaryTray;
    bool mSecondaryTrayOn = false;

    // 喵镇图鉴与里程碑：只读手账弹窗。数据全部来自 ProfileMgr 现有字段 + MetaDB 建筑解锁表
    // (slice 0xfc)，本文件不新增/不写任何统计字段。
    bool mShowAtlasModal = false;
    Sexy::Rect mAtlasCard; // filled by LayoutWidgets so Draw() and the veil hit-test agree

    explicit MainScreen(WonderburgApp* app);
    ~MainScreen() override;

    void InitIntro(bool fadeIn, bool playIntro);
    void OnViewportChanged(int newW);
    void LayoutWidgets();
    void RefreshOptionLabels();
    void FinishIntroImmediately();

    void AddedToManager(Sexy::WidgetManager* wm) override;
    void RemovedFromManager(Sexy::WidgetManager* wm) override;

    void Update() override;
    void UpdateF(float frac) override;
    void Draw(Sexy::Graphics* g) override;
    void DrawOverlay(Sexy::Graphics* g) override;

    void MouseMove(int x, int y) override;
    void MouseDown(int x, int y, int btn) override;
    bool KeyDown(int keyCode) override;
    void ButtonDepress(int id) override;

private:
    void UpdateIntroStone(float dt);
    void UpdateIntroPlanks(float dt);
    void UpdateHoverPlanks();
    void ApplyButtonColors(int alpha);
    void DrawMeowburgHome(Sexy::Graphics* g);
    void DrawMeowburgCredits(Sexy::Graphics* g);
    void DrawOptionsModal(Sexy::Graphics* g);
    void DrawAtlasModal(Sexy::Graphics* g);
    // shortName: 瓦片内底部 2 字短名（kAtlasShortName，图鉴内唯一句柄）；可空。
    void DrawAtlasTile(Sexy::Graphics* g, const Sexy::Rect& tile, int bldgType, bool unlocked,
                       const char16_t* shortName);
};

} // namespace Game

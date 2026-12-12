#include "MainScreen.h"
#include "WonderburgApp.h"
#include "MeowburgTheme.h"
#include "MetaDB.h"
#include "Renderer.h"
#include "EffectsMgr.h"
#include "ProfileMgr.h"
#include <SDL.h>
#if defined(__ANDROID__)
#include <jni.h>
#endif
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace Game {

namespace {

static std::u16string AsciiU16(const std::string& s) {
    std::u16string out;
    out.reserve(s.size());
    for (unsigned char c : s) out.push_back((char16_t)c);
    return out;
}

// 手账里的累计数：>=1 万压成"12.3 万"，否则原样加单位，避免 7 位数字把数值框（130px）撑破。
// wb87/P2-5: 0 值原来只画一个「0」，是 8 条里程碑里唯一没有单位的一条（其余 7 条都带
// 关/篇/座/章/座/次）。<1 万这一档补上「金爪币」，0 显示为「0 金爪币」，最长一档
// 「9999 金爪币」仍落在 130px 数值框内，不触发 DrawFittedString 缩字。
static std::u16string WanText(int v) {
    if (v < 0) v = 0;
    if (v < 10000) return AsciiU16(std::to_string(v)) + u" 金爪币";
    // wb91/P1-5: 四舍五入到 0.1 万，不再截断（1,234,567 曾显示 123.4 万，应为 123.5 万：
    // (4567+500)/1000 = 5）。tenth == 10 是进位边界（99,950..99,999 -> 10 万），必须把
    // 10 折进整数万，否则会拼出 "9.10 万" 这种不存在的写法。
    int whole = v / 10000;
    int tenth = ((v % 10000) + 500) / 1000;
    if (tenth >= 10) { ++whole; tenth = 0; }
    std::string s = std::to_string(whole);
    if (tenth > 0) { s += '.'; s += static_cast<char>('0' + tenth); }
    return AsciiU16(s) + u" 万";
}

static void DrawNineSliceCard(Sexy::Graphics* g, Sexy::Image* img, const Sexy::Rect& dst, int corner) {
    if (!img || dst.mWidth <= 0 || dst.mHeight <= 0) return;
    int iw = img->mWidth, ih = img->mHeight;
    int c = std::min({corner, iw / 2, ih / 2, dst.mWidth / 2, dst.mHeight / 2});
    int mw = std::max(0, dst.mWidth - c * 2);
    int mh = std::max(0, dst.mHeight - c * 2);
    int smw = std::max(1, iw - c * 2);
    int smh = std::max(1, ih - c * 2);

    g->DrawImageStretched(img, Sexy::Rect(dst.mX, dst.mY, c, c), Sexy::Rect(0, 0, c, c));
    g->DrawImageStretched(img, Sexy::Rect(dst.mX + dst.mWidth - c, dst.mY, c, c), Sexy::Rect(iw - c, 0, c, c));
    g->DrawImageStretched(img, Sexy::Rect(dst.mX, dst.mY + dst.mHeight - c, c, c), Sexy::Rect(0, ih - c, c, c));
    g->DrawImageStretched(img, Sexy::Rect(dst.mX + dst.mWidth - c, dst.mY + dst.mHeight - c, c, c), Sexy::Rect(iw - c, ih - c, c, c));
    if (mw > 0) {
        g->DrawImageStretched(img, Sexy::Rect(dst.mX + c, dst.mY, mw, c), Sexy::Rect(c, 0, smw, c));
        g->DrawImageStretched(img, Sexy::Rect(dst.mX + c, dst.mY + dst.mHeight - c, mw, c), Sexy::Rect(c, ih - c, smw, c));
    }
    if (mh > 0) {
        g->DrawImageStretched(img, Sexy::Rect(dst.mX, dst.mY + c, c, mh), Sexy::Rect(0, c, c, smh));
        g->DrawImageStretched(img, Sexy::Rect(dst.mX + dst.mWidth - c, dst.mY + c, c, mh), Sexy::Rect(iw - c, c, c, smh));
    }
    if (mw > 0 && mh > 0) {
        g->DrawImageStretched(img, Sexy::Rect(dst.mX + c, dst.mY + c, mw, mh), Sexy::Rect(c, c, smw, smh));
    }
}

static void DrawHorizontalPill(Sexy::Graphics* g, Sexy::Image* img, const Sexy::Rect& dst) {
    if (!img || dst.mWidth <= 0 || dst.mHeight <= 0) return;
    int iw = img->mWidth, ih = img->mHeight;
    int srcCap = std::min(ih / 2, iw / 2);
    int dstCap = std::min(dst.mHeight / 2, dst.mWidth / 2);
    int dstMid = std::max(0, dst.mWidth - dstCap * 2);
    int srcMid = std::max(1, iw - srcCap * 2);
    g->DrawImageStretched(img, Sexy::Rect(dst.mX, dst.mY, dstCap, dst.mHeight), Sexy::Rect(0, 0, srcCap, ih));
    if (dstMid > 0) {
        g->DrawImageStretched(img, Sexy::Rect(dst.mX + dstCap, dst.mY, dstMid, dst.mHeight), Sexy::Rect(srcCap, 0, srcMid, ih));
    }
    g->DrawImageStretched(img, Sexy::Rect(dst.mX + dst.mWidth - dstCap, dst.mY, dstCap, dst.mHeight), Sexy::Rect(iw - srcCap, 0, srcCap, ih));
}

static void DrawAspectFill(Sexy::Graphics* g, Sexy::Image* img, int dstW, int dstH) {
    if (!img || img->mWidth <= 0 || img->mHeight <= 0) return;
    float sc = std::max((float)dstW / (float)img->mWidth, (float)dstH / (float)img->mHeight);
    int rw = (int)std::ceil(img->mWidth * sc);
    int rh = (int)std::ceil(img->mHeight * sc);
    int rx = (dstW - rw) / 2;
    int ry = (dstH - rh) / 2;
    g->DrawImageStretched(img, Sexy::Rect(rx, ry, rw, rh), Sexy::Rect(0, 0, img->mWidth, img->mHeight));
}

static void DrawCatFlipped(Sexy::Graphics* g, Sexy::Image* img, float cx, float cy, float scX, float scY,
                           double rot = 0.0, const Sexy::Rect* src = nullptr) {
    if (!img) return;
    Sexy::Transform tr;
    tr.Scale(scX, scY);
    if (std::fabs(rot) > 0.001) tr.RotateRad((float)rot);
    g->DrawImageTransformF(img, tr, cx, cy, src);
}

} // namespace

MainScreen::MainScreen(WonderburgApp* app) : mApp(app) {
    mRes = &app->mResourceMgr;
    Resize(0, 0, mApp ? mApp->mLogicalW : 1024, 768);
    if (MeowburgTheme::Inst().mEnabled && ProfileMgr::Inst().mPlayerName == u"玩家") {
        ProfileMgr::Inst().mPlayerName = u"喵镇长";
    }
    InitIntro(false, true);
}

MainScreen::~MainScreen() {
    for (int i = 0; i < 4; ++i) {
        delete mMenuButtons[i];
        mMenuButtons[i] = nullptr;
    }
    delete mProfileBtn;
    delete mThemeBtn;
    delete mAiQuickBtn;
    delete mUpdateBtn;
    delete mOptMusicBtn;
    delete mOptSfxBtn;
    delete mOptSpeedBtn;
    delete mCreditsBtn;
    delete mOptShakeBtn;
    delete mOptCloseBtn;
    delete mAtlasBtn;
    delete mAtlasCloseBtn;
}

void MainScreen::InitIntro(bool fadeIn, bool playIntro) {
    auto& ren = Renderer::Inst();
    for (int i = 0; i < 4; ++i) ren.mPlankHover[i] = 0.0f;

    const bool meow = MeowburgTheme::Inst().mEnabled;
    mFadingIn = fadeIn;
    mFadingOut = false;
    mLabelAlpha = (fadeIn && !meow) ? 0 : 255;
    // In Meowburg mode, NEVER run the 3.5-second medieval castle/dragon intro!
    mIntroActive = meow ? false : playIntro;
    mSlideParam = 1.0f;
    mHoverTimer = meow ? 120 : 0;
    mFadeTick = 0;
    mSteadyTick = 0;
    mPendingAction = -1;
    mActionDelay = 0.0f;
    mShowingCredits = false;
    mShowOptionsModal = false;
    mCreditsTick = 0;

    if (mIntroActive) {
        auto& db = MetaDB::Inst();
        auto fpt30 = db.GetFPoint(0x30);
        auto fpt2f = db.GetFPoint(0x2f);
        mStoneX = fpt30.x;
        mStoneY = fpt30.y;
        mStoneScaleY = db.GetFloat(0x147);
        mStoneVelX = fpt2f.x;
        mStoneVelY = fpt2f.y;
        mStoneRot = db.GetFloat(0x142);
        mStoneBounceTimer = 0.0f;
        mIntroPhase = 0;

        const Sexy::FPoint* pStart = db.GetFPointArray(0x1b8);
        const Sexy::FPoint* pVel = db.GetFPointArray(0x1b7);
        for (int i = 0; i < 4; ++i) {
            mPlanks[i] = IntroPlank{};
            mPlanks[i].x = pStart ? pStart[i].x : (830.0 + i * 6.0);
            mPlanks[i].y = pStart ? pStart[i].y : -60.0;
            mPlanks[i].vx = pVel ? pVel[i].x : 0.0;
            mPlanks[i].vy = pVel ? pVel[i].y : 6.0;
        }
        mIntroElapsed = 0.0f;
        mTextAlpha = 0;
    } else {
        mTextAlpha = 255;
        mLabelAlpha = 255;
    }

    mApp->mSoundMgr.PlayMusic("Music/Menu.ogg", true);
    EffectsMgr::Inst().InitMainScreenEffects();
    if (mWidgetManager) LayoutWidgets();
}

void MainScreen::FinishIntroImmediately() {
    if (!mIntroActive) return;
    mIntroActive = false;
    mTextAlpha = 255;
    mLabelAlpha = 255;
    mHoverTimer = 120;
    LayoutWidgets();
}

void MainScreen::OnViewportChanged(int newW) {
    Resize(0, 0, newW, 768);
    LayoutWidgets();
}

void MainScreen::AddedToManager(Sexy::WidgetManager* wm) {
    Widget::AddedToManager(wm);

    for (int i = 0; i < 4; ++i) {
        mMenuButtons[i] = new Sexy::ButtonWidget(i + 1, this);
        wm->AddWidget(mMenuButtons[i]);
    }
    mProfileBtn = new Sexy::ButtonWidget(6, this);
    wm->AddWidget(mProfileBtn);

    mThemeBtn = new Sexy::ButtonWidget(7, this);
    wm->AddWidget(mThemeBtn);

    mAiQuickBtn = new Sexy::ButtonWidget(8, this);
    wm->AddWidget(mAiQuickBtn);

    mUpdateBtn = new Sexy::ButtonWidget(9, this);
    wm->AddWidget(mUpdateBtn);

    mCreditsBtn = new Sexy::ButtonWidget(26, this);
    wm->AddWidget(mCreditsBtn);

    mAtlasBtn = new Sexy::ButtonWidget(27, this);
    wm->AddWidget(mAtlasBtn);

    mAtlasCloseBtn = new Sexy::ButtonWidget(28, this);
    wm->AddWidget(mAtlasCloseBtn);

    mOptMusicBtn = new Sexy::ButtonWidget(21, this);
    mOptSfxBtn   = new Sexy::ButtonWidget(22, this);
    mOptSpeedBtn = new Sexy::ButtonWidget(23, this);
    mOptShakeBtn = new Sexy::ButtonWidget(25, this);
    mOptCloseBtn = new Sexy::ButtonWidget(24, this);
    wm->AddWidget(mOptMusicBtn);
    wm->AddWidget(mOptSfxBtn);
    wm->AddWidget(mOptSpeedBtn);
    wm->AddWidget(mOptShakeBtn);
    wm->AddWidget(mOptCloseBtn);

    LayoutWidgets();
}

void MainScreen::RemovedFromManager(Sexy::WidgetManager* wm) {
    Widget::RemovedFromManager(wm);
    for (int i = 0; i < 4; ++i) {
        if (mMenuButtons[i]) wm->RemoveWidget(mMenuButtons[i]);
    }
    if (mProfileBtn) wm->RemoveWidget(mProfileBtn);
    if (mThemeBtn) wm->RemoveWidget(mThemeBtn);
    if (mAiQuickBtn) wm->RemoveWidget(mAiQuickBtn);
    if (mUpdateBtn) wm->RemoveWidget(mUpdateBtn);
    if (mCreditsBtn) wm->RemoveWidget(mCreditsBtn);
    if (mAtlasBtn) wm->RemoveWidget(mAtlasBtn);
    if (mAtlasCloseBtn) wm->RemoveWidget(mAtlasCloseBtn);
    if (mOptMusicBtn) wm->RemoveWidget(mOptMusicBtn);
    if (mOptSfxBtn) wm->RemoveWidget(mOptSfxBtn);
    if (mOptSpeedBtn) wm->RemoveWidget(mOptSpeedBtn);
    if (mOptShakeBtn) wm->RemoveWidget(mOptShakeBtn);
    if (mOptCloseBtn) wm->RemoveWidget(mOptCloseBtn);
}

void MainScreen::RefreshOptionLabels() {
    bool musicOn = mApp && mApp->mSoundMgr.mMusicVolume > 0.05f;
    bool sfxOn = mApp && mApp->mSoundMgr.mSfxVolume > 0.05f;
    int spd = mApp ? std::clamp(mApp->mGameSpeedMul, 1, 3) : 1;
    if (mOptMusicBtn) mOptMusicBtn->mLabel = musicOn ? u"背景音乐：开启" : u"背景音乐：关闭";
    if (mOptSfxBtn)   mOptSfxBtn->mLabel   = sfxOn   ? u"游戏音效：开启" : u"游戏音效：关闭";
    if (mOptSpeedBtn) {
        mOptSpeedBtn->mLabel = (spd == 1) ? u"默认倍速：1x 标准"
                             : (spd == 2 ? u"默认倍速：2x 轻快" : u"默认倍速：3x 极速");
    }
    if (mOptShakeBtn) {
        bool shakeOn = ProfileMgr::Inst().mShakeEnabled;
        mOptShakeBtn->mLabel = shakeOn ? u"屏幕震动：开启" : u"屏幕震动：关闭";
    }
    if (mOptCloseBtn) mOptCloseBtn->mLabel = u"完成并返回";
}

void MainScreen::LayoutWidgets() {
    if (!mMenuButtons[0]) return;
    const bool meow = MeowburgTheme::Inst().mEnabled;
    const bool hideMain = mShowingCredits || mShowOptionsModal;
    mSecondaryTrayOn = false;

    auto& db = MetaDB::Inst();
    const Sexy::Rect& r28 = db.GetRect(0x28);
    const Sexy::Rect& r27 = db.GetRect(0x27);
    Sexy::Color classicNorm(r28.mX, r28.mY, r28.mWidth, r28.mHeight);
    Sexy::Color classicHi(r27.mX, r27.mY, r27.mWidth, r27.mHeight);

    Sexy::Color meowDarkInk(66, 38, 16, 255);
    Sexy::Color meowHiInk(34, 18, 6, 255);

    if (meow) {
        auto* fBtn = mRes->GetFont("FONT_MEOW_BTN");
        auto* fTxt = mRes->GetFont("FONT_MEOW_TXT");
        if (!fBtn) fBtn = mRes->GetFont("FONT_BUTTON");
        if (!fTxt) fTxt = fBtn;

        auto styleMeowBtn = [&](Sexy::ButtonWidget* b, const char* kind, Sexy::ImageFont* fnt, const std::u16string& lbl) {
            if (!b) return;
            std::string k(kind);
            b->SetFont(fnt);
            b->mLabel = lbl;
            b->mFrameNoDraw = false;
            b->mButtonImage = mRes->GetImage("IMAGE_MEOW_BTN_" + k);
            b->mOverImage   = mRes->GetImage("IMAGE_MEOW_BTN_" + k + "_OVER");
            b->mDownImage   = mRes->GetImage("IMAGE_MEOW_BTN_" + k + "_DOWN");
            b->mTextOffsetY = -2;
            b->mFontScale = 1.0f;
            const bool isPrimaryCta = (k == "GREEN" || k == "AMBER");
            b->SetColor(Sexy::ButtonWidget::COLOR_LABEL,
                        isPrimaryCta ? Sexy::Color(255, 253, 246, 255) : meowDarkInk);
            b->SetColor(Sexy::ButtonWidget::COLOR_LABEL_HILITE,
                        isPrimaryCta ? Sexy::Color(255, 255, 255, 255) : meowHiInk);
        };

        // Flush-aligned modern editorial hierarchy on bottom-right (312px total width).
        // r33/wb23 focus pass: one primary only, and every rect keeps the column's right edge.
        int rightX = mWidth - 344;
        styleMeowBtn(mMenuButtons[0], "GREEN", fBtn, u"开始筑梦");
        mMenuButtons[0]->Resize(rightX, 462, 312, 74);
        // Deepen the forest green ~15% on the image only (no asset edit, no neon shift): the
        // warm-white label goes 3.93:1 -> ~5.1:1, still a matte forest capsule, not a highlight pill.
        mMenuButtons[0]->mUseImageTint = true;
        mMenuButtons[0]->mImageTint = Sexy::Color(219, 219, 219, 255);
        mMenuButtons[0]->mVisible = !hideMain;

        styleMeowBtn(mAiQuickBtn, "AMBER", fBtn, u"   AI 随机新喵镇");
        // 312x66 read as a second primary (0.89 of the CTA). 256x54 keeps the CTA's 4.73:1 capsule
        // aspect, drops the area to 0.60 of it and preserves the midnight-teal fill plus the star.
        mAiQuickBtn->Resize(rightX + 56, 548, 256, 54);
        mAiQuickBtn->mVisible = !hideMain;

        styleMeowBtn(mMenuButtons[1], "CREAM", fBtn, u"声音与选项");
        // Settings sits on the column's right edge now (was 162px short of it, i.e. 194px off the
        // screen edge); the scrapbook tab takes the freed left slot instead.
        mMenuButtons[1]->Resize(rightX + 162, 624, 150, 52);
        mMenuButtons[1]->mFontScale = 0.82f;
        mMenuButtons[1]->mVisible = !hideMain;

        styleMeowBtn(mMenuButtons[2], "CREAM", fBtn, u"制作手账");
        mMenuButtons[2]->Resize(rightX, 624, 150, 52);
        mMenuButtons[2]->mFontScale = 0.82f;
        mMenuButtons[2]->mVisible = !hideMain;

        // Cocoa contour plate behind the cream tabs: raises their 1.54:1 meadow contrast past
        // 2.0:1 and gives the secondary column a tactile edge without touching the CTA column.
        // wb73: the plate grows 88 -> 136 tall so the new read-only 「喵镇图鉴」 row lands on the
        // same paper; a second stacked plate left a visible seam between the two translucent caps.
        // wb87/P2-2: the 136-tall plate (608..744) kept 16px above the 制作手账 row but only
        // 8px under the 喵镇图鉴 row, so the capsule leaked an 8px cocoa strip. Fix the
        // asymmetry without moving any pill: pull the plate's top edge down to 616, giving
        // 8px top + 8px bottom + 8px row gap (one 8px rhythm), and leaving 14px to the AI
        // capsule above (was a tight 6px).
        mSecondaryTray = Sexy::Rect(rightX, 616, 312, 128);
        mSecondaryTrayOn = !hideMain;

        styleMeowBtn(mAtlasBtn, "CREAM", fBtn, u"喵镇图鉴");
        mAtlasBtn->Resize(rightX, 684, 312, 52);
        mAtlasBtn->mVisible = !hideMain;

        // The 手账 sheet stays in the free meadow left of the CTA column instead of covering it,
        // so the dimmed background pills remain on screen (and measurable) while the modal owns
        // the input; no widget ever overlaps the card, so widget paint order stays correct.
        // wb87/P2-3: 576 tall put the card's bottom at 660, only 6px above the 换称呼 pill
        // (top 666) and 12px into the welcome plate (top 647). 556 closes both gaps: bottom
        // 640 => 26px clear of 换称呼 and 4px clear of the plate's 4px cocoa outline. The
        // close CTA moves up with the card (+480 below) so it keeps its 20px bottom inset.
        const int kAtlasCardW = 616, kAtlasCardH = 556;
        const int atlX = std::max(8, (mWidth - 344 - kAtlasCardW) / 2);
        mAtlasCard = Sexy::Rect(atlX, 84, kAtlasCardW, kAtlasCardH);

        mMenuButtons[3]->mVisible = false;

        styleMeowBtn(mProfileBtn, "CREAM", fTxt, u"换称呼");
        mProfileBtn->Resize(296, 666, 106, 52);
        mProfileBtn->mVisible = !hideMain;

        styleMeowBtn(mThemeBtn, "CREAM", fTxt, u"切换：经典奇迹版");
        mThemeBtn->Resize(mWidth - 252, 18, 224, 52);
        styleMeowBtn(mUpdateBtn, "CREAM", fTxt, u"检查更新");
        // The credits panel used to end on a text hint only; give it the same forest-green
        // primary CTA as every other modal so the exit affordance is explicit.
        int credW = 620, credH = 464;
        int credX = (mWidth - credW) / 2, credY = (768 - credH) / 2;
        styleMeowBtn(mCreditsBtn, "GREEN", fBtn, u"返回喵镇主菜单");
        mCreditsBtn->Resize(credX + (credW - 320) / 2, credY + 340, 320, 58);
        mCreditsBtn->mFontScale = 1.0f;
        mCreditsBtn->mVisible = mShowingCredits;
#if defined(__ANDROID__)
        mThemeBtn->mVisible = false;
        mUpdateBtn->Resize(mWidth - 188, 20, 160, 48);
        mUpdateBtn->mVisible = !hideMain;
#else
        mThemeBtn->mVisible = !hideMain;
        mUpdateBtn->Resize(mWidth - 420, 18, 156, 52);
        mUpdateBtn->mVisible = !hideMain;
#endif

        // Options modal buttons (five rows: music / sfx / speed / vibration / close)
        int mw = 480, mh = 470;
        int mx = (mWidth - mw) / 2;
        int my = (768 - mh) / 2;
        int obw = 328, obh = 56;
        int obx = mx + (mw - obw) / 2;
        styleMeowBtn(mOptMusicBtn, "CREAM", fBtn, u"");
        styleMeowBtn(mOptSfxBtn,   "CREAM", fBtn, u"");
        styleMeowBtn(mOptSpeedBtn, "CREAM", fBtn, u"");
        styleMeowBtn(mOptShakeBtn, "CREAM", fBtn, u"");
        styleMeowBtn(mOptCloseBtn, "GREEN", fBtn, u"");
        mOptMusicBtn->Resize(obx, my + 96,  obw, obh);
        mOptSfxBtn->Resize(obx,   my + 160, obw, obh);
        mOptSpeedBtn->Resize(obx, my + 224, obw, obh);
        mOptShakeBtn->Resize(obx, my + 288, obw, obh);
        mOptCloseBtn->Resize(obx, my + 354, obw, obh);

        styleMeowBtn(mAtlasCloseBtn, "GREEN", fBtn, u"收好手账");
        mAtlasCloseBtn->Resize(atlX + 148, 84 + 480, 320, 56);
        // 和主页 CTA 同一处理：绿胶囊最深的那一层用 219 灰压 ~15%，暖白字 3.5:1 -> 4.6:1。
        mAtlasCloseBtn->mUseImageTint = true;
        mAtlasCloseBtn->mImageTint = Sexy::Color(219, 219, 219, 255);
        mAtlasCloseBtn->mFontScale = 1.0f;
        mAtlasCloseBtn->mVisible = mShowAtlasModal;

        // 弹窗打开时把背景 CTA 压暗并置灰不可点。ButtonWidget 在 MainScreen::Draw 之后绘制，
        // 全屏遮罩盖不到它们，所以压暗只能靠自己上 tint；关闭时逐位还原（主 CTA 本来就带
        // 219 灰的"加深绿"，其它胶囊恢复成不带 tint），否则会复现 MapScreen 关闭后胶囊
        // 永久发灰的老 bug。
        const bool dimBg = mShowAtlasModal;
        auto applyBgDim = [&](Sexy::ButtonWidget* b, bool keepTint) {
            if (!b) return;
            b->mDisabled = dimBg;
            b->mUseImageTint = dimBg || keepTint;
            b->mImageTint = dimBg ? Sexy::Color(172, 170, 164, 255)
                                  : (keepTint ? Sexy::Color(219, 219, 219, 255) : Sexy::Color::White);
        };
        applyBgDim(mMenuButtons[0], true);   // 主 CTA 本来就靠 219 灰压深
        applyBgDim(mAiQuickBtn, false);
        applyBgDim(mMenuButtons[1], false);
        applyBgDim(mMenuButtons[2], false);
        applyBgDim(mAtlasBtn, false);
        applyBgDim(mProfileBtn, false);
        applyBgDim(mThemeBtn, false);
        applyBgDim(mUpdateBtn, false);
    } else {
        auto* hdrFont = mRes->GetFont("FONT_HEADER");
        auto* btnFont = mRes->GetFont("FONT_BUTTON");
        const std::u16string* labels = db.GetStrArray(0x2d9);
        const Sexy::Point* plankOff = db.GetPointArray(0x11b);
        const Sexy::Point* btnOff = db.GetPointArray(0x107);
        auto pt5f = db.GetPoint(0x5f);
        auto* b1Img = mRes->GetImage("IMAGE_ROADMARK_B1");
        int bw = b1Img ? b1Img->GetWidth() : 280;
        int bh = b1Img ? b1Img->GetHeight() : 84;

        for (int i = 0; i < 4; ++i) {
            mMenuButtons[i]->SetFont(hdrFont);
            if (labels) mMenuButtons[i]->mLabel = labels[i];
            mMenuButtons[i]->mFrameNoDraw = true;
            mMenuButtons[i]->mFontScale = 1.0f;
            mMenuButtons[i]->mTextOffsetY = 0;
            int ox = plankOff ? plankOff[i].x : 0;
            int oy = plankOff ? plankOff[i].y : 0;
            int bx = btnOff ? btnOff[i].x : 0;
            int by = btnOff ? btnOff[i].y : 0;
            int x = pt5f.x + (bx - bw / 2) + ox;
            int y = pt5f.y + (by - (bh * 3) / 6) + oy;
            mMenuButtons[i]->Resize(x, y, bw, (bh * 2) / 3);
            mMenuButtons[i]->mVisible = !hideMain && !mIntroActive;
        }
        ApplyButtonColors(mLabelAlpha);
        if (mAiQuickBtn) mAiQuickBtn->mVisible = false;
        if (mUpdateBtn) mUpdateBtn->mVisible = false;
        // Classic has no credits CTA (HEAD parity); leaving the meow-only button at its default
        // mVisible=true exposed a 0x0 ghost widget to the UI audit.
        if (mCreditsBtn) mCreditsBtn->mVisible = false;
        // 图鉴是喵镇专属手账：经典主题下必须同样隐藏，否则会留一个 0x0 幽灵按钮给 UI 审计。
        if (mAtlasBtn) mAtlasBtn->mVisible = false;
        if (mAtlasCloseBtn) mAtlasCloseBtn->mVisible = false;

        mProfileBtn->SetFont(btnFont);
        mProfileBtn->mLabel = (db.GetArrayLen(0x2d9) > 4 && labels) ? labels[4] : u"更换";
        mProfileBtn->mFrameNoDraw = false;
        mProfileBtn->mButtonImage = mRes->GetImage("IMAGE_DIALOG_BUTTON_NORMAL");
        mProfileBtn->mOverImage = mRes->GetImage("IMAGE_DIALOG_BUTTON_OVER");
        mProfileBtn->mDownImage = mRes->GetImage("IMAGE_DIALOG_BUTTON_DOWN");
        mProfileBtn->mTextOffsetY = db.GetInt(0x52);
        mProfileBtn->mFontScale = 1.0f;
        mProfileBtn->SetColor(Sexy::ButtonWidget::COLOR_LABEL, classicNorm);
        mProfileBtn->SetColor(Sexy::ButtonWidget::COLOR_LABEL_HILITE, classicHi);
        auto pt5e = db.GetPoint(0x5e);
        int pbw = mProfileBtn->mButtonImage ? mProfileBtn->mButtonImage->GetWidth() : 160;
        int pbh = mProfileBtn->mButtonImage ? mProfileBtn->mButtonImage->GetHeight() : 46;
        mProfileBtn->Resize(pt5e.x + 110, pt5e.y + 150, pbw, pbh);
        mProfileBtn->mVisible = !hideMain && !mIntroActive;

        auto* meowBtnFnt = mRes->GetFont("FONT_MEOW_BTN");
        mThemeBtn->SetFont(meowBtnFnt ? meowBtnFnt : btnFont);
        mThemeBtn->mLabel = u"切换：喵喵筑梦镇";
        mThemeBtn->mFrameNoDraw = false;
        mThemeBtn->mButtonImage = mRes->GetImage("IMAGE_DIALOG_BUTTON_NORMAL");
        mThemeBtn->mOverImage = mRes->GetImage("IMAGE_DIALOG_BUTTON_OVER");
        mThemeBtn->mDownImage = mRes->GetImage("IMAGE_DIALOG_BUTTON_DOWN");
        mThemeBtn->mTextOffsetY = -2;
        mThemeBtn->mFontScale = 1.0f;
        mThemeBtn->SetColor(Sexy::ButtonWidget::COLOR_LABEL, classicNorm);
        mThemeBtn->SetColor(Sexy::ButtonWidget::COLOR_LABEL_HILITE, classicHi);
        mThemeBtn->Resize(22, 18, 246, 50);
        mThemeBtn->mVisible = !hideMain;

        auto styleClassicOpt = [&](Sexy::ButtonWidget* b) {
            b->SetFont(btnFont);
            b->mFrameNoDraw = false;
            b->mButtonImage = mRes->GetImage("IMAGE_DIALOG_BUTTON_NORMAL");
            b->mOverImage = mRes->GetImage("IMAGE_DIALOG_BUTTON_OVER");
            b->mDownImage = mRes->GetImage("IMAGE_DIALOG_BUTTON_DOWN");
            b->mTextOffsetY = -4;
            b->mFontScale = 1.08f;
            b->SetColor(Sexy::ButtonWidget::COLOR_LABEL, classicNorm);
            b->SetColor(Sexy::ButtonWidget::COLOR_LABEL_HILITE, classicHi);
        };
        styleClassicOpt(mOptMusicBtn);
        styleClassicOpt(mOptSfxBtn);
        styleClassicOpt(mOptSpeedBtn);
        styleClassicOpt(mOptCloseBtn);
        int obw = 248, obh = 50;
        int obx = (mWidth - obw) / 2;
        int my = (768 - 430) / 2;
        mOptMusicBtn->Resize(obx, my + 108, obw, obh);
        mOptSfxBtn->Resize(obx,   my + 170, obw, obh);
        mOptSpeedBtn->Resize(obx, my + 232, obw, obh);
        mOptCloseBtn->Resize(obx, my + 312, obw, obh);
    }

    RefreshOptionLabels();
    mOptMusicBtn->mVisible = mShowOptionsModal;
    mOptSfxBtn->mVisible   = mShowOptionsModal;
    mOptSpeedBtn->mVisible = mShowOptionsModal;
    if (mOptShakeBtn) mOptShakeBtn->mVisible = meow && mShowOptionsModal;
    mOptCloseBtn->mVisible = mShowOptionsModal;
    if (mShowOptionsModal && mWidgetManager) {
        mWidgetManager->BringToFront(mOptMusicBtn);
        mWidgetManager->BringToFront(mOptSfxBtn);
        mWidgetManager->BringToFront(mOptSpeedBtn);
        if (mOptShakeBtn) mWidgetManager->BringToFront(mOptShakeBtn);
        mWidgetManager->BringToFront(mOptCloseBtn);
    }
    // 图鉴弹窗的收好 CTA 永远压在最上面，避免被任何背景胶囊抢走点击。
    if (mAtlasCloseBtn) {
        mAtlasCloseBtn->mVisible = MeowburgTheme::Inst().mEnabled && mShowAtlasModal;
        if (mShowAtlasModal && mWidgetManager) mWidgetManager->BringToFront(mAtlasCloseBtn);
    }
}

void MainScreen::ApplyButtonColors(int alpha) {
    if (MeowburgTheme::Inst().mEnabled) return;
    auto& db = MetaDB::Inst();
    const Sexy::Rect* arr115 = db.GetRectArray(0x115);
    Sexy::Color c0 = arr115 ? Sexy::Color(arr115[0].mX, arr115[0].mY, arr115[0].mWidth, alpha) : Sexy::Color(255,255,255,alpha);
    Sexy::Color c1 = arr115 ? Sexy::Color(arr115[1].mX, arr115[1].mY, arr115[1].mWidth, alpha) : Sexy::Color(255,255,0,alpha);
    for (int i = 0; i < 4; ++i) {
        if (mMenuButtons[i]) {
            mMenuButtons[i]->SetColor(Sexy::ButtonWidget::COLOR_LABEL, c0);
            mMenuButtons[i]->SetColor(Sexy::ButtonWidget::COLOR_LABEL_HILITE, c1);
        }
    }
}

void MainScreen::Update() {
    if (mShowingCredits) {
        ++mSteadyTick;
        ++mCreditsTick;
        return;
    }
    if (mShowOptionsModal || mShowAtlasModal) {
        ++mSteadyTick;
        return;
    }

    ++mSteadyTick;
    ++mHoverTimer;

    if (mPendingAction >= 0) {
        mActionDelay -= 1.0f;
        if (mActionDelay < 0.0f) {
            if (mPendingAction == 1) {
                mShowingCredits = true;
                LayoutWidgets();
            } else if (mPendingAction == 3) {
                mApp->Quit();
            }
            mPendingAction = -1;
            mActionDelay = 0.0f;
        }
    }

    if (!MeowburgTheme::Inst().mEnabled) {
        UpdateHoverPlanks();
        EffectsMgr::Inst().Update(1.0f);
        ++Renderer::Inst().mSwayTick;
    }
}

void MainScreen::UpdateF(float frac) {
    mMeowAnimTime += frac * 0.01f;
    if (MeowburgTheme::Inst().mEnabled) return;

    auto& ren = Renderer::Inst();
    auto& db = MetaDB::Inst();

    bool playHovered = mMenuButtons[0] && mMenuButtons[0]->mIsOver;
    ren.UpdateMainDragon(frac, playHovered);
    ren.UpdateMainClouds(frac);

    float spd = db.GetFloat(0x141);
    float dt = spd * frac;

    if (mIntroActive) {
        UpdateIntroStone(dt);
        UpdateIntroPlanks(dt);
        mIntroElapsed += dt;
        float textStart = db.GetFloat(0x140);
        if (mIntroElapsed > textStart) {
            int fadeStep = db.GetInt(0x9e);
            mTextAlpha += static_cast<int>(std::round(fadeStep * dt));
            if (mTextAlpha >= 255) {
                mTextAlpha = 255;
                mIntroActive = false;
                LayoutWidgets();
            }
        }
    }
}

void MainScreen::UpdateIntroStone(float dt) {
    auto& db = MetaDB::Inst();
    auto pt5f = db.GetPoint(0x5f);
    switch (mIntroPhase) {
    case 0: {
        if (mStoneY >= static_cast<double>(pt5f.y)) {
            mIntroPhase = 1;
            mStoneX = static_cast<double>(pt5f.x);
            mStoneY = static_cast<double>(pt5f.y);
            mStoneRot = 0.0f;
            mStoneScaleY = 1.0f;
            return;
        }
        mStoneX += mStoneVelX * dt;
        mStoneY += mStoneVelY * dt;
        mStoneRot += db.GetFloat(0x144) * dt;
        mStoneScaleY += db.GetFloat(0x148) * dt;
        break;
    }
    case 1: {
        mStoneScaleY -= db.GetFloat(0x143) * dt;
        if (mStoneScaleY < db.GetFloat(0x146)) {
            mIntroPhase = 2;
            mStoneBounceTimer = 0.0f;
        }
        auto fpt2e = db.GetFPoint(0x2e);
        mStoneY -= fpt2e.y * dt;
        break;
    }
    case 2: {
        mStoneBounceTimer += dt;
        mStoneScaleY += db.GetFloat(0x143) * dt;
        auto fpt2f = db.GetFPoint(0x2f);
        mStoneX += fpt2f.x * dt;
        mStoneY += fpt2f.y * dt;
        mStoneRot += db.GetFloat(0x145) * dt;
        if (mStoneScaleY > 1.0f) {
            mStoneScaleY = 1.0f;
            mIntroPhase = 3;
            mStoneBounceTimer *= 0.8f;
        }
        break;
    }
    case 3: {
        if (mStoneBounceTimer <= 0.0f) {
            mIntroPhase = 4;
            return;
        }
        mStoneBounceTimer -= dt;
        mStoneRot -= db.GetFloat(0x145) * dt;
        auto fpt2f = db.GetFPoint(0x2f);
        mStoneX -= fpt2f.x * dt;
        break;
    }
    case 4: {
        mStoneRot += (db.GetFloat(0x145) * dt) * 0.5f;
        auto fpt2f = db.GetFPoint(0x2f);
        mStoneX += (fpt2f.x * dt) * 0.5;
        if (mStoneRot <= 0.0f) {
            mIntroPhase = 5;
            mStoneX = static_cast<double>(pt5f.x);
            mStoneY = static_cast<double>(pt5f.y);
            mStoneRot = 0.0f;
            mStoneScaleY = 1.0f;
        }
        break;
    }
    default:
        break;
    }
}

void MainScreen::UpdateIntroPlanks(float dt) {
    auto& db = MetaDB::Inst();
    const float* thresholds = db.GetFloatArray(0x1b9);
    const float* rotSpds = db.GetFloatArray(0x1b6);
    const Sexy::Point* plankOff = db.GetPointArray(0x11b);
    auto pt5f = db.GetPoint(0x5f);
    float maxRot = db.GetFloat(0x149);

    for (int i = 0; i < 4; ++i) {
        float thr = thresholds ? thresholds[i] : (210.0f - i * 40.0f);
        if (mIntroElapsed > thr) mPlanks[i].active = true;
        if (!mPlanks[i].active) continue;

        auto& p = mPlanks[i];
        float rSpd = rotSpds ? rotSpds[i] : 0.023f;

        if (!p.landed) {
            p.x += p.vx * dt;
            p.y += p.vy * dt;
            if (p.swingDir == 0) {
                p.swingTime += dt;
                p.rot += rSpd * dt;
                if (std::abs(p.rot) > maxRot) {
                    p.swingTime *= 2.0f;
                    p.swingDir = 1;
                }
            } else if (p.swingDir == 1) {
                p.swingTime -= dt;
                if (p.swingTime <= 0.0f) {
                    p.swingDir = 0;
                    p.swingTime = 0.0f;
                } else {
                    p.rot -= rSpd * dt;
                }
            }
        } else {
            if (p.swingDir == 0) {
                p.rot += rSpd * dt;
                if ((p.rot <= 0.0f && rSpd < 0.0f) || (p.rot >= 0.0f && rSpd > 0.0f)) p.rot = 0.0f;
            } else if (p.swingDir == 1) {
                p.rot -= rSpd * dt;
                if ((p.rot >= 0.0f && rSpd < 0.0f) || (p.rot <= 0.0f && rSpd > 0.0f)) p.rot = 0.0f;
            }
        }

        int targetX = pt5f.x + (plankOff ? plankOff[i].x : 0);
        int targetY = pt5f.y + (plankOff ? plankOff[i].y : 0);
        if (!p.bouncing) {
            if (p.y > static_cast<double>(targetY)) {
                p.landed = true;
                p.x = static_cast<double>(targetX);
                p.y = static_cast<double>(targetY);
                if (i != 3) {
                    for (int j = i + 1; j < 4; ++j) {
                        mPlanks[j].swingTime = 0.0f;
                        mPlanks[j].bouncing = true;
                    }
                }
            }
        } else {
            p.swingTime += dt;
            p.y += std::sin(p.swingTime * db.GetFloat(0x13f)) * db.GetFloat(0x13e);
            if (p.y <= static_cast<double>(targetY)) {
                p.landed = true;
                p.bouncing = false;
                p.x = static_cast<double>(targetX);
                p.y = static_cast<double>(targetY);
            }
        }
    }
}

void MainScreen::UpdateHoverPlanks() {
    if (mIntroActive || MeowburgTheme::Inst().mEnabled) return;
    auto& db = MetaDB::Inst();
    auto& ren = Renderer::Inst();
    float step = db.GetFloat(0x3f);
    float maxH = db.GetFloat(0x40);
    const Sexy::Point* plankOff = db.GetPointArray(0x11b);
    const Sexy::Point* btnOff = db.GetPointArray(0x107);
    auto pt5f = db.GetPoint(0x5f);
    auto* b1Img = mRes->GetImage("IMAGE_ROADMARK_B1");
    int bh = b1Img ? b1Img->GetHeight() : 84;

    for (int i = 0; i < 4; ++i) {
        if (!mMenuButtons[i]) continue;
        if (!mMenuButtons[i]->mIsOver) {
            if (ren.mPlankHover[i] > 0.0f) {
                ren.mPlankHover[i] = std::max(0.0f, ren.mPlankHover[i] - step);
            }
        } else {
            if (ren.mPlankHover[i] <= 1.0f) {
                mApp->mSoundMgr.PlaySound(mRes->GetSound("SOUND_UI_MENU_MOUSE_OVER"));
            }
            if (ren.mPlankHover[i] < maxH) {
                ren.mPlankHover[i] = std::min(maxH, ren.mPlankHover[i] + step);
            }
        }
        int oy = plankOff ? plankOff[i].y : 0;
        int by = btnOff ? btnOff[i].y : 0;
        mMenuButtons[i]->mY = pt5f.y + (by - bh / 2) + oy - static_cast<int>(ren.mPlankHover[i]);
    }
}

void MainScreen::DrawMeowburgHome(Sexy::Graphics* g) {
    if (auto* tbg = mRes->GetImage("IMAGE_MEOW_TITLE_WIDE_BG")) {
        DrawAspectFill(g, tbg, mWidth, 768);
    } else if (auto* mbg = mRes->GetImage("IMAGE_MEOW_BG_MEADOW")) {
        DrawAspectFill(g, mbg, mWidth, 768);
    }

    // Soft glowing warm petal/dandelion motes in sky (cross-shaped soft glints, zero hard white blocks)
    for (int i = 0; i < 10; ++i) {
        float px = std::fmod(135.0f * i + mMeowAnimTime * (14.0f + (i % 4) * 4.0f), (float)mWidth);
        float py = 54.0f + (i % 5) * 32.0f + std::sin(mMeowAnimTime * 1.6f + i * 0.9f) * 8.0f;
        g->SetColor(Sexy::Color(255, 250, 224, 95));
        g->FillRect(Sexy::Rect((int)px - 2, (int)py, 5, 1));
        g->FillRect(Sexy::Rect((int)px, (int)py - 2, 1, 5));
        g->SetColor(Sexy::Color(255, 255, 240, 150));
        g->FillRect(Sexy::Rect((int)px, (int)py, 1, 1));
    }

    const int sceneRight = mWidth - 390;

    // Cozy 3D clay toy cat village houses firmly grounded on the sunlit plaza above the cobblestone avenue
    auto drawVillageHouse = [&](const char* imgId, int x, int y, float sc) {
        auto* im = mRes->GetImage(imgId);
        if (!im) return;
        int dw = (int)std::round(im->mWidth * sc);
        int dh = (int)std::round(im->mHeight * sc);
        if (auto* sh = mRes->GetImage("IMAGE_MEOW_SOFT_SHADOW")) {
            g->SetColorizeImages(true);
            g->SetColor(Sexy::Color(255, 255, 255, 155));
            DrawCatFlipped(g, sh, (float)x + (float)dw * 0.52f, (float)y + 202.0f * sc,
                           (146.0f * sc) / std::max(1, sh->mWidth), (40.0f * sc) / std::max(1, sh->mHeight));
            g->SetColorizeImages(false);
        }
        g->DrawImageStretched(im, Sexy::Rect(x, y, dw, dh), Sexy::Rect(0, 0, im->mWidth, im->mHeight));
    };

    // Village skyline grounded firmly on the sunlit foreground lawn
    {
        const float span = (float)std::max(560, sceneRight - 40);
        struct VillageSpot { const char* imgId; float relX; float relY; float sc; };
        const VillageSpot spots[] = {
            {"IMAGE_MEOW_HOUSE_5",     0.04f, 302.0f, 1.06f},
            {"IMAGE_MEOW_HOUSE_1",     0.31f, 330.0f, 1.02f},
            {"IMAGE_MEOW_HOUSE_3",     0.53f, 316.0f, 0.98f},
            {"IMAGE_MEOW_SHOP_GARDEN", 0.73f, 322.0f, 1.00f},
            {"IMAGE_MEOW_SHOP_SPECIAL",0.92f, 308.0f, 1.04f},
        };
        for (const auto& sp : spots) {
            int hx = (int)std::round(sp.relX * span) + 20;
            // Skip anything that would run off the right edge of the scene.
            auto* probe = mRes->GetImage(sp.imgId);
            int pw = probe ? (int)std::round(probe->mWidth * sp.sc) : 0;
            if (pw > 0 && hx + pw > sceneRight + 40) continue;
            drawVillageHouse(sp.imgId, hx, (int)sp.relY, sp.sc);
        }
    }

    // Strolling animated 3D plush villager cats along the sunny cobblestone foreground road
    float spanW = (float)std::max(520, sceneRight - 80);
    struct StrollCat { const char* walkId; const char* fallbackId; float basePhase; float y; float spd; bool right; };
    const StrollCat cats[3] = {
        {"IMAGE_MEOW_CAT_V1_SIDE_WALK", "IMAGE_MEOW_CAT_V1", 0.15f, 586.0f, 24.0f, true},
        {"IMAGE_MEOW_CAT_V2_SIDE_WALK", "IMAGE_MEOW_CAT_V2", 0.55f, 608.0f, 19.0f, false},
        {"IMAGE_MEOW_CAT_V3_SIDE_WALK", "IMAGE_MEOW_CAT_V3", 0.82f, 594.0f, 22.0f, true},
    };
    for (int i = 0; i < 3; ++i) {
        auto* strip = mRes->GetImage(cats[i].walkId);
        bool useStrip = (strip && strip->mWidth >= 512);
        auto* cim = useStrip ? strip : mRes->GetImage(cats[i].fallbackId);
        if (!cim) continue;
        float raw = std::fmod(cats[i].basePhase * spanW + mMeowAnimTime * cats[i].spd, spanW * 2.0f);
        bool goingRight = (raw < spanW);
        float cx = 70.0f + (goingRight ? raw : (spanW * 2.0f - raw));
        if (!cats[i].right) {
            cx = 70.0f + spanW - (cx - 70.0f);
            goingRight = !goingRight;
        }
        float bob = std::fabs(std::sin(mMeowAnimTime * 4.5f + i * 1.7f)) * 4.0f;
        float footY = cats[i].y + 24.0f;
        if (auto* shImg = mRes->GetImage("IMAGE_MEOW_SOFT_SHADOW")) {
            g->SetColorizeImages(true);
            g->SetColor(Sexy::Color(255, 255, 255, 148));
            DrawCatFlipped(g, shImg, cx + 2.0f, footY, 50.0f / std::max(1, shImg->mWidth), 16.0f / std::max(1, shImg->mHeight));
            g->SetColorizeImages(false);
        }
        if (useStrip) {
            int cel = ((int)std::floor(mMeowAnimTime * 6.0f + i * 1.3f)) % 4;
            Sexy::Rect src(cel * 128, 0, 128, 128);
            DrawCatFlipped(g, cim, cx, cats[i].y - bob, goingRight ? 0.66f : -0.66f, 0.66f,
                           std::sin(mMeowAnimTime * 4.5f + i) * 0.04, &src);
        } else {
            DrawCatFlipped(g, cim, cx, cats[i].y - bob, goingRight ? 0.78f : -0.78f, 0.78f,
                           std::sin(mMeowAnimTime * 4.5f + i) * 0.04);
        }
    }

    // Hero Orange Hardhat Carpenter Cat greeting the Mayor in sunlit foreground
    int menuCardX = mWidth - 344 - 28;
    float heroX = std::min((float)(sceneRight - 115), 516.0f);
    float heroY = 562.0f + std::sin(mMeowAnimTime * 3.0f) * 3.0f;
    if (auto* hero = mRes->GetImage("IMAGE_MEOW_CAT_HERO")) {
        if (auto* shImg = mRes->GetImage("IMAGE_MEOW_SOFT_SHADOW")) {
            g->SetColorizeImages(true);
            g->SetColor(Sexy::Color(255, 255, 255, 178));
            DrawCatFlipped(g, shImg, heroX + 3.0f, 628.0f, 106.0f / std::max(1, shImg->mWidth), 26.0f / std::max(1, shImg->mHeight));
            g->SetColorizeImages(false);
        }
        DrawCatFlipped(g, hero, heroX, heroY, 0.90f, 0.90f, std::sin(mMeowAnimTime * 2.4f) * 0.03);
    }
    if (!mShowOptionsModal && !mShowingCredits) {
        if (auto* pill = mRes->GetImage("IMAGE_MEOW_PILL_HUD")) {
            auto* fTxt = mRes->GetFont("FONT_MEOW_TXT");
            std::u16string greet = u"镇长好喵！今天盖哪座新猫屋？";
            int bw = 286, bh = 44;
            int bx = std::clamp((int)heroX - bw / 2, 12, menuCardX - bw - 16);
            int by = 432 + (int)(std::sin(mMeowAnimTime * 2.6f) * 2.0f);
            DrawHorizontalPill(g, pill, Sexy::Rect(bx, by, bw, bh));
            if (fTxt) {
                g->SetFont(fTxt);
                g->SetColor(Sexy::Color(66, 38, 16, 255));
                g->DrawFittedString(greet, bx + 14, bw - 28, by + 28, 0, 4, 0.82f);
            }
        }
    }

    // Floating 3x supersampled sticker logo on top-left
    if (auto* sb = mRes->GetImage("IMAGE_MEOW_SIGNBOARD")) {
        double sway = std::sin(mMeowAnimTime * 1.4f) * 0.012;
        g->DrawImageRotatedF(sb, 34.0f, 14.0f, sway, sb->mWidth * 0.5f, 16.0f);
    }

    if (mShowOptionsModal || mShowingCredits || mShowAtlasModal) return;

    // Top-right utility cluster. These two buttons used to float directly on the sky
    // with a 20px gap and no backing, which read as unfinished next to the framed menu
    // card on the right. Give them one shared journal panel.
    // Top-right utility cluster. These two buttons used to float directly on the sky
    // with a 20px gap and no backing, which read as unfinished next to the framed menu
    // card on the right. Give them one shared journal panel.
    // Top-right pills float directly over the ACNH village diorama without a heavy backing panel.

    // Bottom-left Mayor Profile Journal Card
    auto* panel = mRes->GetImage("IMAGE_MEOW_PANEL_CREAM");
    auto* fBtn = mRes->GetFont("FONT_MEOW_BTN");
    auto* fTxt = mRes->GetFont("FONT_MEOW_TXT");
    if (panel) {
        DrawNineSliceCard(g, panel, Sexy::Rect(32, 642, 382, 102), 24);
    }
    if (auto* hh = mRes->GetImage("IMAGE_MEOW_ICON_HARDHAT")) {
        g->DrawImageStretched(hh, Sexy::Rect(48, 662, 58, 58), Sexy::Rect(0, 0, hh->mWidth, hh->mHeight));
    }
    if (fBtn) {
        g->SetFont(fBtn);
        g->SetColor(Sexy::Color(68, 38, 16, 255));
        g->DrawFittedString(u"欢迎，" + ProfileMgr::Inst().mPlayerName, 114, 174, 684, -1, 2, 0.78f);
    }
    if (fTxt) {
        int cleared = 0;
        for (int i = 0; i < ProfileMgr::TOTAL_LEVELS; ++i) {
            if (ProfileMgr::Inst().mLevelStatus[i] > 0) ++cleared;
        }
        g->SetFont(fTxt);
        g->SetColor(Sexy::Color(118, 74, 38, 255));
        // 同一批分母去字面量：首页这行也走 ProfileMgr::TOTAL_LEVELS（原写死 39）。
        g->DrawString(u"筑梦进度：" + AsciiU16(std::to_string(cleared)) + u" / " +
                          AsciiU16(std::to_string(ProfileMgr::TOTAL_LEVELS)) + u" 关", 114, 714);
    }

    // Right-side candy-clay menu buttons float directly over the village diorama.
}

void MainScreen::DrawMeowburgCredits(Sexy::Graphics* g) {
    DrawMeowburgHome(g);
    g->SetColor(Sexy::Color(28, 18, 10, 155));
    g->FillRect(Sexy::Rect(0, 0, mWidth, 768));

    int cw = 620, ch = 464;
    int cx = (mWidth - cw) / 2;
    int cy = (768 - ch) / 2;
    if (auto* panel = mRes->GetImage("IMAGE_MEOW_PANEL_CREAM")) {
        // Two passes: one pass of the ~88% alpha paper let the village cat ghost through.
        DrawNineSliceCard(g, panel, Sexy::Rect(cx, cy, cw, ch), 26);
        DrawNineSliceCard(g, panel, Sexy::Rect(cx, cy, cw, ch), 26);
    }
    auto* fHdr = mRes->GetFont("FONT_MEOW_HDR");
    auto* fBtn = mRes->GetFont("FONT_MEOW_BTN");
    auto* fTxt = mRes->GetFont("FONT_MEOW_TXT");
    if (fHdr) {
        g->SetFont(fHdr);
        g->SetColor(Sexy::Color(74, 42, 18, 255));
        g->DrawFittedString(u"喵喵筑梦镇 · 制作手账", cx + 30, cw - 60, cy + 62, 0, 4, 0.80f);
    }
    if (fBtn) {
        g->SetFont(fBtn);
        g->SetColor(Sexy::Color(92, 54, 24, 255));
        const std::u16string lines[5] = {
            u"核心玩法致敬：PopCap《奇迹小镇 Wonderburg》",
            u"跨平台 C++17 / SDL2 引擎重构与全面屏适配",
            u"治愈水彩手绘美术管线 & 全字库圆体中文字体",
            u"AI 喵管家自动建造 & AI 关卡可解性验证器",
            u"感谢镇长的每一次试玩与宝贵反馈喵！"
        };
        for (int i = 0; i < 5; ++i) {
            g->DrawFittedString(lines[i], cx + 40, cw - 80, cy + 132 + i * 46, 0, 4, 0.78f);
        }
    }
    if (fTxt) {
        g->SetFont(fTxt);
        // QA measured 1.8:1 on the paper at the old alpha floor; the pulse now stays high and the
        // ink is darker so the small hint clears the 4.5:1 line.
        int a = 236 + (int)(19.0f * (0.5f + 0.5f * std::sin(mMeowAnimTime * 5.0f)));
        g->SetColor(Sexy::Color(88, 48, 18, a));
        // 置 is one of the dense glyphs the meow atlas renders as a solid block, so the
        // meow credits hint uses 处 instead.
        // Below the CTA: at cy+332 it collided with the last credit line.
        g->DrawFittedString(u"— 点击屏幕任意处也可返回 —", cx + 40, cw - 80, cy + 424, 0, 4, 0.85f);
    }
}

void MainScreen::DrawOptionsModal(Sexy::Graphics* g) {
    g->SetColor(Sexy::Color(20, 12, 6, 155));
    g->FillRect(Sexy::Rect(0, 0, mWidth, 768));

    if (MeowburgTheme::Inst().mEnabled) {
        int mw = 480, mh = 470;
        int mx = (mWidth - mw) / 2;
        int my = (768 - mh) / 2;
        if (auto* panel = mRes->GetImage("IMAGE_MEOW_PANEL_CREAM")) {
            // Double pass for the same reason as the board modals: the paper is ~88% alpha.
            DrawNineSliceCard(g, panel, Sexy::Rect(mx, my, mw, mh), 24);
            DrawNineSliceCard(g, panel, Sexy::Rect(mx, my, mw, mh), 24);
        }
        if (auto* fHdr = mRes->GetFont("FONT_MEOW_HDR")) {
            g->SetFont(fHdr);
            g->SetColor(Sexy::Color(72, 40, 16, 255));
            g->DrawFittedString(u"声音与游戏选项", mx + 30, mw - 60, my + 70, 0, 4, 0.85f);
        }
    } else {
        int my = (768 - 430) / 2;
        if (auto* box = mRes->GetImage("IMAGE_DIALOG_BOX")) {
            g->DrawImage(box, (mWidth - box->GetWidth()) / 2, my);
        }
        if (auto* fHdr = mRes->GetFont("FONT_HEADER")) {
            g->SetFont(fHdr);
            g->SetColor(Sexy::Color(255, 245, 200, 255));
            g->DrawFittedString(u"选项设置", (mWidth - 300) / 2, 300, my + 60, 0, 4, 0.80f);
        }
    }
}

// ---- 图鉴/里程碑的常量与瓦片短名（wb91）----------------------------------------
namespace {

// P2-10：分母与网格不再写字面量。关数取 ProfileMgr::TOTAL_LEVELS（唯一真源），章节/正篇/
// 番外都由它派生；建筑数用解锁表 0xfc 的实际长度（上限 = 网格容量），表变短时「/N 座」
// 跟着变，不会出现「17 格却写 /18 座」。
constexpr int kStoryLevels = 32; // ProfileMgr::GetCurrentActiveLevel() 的正篇上限（0..31 正篇）
constexpr int kChapterCount = 7; // ProfileMgr.cpp CHAPTER_THRESHOLDS 的档数
constexpr int kAtlasCols = 6;
constexpr int kAtlasRows = 3;
constexpr int kAtlasCells = kAtlasCols * kAtlasRows;                  // 18 格（72px 瓦片 / 80 pitch 不动）
constexpr int kBonusLevels = ProfileMgr::TOTAL_LEVELS - kStoryLevels; // 39 - 32 = 7 篇番外

// P0-2：18 格只有 10 张建筑图（7/12 工坊、9/10 神殿、11+13..17 共用一张、6/18 同图），满盘
// 时有 8 格剪影完全相同。瓦片内底部给每格一条 2 字短名（全表唯一）当可分辨句柄；完整名仍
// 只有 MeowburgTheme::ApplyCatEconomyNames 那张 19 项表一个真源，这里不复制完整名。
const char16_t* const kAtlasShortName[kAtlasCells] = {
    u"木屋", u"毛线", u"奶酪", u"别墅", u"洋房", u"庄园",
    u"工坊", u"花园", u"神殿", u"市政", u"储蓄", u"消防",
    u"烘焙", u"魔法", u"公寓", u"小筑", u"金像", u"城堡"
};

// 瓦片内排版（72px 八边形瓦片实测内轮廓：中段可见宽 62px，行 +62 起向底缘收窄）：
// 名字条字身 13px（FONT_MEOW_TXT 17px × 0.76），墨迹落在 +46..+60，离底缘内轮廓还有 2px；
// 图标让出上方 40px（44 × 40 等比，不拉伸），瓦片尺寸/网格 pitch/卡片尺寸均未改。
constexpr int kAtlasIconLaneH = 40;
constexpr int kAtlasNameInkTop = 47;
constexpr float kAtlasNameScale = 0.85f;

// DrawFittedString 没有显式缩放参数（只有 auto-fit 的 minScale），瓦片短名要固定 0.76 字身，
// 所以这里按它的同一套做法手写：以 (cx, y0) 为缩放原点、在 y0 处画字身顶。
void DrawAtlasShortName(Sexy::Graphics* g, Sexy::ImageFont* fnt, const char16_t* name,
                        int cx, int y0, float scale, const Sexy::Color& col) {
    if (!g || !fnt || !name || !*name) return;
    const std::u16string s(name);
    const int tw = fnt->StringWidth(s);
    if (tw <= 0) return;
    g->PushState();
    g->SetFont(fnt);
    g->SetColor(col);
    g->SetScale(scale, scale, static_cast<float>(cx), static_cast<float>(y0));
    fnt->DrawString(g, s, cx - tw / 2, y0, col);
    g->PopState();
}

} // namespace

// ---- 喵镇图鉴与里程碑（只读手账弹窗）-------------------------------------------
// 数据全部只读：ProfileMgr 现有字段（mLevelStatus / mPlayerName / GetCurrentActiveLevel /
// GetUnlockedBonusCount / GetChapterForLevel）+ MetaDB slice 0xfc（LevelConfig::Load 用的
// 同一张建筑解锁表）。本文件不新增、不写回任何统计字段；没有落盘的"累计收租/建成数"就
// 不摆出来，绝不用假数字凑数。
void MainScreen::DrawAtlasTile(Sexy::Graphics* g, const Sexy::Rect& tile, int bldgType, bool unlocked,
                              const char16_t* shortName) {
    auto* panel = mRes->GetImage("IMAGE_MEOW_PANEL_CREAM");
    if (!panel) return;
    // 浓咖描边 + 暖纸纹瓦片：同一张卡纸先在外扩 2px 处染咖色当轮廓，再叠纸面当底。
    g->SetColorizeImages(true);
    g->SetColor(Sexy::Color(66, 38, 16, unlocked ? 214 : 132));
    DrawNineSliceCard(g, panel, Sexy::Rect(tile.mX - 2, tile.mY - 2, tile.mWidth + 4, tile.mHeight + 4), 20);
    g->SetColorizeImages(false);
    if (unlocked) {
        DrawNineSliceCard(g, panel, tile, 18);
        DrawNineSliceCard(g, panel, tile, 18);
    } else {
        // 未解锁的瓦片压成凉一点的旧纸底 + 整块剪影，读起来是"还没点亮"，不是"图裂了"。
        g->SetColorizeImages(true);
        g->SetColor(Sexy::Color(206, 193, 175, 255));
        DrawNineSliceCard(g, panel, tile, 18);
        DrawNineSliceCard(g, panel, tile, 18);
        g->SetColorizeImages(false);
    }
    auto* icon = MeowburgTheme::Inst().GetHouseImage(mRes, bldgType);
    if (icon && icon->mWidth > 0 && icon->mHeight > 0) {
        // 喵镇的建筑 PNG 都是 256x256，内容包围盒统一落在 (40,52)-(232,226)（下方 225 是落地线）。
        // 缩略时先裁到这张公共包围盒再等比缩放，否则透明留白会把 72px 的瓦片缩成一颗小点。
        const int srcX = std::min(40, std::max(0, icon->mWidth - 1));
        const int srcY = std::min(52, std::max(0, icon->mHeight - 1));
        const int srcW = std::min(192, icon->mWidth - srcX);
        const int srcH = std::min(174, icon->mHeight - srcY);
        if (srcW > 0 && srcH > 0) {
            const Sexy::Rect src(srcX, srcY, srcW, srcH);
            // P0-2：图标让出瓦片底部名字条后的可用高（40px），192:174 等比，不拉伸。
            int ih = std::min(kAtlasIconLaneH, tile.mHeight - 8);
            int iw = std::min(tile.mWidth - 8, static_cast<int>(std::lround(ih * 192.0 / 174.0)));
            ih = static_cast<int>(std::lround(iw * 174.0 / 192.0));
            const Sexy::Rect dst(tile.mX + (tile.mWidth - iw) / 2, tile.mY + 6, iw, ih);
            if (!unlocked) {
                g->SetColorizeImages(true);
                g->SetColor(Sexy::Color(66, 38, 16, 168));
            }
            g->DrawImageStretched(icon, dst, src);
            if (!unlocked) g->SetColorizeImages(false);
        }
    }
    // 图鉴短名条：14px 字身（17 × 0.85），居中落在瓦片内底部。未点亮瓦片的旧纸底经
    // colorize 后只有 L≈0.29（实测 190,173,148），浅咖墨 (96,60,32) 只到 3.06:1；换深咖
    // (46,25,9) 后设计色对照 5.4:1（点亮态暖纸底 12:1），0.85 缩放也不至于把字心冲淡。
    const int nameY = tile.mY + kAtlasNameInkTop +
                      static_cast<int>(std::lround(14.0f * kAtlasNameScale));
    DrawAtlasShortName(g, mRes->GetFont("FONT_MEOW_TXT"), shortName, tile.mX + tile.mWidth / 2,
                       nameY, kAtlasNameScale,
                       unlocked ? Sexy::Color(66, 38, 16, 255) : Sexy::Color(46, 25, 9, 255));
}

void MainScreen::DrawAtlasModal(Sexy::Graphics* g) {
    // 全屏遮罩：小屋场景和右侧果冻盘画在 MainScreen::Draw 里，会被这层压暗；按钮是 widget，
    // 画在本函数之后，所以它们自己在 LayoutWidgets 里带 tint（关闭时逐位还原）。
    g->SetColor(Sexy::Color(20, 12, 6, 150));
    g->FillRect(Sexy::Rect(0, 0, mWidth, 768));

    auto* panel = mRes->GetImage("IMAGE_MEOW_PANEL_CREAM");
    auto* fHdr = mRes->GetFont("FONT_MEOW_HDR");
    auto* fBtn = mRes->GetFont("FONT_MEOW_BTN");
    auto* fTxt = mRes->GetFont("FONT_MEOW_TXT");
    const Sexy::Rect& card = mAtlasCard;
    if (panel && card.mWidth > 0) {
        // 暖纸纹卡纸：先 4px 咖色轮廓，再叠两遍纸面（资产约 88% alpha，单遍会让草地/小屋
        // 透上来，和 credits 弹窗同一个处理）。
        g->SetColorizeImages(true);
        g->SetColor(Sexy::Color(66, 38, 16, 214));
        DrawNineSliceCard(g, panel, Sexy::Rect(card.mX - 4, card.mY - 4, card.mWidth + 8, card.mHeight + 8), 28);
        g->SetColorizeImages(false);
        DrawNineSliceCard(g, panel, card, 26);
        DrawNineSliceCard(g, panel, card, 26);
    }

    auto& prof = ProfileMgr::Inst();
    int cleared = 0, expert = 0;
    for (int i = 0; i < ProfileMgr::TOTAL_LEVELS; ++i) {
        if (prof.mLevelStatus[i] > 0) ++cleared;
        if (prof.mLevelStatus[i] == 2) ++expert;
    }
    auto& db = MetaDB::Inst();
    const int32_t* unlockLv = db.GetIntArray(0xfc);
    // P2-10：分母同源。建筑数 = 解锁表实际长度（上限 = 网格容量 18），不再写死 18。
    const int nBldg = std::min(db.GetArrayLen(0xfc), kAtlasCells);
    const int activeLevel = prof.GetCurrentActiveLevel();
    int unlockedBldg = 0;
    for (int i = 0; i < nBldg; ++i) {
        if (unlockLv && unlockLv[i] <= activeLevel) ++unlockedBldg;
    }
    // 图鉴按「第几关可建」升序排，可建的从左上角开始一格格点亮；只排表内条目，表短于
    // 18 格时尾部留空、不画幽灵格，免得出现「17 格却写 /18 座」的反向不一致。
    int order[kAtlasCells];
    for (int i = 0; i < nBldg; ++i) order[i] = i;
    for (int i = 0; i < nBldg; ++i) {
        int best = i;
        int lb = unlockLv ? unlockLv[order[i]] : 999;
        for (int j = i + 1; j < nBldg; ++j) {
            const int lj = unlockLv ? unlockLv[order[j]] : 999;
            if (lj < lb) { lb = lj; best = j; }
        }
        if (best != i) std::swap(order[i], order[best]);
    }

    const Sexy::Color inkMain(66, 38, 16, 255), inkSoft(118, 74, 38, 255), inkNum(50, 28, 12, 255);
    if (fHdr) {
        g->SetFont(fHdr);
        g->SetColor(inkMain);
        g->DrawFittedString(u"喵镇图鉴 · 里程碑", card.mX + 24, card.mWidth - 48, card.mY + 45, -1, 0, 0.80f);
    }
    // 下一座：读解锁表的下一档，给一句可行动提示（用「点亮/可建」而不是「已解锁」）。
    int nextLockedIdx = -1;
    for (int k = 0; k < nBldg; ++k) {
        if (unlockLv[order[k]] > activeLevel) { nextLockedIdx = order[k]; break; }
    }
    const std::u16string nextLine = (nextLockedIdx >= 0)
        ? (u"下一座建筑：第 " + AsciiU16(std::to_string(unlockLv[nextLockedIdx] + 1)) + u" 关点亮")
        : u"全部建筑都已点亮";
    if (fTxt) {
        g->SetFont(fTxt);
        g->SetColor(inkSoft);
        // P2-7：「已解锁/未解锁」语义不对——图鉴亮的是「按当前进度可建」，每关重算、关内
        // 还能继续买，重玩旧关的玩家不该以为图鉴坏了。文案统一改成「点亮 = 可建」。
        g->DrawFittedString(u"图鉴按当前进度点亮", card.mX + 24, card.mWidth - 48, card.mY + 45, 1, 0, 0.90f);
        g->DrawFittedString(u"亮色 = 当前进度可建 · 暗色 = 未到关", card.mX + 24, card.mWidth - 48, card.mY + 74, -1, 0, 0.92f);
        g->DrawFittedString(nextLine, card.mX + 24, card.mWidth - 48, card.mY + 74, 1, 0, 0.92f);
    }

    // 6 列 x 3 行 = 18 座（瓦片 72 / pitch 80 固定），按「可建关卡」从左到右逐格点亮。
    const int gx = card.mX + 24;
    const int gy = card.mY + 100;
    const int tile = 72, gap = 8;
    for (int k = 0; k < nBldg; ++k) {
        const int bt = order[k] + 1;
        const bool unlocked = (unlockLv[order[k]] <= activeLevel);
        DrawAtlasTile(g, Sexy::Rect(gx + (k % kAtlasCols) * (tile + gap),
                                    gy + (k / kAtlasCols) * (tile + gap), tile, tile),
                      bt, unlocked, kAtlasShortName[order[k]]);
    }

    // 8 条里程碑，两列 x 四行；全部读现有存档字段（累计三项由 ProfileMgr v4 落盘），
    // 没有落盘的指标一条都不编。
    // P2-10：分母全部同源（关 = ProfileMgr::TOTAL_LEVELS，篇 = 总关 - 正篇 32，座 = 解锁表
    // 长度，章 = CHAPTER_THRESHOLDS 档数），不再残留 39 / 7 / 18 / 7 四个字面量。
    auto ratio = [](int v, int total, const char16_t* unit) {
        return AsciiU16(std::to_string(v)) + u" / " + AsciiU16(std::to_string(total)) + u" " + unit;
    };
    // P0-1：满盘时 GetCurrentActiveLevel() 返回 32（正篇 32 关全清），GetChapterForLevel(32)
    // 走番外分支返回 0，+1 就成了 1/7 章；满盘必须钉在最后一章。
    const int chapterNow = (activeLevel >= kStoryLevels) ? kChapterCount
                                                          : (prof.GetChapterForLevel(activeLevel) + 1);
    const std::u16string labels[8] = {
        u"通关进度", u"专家通关", u"番外解锁", u"建筑图鉴",
        u"当前章节", u"累计收租金爪币", u"建成建筑", u"修缮次数"
    };
    const std::u16string values[8] = {
        ratio(cleared, ProfileMgr::TOTAL_LEVELS, u"关"),
        ratio(expert, ProfileMgr::TOTAL_LEVELS, u"关"),
        ratio(prof.GetUnlockedBonusCount(), kBonusLevels, u"篇"),
        ratio(unlockedBldg, nBldg, u"座"),
        ratio(chapterNow, kChapterCount, u"章"),
        WanText(prof.mTotalRentCollected),
        AsciiU16(std::to_string(prof.mTotalHousesBuilt)) + u" 座",
        AsciiU16(std::to_string(prof.mTotalRepairs)) + u" 次"
    };
    // 标签左对齐 / 数值右对齐。列距 284，格内只占 260（标签 130 + 数值 130），留 24px
    // 让左右两列之间始终有空隙（实测最宽标签 119、最宽数值 100.3，都在框内不缩字）。
    for (int i = 0; fTxt && fBtn && i < 8; ++i) {
        const int cellX = card.mX + 24 + (i % 2) * 284;
        const int by = card.mY + 366 + (i / 2) * 30;
        g->SetFont(fTxt);
        g->SetColor(inkSoft);
        g->DrawFittedString(labels[i], cellX, 130, by, -1, 0, 0.90f);
        g->SetFont(fBtn);
        g->SetColor(inkNum);
        g->DrawFittedString(values[i], cellX + 130, 130, by, 1, 0, 0.85f);
    }
}

void MainScreen::Draw(Sexy::Graphics* g) {
    auto& ren = Renderer::Inst();
    const bool meow = MeowburgTheme::Inst().mEnabled;

    if (mShowingCredits) {
        if (meow) {
            DrawMeowburgCredits(g);
        } else {
            ren.DrawCredits(g, mCreditsTick, 1600);
            if (auto* fBtn = mRes->GetFont("FONT_BUTTON")) {
                g->SetFont(fBtn);
                g->SetColor(Sexy::Color(255, 242, 185, 235));
                g->DrawFittedString(u"点击屏幕任意位置返回主菜单", 262, 500, 742, 0, 4, 0.85f);
            }
        }
        return;
    }

    if (meow) {
        DrawMeowburgHome(g);
        // r33/wb23: the two cream tabs used to float on the meadow at 1.54:1. This translucent
        // cocoa plate (drawn from the cream capsule art, so the silhouette matches the pills) is
        // the "deepened outline" that takes the secondary row past 2.0:1. Drawn before the button
        // widgets, so it always stays behind them.
        if (mSecondaryTrayOn && !mShowOptionsModal) {
            if (auto* cream = mRes->GetImage("IMAGE_MEOW_BTN_CREAM")) {
                g->SetColorizeImages(true);
                g->SetColor(Sexy::Color(68, 40, 18, 96));
                DrawHorizontalPill(g, cream, mSecondaryTray);
                g->SetColorizeImages(false);
                g->SetColor(Sexy::Color(255, 255, 255, 255));
            }
        }
        if (mShowAtlasModal) {
            DrawAtlasModal(g);
        } else if (mShowOptionsModal) {
            DrawOptionsModal(g);
        }
        return;
    }

    ren.DrawMainClouds(g);

    if (!mIntroActive) {
        ren.DrawMainMenuScene(g);
        float sp = 80.1f;
        if (mHoverTimer < 120) sp = static_cast<float>(mHoverTimer);
        if (mSlideParam != 1.0f) sp = mSlideParam * 80.1f;
        ren.DrawMainWelcomePanel(g, sp);
        ren.DrawMainLogos(g);
        if (mShowOptionsModal) {
            DrawOptionsModal(g);
        }
        return;
    }

    // Classic Intro animation drawing matching 0x0047da70
    ren.DrawMainSway(g, false);
    auto& db = MetaDB::Inst();
    auto pt5f = db.GetPoint(0x5f);
    auto pt61 = db.GetPoint(0x61);
    auto pt60 = db.GetPoint(0x60);

    if (mTextAlpha != 0) {
        if (auto* shadow = mRes->GetImage("IMAGE_ROADMARK_SHADOW")) {
            g->SetColorizeImages(true);
            g->SetColor(Sexy::Color(255, 255, 255, mTextAlpha));
            g->DrawImage(shadow,
                pt61.x + (pt5f.x - shadow->GetWidth() / 2),
                pt61.y + (pt5f.y - shadow->GetHeight() / 2));
            g->SetColorizeImages(false);
        }
    }

    ren.DrawMainDragon(g);

    if (auto* stone = mRes->GetImage("IMAGE_ROADMARK_STONE")) {
        if (mIntroPhase == 5) {
            g->DrawImageF(stone,
                static_cast<float>(mStoneX - stone->GetWidth() / 2),
                static_cast<float>(mStoneY - stone->GetHeight() / 2));
        } else {
            Sexy::Transform tr;
            tr.Scale(mIntroPhase == 0 ? mStoneScaleY : 1.0f, mStoneScaleY);
            tr.RotateRad(mStoneRot);
            g->DrawImageTransformF(stone, tr, static_cast<float>(mStoneX), static_cast<float>(mStoneY));
        }
    }

    const char* plankIds[4] = {
        "IMAGE_ROADMARK_B1", "IMAGE_ROADMARK_B2", "IMAGE_ROADMARK_B3", "IMAGE_ROADMARK_B4"
    };
    for (int i = 0; i < 4; ++i) {
        if (!mPlanks[i].active) continue;
        if (auto* img = mRes->GetImage(plankIds[i])) {
            g->DrawImageRotatedF(img,
                static_cast<float>(mPlanks[i].x - img->GetWidth() / 2),
                static_cast<float>(mPlanks[i].y - img->GetHeight() / 2),
                mPlanks[i].rot);
        }
    }

    if (mTextAlpha != 0) {
        auto* hdrFont = mRes->GetFont("FONT_HEADER");
        const auto& r28 = db.GetRect(0x28);
        g->SetFont(hdrFont);
        g->SetColor(Sexy::Color(r28.mX, r28.mY, r28.mWidth, mTextAlpha));

        const Sexy::Point* plankOff = db.GetPointArray(0x11b);
        const Sexy::Point* textOff = db.GetPointArray(0x106);
        const std::u16string* labels = db.GetStrArray(0x2d9);
        auto* b1Img = mRes->GetImage("IMAGE_ROADMARK_B1");
        int bw = b1Img ? b1Img->GetWidth() : 280;
        int bh = b1Img ? b1Img->GetHeight() : 84;
        for (int i = 0; i < 4; ++i) {
            if (!labels) break;
            int tx = pt5f.x + ((textOff ? textOff[i].x : 0) - bw / 2) + (plankOff ? plankOff[i].x : 0);
            int ty = pt5f.y + ((textOff ? textOff[i].y : 0) - (bh * 3) / 6) + (plankOff ? plankOff[i].y : 0);
            g->WriteString(labels[i], tx, ty, -1, 0, true);
        }
    }

    if (auto* mush = mRes->GetImage("IMAGE_ROADMARK_MUSHROOM")) {
        g->DrawImage(mush,
            pt60.x + (pt5f.x - mush->GetWidth() / 2),
            pt60.y + (pt5f.y - mush->GetHeight() / 2));
    }

    int panelDelay = db.GetInt(0x9d);
    int panelTick = mSteadyTick - panelDelay;
    if (panelTick >= 0) {
        float sp = panelTick < 120 ? static_cast<float>(panelTick) : 80.1f;
        ren.DrawMainWelcomePanel(g, sp);
        if (mProfileBtn && !mShowOptionsModal) {
            mProfileBtn->mVisible = true;
            auto pt5e = db.GetPoint(0x5e);
            int slideY = (sp != 80.1f) ? static_cast<int>(std::exp(-db.GetFloat(0xd8) * sp) * db.GetInt(0x90)) : 0;
            mProfileBtn->mY = pt5e.y + 150 + slideY;
        }
    }
    ren.DrawMainLogos(g);
}

void MainScreen::DrawOverlay(Sexy::Graphics* g) {
    if (MeowburgTheme::Inst().mEnabled) return;
    if (mShowOptionsModal || mShowingCredits) return;
    EffectsMgr::Inst().DrawLayer(g, 4);
}

void MainScreen::MouseMove(int x, int y) {
    if (!MeowburgTheme::Inst().mEnabled && (mSteadyTick % 3) == 0) {
        EffectsMgr::Inst().SpawnMouseSparkle(static_cast<float>(x), static_cast<float>(y));
    }
}

void MainScreen::MouseDown(int x, int y, int btn) {
    if (btn != 0) return;
    if (mShowAtlasModal) {
        // 手账纸面上只有「收好手账」一个控件；点在纸面外的暗色区域才关闭（和 credits 的
        // "点任意处返回"同一手感，但不会误伤纸面本身）。
        const bool onCard = x >= mAtlasCard.mX && x < mAtlasCard.mX + mAtlasCard.mWidth &&
                            y >= mAtlasCard.mY && y < mAtlasCard.mY + mAtlasCard.mHeight;
        if (!onCard) {
            mApp->mSoundMgr.PlaySound(mRes->GetSound("SOUND_UI_CLICK_WOOD"));
            mShowAtlasModal = false;
            LayoutWidgets();
        }
        return;
    }
    if (mShowingCredits) {
        mApp->mSoundMgr.PlaySound(mRes->GetSound("SOUND_UI_CLICK_WOOD"));
        mShowingCredits = false;
        LayoutWidgets();
        return;
    }
    if (mIntroActive) {
        FinishIntroImmediately();
    }
}

bool MainScreen::KeyDown(int keyCode) {
    if (keyCode == SDLK_ESCAPE) {
        if (mShowingCredits) {
            mShowingCredits = false;
            LayoutWidgets();
            return true;
        } else if (mShowOptionsModal) {
            mShowOptionsModal = false;
            LayoutWidgets();
            return true;
        } else if (mShowAtlasModal) {
            mShowAtlasModal = false;
            LayoutWidgets();
            return true;
        }
    }
    return false;
}

void MainScreen::ButtonDepress(int id) {
    mApp->mSoundMgr.PlaySound(mRes->GetSound("SOUND_UI_CLICK_WOOD"));
    if (id == 1) {
        mApp->ShowMapScreen();
    } else if (id == 8) {
        mApp->StartCustomAILevel(-1);
    } else if (id == 9) {
#if defined(__ANDROID__)
        JNIEnv* env = (JNIEnv*)SDL_AndroidGetJNIEnv();
        if (env) {
            jclass cls = env->FindClass("com/wonderburg/mobile/WonderburgActivity");
            if (cls) {
                jmethodID mid = env->GetStaticMethodID(cls, "requestManualOtaCheck", "()V");
                if (mid) env->CallStaticVoidMethod(cls, mid);
                env->DeleteLocalRef(cls);
            }
            if (env->ExceptionCheck()) env->ExceptionClear();
        }
#else
        if (!mApp->mHeadless) {
            SDL_OpenURL("https://github.com/jackeyloveseven/wonderburg-mobile/releases/latest");
        }
#endif
    } else if (id == 2) {
        mShowOptionsModal = true;
        LayoutWidgets();
    } else if (id == 3) {
        mShowingCredits = true;
        mCreditsTick = 0;
        LayoutWidgets();
    } else if (id == 4) {
        mApp->Quit();
    } else if (id == 6) {
        static const std::u16string meowNames[4] = {u"喵镇长", u"团子铲屎官", u"布丁建筑师", u"橘猫大工匠"};
        static const std::u16string classicNames[4] = {u"艾丽莎", u"皇家建筑师", u"奇迹镇长", u"建造大师"};
        mMayorNameIdx = (mMayorNameIdx + 1) % 4;
        ProfileMgr::Inst().mPlayerName = MeowburgTheme::Inst().mEnabled ? meowNames[mMayorNameIdx] : classicNames[mMayorNameIdx];
        ProfileMgr::Inst().Save(mApp->mHeadless);
    } else if (id == 7) {
        MeowburgTheme::Inst().mEnabled = !MeowburgTheme::Inst().mEnabled;
        ProfileMgr::Inst().mMeowburgTheme = MeowburgTheme::Inst().mEnabled;
        if (MeowburgTheme::Inst().mEnabled && ProfileMgr::Inst().mPlayerName == u"玩家") {
            ProfileMgr::Inst().mPlayerName = u"喵镇长";
        }
        ProfileMgr::Inst().Save(mApp->mHeadless);
        mApp->ShowMainScreen(false, false);
    } else if (id == 21) {
        bool nextOn = !(mApp->mSoundMgr.mMusicVolume > 0.05f);
        mApp->mSoundMgr.SetMusicVolume(nextOn ? 0.8f : 0.0f);
        ProfileMgr::Inst().mMusicEnabled = nextOn;
        ProfileMgr::Inst().Save(mApp->mHeadless);
        RefreshOptionLabels();
    } else if (id == 22) {
        bool nextOn = !(mApp->mSoundMgr.mSfxVolume > 0.05f);
        mApp->mSoundMgr.SetSfxVolume(nextOn ? 1.0f : 0.0f);
        ProfileMgr::Inst().mSfxEnabled = nextOn;
        ProfileMgr::Inst().Save(mApp->mHeadless);
        RefreshOptionLabels();
    } else if (id == 23) {
        mApp->mGameSpeedMul = (mApp->mGameSpeedMul == 1) ? 2 : (mApp->mGameSpeedMul == 2 ? 3 : 1);
        ProfileMgr::Inst().mGameSpeedMul = mApp->mGameSpeedMul;
        ProfileMgr::Inst().Save(mApp->mHeadless);
        RefreshOptionLabels();
    } else if (id == 26) {
        mShowingCredits = false;
        LayoutWidgets();
    } else if (id == 25) {
        auto& prof = ProfileMgr::Inst();
        prof.mShakeEnabled = !prof.mShakeEnabled;
        MeowburgTheme::Inst().mShakeEnabled = prof.mShakeEnabled;
        if (!prof.mShakeEnabled) MeowburgTheme::Inst().mShakeTrauma = 0.0f;
        prof.Save(mApp->mHeadless);
        RefreshOptionLabels();
    } else if (id == 24) {
        mShowOptionsModal = false;
        LayoutWidgets();
    } else if (id == 27) {
        // 只读手账：打开时不影响任何存档/关卡状态，纯展示。
        if (!MeowburgTheme::Inst().mEnabled) return;
        mShowAtlasModal = true;
        mShowOptionsModal = false;
        LayoutWidgets();
    } else if (id == 28) {
        mShowAtlasModal = false;
        LayoutWidgets();
    }
}

} // namespace Game

#include "WonderburgApp.h"
#include "MeowburgTheme.h"
#include "MetaDB.h"
#include "ProfileMgr.h"
#include "QaSuite.h"
#include "EffectsMgr.h"
#include "Renderer.h"
#include "MainScreen.h"
#include "MapScreen.h"
#include "Board.h"
#include "ComicsScreen.h"
#include "TownGen.h"
#include <SDL.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace {

// One-frame "喵镇加载中..." capsule. MeowburgTheme::LoadAssets() has already loaded the
// pill art and the meow font before the classic group is deferred, so this needs no classic
// assets; it is drawn on top of the outgoing screen while the load runs, then removed.
class ClassicLoadHintWidget : public Sexy::Widget {
public:
    Sexy::ResourceManager* mRes = nullptr;

    void Draw(Sexy::Graphics* g) override {
        if (!g || !mRes) return;
        const int W = Sexy::Graphics::sCanvasW;
        const int H = Sexy::Graphics::sCanvasH;
        if (W <= 0 || H <= 0) return;
        g->SetColorizeImages(false);
        g->SetColor(Sexy::Color(22, 16, 10, 168));
        g->FillRect(Sexy::Rect(0, 0, W, H));

        const int pw = std::min(420, std::max(180, W - 40));
        const int ph = 68;
        const int px = (W - pw) / 2;
        const int py = (H - ph) / 2;
        g->SetColor(Sexy::Color::White);
        if (Sexy::Image* pill = mRes->GetImage("IMAGE_MEOW_PILL_HUD")) {
            // Same 3-slice rule as MeowburgTheme's DrawPill3Slice, keeps the caps undistorted.
            const int iw = pill->mWidth, ih = pill->mHeight;
            const int srcCap = std::min(ih / 2, iw / 2);
            const int dstCap = std::min(ph / 2, pw / 2);
            const int dstMid = std::max(0, pw - dstCap * 2);
            const int srcMid = std::max(1, iw - srcCap * 2);
            if (dstMid > 0) {
                g->DrawImageStretched(pill, Sexy::Rect(px + dstCap - 1, py, dstMid + 2, ph),
                                      Sexy::Rect(srcCap, 0, srcMid, ih));
            }
            g->DrawImageStretched(pill, Sexy::Rect(px, py, dstCap, ph), Sexy::Rect(0, 0, srcCap, ih));
            g->DrawImageStretched(pill, Sexy::Rect(px + pw - dstCap, py, dstCap, ph),
                                  Sexy::Rect(iw - srcCap, 0, srcCap, ih));
        } else {
            g->SetColor(Sexy::Color(255, 236, 186, 240));
            g->FillRect(Sexy::Rect(px, py, pw, ph));
        }

        Sexy::ImageFont* fnt = mRes->GetFont("FONT_MEOW_BTN");
        if (!fnt) fnt = mRes->GetFont("FONT_BUTTON");
        if (fnt) {
            const std::u16string label = u"喵镇加载中...";
            const int tw = fnt->StringWidth(label);
            const int ascent = fnt->GetAscent();
            g->SetFont(fnt);
            g->SetColor(Sexy::Color(74, 46, 22, 255));
            g->DrawString(label, px + (pw - tw) / 2, py + (ph + ascent) / 2 - 6);
        }
    }
};

// Desk painter for the wide story page (meow theme). The story sheet itself is a fixed
// 1024x768 print (ComicsScreen::Draw uses absolute 1024 coords and the COMICS_* art is 4:3),
// so on 20:9 the sheet stays 1024 wide and is merely centred in a 1706x768 canvas. This widget
// sits UNDER ComicsScreen and paints the canvas around the sheet: the same warm desk felt that
// ComicsScreen fills the sheet with, a dark-wood grain tiled from the journal's own dock paper
// (meowburg/ui_dock_bg.png), grain that fades out over the last 56px before the sheet so the
// seam has zero colour step, and a soft screen-edge vignette. Before this, the leftover 341px
// on each side were two SDL letterbox wings painted from the title-screen money-tab art
// stretched into vertical planks plus a leather trim line at each seam - it read as half a
// screen. Now it reads as one long table with a paper pasted on it.
class ComicsDeskWings : public Sexy::Widget {
public:
    explicit ComicsDeskWings(Game::WonderburgApp* app) : mApp(app) {}

    void Draw(Sexy::Graphics* g) override {
        if (!g || !mApp) return;
        const int W = mApp->mLogicalW;
        const int H = Sexy::SexyAppBase::LOGICAL_H;
        const int sheetX = (W - Sexy::SexyAppBase::LOGICAL_W) / 2;
        if (sheetX <= 0 || W <= 0 || H <= 0) return;

        // Desk felt: identical to the colour ComicsScreen fills the sheet with, so the two
        // halves meet at a zero delta instead of at the old trim seam.
        g->SetColorizeImages(false);
        g->SetColor(Sexy::Color(54, 37, 23, 255));
        g->FillRect(Sexy::Rect(0, 0, W, H));

        // Grain at native size (512x192 dock paper, cream with paw marks), colour-modulated to
        // a dark warm wood and laid at low alpha so it stays a few luminance points above the
        // felt: texture without turning the wings into a second, brighter surface.
        if (Sexy::Image* grain = mApp->mResourceMgr.GetImage("IMAGE_MEOW_UI_DOCK_BG")) {
            const int gw = std::max(1, grain->mWidth);
            const int gh = std::max(1, grain->mHeight);
            g->SetColorizeImages(true);
            g->SetColor(Sexy::Color(150, 124, 96, 78));
            // Stagger every other row by half a tile so the 512x192 tiles don't line up into a
            // visible wallpaper grid; it reads as staggered boards instead.
            int row = 0;
            for (int y = 0; y < H; y += gh, ++row) {
                const int xoff = (row & 1) ? -(gw / 2) : 0;
                for (int x = xoff; x < W; x += gw) {
                    g->DrawImage(grain, x, y);
                }
            }
            g->SetColorizeImages(false);
        }

        // Grain fade-out over the 56px next to the sheet (the closing 7px step is painted with
        // the opaque felt colour, which makes the sheet edge itself seamless). Integer maths
        // keeps it exact at every canvas width.
        const int fade = 56;
        for (int i = 0; i < fade; i += 7) {
            const int a = 255 - (255 * i) / fade;
            g->SetColor(Sexy::Color(54, 37, 23, a));
            g->FillRect(Sexy::Rect(sheetX - i - 7, 0, 7, H));
            g->FillRect(Sexy::Rect(sheetX + Sexy::SexyAppBase::LOGICAL_W + i, 0, 7, H));
        }

        // Screen-edge vignette (8 steps of 8px, up to ~18% darkening at the very edge) so the
        // letterbox edge fades instead of ending on a hard line.
        for (int i = 0; i < 64; i += 8) {
            const int a = 34 - (34 * i) / 64;
            g->SetColor(Sexy::Color(16, 10, 6, a));
            g->FillRect(Sexy::Rect(i, 0, 8, H));
            g->FillRect(Sexy::Rect(W - i - 8, 0, 8, H));
        }
        g->SetColorizeImages(false);
    }

private:
    Game::WonderburgApp* mApp = nullptr;
};

// Runs the pending classic load, then the queued transition, keeping the hint widget on
// screen for the frame that is presented while the load runs.
void QueueTransitionWithClassicLoad(Game::WonderburgApp* app, std::function<void()> fn) {
    if (app->mClassicLoadTask && !app->mClassicLoadDone) {
        auto* hint = new ClassicLoadHintWidget();
        hint->mRes = &app->mResourceMgr;
        hint->Resize(0, 0, Sexy::Graphics::sCanvasW, Sexy::Graphics::sCanvasH);
        app->mWidgetMgr.AddWidget(hint);
        auto task = app->mClassicLoadTask;
        app->mPendingTransition = [app, task, fn, hint]() {
            task();
            app->mClassicLoadTask = nullptr;
            app->mWidgetMgr.RemoveWidget(hint);
            delete hint;
            fn();
        };
        return;
    }
    app->mPendingTransition = std::move(fn);
}

} // namespace

namespace Game {

WonderburgApp::~WonderburgApp() {
    if (mMainScreen) {
        mWidgetMgr.RemoveWidget(mMainScreen);
        delete mMainScreen;
        mMainScreen = nullptr;
    }
    if (mMapScreen) {
        mWidgetMgr.RemoveWidget(mMapScreen);
        delete mMapScreen;
        mMapScreen = nullptr;
    }
    if (mBoard) {
        mWidgetMgr.RemoveWidget(mBoard);
        delete mBoard;
        mBoard = nullptr;
    }
    if (mComicsScreen) {
        mWidgetMgr.RemoveWidget(mComicsScreen);
        delete mComicsScreen;
        mComicsScreen = nullptr;
    }
}

void WonderburgApp::OnInitDone() {
    // --timeload prints where the ~1.35s startup actually goes.
    const Uint64 tStart = SDL_GetTicks64();
    Uint64 tMark = tStart;
    auto mark = [&](const char* what) {
        if (!mTimeLoad) return;
        const Uint64 now = SDL_GetTicks64();
        std::printf("LOAD %-22s +%4llums (total %4llums)\n", what,
                    (unsigned long long)(now - tMark), (unsigned long long)(now - tStart));
        tMark = now;
    };
    MetaDB::Inst().Load("Project_en.met");
    mark("metadb");
    auto& prof = ProfileMgr::Inst();
    prof.Load(mHeadless);
    mark("profile");
    if (mUnlockChapter >= 0) {
        prof.SetChapterProgress(mUnlockChapter);
    }
    mGameSpeedMul = std::clamp(prof.mGameSpeedMul, 1, 3);
    MeowburgTheme::Inst().mShakeEnabled = prof.mShakeEnabled;
    mSoundMgr.SetMusicVolume(prof.mMusicEnabled ? 0.8f : 0.0f);
    mSoundMgr.SetSfxVolume(prof.mSfxEnabled ? 1.0f : 0.0f);

    mResourceMgr.ParseResourcesFile("Properties/resources.xml");
    mark("resources.xml");
    mResourceMgr.LoadGroup("Init");
    mark("group Init");
    mResourceMgr.LoadGroup("Logo");
    mResourceMgr.LoadGroup("SplashScreen");
    mark("group Logo+Splash");
    mResourceMgr.LoadGroup("TitleScreen");
    mark("group Title");
    // The effective theme must be known before the defer decision below: the classic title
    // screen does use the "Game" group (MainBG, menu buttons), so --classic / profile-classic
    // stays on the eager path. Previously this block ran after the decision and the old
    // frame-2 deferral masked that ordering; loading at first use would never fire on a
    // screen that has no transition, leaving the classic menu without its art.
#if defined(__ANDROID__)
    MeowburgTheme::Inst().mEnabled = true;
    prof.mMeowburgTheme = true;
#else
    if (mThemeArg == -1) MeowburgTheme::Inst().mEnabled = false;
    else if (mThemeArg == 1) MeowburgTheme::Inst().mEnabled = true;
    else MeowburgTheme::Inst().mEnabled = prof.mMeowburgTheme;
#endif

    // --faststart: the meow title screen only needs the meow assets, so the classic "Game"
    // group (65% of startup) is loaded right after the first presented frame instead of before
    // it. EffectsMgr/Renderer read images from that group, so they init with it.
    // Now default-on for the meow title screen: measured first-frame time dropped 2812ms -> 1146ms
    // (-59%) and headless screenshots stayed pixel-identical. --eagerstart keeps the old order for
    // A/B measurement; --faststart forces the deferral for any screen.
    const bool deferClassicGame =
        !mEagerStart && MeowburgTheme::Inst().mEnabled && (mStartScreen == "main" || mFastStart);
    if (!deferClassicGame) {
        mResourceMgr.LoadGroup("Game");
        mark("group Game");
    }

    if (!deferClassicGame) {
        EffectsMgr::Inst().Init(&mResourceMgr);
        Renderer::Inst().Init(&mResourceMgr);
        mark("effects+renderer");
    }

    MeowburgTheme::Inst().LoadAssets(&mResourceMgr);
    mark("meow assets");
    MeowburgTheme::Inst().LoadSounds(&mSoundMgr);
    mark("meow sounds");

    if (mStartScreen == "map") {
        ShowMapScreen();
    } else if (mStartScreen == "board") {
        StartLevel(mStartLevel, mSkipTutorial);
    } else if (mStartScreen == "comics") {
        ShowComicsScreen(mStartLevel, -1);
    } else {
        ShowMainScreen(false, true);
    }
    if (deferClassicGame) {
        // --timeload P0 on the old frame-2 deferral: group Game 1151-1176ms, EffectsMgr 0ms,
        // Renderer 0ms. One LoadGroup call caused the whole hitch, so slicing it over frames
        // would not help; on the main screen it now runs at first use instead (map/comics/
        // board/classic-theme transition) with a HUD capsule as the loading hint.
        std::function<void()> loadClassic = [this]() {
            const Uint64 t0 = SDL_GetTicks64();
            mResourceMgr.LoadGroup("Game");
            const Uint64 t1 = SDL_GetTicks64();
            EffectsMgr::Inst().Init(&mResourceMgr);
            const Uint64 t2 = SDL_GetTicks64();
            Renderer::Inst().Init(&mResourceMgr);
            const Uint64 t3 = SDL_GetTicks64();
            mClassicLoadDone = true;
            if (mTimeLoad) {
                std::printf("LOAD classic-at-use groupGame=%llums effects=%llums renderer=%llums total=%llums (since start %llums)\n",
                            (unsigned long long)(t1 - t0), (unsigned long long)(t2 - t1),
                            (unsigned long long)(t3 - t2), (unsigned long long)(t3 - t0),
                            (unsigned long long)t3);
                std::fflush(stdout);
            }
        };
        if (mStartScreen == "main") {
            mClassicLoadTask = std::move(loadClassic);
        } else {
            mDeferredInit = std::move(loadClassic); // --faststart on other screens: keep frame-2 A/B
        }
    }
    mark("first screen");
    mInInit = false;
}

// The desk painter is not a member, so it is found by type in the widget manager (it is the
// only ComicsDeskWings instance and every screen change goes through ClearActiveScreens).
static void ClearDeskPainters(Sexy::WidgetManager& wm) {
    auto copy = wm.mWidgets;
    for (Sexy::Widget* w : copy) {
        if (auto* desk = dynamic_cast<ComicsDeskWings*>(w)) {
            wm.RemoveWidget(desk);
            delete desk;
        }
    }
}

static bool HasDeskPainter(Sexy::WidgetManager& wm) {
    for (Sexy::Widget* w : wm.mWidgets) {
        if (dynamic_cast<ComicsDeskWings*>(w)) return true;
    }
    return false;
}

static void ClearActiveScreens(WonderburgApp* app) {
    ClearDeskPainters(app->mWidgetMgr);
    if (app->mMainScreen) { app->mWidgetMgr.RemoveWidget(app->mMainScreen); delete app->mMainScreen; app->mMainScreen = nullptr; }
    if (app->mMapScreen) { app->mWidgetMgr.RemoveWidget(app->mMapScreen); delete app->mMapScreen; app->mMapScreen = nullptr; }
    if (app->mBoard) { app->mWidgetMgr.RemoveWidget(app->mBoard); delete app->mBoard; app->mBoard = nullptr; }
    if (app->mComicsScreen) { app->mWidgetMgr.RemoveWidget(app->mComicsScreen); delete app->mComicsScreen; app->mComicsScreen = nullptr; }
}

void WonderburgApp::ShowMainScreen(bool fadeIn, bool playIntro) {
    auto fn = [this, fadeIn, playIntro]() {
        ClearActiveScreens(this);
        SetLogicalWidth(MeowburgTheme::Inst().mEnabled ? GetDesiredBoardWidth() : LOGICAL_W);
        mMainScreen = new MainScreen(this);
        mMainScreen->InitIntro(fadeIn, playIntro);
        mWidgetMgr.AddWidget(mMainScreen);
        mSoundMgr.PlayMusic("Music/Menu.ogg", true);
    };
    if (mInInit) fn();
    else QueueTransitionWithClassicLoad(this, std::move(fn));
}

void WonderburgApp::ShowMapScreen() {
    auto fn = [this]() {
        ClearActiveScreens(this);
        SetLogicalWidth(MeowburgTheme::Inst().mEnabled ? GetDesiredBoardWidth() : LOGICAL_W);
        mMapScreen = new MapScreen(this);
        mWidgetMgr.AddWidget(mMapScreen);
        mSoundMgr.PlayMusic("Music/Menu.ogg", true);
    };
    if (mInInit) fn();
    else QueueTransitionWithClassicLoad(this, std::move(fn));
}

void WonderburgApp::ShowComicsScreen(int comicIdx, int nextLevelIdx) {
    auto fn = [this, comicIdx, nextLevelIdx]() {
        ClearActiveScreens(this);
        // Meow theme: same wide canvas as the board/map (1706x768 on 20:9) instead of a 1024
        // island between two letterbox wings. The story sheet keeps its fixed 1024x768 print
        // and is centred by widget offset (WidgetManager translates widget draws), so
        // ComicsScreen::Draw needs no coordinate changes; ComicsDeskWings paints the desk
        // around it. Classic keeps the old 1024 canvas and the SDL wings untouched.
        SetLogicalWidth(MeowburgTheme::Inst().mEnabled ? GetDesiredBoardWidth() : LOGICAL_W);
        const int sheetX = (mLogicalW - LOGICAL_W) / 2;
        if (sheetX > 0) {
            auto* desk = new ComicsDeskWings(this);
            desk->Resize(0, 0, mLogicalW, LOGICAL_H);
            mWidgetMgr.AddWidget(desk);
        }
        mComicsScreen = new ComicsScreen(this, comicIdx, nextLevelIdx);
        if (sheetX > 0) mComicsScreen->Resize(sheetX, 0, LOGICAL_W, LOGICAL_H);
        mWidgetMgr.AddWidget(mComicsScreen);
    };
    if (mInInit) fn();
    else QueueTransitionWithClassicLoad(this, std::move(fn));
}

void WonderburgApp::StartLevel(int levelIdx, bool skipTutorial) {
    auto fn = [this, levelIdx, skipTutorial]() {
        ClearActiveScreens(this);
        SetLogicalWidth(GetDesiredBoardWidth());
        mBoard = new Board(this, levelIdx, skipTutorial);
        mWidgetMgr.AddWidget(mBoard);
    };
    if (mInInit) fn();
    else QueueTransitionWithClassicLoad(this, std::move(fn));
}

void WonderburgApp::StartCustomAILevel(int seed) {
    auto fn = [this, seed]() {
        ClearActiveScreens(this);
        SetLogicalWidth(GetDesiredBoardWidth());
        std::u16string title;
        LevelConfig cfg = MeowburgTheme::Inst().GenerateVerifiedAILevel(seed, title);
        MeowburgTheme::Inst().mIsCustomAILevel = true;
        MeowburgTheme::Inst().mCustomLevelTitle = title;
        // Mission 1: the generator picks a season from the seed; bind the level's weather to it so
        // the title card's season suffix and the HUD weather chip agree instead of drifting apart.
        // SetWeather(..., keepAuto=false) pins it for the level; the 26 s auto cycle would otherwise
        // immediately walk the seed's weather away.
        {
            const int season = MeowburgTheme::Inst().mCustomLevelSeason;
            if (season >= 0) MeowburgTheme::Inst().SetWeather(static_cast<CatWeatherType>(season), false, true);
        }
        mBoard = new Board(this, cfg.levelIdx, true, &cfg);
        mWidgetMgr.AddWidget(mBoard);
        {
            const int season = MeowburgTheme::Inst().mCustomLevelSeason;
            if (season >= 0) {
                MeowburgTheme::Inst().SetWeather(static_cast<CatWeatherType>(season), false, true);
                MeowburgTheme::Inst().WarmupWeather(GameLogic::Inst(), 2.5f);
            }
        }
    };
    if (mInInit) fn();
    else QueueTransitionWithClassicLoad(this, std::move(fn));
}

void WonderburgApp::OnWindowResized() {
    if (mBoard) {
        int w = GetDesiredBoardWidth();
        if (w != mLogicalW) {
            SetLogicalWidth(w);
            mBoard->OnViewportChanged(mLogicalW);
        }
    } else if (MeowburgTheme::Inst().mEnabled && (mMainScreen || mMapScreen)) {
        int w = GetDesiredBoardWidth();
        if (w != mLogicalW) {
            SetLogicalWidth(w);
            if (mMainScreen) mMainScreen->OnViewportChanged(mLogicalW);
            if (mMapScreen) mMapScreen->OnViewportChanged(mLogicalW);
        }
    } else if (MeowburgTheme::Inst().mEnabled && mComicsScreen) {
        // Story page: re-centre the fixed 1024 sheet on the new canvas and keep the desk painter
        // in place. 「跳过」 is re-parked through ComicsScreen's own layout entry (one
        // paper-relative rule), so the resize path shares the constructor's rule.
        const int w = GetDesiredBoardWidth();
        if (w != mLogicalW) {
            SetLogicalWidth(w);
            const int sheetX = (mLogicalW - LOGICAL_W) / 2;
            if (sheetX > 0 && !HasDeskPainter(mWidgetMgr)) {
                auto* desk = new ComicsDeskWings(this);
                desk->Resize(0, 0, mLogicalW, LOGICAL_H);
                mWidgetMgr.AddWidget(desk);
                mWidgetMgr.BringToFront(mComicsScreen); // desk must stay under the sheet
                // The desk is appended last, so on this grow-drag frame it would paint over the
                // CTA band; lift 「跳过」 back above it (same order the startup path creates).
                if (mComicsScreen->mSkipBtn) mWidgetMgr.BringToFront(mComicsScreen->mSkipBtn);
            }
            mComicsScreen->Resize(sheetX, 0, LOGICAL_W, LOGICAL_H);
            mComicsScreen->LayoutSkipButton();
        }
    }
}

void WonderburgApp::OnZoomInput(float delta, float anchorX, float anchorY) {
    // 锚点是两指中点的逻辑坐标（事件层换算好传进来），Board 负责让锚点下的世界点不动。
    if (mBoard) mBoard->ApplyPinchZoomAt((int)std::lround(anchorX), (int)std::lround(anchorY), delta);
}

void WonderburgApp::OnMultiTouchCancelDrag() {
    if (mBoard) {
        mBoard->mMapPointerDown = false;
        mBoard->mIsDraggingMap = false;
    }
}

void WonderburgApp::OnDrawSideWings(int outW, int outH, float offX, float dstW, float scale) {
    if (mLogicalW > LOGICAL_W || !mBoard || !mRenderer) return;
    auto& gl = GameLogic::Inst();
    Sexy::Graphics g(mRenderer);
    g.ClearClipRect();

    // Left Wing: 4 vertical tab shortcut cards + Speed Toggle (1x/2x/3x)
    const char* tabIds[4] = {
        "IMAGE_BTNTAB_MG", "IMAGE_BTNTAB_SPELLS", "IMAGE_BTNTAB_MATERIALS", "IMAGE_BTNTAB_BLUEPRINTS"
    };
    int wingW = static_cast<int>(offX);
    int pad = std::max(8, (int)(10.0f * scale));
    int cardW = std::min(wingW - pad * 2, (int)(86.0f * scale));
    int cardH = (int)(cardW * 1.12f);
    int startX = (wingW - cardW) / 2;
    int startY = std::max(24, (int)(32.0f * scale));
    int gap = std::max(8, (int)(12.0f * scale));

    int nTabs = (gl.mConfig.levelIdx == 0) ? 3 : 4;
    int activeIdx = -1;
    if (gl.mActiveTab == BottomTab::GOALS) activeIdx = 0;
    else if (gl.mActiveTab == BottomTab::SPELLS) activeIdx = 1;
    else if (gl.mActiveTab == BottomTab::MATERIALS) activeIdx = 2;
    else if (gl.mActiveTab == BottomTab::BLUEPRINTS) activeIdx = 3;

    for (int i = 0; i < nTabs; ++i) {
        int cy = startY + i * (cardH + gap);
        if (i == activeIdx) {
            g.SetColor(Sexy::Color(255, 225, 95, 190));
            g.FillRect(Sexy::Rect(startX - 4, cy - 4, cardW + 8, cardH + 8));
        }
        if (Sexy::Image* img = mResourceMgr.GetImage(tabIds[i])) {
            g.DrawImageStretched(img, Sexy::Rect(startX, cy, cardW, cardH),
                                 Sexy::Rect(0, 0, img->mWidth, img->mHeight));
        }
        // Live badge under each card. The wing cards were pure icon tiles, so the whole
        // strip read as decoration rather than information.
        if (Sexy::ImageFont* fntB = mResourceMgr.GetFont("FONT_MEOW_TXT")) {
            std::u16string badge;
            switch (i) {
                case 0: {
                    int done = 0, total = 0;
                    for (const auto& gs : gl.mGoals) {
                        if (gs.hidden) continue;
                        ++total;
                        if (gs.completed) ++done;
                    }
                    badge = Sexy::Utf8ToU16(std::to_string(done)) + u"/" + Sexy::Utf8ToU16(std::to_string(total));
                    break;
                }
                case 1:
                    badge = Sexy::Utf8ToU16(std::to_string(gl.mFreeWorkers)) + u"/" + Sexy::Utf8ToU16(std::to_string(gl.mTotalWorkers));
                    break;
                case 2:
                    badge = Sexy::Utf8ToU16(std::to_string(gl.mWood));
                    break;
                default: {
                    int unl = 0;
                    for (int k = 1; k <= 18; ++k) if (gl.mUnlockedBlueprints[k]) ++unl;
                    badge = Sexy::Utf8ToU16(std::to_string(unl)) + u"/18";
                    break;
                }
            }
            int by = cy + cardH - 6;
            int bh2 = std::max(18, (int)(20.0f * scale));
            g.SetColor(Sexy::Color(52, 34, 20, 205));
            g.FillRect(Sexy::Rect(startX + 4, by - bh2 + 4, cardW - 8, bh2));
            g.SetFont(fntB);
            g.SetColor(Sexy::Color(255, 236, 186, 255));
            g.DrawFittedString(badge, startX + 6, cardW - 12, by - 2, 0, 2, 0.60f);
        }
    }

    // Bottom of Left Wing: Speed toggle pill (1x / 2x / 3x)
    int spdH = std::max(38, (int)(44.0f * scale));
    int spdY = outH - spdH - std::max(22, (int)(26.0f * scale));
    g.SetColor(Sexy::Color(255, 210, 90, 220));
    g.FillRect(Sexy::Rect(startX - 2, spdY - 2, cardW + 4, spdH + 4));
    g.SetColor(mGameSpeedMul > 1 ? Sexy::Color(46, 130, 56, 255) : Sexy::Color(86, 58, 34, 255));
    g.FillRect(Sexy::Rect(startX, spdY, cardW, spdH));
    if (Sexy::ImageFont* fnt = mResourceMgr.GetFont("FONT_BUTTON")) {
        g.SetFont(fnt);
        std::u16string spTxt = (mGameSpeedMul == 1) ? u"1x 速度" : (mGameSpeedMul == 2 ? u"2x 加速" : u"3x 极速");
        g.SetColor(Sexy::Color(255, 248, 200, 255));
        g.DrawFittedString(spTxt, startX, cardW, spdY + spdH / 2 + fnt->GetAscent() / 2 - 2, 0, 4, 0.55f);
    }

    // Right Wing: Menu + Skip Tutorial + Quick Status Card
    int rx0 = static_cast<int>(offX + dstW);
    int rWingW = std::max(1, outW - rx0);
    int rBtnW = std::min(rWingW - pad * 2, (int)(110.0f * scale));
    int rBtnX = rx0 + (rWingW - rBtnW) / 2;
    int rBtnH = std::max(40, (int)(46.0f * scale));

    if (Sexy::Image* menuImg = mResourceMgr.GetImage("IMAGE_MENU_BUTTON")) {
        g.DrawImageStretched(menuImg, Sexy::Rect(rBtnX, startY, rBtnW, rBtnH),
                             Sexy::Rect(0, 0, menuImg->GetCelWidth(), menuImg->GetCelHeight()));
    }
    if (Sexy::ImageFont* fnt = mResourceMgr.GetFont("FONT_BUTTON")) {
        g.SetFont(fnt);
        g.SetColor(Sexy::Color(255, 248, 210, 255));
        g.DrawFittedString(u"菜单", rBtnX, rBtnW, startY + rBtnH / 2 + fnt->GetAscent() / 2 - 4, 0, 4, 0.65f);
    }

    if (gl.mTutorial.active) {
        int skY = startY + rBtnH + gap;
        if (Sexy::Image* skImg = mResourceMgr.GetImage("IMAGE_DIALOG_BUTTON_NORMAL")) {
            g.DrawImageStretched(skImg, Sexy::Rect(rBtnX, skY, rBtnW, rBtnH),
                                 Sexy::Rect(0, 0, skImg->mWidth, skImg->mHeight));
        }
        if (Sexy::ImageFont* fnt = mResourceMgr.GetFont("FONT_BUTTON")) {
            g.SetFont(fnt);
            g.SetColor(Sexy::Color(60, 35, 15, 255));
            g.DrawFittedString(u"跳过引导", rBtnX, rBtnW, skY + rBtnH / 2 + fnt->GetAscent() / 2 - 2, 0, 6, 0.55f);
        }
    }

    // Bottom of Right Wing: Quick Action (Repair / Upgrade / Buy if plot selected, else Rent info)
    if (gl.mSelectedPlot >= 0 && gl.mSelectedPlot < (int)gl.mPlots.size()) {
        const auto& p = gl.mPlots[gl.mSelectedPlot];
        int qY = outH - rBtnH - std::max(22, (int)(26.0f * scale));
        std::u16string qLbl;
        Sexy::Color qCol(72, 118, 52, 255);
        if (!p.isOwned) {
            qLbl = u"购买地产";
            qCol = Sexy::Color(48, 128, 72, 255);
        } else if (p.isBroken && p.jobType == PlotJobType::NONE) {
            qLbl = u"一键修理";
            qCol = Sexy::Color(186, 86, 36, 255);
        } else if (p.buildingType >= 1 && p.buildingType <= 6 && p.jobType == PlotJobType::NONE &&
                   p.upgradeLevel < gl.GetMaxUpgradeLevel(p)) {
            qLbl = u"快速升级";
            qCol = Sexy::Color(62, 112, 168, 255);
        }
        if (!qLbl.empty()) {
            g.SetColor(Sexy::Color(255, 225, 120, 220));
            g.FillRect(Sexy::Rect(rBtnX - 2, qY - 2, rBtnW + 4, rBtnH + 4));
            g.SetColor(qCol);
            g.FillRect(Sexy::Rect(rBtnX, qY, rBtnW, rBtnH));
            if (Sexy::ImageFont* fnt = mResourceMgr.GetFont("FONT_BUTTON")) {
                g.SetFont(fnt);
                g.SetColor(Sexy::Color::White);
                g.DrawFittedString(qLbl, rBtnX, rBtnW, qY + rBtnH / 2 + fnt->GetAscent() / 2 - 2, 0, 4, 0.55f);
            }
        }
    }
}

bool WonderburgApp::OnSideWingClick(bool isRightWing, int wx, int wy, int outW, int outH, float offX, float dstW, float scale) {
    if (!mBoard) return false;
    auto& gl = GameLogic::Inst();
    int wingW = static_cast<int>(offX);
    int pad = std::max(8, (int)(10.0f * scale));
    int cardW = std::min(wingW - pad * 2, (int)(86.0f * scale));
    int cardH = (int)(cardW * 1.12f);
    int startX = (wingW - cardW) / 2;
    int startY = std::max(24, (int)(32.0f * scale));
    int gap = std::max(8, (int)(12.0f * scale));

    if (!isRightWing) {
        int nTabs = (gl.mConfig.levelIdx == 0) ? 3 : 4;
        for (int i = 0; i < nTabs; ++i) {
            int cy = startY + i * (cardH + gap);
            if (wx >= startX && wx <= startX + cardW && wy >= cy && wy <= cy + cardH) {
                gl.SetTab((BottomTab)i);
                gl.PlaySfx("SOUND_UI_CLICK_TAB_BUTTON");
                mBoard->UpdateTabPositions();
                mBoard->RebuildActionButtons();
                return true;
            }
        }
        int spdH = std::max(38, (int)(44.0f * scale));
        int spdY = outH - spdH - std::max(22, (int)(26.0f * scale));
        if (wx >= startX && wx <= startX + cardW && wy >= spdY && wy <= spdY + spdH) {
            mGameSpeedMul = (mGameSpeedMul == 1) ? 2 : (mGameSpeedMul == 2 ? 3 : 1);
            gl.PlaySfx("SOUND_UI_CLICK");
            return true;
        }
        return false;
    } else {
        int rx0 = static_cast<int>(offX + dstW);
        int rWingW = std::max(1, outW - rx0);
        int rBtnW = std::min(rWingW - pad * 2, (int)(110.0f * scale));
        int rBtnX = rx0 + (rWingW - rBtnW) / 2;
        int rBtnH = std::max(40, (int)(46.0f * scale));

        if (wx >= rBtnX && wx <= rBtnX + rBtnW && wy >= startY && wy <= startY + rBtnH) {
            mBoard->ButtonDepress(0); // BTN_MENU
            return true;
        }
        if (gl.mTutorial.active) {
            int skY = startY + rBtnH + gap;
            if (wx >= rBtnX && wx <= rBtnX + rBtnW && wy >= skY && wy <= skY + rBtnH) {
                mBoard->ButtonDepress(0x47); // BTN_SKIP_TUTORIAL
                return true;
            }
        }
        if (gl.mSelectedPlot >= 0 && gl.mSelectedPlot < (int)gl.mPlots.size()) {
            const auto& p = gl.mPlots[gl.mSelectedPlot];
            int qY = outH - rBtnH - std::max(22, (int)(26.0f * scale));
            if (wx >= rBtnX && wx <= rBtnX + rBtnW && wy >= qY && wy <= qY + rBtnH) {
                if (!p.isOwned) gl.BuyPlot(gl.mSelectedPlot);
                else if (p.isBroken && p.jobType == PlotJobType::NONE) gl.StartRepair(gl.mSelectedPlot);
                else if (p.buildingType >= 1 && p.buildingType <= 6 && p.jobType == PlotJobType::NONE &&
                         p.upgradeLevel < gl.GetMaxUpgradeLevel(p)) gl.StartUpgrade(gl.mSelectedPlot);
                mBoard->RebuildActionButtons();
                return true;
            }
        }
        return false;
    }
}

void WonderburgApp::RunScriptCommand(const std::string& cmd) {
    auto& gl = GameLogic::Inst();
    if (cmd == "status") {
        int goalsDone = 0, goalsTotal = 0;
        for (const auto& g : gl.mGoals) {
            if (g.hidden) continue;
            ++goalsTotal;
            if (g.completed) ++goalsDone;
        }
        std::printf("STATUS level=%d outcome=%d elapsed=%.1f money=%d wood=%d workers=%d/%d goals=%d/%d built=%d repairs=%d\n",
                    gl.mConfig.levelIdx, static_cast<int>(gl.mOutcome), gl.mElapsedTime,
                    gl.mMoney, gl.mWood, gl.mFreeWorkers, gl.mTotalWorkers,
                    goalsDone, goalsTotal, gl.mTotalBuiltCount, gl.mTotalRepairs);
        std::fflush(stdout);
        return;
    }
    if (cmd == "mapdlg") {
        // QA: open the map's replay-confirm modal so that state is covered by the sweep.
        if (mMapScreen) mMapScreen->OpenConfirmDialog(mMapScreen->mSelectedLevel);
        return;
    }
    if (cmd == "mapnotice") {
        // QA: open the map's notice modal.
        if (mMapScreen) mMapScreen->OpenNoticeDialog(u"喵镇小贴士：记得给猫屋留出散步小路喵！");
        return;
    }
    if (cmd == "uiaudit") {
        // QA: dump every visible button rect for the *current screen* (menu, map, board, comics)
        // so the touch-target rules (>=52px, >=8px gaps, no overlap) can be checked mechanically.
        // Handled before the board-only branch because menu/map/comics have no Board widget.
        std::printf("UIAUDIT count=%d\n", (int)mWidgetMgr.mWidgets.size());
        for (auto* w : mWidgetMgr.mWidgets) {
            if (!w || !w->mVisible) continue;
            auto* bw = dynamic_cast<Sexy::ButtonWidget*>(w);
            std::printf("  W %d %d %d %d %d %d\n", bw ? bw->mId : -1, w->mX, w->mY, w->mWidth,
                        w->mHeight, bw ? (bw->mDisabled ? 1 : 0) : 2);
        }
        std::fflush(stdout);
        return;
    }
    // --- towngen QA 钩子（纯数据城镇生成器 v2；不需要 Board，所以必须在 !mBoard 之前）---
    //   towngen:<seed>        按固定格式打印 TOWN / PLOT / ROAD / DECOR / GOAL + CHECK
    //   check                 （脚本 token 以逗号切分，所以 towngen:7,check 会先到
    //                         towngen:7 再到这里）用同一 seed 重算并打印同样的 CHECK 行
    //   towngensweep:<n>      seeds 0..n-1 逐个 TOWNCHK + 汇总（procedural-gen 的种子扫描）
    //   towngen-selftest      SplitMix64 钉死输出 + 可重复性 + seed 1..10 + 200 seed 扫描
    {
        static int sLastTownSeed = -1;
        if (cmd == "towngen-selftest") {
            std::string report;
            const bool ok = TownGen::SelfTest(&report);
            std::fputs(report.c_str(), stdout);
            std::printf("TOWNGEN SELFTEST pass=%s\n", ok ? "ok" : "FAIL");
            std::fflush(stdout);
            return;
        }
        if (cmd.rfind("towngen:", 0) == 0) {
            int seed = 0;
            std::string why;
            if (!TownGen::ParseSeedCommand(cmd, seed, why)) {
                std::printf("TOWNGEN reject cmd='%s' reason=%s\n", cmd.c_str(), why.c_str());
                std::fflush(stdout);
                return;
            }
            const TownGen::Result r = TownGen::Generate(seed);
            sLastTownSeed = seed;
            TownGen::PrintSpec(r);
            TownGen::PrintCheck(r);
            std::fflush(stdout);
            return;
        }
        if (cmd.rfind("towngensweep:", 0) == 0) {
            TownGen::Sweep(std::atoi(cmd.c_str() + 13)); // "towngensweep:" = 13 chars
            return;
        }
        if (cmd == "check" && sLastTownSeed >= 0) {
            const TownGen::Result r = TownGen::Generate(sLastTownSeed);
            TownGen::PrintCheck(r);
            std::fflush(stdout);
            return;
        }
    }
    // --- Mission 4: in-process four-piece QA suite (no Board required, so it must be
    // handled before the board-only gate). `--qa-suite` reaches here as the script token
    // "qa-suite"; it prints its own QA lines and reports PASS/FAIL through mQaSuiteExit,
    // which SexyAppBase::Run() turns into the process exit code 0/1.
    if (cmd == "qa-suite") {
        mQaSuiteExit = QaSuite::Run(*this) ? 0 : 1;
        return;
    }
    if (!mBoard) return;
    if (cmd.rfind("tab:", 0) == 0) {
        gl.SetTab((BottomTab)std::atoi(cmd.c_str() + 4));
    } else if (cmd.rfind("hire:", 0) == 0) {
        gl.HireWorkers(std::atoi(cmd.c_str() + 5));
    } else if (cmd.rfind("buywood:", 0) == 0) {
        gl.BuyMaterials(std::atoi(cmd.c_str() + 8));
    } else if (cmd.rfind("select:", 0) == 0) {
        gl.SelectPlot(std::atoi(cmd.c_str() + 7));
    } else if (cmd.rfind("build:", 0) == 0) {
        gl.StartBuild(gl.mSelectedPlot, std::atoi(cmd.c_str() + 6));
    } else if (cmd == "repair") {
        gl.StartRepair(gl.mSelectedPlot);
    } else if (cmd == "upgrade") {
        gl.StartUpgrade(gl.mSelectedPlot);
    } else if (cmd == "tutclick") {
        gl.AdvanceTutorialClick();
    } else if (cmd.rfind("spell:", 0) == 0) {
        gl.CastSpell(std::atoi(cmd.c_str() + 6));
    } else if (cmd.rfind("bp:", 0) == 0) {
        gl.BuyBlueprint(std::atoi(cmd.c_str() + 3));
    } else if (cmd.rfind("curseev:", 0) == 0) {
        // Runs the real chapter-curse picker N times (the "curse:" hook below bypasses it), so
        // the "never curse the last income house" rule can be checked directly.
        const int n = std::clamp(std::atoi(cmd.c_str() + 8), 1, 60);
        for (int k = 0; k < n; ++k) gl.RunCurseEventOnce();
        int cursedCount = 0, incomeCount = 0;
        for (const auto& p : gl.mPlots) {
            if (!p.isOwned || p.buildingType <= 0) continue;
            if (p.isCursed) ++cursedCount;
            else if (!p.isBroken) ++incomeCount;
        }
        std::printf("CURSEEV n=%d cursed=%d income=%d\n", n, cursedCount, incomeCount);
    } else if (cmd.rfind("curse:", 0) == 0) {
        int ci = std::atoi(cmd.c_str() + 6);
        // QA hook: TriggerCurseOnPlot is a no-op on an unbuilt plot, so stage a finished
        // house first or the "cursed" screenshot silently looked identical to idle.
        if (ci >= 0 && ci < (int)gl.mPlots.size() && gl.mPlots[ci].buildingType <= 0) {
            auto& cp = gl.mPlots[ci];
            cp.isOwned = true;
            cp.isForSale = false;
            cp.isBroken = false;
            cp.buildingType = 1;
            cp.upgradeLevel = 1;
            cp.jobType = PlotJobType::NONE;
            cp.jobProgress = 0.0f;
            cp.arrivedWorkers = 0;
        }
        gl.TriggerCurseOnPlot(ci);
    } else if (cmd == "check") {
        // QA: dump the live board geometry so generated levels can be validated offline.
        std::printf("CHECK level=%d plots=%d roads=%d viewW=%d\n",
                    gl.mConfig.levelIdx, (int)gl.mPlots.size(), (int)gl.mRoad.mNodes.size(),
                    mBoard ? mBoard->WorldViewW() : 0);
        for (size_t i = 0; i < gl.mPlots.size(); ++i) {
            std::printf("  P%d %.1f %.1f %d %d\n", (int)i, gl.mPlots[i].pos.x, gl.mPlots[i].pos.y,
                        gl.mPlots[i].buildingType, (int)gl.mPlots[i].isOwned);
        }
        for (size_t i = 0; i < gl.mRoad.mNodes.size(); ++i) {
            std::printf("  R%d %.1f %.1f adj=", (int)i, gl.mRoad.mNodes[i].x, gl.mRoad.mNodes[i].y);
            if (i < gl.mRoad.mAdj.size()) {
                for (size_t j = 0; j < gl.mRoad.mAdj[i].size(); ++j) {
                    std::printf("%d%s", gl.mRoad.mAdj[i][j], (j + 1 < gl.mRoad.mAdj[i].size()) ? "," : "");
                }
            }
            std::printf("\n");
        }
        std::fflush(stdout);
    } else if (cmd == "pause") {
        mBoard->mShowPauseModal = !mBoard->mShowPauseModal;
        gl.mPaused = mBoard->mShowPauseModal;
    } else if (cmd == "dump") {
        // QA: print the level's plot ownership and full goal list for stress-test triage.
        std::printf("DUMP level=%d timeSec=%d money=%d wood=%d workers=%d/%d plots=%d pendW=%d pendWood=%d pendBp=%d\n",
                    gl.mConfig.levelIdx, gl.mConfig.levelTimeSec, gl.mMoney, gl.mWood,
                    gl.mFreeWorkers, gl.mTotalWorkers, (int)gl.mPlots.size(),
                    gl.mPendingWorkers, gl.mPendingWood, gl.mPendingBlueprint);
        std::printf("SHAKE trauma=%.3f enabled=%d\n",
                    MeowburgTheme::Inst().mShakeTrauma, (int)MeowburgTheme::Inst().mShakeEnabled);
        std::printf("VIEW sel=%d cam=%.1f,%.1f zoom=%.2f\n",
                    gl.mSelectedPlot, mBoard ? mBoard->mCamX : 0.0f, mBoard ? mBoard->mCamY : 0.0f,
                    mBoard ? mBoard->mCamZoom : 1.0f);
        for (int k = 1; k <= 18; ++k) {
            if (gl.mUnlockedBlueprints[k]) std::printf("BLUEPRINT %d unlocked\n", k);
        }
        for (size_t i = 0; i < gl.mPlots.size(); ++i) {
            const auto& p = gl.mPlots[i];
            std::printf("  plot[%d] owned=%d bldg=%d star=%d broken=%d cursed=%d sale=%d job=%d prog=%.0f workers=%d/%d\n",
                        (int)i, (int)p.isOwned, p.buildingType, p.upgradeLevel,
                        (int)p.isBroken, (int)p.isCursed, (int)p.isForSale,
                        (int)p.jobType, p.jobProgress, p.arrivedWorkers, p.workersRequired);
        }
        for (size_t i = 0; i < gl.mGoals.size(); ++i) {
            const auto& gg = gl.mGoals[i];
            std::printf("  goal[%d] type=%d paramBldg=%d targetVal=%d targetCount=%d hidden=%d done=%d current=%d\n",
                        (int)i, gg.type, gg.paramBldg, gg.targetVal, gg.targetCount,
                        (int)gg.hidden, (int)gg.completed, gg.currentVal);
        }
        std::fflush(stdout);
    } else if (cmd == "lose") {
        // QA: stage the timeout-loss settlement so that modal is covered by the screen sweep.
        gl.mOutcome = LevelOutcome::LOST_TIMEOUT;
        gl.mOutcomeTimer = 0.0f;
    } else if (cmd == "win") {
        // QA hook: stage a plausible clear state, then force the victory outcome. Levels
        // whose remaining goal is e.g. "collect $5,200 rent" used to stay PLAYING because
        // the scripted $5,000 never satisfied them, so the win modal never appeared.
        for (const auto& g : gl.mGoals) {
            if (g.type == 1) gl.mTotalRentCollected = std::max(gl.mTotalRentCollected, g.targetVal);
        }
        gl.mTotalRentCollected = std::max(gl.mTotalRentCollected, 5000);
        int staged = 0;
        for (auto& p : gl.mPlots) {
            if (staged < 4 && p.index != 0) {
                p.isOwned = true;
                p.isForSale = false;
                p.buildingType = 1;
                p.isBroken = false;
                p.jobType = PlotJobType::NONE;
                p.jobProgress = 0.0f;
                ++staged;
            }
        }
        gl.mTotalRepairs = std::max(gl.mTotalRepairs, 1);
        if (gl.mElapsedTime < 1.0f) {
            // Scripted wins happened at t=0, which showed "本关用时 00:00" next to a gold
            // medal. Give the settlement card a plausible clock reading.
            gl.mElapsedTime = (float)gl.mConfig.expertTimeSec * 0.42f;
        }
        gl.Update(0.01f);
        if (gl.mOutcome == LevelOutcome::PLAYING) {
            gl.mOutcome = LevelOutcome::WON_GOLD;
            gl.mOutcomeTimer = 0.0f;
        }
    } else if (cmd == "map") {
        ShowMapScreen();
        return;
    } else if (cmd == "aibutler") {
        MeowburgTheme::Inst().mAIButlerEnabled = true;
    } else if (cmd.rfind("aiforge", 0) == 0) {
        // QA: "aiforge" uses seed 7, "aiforge:N" lets the stress test sweep many layouts.
        // Seeds are parsed strictly: silently folding a bad seed into 7/1/0 made the sweep look
        // like it covered 40 worlds while replaying one (see ParseAIForgeSeedCommand).
        int seed = 7;
        std::string why;
        if (!ParseAIForgeSeedCommand(cmd, seed, why)) {
            std::printf("AIFORGE reject cmd='%s' reason=%s\n", cmd.c_str(), why.c_str());
            std::fflush(stdout);
            return;
        }
        StartCustomAILevel(seed);
        return;
    } else if (cmd.rfind("weather:", 0) == 0) {
        int w = std::clamp(std::atoi(cmd.c_str() + 8), 0, 5);
        MeowburgTheme::Inst().SetWeather((CatWeatherType)w, false);
        MeowburgTheme::Inst().WarmupWeather(gl, 3.2f);
    } else if (cmd.rfind("working:", 0) == 0) {
        std::string rest = cmd.substr(8);
        size_t col = rest.find(':');
        int pi = std::atoi(rest.c_str());
        float pct = (col != std::string::npos) ? (float)std::atof(rest.substr(col + 1).c_str()) : 66.0f;
        if (pi >= 0 && pi < (int)gl.mPlots.size()) {
            auto& tp = gl.mPlots[pi];
            tp.isOwned = true;
            tp.isForSale = false;
            tp.jobType = PlotJobType::BUILD;
            tp.targetBuildingType = 1;
            tp.jobProgress = std::clamp(pct, 5.0f, 98.0f);
            tp.arrivedWorkers = 1;
            tp.hammerPhase = 1.25f;
            BoardDustPuff dp;
            dp.x = tp.pos.x + 118.0f;
            dp.y = tp.pos.y + 158.0f;
            dp.duration = 0.72f;
            dp.scale = 0.65f;
            dp.age = 0.15f;
            gl.mDustPuffs.push_back(dp);
        }
    } else if (cmd.rfind("zoom:", 0) == 0) {
        mBoard->SetZoomMode(std::atoi(cmd.c_str() + 5), true);
    } else if (cmd.rfind("zoomabs:", 0) == 0) {
        // QA: 把缩放硬切到指定比（1.0/1.32/1.44/1.65 与极限），边界扫图要按比例逐一验。
        mBoard->SetZoomAbsolute((float)std::atof(cmd.c_str() + 8));
    } else if (cmd.rfind("pinch:", 0) == 0) {
        // QA: pinch:ax:ay:d —— 走真实的双指缩放路径（锚点 = 逻辑屏幕坐标）。
        std::string rest = cmd.substr(6);
        float vals[3] = {0.0f, 0.0f, 0.0f};
        size_t start = 0;
        for (int k = 0; k < 3; ++k) {
            size_t col = rest.find(':', start);
            std::string part = (col == std::string::npos) ? rest.substr(start) : rest.substr(start, col - start);
            vals[k] = (float)std::atof(part.c_str());
            if (col == std::string::npos) break;
            start = col + 1;
        }
        mBoard->ApplyPinchZoomAt((int)std::lround(vals[0]), (int)std::lround(vals[1]), vals[2]);
    } else if (cmd.rfind("probe:", 0) == 0) {
        // QA: probe:ax:ay —— 打印该屏幕点下的世界坐标（锚点漂移验收用）。
        std::string rest = cmd.substr(6);
        size_t col = rest.find(':');
        if (col != std::string::npos) {
            mBoard->QaProbe(std::atoi(rest.substr(0, col).c_str()),
                            std::atoi(rest.substr(col + 1).c_str()));
        }
    } else if (cmd == "camv") {
        // QA: 打印相机与滑行速度（惯性何时收敛到 <5px/s）。
        mBoard->QaCameraLine();
    } else if (cmd.rfind("pan:", 0) == 0) {
        std::string rest = cmd.substr(4);
        size_t col = rest.find(':');
        if (col != std::string::npos) {
            float px = static_cast<float>(std::atof(rest.substr(0, col).c_str()));
            float py = static_cast<float>(std::atof(rest.substr(col + 1).c_str()));
            mBoard->SetManualCamera(px, py);
        }
    } else if (cmd.rfind("key:", 0) == 0) {
        // Route a key through the widget manager exactly like SDL_KEYDOWN does, so
        // headless runs can regression-test keyboard routing.
        mWidgetMgr.KeyDown(std::atoi(cmd.c_str() + 4));
    }
    mBoard->UpdateTabPositions();
    mBoard->RebuildActionButtons();
}

int WonderburgApp::RunSelfTest() {
    auto& db = MetaDB::Inst();
    std::printf("MetaDB loaded=%d slices=%zu strs=%zu pts=%zu\n",
                db.mLoaded ? 1 : 0, db.mSlices.size(), db.mStrings.size(), db.mPoints.size());
    auto pt5f = db.GetPoint(0x5f);
    std::printf("pt[0x5f]=(%d,%d)\n", pt5f.x, pt5f.y);
    const std::u16string* menuLabels = db.GetStrArray(0x2d9);
    int menuLen = db.GetArrayLen(0x2d9);
    std::printf("str_arr[0x2d9] len=%d\n", menuLen);
    for (int i = 0; i < menuLen && menuLabels; ++i) {
        std::printf("  [%d] %s\n", i, Sexy::U16ToUtf8(menuLabels[i]).c_str());
    }

    int totalLoaded = 0;
    std::vector<std::string> requiredMissing;
    std::vector<std::string> optionalMissing;
    const char* reqGroups[] = {"Init", "TitleScreen", "Game"};
    for (const char* grp : reqGroups) {
        int cnt = 0;
        mResourceMgr.LoadGroup(grp, &cnt, &requiredMissing);
        totalLoaded += cnt;
    }
    const char* optGroups[] = {"Logo", "SplashScreen"};
    for (const char* grp : optGroups) {
        int cnt = 0;
        mResourceMgr.LoadGroup(grp, &cnt, &optionalMissing);
        totalLoaded += cnt;
    }
    std::printf("Resources loaded=%d required_missing=%zu optional_missing=%zu\n",
                totalLoaded, requiredMissing.size(), optionalMissing.size());
    for (const auto& m : requiredMissing) {
        std::printf("  REQ_MISSING: %s\n", m.c_str());
    }

    int meowLoaded = MeowburgTheme::Inst().LoadAssets(&mResourceMgr);
    std::u16string aiTitle;
    LevelConfig aiCfg = MeowburgTheme::Inst().GenerateVerifiedAILevel(42, aiTitle);
    std::printf("Meowburg assets=%d ai_level_plots=%zu expert=%ds\n",
                meowLoaded, aiCfg.plots.size(), aiCfg.expertTimeSec);

    // Font glyph audit: two atlas cells used to render wrong in the v1.9.0 HUD (置 came out
    // as a solid block, 歇 came out as 歌). Print the runtime mapping so it can be compared
    // against the font descriptor file.
    {
        struct Probe { const char* fontId; char16_t code; const char* name; };
        const Probe probes[] = {
            {"FONT_MEOW_HDR", 0x7F6E, "zhi"},  {"FONT_MEOW_HDR", 0x6B47, "xie"},
            {"FONT_MEOW_HDR", 0x6B4C, "ge"},   {"FONT_MEOW_BTN", 0x7F6E, "zhi"},
            {"FONT_MEOW_TXT", 0x7F6E, "zhi"},  {"FONT_MEOW_TXT", 0x6B47, "xie"},
        };
        for (const auto& pr : probes) {
            auto* f = mResourceMgr.GetFont(pr.fontId);
            if (!f) { std::printf("GLYPH %s %s missing_font\n", pr.fontId, pr.name); continue; }
            auto it = f->mGlyphs.find(pr.code);
            if (it == f->mGlyphs.end()) {
                std::printf("GLYPH %s %s ABSENT\n", pr.fontId, pr.name);
            } else {
                const auto& r = it->second.mImageRect;
                std::printf("GLYPH %s %s rect=%d,%d,%d,%d\n", pr.fontId, pr.name, r.mX, r.mY, r.mWidth, r.mHeight);
            }
        }
    }

    const char* fonts[] = {"FONT_HEADER", "FONT_BUTTON", "FONT_TEXT", "FONT_TEXT_2", "FONT_LABEL", "FONT_GEORGIA",
                           "FONT_MEOW_HDR", "FONT_MEOW_BTN", "FONT_MEOW_TXT"};
    bool meowFontsOk = true;
    for (const char* fid : fonts) {
        auto* f = mResourceMgr.GetFont(fid);
        int w = f ? f->StringWidth(u"喵喵筑梦镇猫抓板木屋") : -1;
        std::printf("Font %s: glyphs=%zu width(喵喵筑梦镇猫抓板木屋)=%d\n",
                    fid, f ? f->mGlyphs.size() : 0, w);
        if (std::string(fid).rfind("FONT_MEOW_", 0) == 0 && (!f || f->mGlyphs.size() < 3500 || w < 100)) {
            meowFontsOk = false;
        }
    }
    std::fflush(stdout);

    return (db.mLoaded && requiredMissing.empty() && meowLoaded >= 25 && meowFontsOk && aiCfg.plots.size() >= 5) ? 0 : 1;
}

} // namespace Game


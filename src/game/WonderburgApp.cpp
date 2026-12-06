#include "WonderburgApp.h"
#include "MeowburgTheme.h"
#include "MetaDB.h"
#include "ProfileMgr.h"
#include "EffectsMgr.h"
#include "Renderer.h"
#include "MainScreen.h"
#include "MapScreen.h"
#include "Board.h"
#include "ComicsScreen.h"
#include <SDL.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>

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
    MetaDB::Inst().Load("Project_en.met");
    auto& prof = ProfileMgr::Inst();
    prof.Load(mHeadless);
    if (mUnlockChapter >= 0) {
        prof.SetChapterProgress(mUnlockChapter);
    }
    mGameSpeedMul = std::clamp(prof.mGameSpeedMul, 1, 3);
    mSoundMgr.SetMusicVolume(prof.mMusicEnabled ? 0.8f : 0.0f);
    mSoundMgr.SetSfxVolume(prof.mSfxEnabled ? 1.0f : 0.0f);

    mResourceMgr.ParseResourcesFile("Properties/resources.xml");
    mResourceMgr.LoadGroup("Init");
    mResourceMgr.LoadGroup("Logo");
    mResourceMgr.LoadGroup("SplashScreen");
    mResourceMgr.LoadGroup("TitleScreen");
    mResourceMgr.LoadGroup("Game");

    EffectsMgr::Inst().Init(&mResourceMgr);
    Renderer::Inst().Init(&mResourceMgr);

#if defined(__ANDROID__)
    MeowburgTheme::Inst().mEnabled = true;
    prof.mMeowburgTheme = true;
#else
    if (mThemeArg == -1) MeowburgTheme::Inst().mEnabled = false;
    else if (mThemeArg == 1) MeowburgTheme::Inst().mEnabled = true;
    else MeowburgTheme::Inst().mEnabled = prof.mMeowburgTheme;
#endif
    MeowburgTheme::Inst().LoadAssets(&mResourceMgr);
    MeowburgTheme::Inst().LoadSounds(&mSoundMgr);

    if (mStartScreen == "map") {
        ShowMapScreen();
    } else if (mStartScreen == "board") {
        StartLevel(mStartLevel, mSkipTutorial);
    } else if (mStartScreen == "comics") {
        ShowComicsScreen(mStartLevel, -1);
    } else {
        ShowMainScreen(false, true);
    }
    mInInit = false;
}

static void ClearActiveScreens(WonderburgApp* app) {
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
    else mPendingTransition = std::move(fn);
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
    else mPendingTransition = std::move(fn);
}

void WonderburgApp::ShowComicsScreen(int comicIdx, int nextLevelIdx) {
    auto fn = [this, comicIdx, nextLevelIdx]() {
        ClearActiveScreens(this);
        SetLogicalWidth(LOGICAL_W);
        mComicsScreen = new ComicsScreen(this, comicIdx, nextLevelIdx);
        mWidgetMgr.AddWidget(mComicsScreen);
    };
    if (mInInit) fn();
    else mPendingTransition = std::move(fn);
}

void WonderburgApp::StartLevel(int levelIdx, bool skipTutorial) {
    auto fn = [this, levelIdx, skipTutorial]() {
        ClearActiveScreens(this);
        SetLogicalWidth(GetDesiredBoardWidth());
        mBoard = new Board(this, levelIdx, skipTutorial);
        mWidgetMgr.AddWidget(mBoard);
    };
    if (mInInit) fn();
    else mPendingTransition = std::move(fn);
}

void WonderburgApp::StartCustomAILevel(int seed) {
    auto fn = [this, seed]() {
        ClearActiveScreens(this);
        SetLogicalWidth(GetDesiredBoardWidth());
        std::u16string title;
        LevelConfig cfg = MeowburgTheme::Inst().GenerateVerifiedAILevel(seed, title);
        MeowburgTheme::Inst().mIsCustomAILevel = true;
        MeowburgTheme::Inst().mCustomLevelTitle = title;
        mBoard = new Board(this, cfg.levelIdx, true, &cfg);
        mWidgetMgr.AddWidget(mBoard);
    };
    if (mInInit) fn();
    else mPendingTransition = std::move(fn);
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
    }
}

void WonderburgApp::OnZoomInput(float delta) {
    if (mBoard) mBoard->ApplyPinchZoom(delta);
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
    } else if (cmd.rfind("curse:", 0) == 0) {
        gl.TriggerCurseOnPlot(std::atoi(cmd.c_str() + 6));
    } else if (cmd == "win") {
        gl.mTotalRentCollected = 5000;
        for (auto& p : gl.mPlots) {
            if (p.index == 3 || p.index == 4) { p.isOwned = true; p.buildingType = 1; p.isBroken = false; }
        }
        gl.mTotalRepairs = 1;
        gl.Update(0.01f);
    } else if (cmd == "map") {
        ShowMapScreen();
        return;
    } else if (cmd == "aibutler") {
        MeowburgTheme::Inst().mAIButlerEnabled = true;
    } else if (cmd == "aiforge") {
        StartCustomAILevel(7);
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


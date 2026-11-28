#include "WonderburgApp.h"
#include "MetaDB.h"
#include "ProfileMgr.h"
#include "EffectsMgr.h"
#include "Renderer.h"
#include "MainScreen.h"
#include "MapScreen.h"
#include "Board.h"
#include <SDL.h>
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
}

void WonderburgApp::OnInitDone() {
    MetaDB::Inst().Load("Project_en.met");
    ProfileMgr::Inst().Load(mHeadless);
    if (mUnlockChapter >= 0) {
        ProfileMgr::Inst().SetChapterProgress(mUnlockChapter);
    }

    mResourceMgr.ParseResourcesFile("Properties/resources.xml");
    mResourceMgr.LoadGroup("Init");
    mResourceMgr.LoadGroup("Logo");
    mResourceMgr.LoadGroup("SplashScreen");
    mResourceMgr.LoadGroup("TitleScreen");
    mResourceMgr.LoadGroup("Game");

    EffectsMgr::Inst().Init(&mResourceMgr);
    Renderer::Inst().Init(&mResourceMgr);

    if (mStartScreen == "map") {
        ShowMapScreen();
    } else if (mStartScreen == "board") {
        StartLevel(mStartLevel, mSkipTutorial);
    } else {
        ShowMainScreen(false, true);
    }
}

void WonderburgApp::ShowMainScreen(bool fadeIn, bool playIntro) {
    if (mBoard) {
        mWidgetMgr.RemoveWidget(mBoard);
        delete mBoard;
        mBoard = nullptr;
    }
    if (mMapScreen) {
        mWidgetMgr.RemoveWidget(mMapScreen);
        delete mMapScreen;
        mMapScreen = nullptr;
    }
    if (mMainScreen) {
        mWidgetMgr.RemoveWidget(mMainScreen);
        delete mMainScreen;
        mMainScreen = nullptr;
    }
    mMainScreen = new MainScreen(this);
    mMainScreen->InitIntro(fadeIn, playIntro);
    mWidgetMgr.AddWidget(mMainScreen);
    mSoundMgr.PlayMusic("Music/Menu.ogg", true);
}

void WonderburgApp::ShowMapScreen() {
    if (mBoard) {
        mWidgetMgr.RemoveWidget(mBoard);
        delete mBoard;
        mBoard = nullptr;
    }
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
    mMapScreen = new MapScreen(this);
    mWidgetMgr.AddWidget(mMapScreen);
    mSoundMgr.PlayMusic("Music/Menu.ogg", true);
}

void WonderburgApp::StartLevel(int levelIdx, bool skipTutorial) {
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
    mBoard = new Board(this, levelIdx, skipTutorial);
    mWidgetMgr.AddWidget(mBoard);
}

void WonderburgApp::RunScriptCommand(const std::string& cmd) {
    if (!mBoard) return;
    auto& gl = GameLogic::Inst();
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
    } else if (cmd == "win") {
        gl.mTotalRentCollected = 5000;
        for (auto& p : gl.mPlots) {
            if (p.index == 3 || p.index == 4) { p.isOwned = true; p.buildingType = 1; p.isBroken = false; }
        }
        gl.mTotalRepairs = 1;
        gl.Update(0.01f);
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

    const char* fonts[] = {"FONT_HEADER", "FONT_BUTTON", "FONT_TEXT", "FONT_TEXT_2", "FONT_LABEL", "FONT_GEORGIA"};
    for (const char* fid : fonts) {
        auto* f = mResourceMgr.GetFont(fid);
        int w = f ? f->StringWidth(u"进入游戏") : -1;
        std::printf("Font %s: glyphs=%zu width(进入游戏)=%d\n",
                    fid, f ? f->mGlyphs.size() : 0, w);
    }
    std::fflush(stdout);

    return (db.mLoaded && requiredMissing.empty()) ? 0 : 1;
}

} // namespace Game

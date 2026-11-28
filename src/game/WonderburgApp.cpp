#include "WonderburgApp.h"
#include "MetaDB.h"
#include "ProfileMgr.h"
#include "EffectsMgr.h"
#include "Renderer.h"
#include "MainScreen.h"
#include "MapScreen.h"
#include <SDL.h>
#include <cstdio>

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
    } else {
        ShowMainScreen(false, true);
    }
}

void WonderburgApp::ShowMainScreen(bool fadeIn, bool playIntro) {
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
}

void WonderburgApp::ShowMapScreen() {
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
}

void WonderburgApp::StartLevel(int levelIdx) {
    SDL_Log("StartLevel(%d) requested (M3 Board/GameLogic pending)", levelIdx + 1);
    if (mMapScreen) {
        char buf[96];
        if (levelIdx < 32) {
            std::snprintf(buf, sizeof(buf), "第 %d 关（M3 关卡引擎即将接入）", levelIdx + 1);
        } else {
            std::snprintf(buf, sizeof(buf), "奖金关卡 %d（M3 关卡引擎即将接入）", levelIdx - 31);
        }
        mMapScreen->OpenNoticeDialog(Sexy::Utf8ToU16(buf));
    }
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

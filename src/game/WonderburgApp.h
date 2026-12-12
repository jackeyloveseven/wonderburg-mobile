#pragma once
#include "sexy/SexyAppBase.h"

namespace Game {

class MainScreen;
class MapScreen;
class Board;
class ComicsScreen;

class WonderburgApp : public Sexy::SexyAppBase {
public:
    MainScreen* mMainScreen = nullptr;
    MapScreen* mMapScreen = nullptr;
    Board* mBoard = nullptr;
    ComicsScreen* mComicsScreen = nullptr;
    bool mInInit = true;

    ~WonderburgApp() override;
    void OnInitDone() override;
    int RunSelfTest() override;
    void RunScriptCommand(const std::string& cmd) override;
    void OnWindowResized() override;
    void OnZoomInput(float delta, float anchorX = -1.0f, float anchorY = -1.0f) override;
    void OnMultiTouchCancelDrag() override;
    void OnDrawSideWings(int outW, int outH, float offX, float dstW, float scale) override;
    bool OnSideWingClick(bool isRightWing, int wx, int wy, int outW, int outH, float offX, float dstW, float scale) override;

    void ShowMainScreen(bool fadeIn = false, bool playIntro = true);
    void ShowMapScreen();
    void ShowComicsScreen(int comicIdx, int nextLevelIdx = -1);
    void StartLevel(int levelIdx, bool skipTutorial = false);
    void StartCustomAILevel(int seed = -1);
};

} // namespace Game

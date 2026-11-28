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

    ~WonderburgApp() override;
    void OnInitDone() override;
    int RunSelfTest() override;
    void RunScriptCommand(const std::string& cmd) override;

    void ShowMainScreen(bool fadeIn = false, bool playIntro = true);
    void ShowMapScreen();
    void ShowComicsScreen(int comicIdx, int nextLevelIdx = -1);
    void StartLevel(int levelIdx, bool skipTutorial = false);
};

} // namespace Game

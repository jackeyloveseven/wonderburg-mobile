#pragma once
#include "sexy/SexyAppBase.h"

namespace Game {

class MainScreen;
class MapScreen;
class Board;

class WonderburgApp : public Sexy::SexyAppBase {
public:
    MainScreen* mMainScreen = nullptr;
    MapScreen* mMapScreen = nullptr;
    Board* mBoard = nullptr;

    ~WonderburgApp() override;
    void OnInitDone() override;
    int RunSelfTest() override;
    void RunScriptCommand(const std::string& cmd) override;

    void ShowMainScreen(bool fadeIn = false, bool playIntro = true);
    void ShowMapScreen();
    void StartLevel(int levelIdx, bool skipTutorial = false);
};

} // namespace Game

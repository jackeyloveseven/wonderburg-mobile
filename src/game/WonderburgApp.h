#pragma once
#include "sexy/SexyAppBase.h"

namespace Game {

class MainScreen;
class MapScreen;

class WonderburgApp : public Sexy::SexyAppBase {
public:
    MainScreen* mMainScreen = nullptr;
    MapScreen* mMapScreen = nullptr;

    ~WonderburgApp() override;
    void OnInitDone() override;
    int RunSelfTest() override;

    void ShowMainScreen(bool fadeIn = false, bool playIntro = true);
    void ShowMapScreen();
    void StartLevel(int levelIdx);
};

} // namespace Game

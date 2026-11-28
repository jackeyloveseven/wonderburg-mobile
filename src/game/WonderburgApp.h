#pragma once
#include "sexy/SexyAppBase.h"

namespace Game {

class MainScreen;

class WonderburgApp : public Sexy::SexyAppBase {
public:
    MainScreen* mMainScreen = nullptr;

    ~WonderburgApp() override;
    void OnInitDone() override;
    int RunSelfTest() override;
};

} // namespace Game

#pragma once
#include "SexyTypes.h"
#include "Graphics.h"
#include "ResourceManager.h"
#include "SoundManager.h"
#include "Widget.h"
#include <SDL.h>
#include <string>

namespace Sexy {

class SexyAppBase {
public:
    static constexpr int LOGICAL_W = 1024;
    static constexpr int LOGICAL_H = 768;

    SDL_Window* mWindow = nullptr;
    SDL_Renderer* mRenderer = nullptr;
    SDL_Texture* mBackBuffer = nullptr;

    ResourceManager mResourceMgr;
    SoundManager mSoundMgr;
    WidgetManager mWidgetMgr;

    bool mRunning = false;
    bool mHeadless = false;
    int mUpdateCnt = 0;

    // CLI test automation
    bool mSelfTest = false;
    std::string mScreenshotPath;
    std::string mStartScreen = "main";
    int mStartLevel = 0;
    bool mSkipTutorial = false;
    std::string mScriptActions;
    int mUnlockChapter = -1;
    int mTargetTicks = -1;
    bool mHasHover = false;
    int mHoverX = 0, mHoverY = 0;
    bool mHasClick = false;
    int mClickX = 0, mClickY = 0;

    virtual ~SexyAppBase();

    bool ParseArgs(int argc, char* argv[]);
    virtual bool Init();
    virtual int Run();
    virtual void Shutdown();

    virtual void OnInitDone() {}
    virtual int RunSelfTest() { return 0; }
    virtual void RunScriptCommand(const std::string&) {}

    void Quit() { mRunning = false; }
    bool SaveScreenshotPNG(const std::string& path);

protected:
    void WindowToLogical(int wx, int wy, int& lx, int& ly) const;
    void PresentToWindow();
};

} // namespace Sexy

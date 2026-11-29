#pragma once
#include "SexyTypes.h"
#include "Graphics.h"
#include "ResourceManager.h"
#include "SoundManager.h"
#include "Widget.h"
#include <SDL.h>
#include <functional>
#include <string>

namespace Sexy {

class SexyAppBase {
public:
    static constexpr int LOGICAL_W = 1024;
    static constexpr int LOGICAL_H = 768;
    int mLogicalW = LOGICAL_W;

    SDL_Window* mWindow = nullptr;
    SDL_Renderer* mRenderer = nullptr;
    SDL_Texture* mBackBuffer = nullptr;

    ResourceManager mResourceMgr;
    SoundManager mSoundMgr;
    WidgetManager mWidgetMgr;

    bool mRunning = false;
    bool mHeadless = false;
    int mUpdateCnt = 0;
    int mGameSpeedMul = 1; // 1x / 2x / 3x speed multiplier
    std::function<void()> mPendingTransition;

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
    int mAspectW = 0, mAspectH = 0; // e.g., --aspect 20:9 for widescreen phone preview
    int mThemeArg = 0; // 1=--meowburg, -1=--classic
    bool mMultiTouchActive = false;

    virtual ~SexyAppBase();

    bool ParseArgs(int argc, char* argv[]);
    virtual bool Init();
    virtual int Run();
    virtual void Shutdown();

    virtual void OnInitDone() {}
    virtual int RunSelfTest() { return 0; }
    virtual void RunScriptCommand(const std::string&) {}
    virtual void OnWindowResized() {}
    virtual void OnZoomInput(float /*delta*/) {}
    virtual void OnMultiTouchCancelDrag() {}
    virtual void OnDrawSideWings(int /*outW*/, int /*outH*/, float /*offX*/, float /*dstW*/, float /*scale*/) {}
    virtual bool OnSideWingClick(bool /*isRightWing*/, int /*wx*/, int /*wy*/, int /*outW*/, int /*outH*/, float /*offX*/, float /*dstW*/, float /*scale*/) { return false; }

    int GetDesiredBoardWidth() const;
    void SetLogicalWidth(int w);
    void Quit() { mRunning = false; }
    bool SaveScreenshotPNG(const std::string& path);

protected:
    void WindowToLogical(int wx, int wy, int& lx, int& ly) const;
    void PresentToWindow();
    void DrawWidescreenBackdrop(int outW, int outH, float offX, float offY, float dstW, float dstH, float scale);
};

} // namespace Sexy

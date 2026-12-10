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
    bool mTimeLoad = false; // --timeload: print per-stage startup timings
    bool mFastStart = false; // --faststart: force the deferred classic load for any screen
    bool mEagerStart = false; // --eagerstart: keep the old eager load (for A/B measurement)
    bool mHiddenWindow = false; // --hidden-window: run the real-time loop without showing it
    int mFrameLimit = -1;       // --frames N: real-time loop runs N frames, then screenshots + quits
    std::function<void()> mDeferredInit;
    // Classic "Game" group loaded at first use instead of on frame 2 (see WonderburgApp):
    // the task is run by the first screen transition that needs classic assets, with the
    // HUD capsule below shown for one presented frame so the 1.15s decode is not a silent freeze.
    std::function<void()> mClassicLoadTask;
    bool mClassicLoadDone = false;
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
    // Music volume parked while the window is unfocused/minimized (0 = nothing parked).
    float mFocusedMusicVol = 0.0f;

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

    // QA: `resize:WxH` runs the real resize path (SDL_WINDOWEVENT_RESIZED -> OnWindowResized)
    // under --headless. A bad size is logged and fails the run (exit 2), never skipped silently.
    bool SimulateWindowResize(int w, int h);
    int mResizeRejects = 0; // refused resize:WxH tokens this run

protected:
    // One dispatch for window events, shared by the real SDL event pump and the resize hook.
    void HandleWindowEvent(const SDL_WindowEvent& wev);

    void WindowToLogical(int wx, int wy, int& lx, int& ly) const;
    void PresentToWindow();
    void DrawWidescreenBackdrop(int outW, int outH, float offX, float offY, float dstW, float dstH, float scale);
};

} // namespace Sexy

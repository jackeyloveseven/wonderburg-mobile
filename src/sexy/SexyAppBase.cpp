#include "SexyAppBase.h"
#include "FileIO.h"
#include "stb_image_write.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace Sexy {

SexyAppBase::~SexyAppBase() {
    Shutdown();
}

bool SexyAppBase::ParseArgs(int argc, char* argv[]) {
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--self-test") mSelfTest = true;
        else if (a == "--headless") mHeadless = true;
        else if (a == "--timeload") mTimeLoad = true;
        else if (a == "--faststart") mFastStart = true;
        else if (a == "--eagerstart") mEagerStart = true;
        else if (a == "--hidden-window") mHiddenWindow = true;
        else if (a == "--frames" && i + 1 < argc) mFrameLimit = std::atoi(argv[++i]);
        else if (a == "--perf-bench" && i + 1 < argc) mPerfBench = std::atoi(argv[++i]);
        else if (a == "--perf-bench-present" && i + 1 < argc) { mPerfBench = std::atoi(argv[++i]); mPerfBenchPresent = true; }
        else if (a == "--screenshot" && i + 1 < argc) mScreenshotPath = argv[++i];
        else if (a == "--screen" && i + 1 < argc) mStartScreen = argv[++i];
        else if (a == "--level" && i + 1 < argc) mStartLevel = std::atoi(argv[++i]);
        else if (a == "--skip-tutorial") mSkipTutorial = true;
        else if (a == "--script" && i + 1 < argc) mScriptActions = argv[++i];
        // Mission 4: one-shot in-process QA suite. Appended to any --script tokens (so
        // `--script wait:3 --qa-suite` still runs it at the end) and forced headless: the suite
        // must never open a window, read the real save, or depend on a display.
        else if (a == "--qa-suite") {
            mHeadless = true;
            mScriptActions = mScriptActions.empty() ? "qa-suite" : (mScriptActions + ",qa-suite");
        }
        else if (a == "--unlock" && i + 1 < argc) mUnlockChapter = std::atoi(argv[++i]);
        else if (a == "--ticks" && i + 1 < argc) mTargetTicks = std::atoi(argv[++i]);
        else if (a == "--hover" && i + 2 < argc) {
            mHasHover = true;
            mHoverX = std::atoi(argv[++i]);
            mHoverY = std::atoi(argv[++i]);
        } else if (a == "--click" && i + 2 < argc) {
            mHasClick = true;
            mClickX = std::atoi(argv[++i]);
            mClickY = std::atoi(argv[++i]);
        } else if (a == "--aspect" && i + 1 < argc) {
            std::string sp = argv[++i];
            size_t col = sp.find(':');
            if (col != std::string::npos) {
                mAspectW = std::atoi(sp.substr(0, col).c_str());
                mAspectH = std::atoi(sp.substr(col + 1).c_str());
            }
        } else if (a == "--meowburg") {
            mThemeArg = 1;
        } else if (a == "--classic") {
            mThemeArg = -1;
        }
    }
    if (mSelfTest) mHeadless = true;
    return true;
}

bool SexyAppBase::Init() {
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "1");
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
    Uint32 sdlFlags = SDL_INIT_VIDEO | (mHeadless ? 0u : SDL_INIT_AUDIO);
    if (SDL_Init(sdlFlags) != 0) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return false;
    }

#ifdef __ANDROID__
    AssetIndex::SetBaseDir("");
#else
    // Look for assets/ next to executable or in current working directory
    SDL_RWops* probe = SDL_RWFromFile("assets/asset_index.txt", "rb");
    if (probe) {
        SDL_RWclose(probe);
        AssetIndex::SetBaseDir("assets");
    } else {
        AssetIndex::SetBaseDir("");
    }
#endif
    AssetIndex::Load("asset_index.txt");

    // work mode must not pay for a visible window or the vsync wait, or present (~55 ms) hides the hot path.
    const bool perfWork = mPerfBench > 0 && !mPerfBenchPresent;
    if (perfWork) mHiddenWindow = true;
    Uint32 winFlags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
    if (mHeadless || mHiddenWindow) winFlags |= SDL_WINDOW_HIDDEN;
#ifdef __ANDROID__
    winFlags = SDL_WINDOW_FULLSCREEN;
#endif
    mWindow = SDL_CreateWindow("Wonderburg", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                               LOGICAL_W, LOGICAL_H, winFlags);
    if (!mWindow) return false;

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
    if (perfWork) SDL_SetHint(SDL_HINT_RENDER_VSYNC, "0");
    Uint32 renFlags = mHeadless ? SDL_RENDERER_SOFTWARE
                                : (SDL_RENDERER_ACCELERATED | (perfWork ? 0u : SDL_RENDERER_PRESENTVSYNC));
    mRenderer = SDL_CreateRenderer(mWindow, -1, renFlags);
    if (!mRenderer) {
        mRenderer = SDL_CreateRenderer(mWindow, -1, SDL_RENDERER_SOFTWARE);
    }
    if (!mRenderer) return false;

    mBackBuffer = SDL_CreateTexture(mRenderer, SDL_PIXELFORMAT_ABGR8888,
                                    SDL_TEXTUREACCESS_TARGET, LOGICAL_W, LOGICAL_H);
    if (!mBackBuffer) return false;

    mSoundMgr.Init(mHeadless);
    mResourceMgr.mRenderer = mRenderer;
    mResourceMgr.mSoundMgr = &mSoundMgr;

    OnInitDone();
    return true;
}

void SexyAppBase::Shutdown() {
    mSoundMgr.Shutdown();
    mResourceMgr.Clear();
    if (mBackBuffer) { SDL_DestroyTexture(mBackBuffer); mBackBuffer = nullptr; }
    if (mRenderer) { SDL_DestroyRenderer(mRenderer); mRenderer = nullptr; }
    if (mWindow) { SDL_DestroyWindow(mWindow); mWindow = nullptr; }
    SDL_Quit();
}

int SexyAppBase::GetDesiredBoardWidth() const {
    if (mAspectW > 0 && mAspectH > 0) {
        return std::clamp((LOGICAL_H * mAspectW) / mAspectH, LOGICAL_W, 1760);
    }
    int outW = LOGICAL_W, outH = LOGICAL_H;
    if (mRenderer) {
        SDL_GetRendererOutputSize(mRenderer, &outW, &outH);
    } else if (mWindow) {
        SDL_GetWindowSize(mWindow, &outW, &outH);
    }
    if (outW > 0 && outH > 0) {
        return std::clamp((LOGICAL_H * outW) / outH, LOGICAL_W, 1760);
    }
    return LOGICAL_W;
}

void SexyAppBase::SetLogicalWidth(int w) {
    w = std::clamp(w, LOGICAL_W, 1760);
    Graphics::sCanvasW = w;
    Graphics::sCanvasH = LOGICAL_H;
    if (w == mLogicalW && mBackBuffer != nullptr) return;
    mLogicalW = w;
    if (mBackBuffer) {
        SDL_DestroyTexture(mBackBuffer);
        mBackBuffer = nullptr;
    }
    if (mRenderer) {
        mBackBuffer = SDL_CreateTexture(mRenderer, SDL_PIXELFORMAT_ABGR8888,
                                        SDL_TEXTUREACCESS_TARGET, mLogicalW, LOGICAL_H);
    }
}

void SexyAppBase::HandleWindowEvent(const SDL_WindowEvent& wev) {
    if (wev.event == SDL_WINDOWEVENT_SIZE_CHANGED || wev.event == SDL_WINDOWEVENT_RESIZED) {
        OnWindowResized();
    } else if (wev.event == SDL_WINDOWEVENT_FOCUS_LOST || wev.event == SDL_WINDOWEVENT_MINIMIZED) {
        // Park the music bus while backgrounded; SoundManager's ramp fades it out.
        if (mFocusedMusicVol <= 0.0f) mFocusedMusicVol = mSoundMgr.mMusicVolume;
        mSoundMgr.SetMusicVolume(0.0f);
    } else if (wev.event == SDL_WINDOWEVENT_FOCUS_GAINED || wev.event == SDL_WINDOWEVENT_RESTORED) {
        if (mFocusedMusicVol > 0.0f) { mSoundMgr.SetMusicVolume(mFocusedMusicVol); mFocusedMusicVol = 0.0f; }
    }
}

// Strict WxH parse: std::atoi would fold "abc"/"0x0" to 0 and "1365x768x2" to 1365 silently.
static bool ParseResizeSpec(const std::string& spec, int& w, int& h) {
    const size_t x = spec.find_first_of("xX");
    if (x == std::string::npos || x == 0 || x + 1 >= spec.size()) return false;
    auto digits = [](const std::string& s) {
        return !s.empty() && s.size() <= 5 && s.find_first_not_of("0123456789") == std::string::npos;
    };
    if (!digits(spec.substr(0, x)) || !digits(spec.substr(x + 1))) return false;
    w = std::atoi(spec.substr(0, x).c_str());
    h = std::atoi(spec.substr(x + 1).c_str());
    return true;
}

bool SexyAppBase::SimulateWindowResize(int w, int h) {
    // A real window outside this range cannot be laid out for, and 0 would divide by zero in
    // GetDesiredBoardWidth. Refuse loudly rather than clamping to a plausible-looking size.
    if (w < 16 || h < 16 || w > 8192 || h > 8192) {
        SDL_Log("[resize] rejected %dx%d: each axis must be 16..8192", w, h);
        return false;
    }
    if (!mWindow || !mRenderer) {
        SDL_Log("[resize] rejected %dx%d: no window/renderer (Init failed?)", w, h);
        return false;
    }
    const int prevCanvas = mLogicalW;
    // Resize the real window, then mirror its ratio into the --aspect override: the headless
    // software renderer may not report a synthetic client size, and GetDesiredBoardWidth has to
    // stay deterministic. (SDL2's SDL_SetWindowSize returns void.)
    SDL_SetWindowSize(mWindow, w, h);
    mAspectW = w;
    mAspectH = h;
    // Feed the same dispatch a drag-resize produces: prefer the event SDL queues for it and
    // synthesize the identical struct only when the headless backend sends none.
    SDL_PumpEvents();
    bool fromEvent = false;
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        if (ev.type != SDL_WINDOWEVENT) continue;
        if (ev.window.event == SDL_WINDOWEVENT_SIZE_CHANGED || ev.window.event == SDL_WINDOWEVENT_RESIZED) fromEvent = true;
        HandleWindowEvent(ev.window);
    }
    if (!fromEvent) {
        SDL_WindowEvent wev;
        SDL_zero(wev);
        wev.event = SDL_WINDOWEVENT_RESIZED;
        wev.data1 = w;
        wev.data2 = h;
        HandleWindowEvent(wev);
    }
    int winW = 0, winH = 0, bufW = 0, bufH = 0;
    SDL_GetWindowSize(mWindow, &winW, &winH);
    if (mBackBuffer) SDL_QueryTexture(mBackBuffer, nullptr, nullptr, &bufW, &bufH);
    // Texture size, not pointer: SDL may reuse the destroyed texture's address.
    SDL_Log("[resize] %dx%d -> window %dx%d canvas %dx%d (was %dx%d) backbuffer=%dx%d src=%s",
            w, h, winW, winH, mLogicalW, LOGICAL_H, prevCanvas, LOGICAL_H, bufW, bufH,
            fromEvent ? "event" : "synthetic");
    return true;
}

void SexyAppBase::WindowToLogical(int wx, int wy, int& lx, int& ly) const {
    int winW = mLogicalW, winH = LOGICAL_H;
    SDL_GetWindowSize(mWindow, &winW, &winH);
    if (winW <= 0 || winH <= 0) { lx = wx; ly = wy; return; }

    float scale = std::min(static_cast<float>(winW) / mLogicalW, static_cast<float>(winH) / LOGICAL_H);
    float dstW = mLogicalW * scale;
    float dstH = LOGICAL_H * scale;
    float offX = (winW - dstW) * 0.5f;
    float offY = (winH - dstH) * 0.5f;

    lx = static_cast<int>((wx - offX) / scale);
    ly = static_cast<int>((wy - offY) / scale);
}

void SexyAppBase::DrawWidescreenBackdrop(int outW, int outH, float offX, float offY, float dstW, float dstH, float scale) {
    if (offX <= 4.0f) return;
    // Warm dark-oak parchment panels on both side wings (no black bars!)
    SDL_SetRenderDrawBlendMode(mRenderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(mRenderer, 54, 34, 18, 255);
    SDL_FRect leftBg{0.0f, 0.0f, offX, static_cast<float>(outH)};
    SDL_FRect rightBg{offX + dstW, 0.0f, static_cast<float>(outW) - (offX + dstW), static_cast<float>(outH)};
    SDL_RenderFillRectF(mRenderer, &leftBg);
    SDL_RenderFillRectF(mRenderer, &rightBg);

    if (Image* tabTex = mResourceMgr.GetImage("IMAGE_TABMONEYGOALS")) {
        if (tabTex->mTexture) {
            SDL_SetTextureColorMod(tabTex->mTexture, 145, 118, 92);
            SDL_SetTextureAlphaMod(tabTex->mTexture, 115);
            SDL_RenderCopyF(mRenderer, tabTex->mTexture, nullptr, &leftBg);
            SDL_RenderCopyF(mRenderer, tabTex->mTexture, nullptr, &rightBg);
            SDL_SetTextureColorMod(tabTex->mTexture, 255, 255, 255);
            SDL_SetTextureAlphaMod(tabTex->mTexture, 255);
        }
    }

    Image* lineImg = mResourceMgr.GetImage("IMAGE_WIDESCREEN_LINE");
    if (lineImg && lineImg->mTexture) {
        SDL_FRect l1{offX - lineImg->mWidth * scale, 0, lineImg->mWidth * scale, dstH};
        SDL_FRect l2{offX + dstW, 0, lineImg->mWidth * scale, dstH};
        SDL_RenderCopyF(mRenderer, lineImg->mTexture, nullptr, &l1);
        SDL_RenderCopyF(mRenderer, lineImg->mTexture, nullptr, &l2);
    }

    if (offX >= 56.0f * scale) {
        OnDrawSideWings(outW, outH, offX, dstW, scale);
    } else if (offX >= 40.0f) {
        Image* ornImg = mResourceMgr.GetImage("IMAGE_WIDESCREEN_BOARD_ORNAMENT");
        if (ornImg && ornImg->mTexture) {
            float ow = ornImg->mWidth * scale;
            float oh = ornImg->mHeight * scale;
            SDL_FRect o1{offX * 0.5f - ow * 0.5f, (outH - oh) * 0.5f, ow, oh};
            SDL_FRect o2{offX + dstW + offX * 0.5f - ow * 0.5f, (outH - oh) * 0.5f, ow, oh};
            SDL_RenderCopyF(mRenderer, ornImg->mTexture, nullptr, &o1);
            SDL_RenderCopyF(mRenderer, ornImg->mTexture, nullptr, &o2);
        }
    }
    (void)offY;
}

void SexyAppBase::PresentToWindow() {
    SDL_SetRenderTarget(mRenderer, nullptr);
    int outW = mLogicalW, outH = LOGICAL_H;
    SDL_GetRendererOutputSize(mRenderer, &outW, &outH);
    SDL_SetRenderDrawColor(mRenderer, 28, 18, 10, 255);
    SDL_RenderClear(mRenderer);

    float scale = std::min(static_cast<float>(outW) / mLogicalW, static_cast<float>(outH) / LOGICAL_H);
    float dstW = mLogicalW * scale;
    float dstH = LOGICAL_H * scale;
    float offX = (outW - dstW) * 0.5f;
    float offY = (outH - dstH) * 0.5f;

    DrawWidescreenBackdrop(outW, outH, offX, offY, dstW, dstH, scale);

    SDL_FRect dst{offX, offY, dstW, dstH};
    SDL_RenderCopyF(mRenderer, mBackBuffer, nullptr, &dst);
    SDL_RenderPresent(mRenderer);
}

bool SexyAppBase::SaveScreenshotPNG(const std::string& path) {
    if (mAspectW > 0 && mAspectH > 0 && mLogicalW == LOGICAL_W) {
        int outH = LOGICAL_H;
        int outW = std::max(LOGICAL_W, (outH * mAspectW) / mAspectH);
        SDL_Texture* wideTex = SDL_CreateTexture(mRenderer, SDL_PIXELFORMAT_ABGR8888,
                                                 SDL_TEXTUREACCESS_TARGET, outW, outH);
        if (wideTex) {
            SDL_SetRenderTarget(mRenderer, wideTex);
            SDL_SetRenderDrawColor(mRenderer, 28, 18, 10, 255);
            SDL_RenderClear(mRenderer);
            float scale = std::min(static_cast<float>(outW) / LOGICAL_W, static_cast<float>(outH) / LOGICAL_H);
            float dstW = LOGICAL_W * scale;
            float dstH = LOGICAL_H * scale;
            float offX = (outW - dstW) * 0.5f;
            float offY = (outH - dstH) * 0.5f;
            DrawWidescreenBackdrop(outW, outH, offX, offY, dstW, dstH, scale);
            SDL_FRect dst{offX, offY, dstW, dstH};
            SDL_RenderCopyF(mRenderer, mBackBuffer, nullptr, &dst);
            std::vector<uint8_t> pixels(outW * outH * 4);
            bool ok = (SDL_RenderReadPixels(mRenderer, nullptr, SDL_PIXELFORMAT_ABGR8888, pixels.data(), outW * 4) == 0);
            SDL_SetRenderTarget(mRenderer, nullptr);
            SDL_DestroyTexture(wideTex);
            if (ok) return stbi_write_png(path.c_str(), outW, outH, 4, pixels.data(), outW * 4) != 0;
        }
    }
    SDL_SetRenderTarget(mRenderer, mBackBuffer);
    std::vector<uint8_t> pixels(mLogicalW * LOGICAL_H * 4);
    if (SDL_RenderReadPixels(mRenderer, nullptr, SDL_PIXELFORMAT_ABGR8888, pixels.data(), mLogicalW * 4) != 0) {
        SDL_SetRenderTarget(mRenderer, nullptr);
        return false;
    }
    SDL_SetRenderTarget(mRenderer, nullptr);
    return stbi_write_png(path.c_str(), mLogicalW, LOGICAL_H, 4, pixels.data(), mLogicalW * 4) != 0;
}

// Nearest-rank percentile over sorted millisecond samples (n=600 -> p50 = the 300th smallest,
// p95 = the 570th, p99 = the 594th). Matches the definition used by the perf-optimization skill's
// frame-time harness, so numbers from both are comparable.
static double PercentileMs(const std::vector<double>& sorted, double p) {
    if (sorted.empty()) return 0.0;
    size_t k = (size_t)std::ceil(p * (double)sorted.size());
    if (k < 1) k = 1;
    if (k > sorted.size()) k = sorted.size();
    return sorted[k - 1];
}

// One per-frame stage series -> its p50/p95/p99 in ms, printed as the machine-readable "PERF <tag>"
// line. An empty series prints zeros, so a missing stage never breaks a CI grep.
struct PerfPcts {
    double p50 = 0.0, p95 = 0.0, p99 = 0.0;
};
static PerfPcts PrintPerfPcts(const char* tag, const std::vector<double>& v) {
    std::vector<double> s = v;
    std::sort(s.begin(), s.end());
    PerfPcts r{PercentileMs(s, 0.50), PercentileMs(s, 0.95), PercentileMs(s, 0.99)};
    std::printf("PERF %s p50=%.3f p95=%.3f p99=%.3f n=%d\n", tag, r.p50, r.p95, r.p99, (int)s.size());
    return r;
}

// A frame total measured with the presented path is dominated by the window/vsync wait, so every
// stage reports its own percentiles and "work" = update + draw is what a hot-path change moves.
static void PrintPerfBench(const std::vector<double>& samples, int warmup, bool meow, const char* screen,
                           int level, int canvasW, int framesRun, const std::vector<double>& upd,
                           const std::vector<double>& draw, const std::vector<double>& pres) {
    std::vector<double> work;
    for (size_t i = 0; i < upd.size() && i < draw.size(); ++i) work.push_back(upd[i] + draw[i]);
    PrintPerfPcts("work", work);
    const PerfPcts u = PrintPerfPcts("update", upd);
    const PerfPcts d = PrintPerfPcts("draw", draw);
    const PerfPcts p = PrintPerfPcts("present", pres);
    std::printf("PERF split update=%.3f/%.3f/%.3f draw=%.3f/%.3f/%.3f present=%.3f/%.3f/%.3f\n",
                u.p50, u.p95, u.p99, d.p50, d.p95, d.p99, p.p50, p.p95, p.p99);
    if (samples.empty()) {
        std::printf("PERF p50=0.000 p95=0.000 p99=0.000 n=0\n");
        std::fflush(stdout);
        return;
    }
    std::vector<double> sorted = samples;
    std::sort(sorted.begin(), sorted.end());
    double sum = 0.0;
    for (double v : samples) sum += v;
    std::printf("PERF p50=%.3f p95=%.3f p99=%.3f n=%d\n",
                PercentileMs(sorted, 0.50), PercentileMs(sorted, 0.95), PercentileMs(sorted, 0.99),
                (int)samples.size());
    std::printf("PERF-BENCH scene=%s level=%d meow=%d canvas=%dx%d warmup=%d avg=%.3f min=%.3f max=%.3f\n",
                screen, level, meow ? 1 : 0, canvasW, SexyAppBase::LOGICAL_H, warmup, sum / (double)samples.size(),
                sorted.front(), sorted.back());
    std::fflush(stdout);
}

int SexyAppBase::Run() {
    if (mSelfTest) {
        return RunSelfTest();
    }

    mRunning = true;
    const Uint64 freq = SDL_GetPerformanceFrequency();
    Uint64 prev = SDL_GetPerformanceCounter();
    double accum = 0.0;
    constexpr double FIXED_DT = 0.01; // 100 Hz PopCap tick

    // Headless deterministic tick mode
    if (mTargetTicks >= 0 || !mScriptActions.empty()) {
        if (!mScriptActions.empty()) {
            size_t pos = 0;
            while (pos < mScriptActions.size()) {
                size_t comma = mScriptActions.find(',', pos);
                std::string tok = (comma == std::string::npos)
                                      ? mScriptActions.substr(pos)
                                      : mScriptActions.substr(pos, comma - pos);
                pos = (comma == std::string::npos) ? mScriptActions.size() : (comma + 1);
                if (tok.rfind("wait:", 0) == 0) {
                    int ticks = std::atoi(tok.c_str() + 5);
                    for (int t = 0; t < ticks; ++t) {
                        if (mPendingTransition) {
                            auto fn = std::move(mPendingTransition);
                            mPendingTransition = nullptr;
                            fn();
                        }
                        mWidgetMgr.Update();
                        mWidgetMgr.UpdateF(1.0f);
                        ++mUpdateCnt;
                    }
                } else if (tok.rfind("drag:", 0) == 0) {
                    // drag:x1:y1:x2:y2 - press, move, release. Lets the headless sweep verify
                    // the tap-vs-pan dead zone without a real touch screen.
                    int vals[4] = {0, 0, 0, 0};
                    std::string rest = tok.substr(5);
                    size_t start = 0;
                    for (int k = 0; k < 4; ++k) {
                        size_t col = rest.find(':', start);
                        std::string part = (col == std::string::npos) ? rest.substr(start)
                                                                     : rest.substr(start, col - start);
                        vals[k] = std::atoi(part.c_str());
                        if (col == std::string::npos) break;
                        start = col + 1;
                    }
                    mWidgetMgr.MouseMove(vals[0], vals[1]);
                    mWidgetMgr.MouseDown(vals[0], vals[1], 0);
                    int midX = (vals[0] + vals[2]) / 2, midY = (vals[1] + vals[3]) / 2;
                    mWidgetMgr.MouseMove(midX, midY);
                    mWidgetMgr.MouseMove(vals[2], vals[3]);
                    mWidgetMgr.MouseUp(vals[2], vals[3], 0);
                } else if (tok.rfind("down:", 0) == 0) {
                    std::string rest = tok.substr(5);
                    size_t col = rest.find(':');
                    if (col != std::string::npos) {
                        int cx = std::atoi(rest.substr(0, col).c_str());
                        int cy = std::atoi(rest.substr(col + 1).c_str());
                        mWidgetMgr.MouseMove(cx, cy);
                        mWidgetMgr.MouseDown(cx, cy, 0);
                    }
                } else if (tok.rfind("move:", 0) == 0 || tok.rfind("up:", 0) == 0) {
                    // move:x:y / up:x:y —— 分帧的移动与抬起。drag: 在一次 token 里就按-移-抬，
                    // 造不出「快速拖 300px 再松手」的节奏，惯性滑行与 250ms 点按窗口测不了。
                    const bool isUp = (tok.rfind("up:", 0) == 0);
                    std::string rest = tok.substr(isUp ? 3 : 5);
                    size_t col = rest.find(':');
                    if (col != std::string::npos) {
                        int cx = std::atoi(rest.substr(0, col).c_str());
                        int cy = std::atoi(rest.substr(col + 1).c_str());
                        mWidgetMgr.MouseMove(cx, cy);
                        if (isUp) mWidgetMgr.MouseUp(cx, cy, 0);
                    }
                } else if (tok.rfind("click:", 0) == 0) {
                    std::string rest = tok.substr(6);
                    size_t col = rest.find(':');
                    if (col != std::string::npos) {
                        int cx = std::atoi(rest.substr(0, col).c_str());
                        int cy = std::atoi(rest.substr(col + 1).c_str());
                        mWidgetMgr.MouseMove(cx, cy);
                        mWidgetMgr.MouseDown(cx, cy, 0);
                        mWidgetMgr.MouseUp(cx, cy, 0);
                    }
                    if (mPendingTransition) {
                        auto fn = std::move(mPendingTransition);
                        mPendingTransition = nullptr;
                        fn();
                    }
                } else if (tok.rfind("resize:", 0) == 0) {
                    // QA: resize:WxH - run the real resize path (SDL_WINDOWEVENT_RESIZED ->
                    // OnWindowResized) on demand, so the comics/board/map resize branches are
                    // testable headless at any aspect. A bad size fails the run (exit 2).
                    int rw = 0, rh = 0;
                    if (!ParseResizeSpec(tok.substr(7), rw, rh) || !SimulateWindowResize(rw, rh)) {
                        SDL_Log("[script] resize rejected: '%s' (want WxH, positive ints)", tok.c_str());
                        ++mResizeRejects;
                    }
                } else if (!tok.empty()) {
                    RunScriptCommand(tok);
                    if (mPendingTransition) {
                        auto fn = std::move(mPendingTransition);
                        mPendingTransition = nullptr;
                        fn();
                    }
                }
            }
        }
        for (int t = 0; t < std::max(0, mTargetTicks); ++t) {
            if (mHasHover && t == std::max(0, mTargetTicks - 25)) {
                mWidgetMgr.MouseMove(mHoverX, mHoverY);
            }
            if (mHasClick && t == std::max(0, mTargetTicks - 15)) {
                mWidgetMgr.MouseMove(mClickX, mClickY);
                mWidgetMgr.MouseDown(mClickX, mClickY, 0);
                mWidgetMgr.MouseUp(mClickX, mClickY, 0);
            }
            mWidgetMgr.Update();
            mWidgetMgr.UpdateF(1.0f);
            ++mUpdateCnt;
        }
        if (!mScriptActions.empty() || mTargetTicks >= 0) RunScriptCommand("status");
        if (mDeferredInit) {
            auto fn = std::move(mDeferredInit);
            mDeferredInit = nullptr;
            fn();
        }
        SDL_SetRenderTarget(mRenderer, mBackBuffer);
        SDL_SetRenderDrawColor(mRenderer, 0, 0, 0, 255);
        SDL_RenderClear(mRenderer);
        Graphics g(mRenderer);
        mWidgetMgr.DrawScreen(&g);
        SDL_SetRenderTarget(mRenderer, nullptr);

        if (mResizeRejects > 0) {
            SDL_Log("[script] %d resize:WxH command(s) rejected", mResizeRejects);
            return 2;
        }
        // Mission 4: a requested QA suite owns the exit code (0/1). Default -1 keeps the
        // historical 0 for every other script/ticks run.
        if (mQaSuiteExit >= 0) return mQaSuiteExit;
        if (!mScreenshotPath.empty()) {
            bool ok = SaveScreenshotPNG(mScreenshotPath);
            SDL_Log("Saved screenshot %s: %s", mScreenshotPath.c_str(), ok ? "OK" : "FAIL");
            return ok ? 0 : 1;
        }
        return 0;
    }

    int frameNo = 0;
    double frameAccumMs = 0.0, frameMaxMs = 0.0;
    Uint64 lastFrameTick = SDL_GetTicks64();
    // --perf-bench reuses this loop (and --frames' notion of a frame) but samples with the
    // high-resolution counter: SDL_GetTicks64 is 1 ms, which would quantise a 2-5 ms frame into
    // two bars. Warm-up frames are dropped so first-use texture/font uploads cannot pollute the
    // tail percentiles; the steady-state sample count is exactly mPerfBench (n=600).
    const int perfWarmup = (mPerfBench > 0) ? std::min(60, std::max(1, mPerfBench / 10)) : 0;
    std::vector<double> perfSamples;
    // Where the frame goes: the 100 Hz fixed step runs 0..N times depending on the real frame time,
    // so each stage keeps its own samples and none is averaged into the present/vsync wait.
    std::vector<double> perfUpd, perfDraw, perfPres;
    Uint64 perfPrev = SDL_GetPerformanceCounter();
    if (mPerfBench > 0) {
        perfSamples.reserve((size_t)mPerfBench);
        perfUpd.reserve((size_t)mPerfBench);
        perfDraw.reserve((size_t)mPerfBench);
        perfPres.reserve((size_t)mPerfBench);
    }
    while (mRunning) {
        if (mPendingTransition) {
            auto fn = std::move(mPendingTransition);
            mPendingTransition = nullptr;
            fn();
        }
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) {
                mRunning = false;
            } else if (ev.type == SDL_WINDOWEVENT) {
                HandleWindowEvent(ev.window);
            } else if (ev.type == SDL_MOUSEWHEEL) {
                if (ev.wheel.y != 0) OnZoomInput(static_cast<float>(ev.wheel.y) * 0.15f);
            } else if (ev.type == SDL_FINGERDOWN) {
                if (SDL_GetNumTouchFingers(ev.tfinger.touchId) >= 2) {
                    mMultiTouchActive = true;
                    OnMultiTouchCancelDrag();
                }
            } else if (ev.type == SDL_FINGERUP) {
                if (SDL_GetNumTouchFingers(ev.tfinger.touchId) == 0) {
                    mMultiTouchActive = false;
                }
            } else if (ev.type == SDL_MULTIGESTURE) {
                mMultiTouchActive = true;
                OnMultiTouchCancelDrag();
                if (std::fabs(ev.mgesture.dDist) > 0.002f) {
                    // SDL 给的 x/y 就是两指中点的窗口归一化坐标；换成逻辑坐标后交给 Board
                    // 当缩放锚点，捏合过程中锚点下的世界点就不会漂。
                    int winW = 0, winH = 0, ax = -1, ay = -1;
                    SDL_GetWindowSize(mWindow, &winW, &winH);
                    if (winW > 0 && winH > 0) {
                        WindowToLogical((int)std::lround(ev.mgesture.x * winW),
                                        (int)std::lround(ev.mgesture.y * winH), ax, ay);
                    }
                    OnZoomInput(ev.mgesture.dDist * 3.5f, (float)ax, (float)ay);
                }
            } else if (ev.type == SDL_MOUSEMOTION) {
                if (mMultiTouchActive) continue;
                int lx = 0, ly = 0;
                WindowToLogical(ev.motion.x, ev.motion.y, lx, ly);
                mWidgetMgr.MouseMove(lx, ly);
            } else if (ev.type == SDL_MOUSEBUTTONDOWN) {
                if (mMultiTouchActive) continue;
                if (mLogicalW == LOGICAL_W) {
                    int winW = LOGICAL_W, winH = LOGICAL_H;
                    SDL_GetWindowSize(mWindow, &winW, &winH);
                    float scale = std::min(static_cast<float>(winW) / LOGICAL_W, static_cast<float>(winH) / LOGICAL_H);
                    float dstW = LOGICAL_W * scale;
                    float offX = (winW - dstW) * 0.5f;
                    if (ev.button.button == SDL_BUTTON_LEFT && offX >= 56.0f * scale &&
                        (ev.button.x < offX || ev.button.x > offX + dstW)) {
                        int outW = winW, outH = winH;
                        SDL_GetRendererOutputSize(mRenderer, &outW, &outH);
                        float sx = (winW > 0) ? (float)outW / (float)winW : 1.0f;
                        float sy = (winH > 0) ? (float)outH / (float)winH : 1.0f;
                        float oScale = std::min((float)outW / LOGICAL_W, (float)outH / LOGICAL_H);
                        float oDstW = LOGICAL_W * oScale;
                        float oOffX = (outW - oDstW) * 0.5f;
                        bool isRight = (ev.button.x > offX + dstW);
                        if (OnSideWingClick(isRight, (int)(ev.button.x * sx), (int)(ev.button.y * sy), outW, outH, oOffX, oDstW, oScale)) {
                            continue;
                        }
                    }
                }
                int lx = 0, ly = 0;
                WindowToLogical(ev.button.x, ev.button.y, lx, ly);
                mWidgetMgr.MouseDown(lx, ly, ev.button.button == SDL_BUTTON_RIGHT ? 1 : 0);
            } else if (ev.type == SDL_MOUSEBUTTONUP) {
                int lx = 0, ly = 0;
                WindowToLogical(ev.button.x, ev.button.y, lx, ly);
                mWidgetMgr.MouseUp(lx, ly, ev.button.button == SDL_BUTTON_RIGHT ? 1 : 0);
            } else if (ev.type == SDL_KEYDOWN) {
                mWidgetMgr.KeyDown(ev.key.keysym.sym);
            }
        }

        Uint64 now = SDL_GetPerformanceCounter();
        double dt = static_cast<double>(now - prev) / static_cast<double>(freq);
        prev = now;
        if (dt > 0.1) dt = 0.1;
        accum += dt;

        const Uint64 tUpd0 = mPerfBench > 0 ? SDL_GetPerformanceCounter() : 0;
        while (accum >= FIXED_DT) {
            mWidgetMgr.Update();
            mWidgetMgr.UpdateF(1.0f);
            ++mUpdateCnt;
            accum -= FIXED_DT;
        }
        const Uint64 tUpd1 = mPerfBench > 0 ? SDL_GetPerformanceCounter() : 0;

        SDL_SetRenderTarget(mRenderer, mBackBuffer);
        SDL_SetRenderDrawColor(mRenderer, 0, 0, 0, 255);
        SDL_RenderClear(mRenderer);
        Graphics g(mRenderer);
        mWidgetMgr.DrawScreen(&g);
        const Uint64 tDraw1 = mPerfBench > 0 ? SDL_GetPerformanceCounter() : 0;
        PresentToWindow();
        // Same warm-up gate as the frame total (frameNo is incremented just below), so every
        // "PERF <stage> ... n=" line and "PERF p50=" describe the same 600 steady-state frames.
        if (mPerfBench > 0 && frameNo + 1 > perfWarmup) {
            const Uint64 tPres1 = SDL_GetPerformanceCounter();
            const double toMs = 1000.0 / (double)freq;
            perfUpd.push_back((double)(tUpd1 - tUpd0) * toMs);
            perfDraw.push_back((double)(tDraw1 - tUpd1) * toMs);
            perfPres.push_back((double)(tPres1 - tDraw1) * toMs);
        }
        {
            const Uint64 nowTick = SDL_GetTicks64();
            const double ms = (double)(nowTick - lastFrameTick);
            lastFrameTick = nowTick;
            frameAccumMs += ms;
            if (ms > frameMaxMs) frameMaxMs = ms;
        }
        ++frameNo;
        if (mPerfBench > 0) {
            const Uint64 nowHi = SDL_GetPerformanceCounter();
            const double sampleMs = (double)(nowHi - perfPrev) * 1000.0 / (double)freq;
            perfPrev = nowHi;
            if (frameNo > perfWarmup && (int)perfSamples.size() < mPerfBench) perfSamples.push_back(sampleMs);
        }
        if (frameNo == 1 && mTimeLoad) {
            std::printf("LOAD first frame presented +%llums\n",
                        (unsigned long long)SDL_GetTicks64());
            std::fflush(stdout);
        }
        if (mDeferredInit) {
            auto fn = std::move(mDeferredInit);
            mDeferredInit = nullptr;
            fn();
        }
        // --perf-bench owns the stop condition when present: it needs its full sample window even
        // if --frames asked for fewer, otherwise the PERF line would silently never print.
        if (mPerfBench > 0 && frameNo >= mPerfBench + perfWarmup) {
            // Say which path was measured: a hidden window renders for real but its present is only
            // the submit/blob step, so the recorded renderer vsync flag is reported, never assumed.
            SDL_RendererInfo ri{};
            SDL_GetRendererInfo(mRenderer, &ri);
            std::printf("PERF-BENCH-MODE mode=%s hidden=%d vsync=%d renderer=%s\n", mPerfBenchPresent ? "present" : "work",
                        (SDL_GetWindowFlags(mWindow) & SDL_WINDOW_HIDDEN) ? 1 : 0,
                        (ri.flags & SDL_RENDERER_PRESENTVSYNC) ? 1 : 0, ri.name ? ri.name : "?");
            PrintPerfBench(perfSamples, perfWarmup, mThemeArg == 1, mStartScreen.c_str(), mStartLevel, mLogicalW,
                           frameNo, perfUpd, perfDraw, perfPres);
            if (!mScreenshotPath.empty()) {
                const bool ok = SaveScreenshotPNG(mScreenshotPath);
                SDL_Log("Saved perf-bench screenshot %s: %s", mScreenshotPath.c_str(), ok ? "OK" : "FAIL");
            }
            break;
        }
        if (mFrameLimit > 0 && frameNo >= mFrameLimit) {
            if (mTimeLoad) {
                const int n = std::max(1, frameNo - 1);
                std::printf("FRAMES frames=%d avg=%.1fms max=%.1fms\n", frameNo,
                            frameAccumMs / (double)n, frameMaxMs);
                std::fflush(stdout);
            }
            if (!mScreenshotPath.empty()) {
                const bool ok = SaveScreenshotPNG(mScreenshotPath);
                SDL_Log("Saved frame-limit screenshot %s: %s", mScreenshotPath.c_str(), ok ? "OK" : "FAIL");
            }
            break;
        }
    }
    return 0;
}

} // namespace Sexy

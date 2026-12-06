#include "SexyAppBase.h"
#include "FileIO.h"
#include "stb_image_write.h"
#include <algorithm>
#include <cmath>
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
        else if (a == "--screenshot" && i + 1 < argc) mScreenshotPath = argv[++i];
        else if (a == "--screen" && i + 1 < argc) mStartScreen = argv[++i];
        else if (a == "--level" && i + 1 < argc) mStartLevel = std::atoi(argv[++i]);
        else if (a == "--skip-tutorial") mSkipTutorial = true;
        else if (a == "--script" && i + 1 < argc) mScriptActions = argv[++i];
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

    Uint32 winFlags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
    if (mHeadless) winFlags |= SDL_WINDOW_HIDDEN;
#ifdef __ANDROID__
    winFlags = SDL_WINDOW_FULLSCREEN;
#endif
    mWindow = SDL_CreateWindow("Wonderburg", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                               LOGICAL_W, LOGICAL_H, winFlags);
    if (!mWindow) return false;

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
    Uint32 renFlags = mHeadless ? SDL_RENDERER_SOFTWARE : (SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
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
        SDL_SetRenderTarget(mRenderer, mBackBuffer);
        SDL_SetRenderDrawColor(mRenderer, 0, 0, 0, 255);
        SDL_RenderClear(mRenderer);
        Graphics g(mRenderer);
        mWidgetMgr.DrawScreen(&g);
        SDL_SetRenderTarget(mRenderer, nullptr);

        if (!mScreenshotPath.empty()) {
            bool ok = SaveScreenshotPNG(mScreenshotPath);
            SDL_Log("Saved screenshot %s: %s", mScreenshotPath.c_str(), ok ? "OK" : "FAIL");
            return ok ? 0 : 1;
        }
        return 0;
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
                if (ev.window.event == SDL_WINDOWEVENT_SIZE_CHANGED || ev.window.event == SDL_WINDOWEVENT_RESIZED) {
                    OnWindowResized();
                }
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
                if (std::fabs(ev.mgesture.dDist) > 0.002f) OnZoomInput(ev.mgesture.dDist * 3.5f);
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

        while (accum >= FIXED_DT) {
            mWidgetMgr.Update();
            mWidgetMgr.UpdateF(1.0f);
            ++mUpdateCnt;
            accum -= FIXED_DT;
        }

        SDL_SetRenderTarget(mRenderer, mBackBuffer);
        SDL_SetRenderDrawColor(mRenderer, 0, 0, 0, 255);
        SDL_RenderClear(mRenderer);
        Graphics g(mRenderer);
        mWidgetMgr.DrawScreen(&g);
        PresentToWindow();
    }
    return 0;
}

} // namespace Sexy

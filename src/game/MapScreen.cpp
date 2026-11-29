#include "MapScreen.h"
#include "WonderburgApp.h"
#include "MeowburgTheme.h"
#include "MetaDB.h"
#include "ProfileMgr.h"
#include "Renderer.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace Game {

MapScreen::MapScreen(WonderburgApp* app) : mApp(app) {
    mRes = &app->mResourceMgr;
    Resize(0, 0, 1024, 768);
    RefreshProgress();
    mApp->mSoundMgr.PlaySound(mRes->GetSound("SOUND_UI_MAPENTRY"));
    mApp->mSoundMgr.PlayMusic("Music/Storyline.ogg", true);
}

MapScreen::~MapScreen() {
    delete mPlayBtn;
    delete mMenuBtn;
    delete mThemeBtn;
    delete mAiForgeBtn;
    delete mDialogYesBtn;
    delete mDialogNoBtn;
    delete mDialogOkBtn;
}

void MapScreen::RefreshProgress() {
    auto& db = MetaDB::Inst();
    float restOff = db.GetFloat(0x10a); // 0.145
    if (restOff <= 0.0f) restOff = 0.145f;
    for (int i = 0; i < 39; ++i) {
        mPinScaleOff[i] = restOff;
    }
    mUnlockedBonuses = ProfileMgr::Inst().GetUnlockedBonusCount();

    auto* sheep2 = mRes->GetImage("IMAGE_MAP_ANIM_SHEEPS_02");
    if (sheep2) {
        mSheepFrame[1] = static_cast<float>(sheep2->GetCelCount()) * 0.5f;
    }
    auto pt7b = db.GetPoint(0x7b); // (200, 400)
    int span = std::max(1, pt7b.y - pt7b.x);
    for (int i = 0; i < 3; ++i) {
        mFishDelay[i] = static_cast<float>(pt7b.x + (std::rand() % span));
        mFishFrame[i] = 0.0f;
        mFishKind[i] = std::rand() & 1;
    }
    Renderer::Inst().ResetMapTooltip();
}

void MapScreen::AddedToManager(Sexy::WidgetManager* wm) {
    Widget::AddedToManager(wm);
    auto& db = MetaDB::Inst();

    auto* hdrFont = mRes->GetFont("FONT_HEADER");
    auto* btnFont = mRes->GetFont("FONT_BUTTON");
    const auto& r28 = db.GetRect(0x28);
    const auto& r27 = db.GetRect(0x27);
    Sexy::Color cNorm(r28.mX, r28.mY, r28.mWidth, r28.mHeight);
    Sexy::Color cHi(r27.mX, r27.mY, r27.mWidth, r27.mHeight);

    mPlayBtn = new Sexy::ButtonWidget(1, this);
    mPlayBtn->SetFont(hdrFont);
    mPlayBtn->mLabel = db.GetStr(0xf7); // '进入游戏'
    mPlayBtn->mButtonImage = mRes->GetImage("IMAGE_MAP_BTN_NORMAL");
    mPlayBtn->mOverImage = mRes->GetImage("IMAGE_MAP_BTN_OVER");
    mPlayBtn->mDownImage = mRes->GetImage("IMAGE_MAP_BTN_DOWN");
    mPlayBtn->mTextOffsetY = -4;
    mPlayBtn->SetColor(Sexy::ButtonWidget::COLOR_LABEL, cNorm);
    mPlayBtn->SetColor(Sexy::ButtonWidget::COLOR_LABEL_HILITE, cHi);
    int pw = (int)std::round((mPlayBtn->mButtonImage ? mPlayBtn->mButtonImage->GetWidth() : 220) * 1.15f);
    int ph = (int)std::round((mPlayBtn->mButtonImage ? mPlayBtn->mButtonImage->GetHeight() : 70) * 1.15f);
    mPlayBtn->mFontScale = 1.15f;
    auto pt5a = db.GetPoint(0x5a); // (0, 570)
    mPlayBtn->Resize((1024 - pw) / 2, pt5a.y - 6, pw, ph);
    wm->AddWidget(mPlayBtn);

    mMenuBtn = new Sexy::ButtonWidget(2, this);
    mMenuBtn->SetFont(btnFont);
    mMenuBtn->mLabel = db.GetStr(0xf8); // '菜单'
    mMenuBtn->mButtonImage = mRes->GetImage("IMAGE_DIALOG_BUTTON_NORMAL");
    mMenuBtn->mOverImage = mRes->GetImage("IMAGE_DIALOG_BUTTON_OVER");
    mMenuBtn->mDownImage = mRes->GetImage("IMAGE_DIALOG_BUTTON_DOWN");
    mMenuBtn->mTextOffsetY = -4;
    mMenuBtn->SetColor(Sexy::ButtonWidget::COLOR_LABEL, cNorm);
    mMenuBtn->SetColor(Sexy::ButtonWidget::COLOR_LABEL_HILITE, cHi);
    int mwBase = mMenuBtn->mButtonImage ? mMenuBtn->mButtonImage->GetWidth() : 160;
    int mhBase = mMenuBtn->mButtonImage ? mMenuBtn->mButtonImage->GetHeight() : 46;
    int mw = 204;
    int mh = 56;
    mMenuBtn->mFontScale = 1.22f;
    mMenuBtn->Resize((1024 - mw) / 2, 702, mw, mh);
    wm->AddWidget(mMenuBtn);

    // Modal dialog buttons (hidden initially)
    int dw = (int)std::round((float)mwBase * 1.16f);
    int dh = (int)std::round((float)mhBase * 1.16f);
    auto makeDlgBtn = [&](int id, const std::u16string& label, int x, int y) {
        auto* b = new Sexy::ButtonWidget(id, this);
        b->SetFont(btnFont);
        b->mLabel = label;
        b->mButtonImage = mRes->GetImage("IMAGE_DIALOG_BUTTON_NORMAL");
        b->mOverImage = mRes->GetImage("IMAGE_DIALOG_BUTTON_OVER");
        b->mDownImage = mRes->GetImage("IMAGE_DIALOG_BUTTON_DOWN");
        b->mTextOffsetY = -4;
        b->mFontScale = 1.16f;
        b->SetColor(Sexy::ButtonWidget::COLOR_LABEL, cNorm);
        b->SetColor(Sexy::ButtonWidget::COLOR_LABEL_HILITE, cHi);
        b->Resize(x, y, dw, dh);
        b->mVisible = false;
        wm->AddWidget(b);
        return b;
    };
    mDialogYesBtn = makeDlgBtn(101, u"是", 512 - dw - 18, 490);
    mDialogNoBtn  = makeDlgBtn(102, u"否", 512 + 18, 490);
    mDialogOkBtn  = makeDlgBtn(103, u"确定", 512 - dw / 2, 490);

    mThemeBtn = makeDlgBtn(70, MeowburgTheme::Inst().mEnabled ? u"模式: MEOWBURG" : u"模式: 奇迹小镇", 20, 16);
    mThemeBtn->Resize(20, 16, 232, 50);
    mThemeBtn->mVisible = true;
    mAiForgeBtn = makeDlgBtn(71, u"AI 生成新小镇", 264, 16);
    mAiForgeBtn->Resize(264, 16, 232, 50);
    mAiForgeBtn->mVisible = MeowburgTheme::Inst().mEnabled;
}

void MapScreen::RemovedFromManager(Sexy::WidgetManager* wm) {
    Widget::RemovedFromManager(wm);
    if (mPlayBtn) wm->RemoveWidget(mPlayBtn);
    if (mMenuBtn) wm->RemoveWidget(mMenuBtn);
    if (mThemeBtn) wm->RemoveWidget(mThemeBtn);
    if (mAiForgeBtn) wm->RemoveWidget(mAiForgeBtn);
    if (mDialogYesBtn) wm->RemoveWidget(mDialogYesBtn);
    if (mDialogNoBtn) wm->RemoveWidget(mDialogNoBtn);
    if (mDialogOkBtn) wm->RemoveWidget(mDialogOkBtn);
}

void MapScreen::OpenConfirmDialog(int levelIdx) {
    mPendingReplayLevel = levelIdx;
    mShowConfirmDialog = true;
    mShowNoticeDialog = false;
    if (mDialogYesBtn) { mDialogYesBtn->mVisible = true; mWidgetManager->BringToFront(mDialogYesBtn); }
    if (mDialogNoBtn)  { mDialogNoBtn->mVisible = true;  mWidgetManager->BringToFront(mDialogNoBtn); }
    if (mDialogOkBtn)  mDialogOkBtn->mVisible = false;
    if (mPlayBtn) mPlayBtn->mDisabled = true;
    if (mMenuBtn) mMenuBtn->mDisabled = true;
}

void MapScreen::OpenNoticeDialog(const std::u16string& msg) {
    mNoticeText = msg;
    mShowNoticeDialog = true;
    mShowConfirmDialog = false;
    if (mDialogYesBtn) mDialogYesBtn->mVisible = false;
    if (mDialogNoBtn)  mDialogNoBtn->mVisible = false;
    if (mDialogOkBtn)  { mDialogOkBtn->mVisible = true; mWidgetManager->BringToFront(mDialogOkBtn); }
    if (mPlayBtn) mPlayBtn->mDisabled = true;
    if (mMenuBtn) mMenuBtn->mDisabled = true;
}

void MapScreen::CloseDialogs() {
    mShowConfirmDialog = false;
    mShowNoticeDialog = false;
    mPendingReplayLevel = -1;
    if (mDialogYesBtn) mDialogYesBtn->mVisible = false;
    if (mDialogNoBtn)  mDialogNoBtn->mVisible = false;
    if (mDialogOkBtn)  mDialogOkBtn->mVisible = false;
    if (mPlayBtn) mPlayBtn->mDisabled = false;
    if (mMenuBtn) mMenuBtn->mDisabled = false;
}

void MapScreen::Update() {
    int tipLevel = (mShowConfirmDialog || mShowNoticeDialog) ? -1 : mHoveredLevel;
    if (tipLevel >= 32 && (tipLevel - 32) >= mUnlockedBonuses) tipLevel = -1;
    Renderer::Inst().UpdateMapTooltip(tipLevel, mMouseX, mMouseY);

    if (mShowConfirmDialog || mShowNoticeDialog) return;

    mPlayGlowAlpha += static_cast<int>(mPlayGlowDir * 3.0f);
    if (mPlayGlowAlpha >= 255) { mPlayGlowAlpha = 255; mPlayGlowDir = -1.0f; }
    else if (mPlayGlowAlpha <= 90) { mPlayGlowAlpha = 90; mPlayGlowDir = 1.0f; }
}

void MapScreen::UpdateF(float frac) {
    UpdateAnimations(frac);
}

void MapScreen::UpdateAnimations(float frac) {
    auto& db = MetaDB::Inst();
    mHoverTime += frac;
    mSceneTime += frac;
    mShipTime += frac;

    float restOff = db.GetFloat(0x10a); // 0.145
    float stepOff = db.GetFloat(0x107); // 0.03
    float kBounce = db.GetFloat(0x108); // 0.013
    float thrBounce = db.GetFloat(0x109); // 0.1
    float ampBounce = db.GetFloat(0x10b); // 0.14
    float freqBounce = db.GetFloat(0x10c); // 0.11

    int totalShown = std::min(39, 32 + mUnlockedBonuses);
    for (int i = 0; i < totalShown; ++i) {
        if (mHoveredLevel == i && !mShowConfirmDialog && !mShowNoticeDialog) {
            if (!mHoverBounceDone) {
                float e = std::exp(-kBounce * mHoverTime);
                mPinScaleOff[i] = e * ampBounce * std::cos(mHoverTime * freqBounce);
                if (e < thrBounce) mHoverBounceDone = true;
            }
        } else if (mPinScaleOff[i] != restOff) {
            if (mPinScaleOff[i] < restOff) {
                mPinScaleOff[i] = std::min(restOff, mPinScaleOff[i] + stepOff * frac);
            } else {
                mPinScaleOff[i] = std::max(restOff, mPinScaleOff[i] - stepOff * frac);
            }
        }
    }

    // Active pin gentle rocking (0x00483ea0)
    int active = ProfileMgr::Inst().GetCurrentActiveLevel();
    if (mHoveredLevel == active && !mShowConfirmDialog && !mShowNoticeDialog) {
        mActivePinTime = std::min(db.GetFloat(0x103), mActivePinTime + db.GetFloat(0x102) * frac);
    } else {
        mActivePinTime = std::max(0.0f, mActivePinTime - db.GetFloat(0x102) * frac);
    }
    auto fpt23 = db.GetFPoint(0x23); // (0.015, 0.03)
    float rockAmp = static_cast<float>(fpt23.x) + mActivePinTime;
    mActivePinAngle = std::sin(mSceneTime * db.GetFloat(0x10d)) * rockAmp;

    // Start button 3 rotating/pulsing stars
    mStarAngle[0] += 0.012f * frac;
    mStarAngle[1] -= 0.016f * frac;
    mStarAngle[2] += 0.020f * frac;
    for (int i = 0; i < 3; ++i) {
        mStarScale[i] = 0.05f * std::sin(mSceneTime * 0.04f + i * 2.1f);
    }

    // 14 animated world-map props (0x00485ae0)
    const float* speeds = db.GetFloatArray(9);
    auto adv = [&](float& f, const char* id, float spd) {
        auto* im = mRes->GetImage(id);
        int cnt = im ? im->GetCelCount() : 1;
        f += spd * frac;
        if (f >= static_cast<float>(cnt)) f = 0.0f;
    };

    if (mUnlockedBonuses > 0) adv(mWheelFrame, "IMAGE_MAP_ANIM_WHEEL", speeds ? speeds[0] : 0.15f);

    if (mUnlockedBonuses > 3) {
        float wfSpd = speeds ? speeds[1] : 0.1f;
        if (mWindFlagWait > 0.0f) {
            mWindFlagWait -= frac;
        } else {
            mWindFlagFrame += wfSpd * frac;
            auto* wf = mRes->GetImage("IMAGE_MAP_ANIM_WIND_FLAG");
            int cnt = wf ? wf->GetCelCount() : 37;
            if (mWindFlagFrame >= static_cast<float>(cnt)) {
                mWindFlagFrame = 0.0f;
                mWindFlagWait = static_cast<float>(db.GetInt(9)); // 300
            } else {
                const int32_t* pauses = db.GetIntArray(10); // [10, 29]
                int pLen = db.GetArrayLen(10);
                int cur = static_cast<int>(mWindFlagFrame);
                for (int k = 0; k < pLen; ++k) {
                    if (cur == pauses[k] && mWindFlagPauseIdx != cur) {
                        mWindFlagPauseIdx = cur;
                        mWindFlagWait = static_cast<float>(db.GetInt(9));
                        break;
                    }
                }
                if (mWindFlagWait <= 0.0f && cur != mWindFlagPauseIdx) mWindFlagPauseIdx = -1;
            }
        }
        adv(mBonus04Frame, "IMAGE_ANIM_BONUS04", speeds ? speeds[2] : 0.1f);
    }

    adv(mFlagFrame[0], "IMAGE_MAP_ANIM_FLAG_01", speeds ? speeds[3] : 0.105f);
    if (mUnlockedBonuses > 6) adv(mFlagFrame[1], "IMAGE_MAP_ANIM_FLAG_02", speeds ? speeds[4] : 0.099f);
    if (mUnlockedBonuses > 2) adv(mFlagFrame[2], "IMAGE_MAP_ANIM_FLAG_03", speeds ? speeds[5] : 0.1f);
    adv(mSheepFrame[0], "IMAGE_MAP_ANIM_SHEEPS_01", speeds ? speeds[6] : 0.1f);
    adv(mSheepFrame[1], "IMAGE_MAP_ANIM_SHEEPS_02", speeds ? speeds[7] : 0.1f);

    mShipAngle = db.GetFloat(0x110) * std::sin(mShipTime * db.GetFloat(0x111)); // 0.04 * sin(t * 0.015)

    if (mUnlockedBonuses > 1) {
        int maxA = db.GetInt(8); // 150
        mLightAlpha = (std::sin(mSceneTime * db.GetFloat(0xfa)) + 1.0f) * static_cast<float>(maxA) * 0.5f;
    }

    auto pt7b = db.GetPoint(0x7b); // (200, 400)
    int span = std::max(1, pt7b.y - pt7b.x);
    for (int i = 0; i < 3; ++i) {
        if (mFishDelay[i] <= 0.0f) {
            const char* fid = (mFishKind[i] == 0) ? "IMAGE_MAP_ANIM_FISH_01" : "IMAGE_MAP_ANIM_FISH_02";
            auto* fimg = mRes->GetImage(fid);
            int cnt = fimg ? fimg->GetCelCount() : 28;
            float fspd = speeds ? speeds[10 + i] : 0.1f;
            mFishFrame[i] += fspd * frac;
            if (mFishFrame[i] >= static_cast<float>(cnt)) {
                mFishFrame[i] = 0.0f;
                mFishDelay[i] = static_cast<float>(pt7b.x + (std::rand() % span));
                mFishKind[i] = std::rand() & 1;
            }
        } else {
            mFishDelay[i] -= frac;
        }
    }
}

void MapScreen::UpdateHitTest(int x, int y) {
    if (mShowConfirmDialog || mShowNoticeDialog) {
        mHoveredLevel = -1;
        return;
    }
    auto& db = MetaDB::Inst();
    const Sexy::Point* pts = db.GetPointArray(0x119);
    if (!pts) return;

    int prev = mHoveredLevel;
    mHoveredLevel = -1;
    int active = ProfileMgr::Inst().GetCurrentActiveLevel();
    int hitRadius = 38;
    auto* bonusPinImg = mRes->GetImage("IMAGE_MAP_POINTS_BONUS");
    int bonusRad = std::max(36, bonusPinImg ? (bonusPinImg->GetWidth() / 2 + 8) : 32);

    float bestDist = 1e9f;
    int totalShown = std::min(39, 32 + mUnlockedBonuses);
    for (int i = 0; i < totalShown; ++i) {
        int dx = x - pts[i].x;
        int dy = y - pts[i].y;
        float dist = std::sqrt(static_cast<float>(dx * dx + dy * dy));
        if (i < 32) {
            if (dist < static_cast<float>(hitRadius) && dist < bestDist) {
                if (i <= active || mCheatEnabled) {
                    bestDist = dist;
                    mHoveredLevel = i;
                    mHoverBounceDone = false;
                }
            }
        } else {
            if (dist < static_cast<float>(bonusRad) && dist < bestDist) {
                if ((i - 32) < mUnlockedBonuses) {
                    bestDist = dist;
                    mHoveredLevel = i;
                    mHoverBounceDone = false;
                }
            }
        }
    }

    // Pixel-accurate hit-test on built chapter bonus landmarks (0x004825f0)
    if (mHoveredLevel == -1 && mUnlockedBonuses > 0) {
        const Sexy::Point* bPts = db.GetPointArray(0x199);
        if (bPts) {
            for (int i = 0; i < mUnlockedBonuses && i < 7; ++i) {
                char id[32];
                std::snprintf(id, sizeof(id), "IMAGE_MAP_BONUS_0%d", i + 1);
                auto* bImg = mRes->GetImage(id);
                if (!bImg) continue;
                int lx = x - bPts[i].x;
                int ly = y - bPts[i].y;
                if (bImg->IsPixelOpaque(lx, ly, 0)) {
                    mHoveredLevel = 32 + i;
                    mHoverBounceDone = false;
                    break;
                }
            }
        }
    }

    if (prev != mHoveredLevel) {
        mHoverTime = 0.0f;
    }
}

void MapScreen::MouseMove(int x, int y) {
    mMouseX = x;
    mMouseY = y;
    UpdateHitTest(x, y);
}

void MapScreen::MouseDown(int x, int y, int btn) {
    if (btn != 0) return;
    mMouseX = x;
    mMouseY = y;
    UpdateHitTest(x, y);
    if (mShowConfirmDialog || mShowNoticeDialog) return;

    auto& db = MetaDB::Inst();
    const Sexy::Point* pts = db.GetPointArray(0x119);
    int hitRadius = 38;
    int totalShown = std::min(39, 32 + mUnlockedBonuses);

    if (pts) {
        int bestIdx = -1;
        float bestDist = 1e9f;
        for (int i = 0; i < totalShown; ++i) {
            int dx = x - pts[i].x;
            int dy = y - pts[i].y;
            float dist = std::sqrt(static_cast<float>(dx * dx + dy * dy));
            if (dist < static_cast<float>(hitRadius) && dist < bestDist) {
                bestDist = dist;
                bestIdx = i;
            }
        }
        if (bestIdx >= 0) {
            if (bestIdx < 32) {
                ButtonDepress(bestIdx + 4);
            } else if ((bestIdx - 32) < mUnlockedBonuses) {
                ButtonDepress(bestIdx + 5);
            } else {
                mApp->mSoundMgr.PlaySound(mRes->GetSound("SOUND_UI_CLICK_BUTTON_BLOCKED"));
            }
            return;
        }
    }

    if (mHoveredLevel >= 32 && (mHoveredLevel - 32) < mUnlockedBonuses) {
        ButtonDepress(mHoveredLevel + 5);
    }
}

void MapScreen::KeyDown(int key) {
    static const int seq[6] = {'c', 'h', 'e', 'a', 't', 's'};
    int low = (key >= 'A' && key <= 'Z') ? (key + 32) : key;
    if (low == seq[mCheatIdx]) {
        ++mCheatIdx;
        if (mCheatIdx == 6) {
            mCheatIdx = 0;
            mCheatEnabled = !mCheatEnabled;
            mApp->mSoundMgr.PlaySound(mRes->GetSound(mCheatEnabled ? "SOUND_UI_CLICK" : "SOUND_UI_CLICK_BUTTON_BLOCKED"));
        }
        return;
    } else {
        mCheatIdx = (low == 'c') ? 1 : 0;
    }

    if (mCheatEnabled && key >= '0' && key <= '7') {
        ProfileMgr::Inst().SetChapterProgress(key - '0');
        RefreshProgress();
    }
}

void MapScreen::ButtonDepress(int id) {
    if (id == 101) {
        int lvl = mPendingReplayLevel;
        CloseDialogs();
        if (lvl >= 0) mApp->StartLevel(lvl);
        return;
    }
    if (id == 102 || id == 103) {
        CloseDialogs();
        return;
    }
    if (mShowConfirmDialog || mShowNoticeDialog) return;

    mApp->mSoundMgr.PlaySound(mRes->GetSound("SOUND_UI_CLICK"));
    if (id == 1) {
        int active = ProfileMgr::Inst().GetCurrentActiveLevel();
        int lvl = std::min(active, 31);
        const int introLvls[7] = {0, 4, 9, 14, 19, 24, 29};
        for (int ep = 0; ep < 7; ++ep) {
            if (lvl == introLvls[ep] && ProfileMgr::Inst().mLevelStatus[lvl] == 0) {
                mApp->ShowComicsScreen(ep * 2, lvl);
                return;
            }
        }
        mApp->StartLevel(lvl);
    } else if (id == 70) {
        MeowburgTheme::Inst().mEnabled = !MeowburgTheme::Inst().mEnabled;
        if (mThemeBtn) mThemeBtn->mLabel = MeowburgTheme::Inst().mEnabled ? u"模式: MEOWBURG" : u"模式: 奇迹小镇";
        if (mAiForgeBtn) mAiForgeBtn->mVisible = MeowburgTheme::Inst().mEnabled;
    } else if (id == 71) {
        mApp->StartCustomAILevel();
    } else if (id == 2) {
        mApp->ShowMainScreen(true, false);
    } else if (id >= 4 && id <= 35) {
        int lvl = id - 4;
        int active = ProfileMgr::Inst().GetCurrentActiveLevel();
        if (lvl > active && !mCheatEnabled) {
            mApp->mSoundMgr.PlaySound(mRes->GetSound("SOUND_UI_CLICK_BUTTON_BLOCKED"));
            return;
        }
        if (lvl < active) {
            OpenConfirmDialog(lvl);
        } else {
            mApp->StartLevel(lvl);
        }
    } else if (id >= 37 && id <= 43) {
        int bonusLvl = id - 5; // 32..38
        mApp->StartLevel(bonusLvl);
    }
}

void MapScreen::DrawStartButtonEffects(Sexy::Graphics* g) {
    if (!mPlayBtn) return;
    auto& db = MetaDB::Inst();
    auto* glow = mRes->GetImage("IMAGE_MAP_BTN_EFF_GLOW");
    auto* s1 = mRes->GetImage("IMAGE_MAP_BTN_EFF_STAR1");
    auto* s2 = mRes->GetImage("IMAGE_MAP_BTN_EFF_STAR2");
    int cx = 512;
    int cy = mPlayBtn->mY + mPlayBtn->mHeight / 2;

    g->SetColorizeImages(true);
    if (glow) {
        g->SetColor(Sexy::Color(255, 255, 255, mPlayGlowAlpha));
        g->DrawImage(glow, cx - glow->GetWidth() / 2, cy - glow->GetHeight() / 2);
    }
    const int32_t* alphas = db.GetIntArray(0x193); // [85, 85, 70]
    const float* offs = db.GetFloatArray(0x194);   // [0.2, 0.4]
    Sexy::Image* stars[3] = {s1, s2, s1};
    for (int i = 0; i < 3; ++i) {
        if (!stars[i]) continue;
        float sc = 1.0f - mStarScale[i];
        float ang = mStarAngle[i] + (i > 0 && offs ? offs[i - 1] : 0.0f);
        Sexy::Transform tr;
        tr.Scale(sc, sc);
        tr.RotateRad(ang);
        int a = alphas ? alphas[i] : 80;
        g->SetColor(Sexy::Color(255, 255, 255, a));
        g->DrawImageTransformF(stars[i], tr, static_cast<float>(cx), static_cast<float>(cy));
    }
    g->SetColorizeImages(false);
}

void MapScreen::DrawBonusLandmarks(Sexy::Graphics* g) {
    const Sexy::Point* pts = MetaDB::Inst().GetPointArray(0x199);
    if (!pts) return;
    for (int i = 0; i < mUnlockedBonuses && i < 7; ++i) {
        char id[32];
        std::snprintf(id, sizeof(id), "IMAGE_MAP_BONUS_0%d", i + 1);
        auto* img = mRes->GetImage(id);
        if (!img) continue;
        if (mHoveredLevel == 32 + i) {
            g->DrawImageCel(img, pts[i].x, pts[i].y, 1);
        }
        g->DrawImageCel(img, pts[i].x, pts[i].y, 0);
    }
}

void MapScreen::DrawPinScaled(Sexy::Graphics* g, int idx) {
    auto& db = MetaDB::Inst();
    const Sexy::Point* pts = db.GetPointArray(0x119);
    if (!pts) return;
    float sc = (1.0f - mPinScaleOff[idx]) * 1.26f;

    if (idx < 32) {
        auto* img = mRes->GetImage("IMAGE_MAP_POINTS");
        if (!img) return;
        int st = ProfileMgr::Inst().mLevelStatus[idx];
        int cel = (st == 1) ? 1 : (st == 2 ? 2 : 0);
        Sexy::Rect src = img->GetCelRect(cel);
        int off = db.GetInt(0x62); // 18
        if (off <= 0) off = 18;
        Sexy::Transform tr;
        tr.Scale(sc, sc);
        g->DrawImageTransformF(img, tr,
            static_cast<float>(pts[idx].x - off + src.mWidth * 0.5f),
            static_cast<float>(pts[idx].y - off + src.mHeight * 0.5f), &src);
    } else {
        auto* img = mRes->GetImage("IMAGE_MAP_POINTS_BONUS_EFF");
        if (!img) img = mRes->GetImage("IMAGE_MAP_POINTS_BONUS");
        if (!img) return;
        Sexy::Transform tr;
        tr.Scale(sc, sc);
        g->DrawImageTransformF(img, tr,
            static_cast<float>(pts[idx].x),
            static_cast<float>(pts[idx].y));
    }
}

void MapScreen::DrawPins(Sexy::Graphics* g) {
    auto& db = MetaDB::Inst();
    const Sexy::Point* pts = db.GetPointArray(0x119);
    if (!pts) return;

    int active = ProfileMgr::Inst().GetCurrentActiveLevel();
    float restOff = db.GetFloat(0x10a);
    int off = db.GetInt(0x62); // 18
    if (off <= 0) off = 18;

    auto* pinImg = mRes->GetImage("IMAGE_MAP_POINTS");
    auto* bonusImg = mRes->GetImage("IMAGE_MAP_POINTS_BONUS");
    auto* bonusEffImg = mRes->GetImage("IMAGE_MAP_POINTS_BONUS_EFF");
    auto* bonusLockedImg = mRes->GetImage("IMAGE_MAP_POINTS_BONUS_LOCKED");

    int totalShown = std::min(39, 32 + mUnlockedBonuses);
    for (int i = 0; i < totalShown; ++i) {
        if (i == active && i < 32) {
            if (pinImg) {
                Sexy::Rect src = pinImg->GetCelRect(3);
                Sexy::Transform tr;
                tr.Scale(1.26f, 1.26f);
                tr.RotateRad(mActivePinAngle);
                g->DrawImageTransformF(pinImg, tr,
                    static_cast<float>(pts[i].x - off + src.mWidth * 0.5f),
                    static_cast<float>(pts[i].y - off + src.mHeight * 0.5f), &src);
            }
            continue;
        }
        if (i == active && i == 32 && bonusEffImg) {
            Sexy::Transform tr;
            tr.Scale(1.26f, 1.26f);
            tr.RotateRad(mActivePinAngle);
            g->DrawImageTransformF(bonusEffImg, tr,
                static_cast<float>(pts[i].x), static_cast<float>(pts[i].y));
            continue;
        }

        if (mHoveredLevel == i || std::abs(mPinScaleOff[i] - restOff) > 0.001f) {
            DrawPinScaled(g, i);
        } else if (i < 32) {
            if (pinImg) {
                int st = ProfileMgr::Inst().mLevelStatus[i];
                int cel = (st == 1) ? 1 : (st == 2 ? 2 : 0);
                Sexy::Rect src = pinImg->GetCelRect(cel);
                Sexy::Transform tr;
                tr.Scale(1.26f, 1.26f);
                g->DrawImageTransformF(pinImg, tr,
                    static_cast<float>(pts[i].x - off + src.mWidth * 0.5f),
                    static_cast<float>(pts[i].y - off + src.mHeight * 0.5f), &src);
            }
        } else {
            bool unlocked = (i - 32) < mUnlockedBonuses;
            Sexy::Image* bimg = unlocked ? bonusImg : bonusLockedImg;
            if (bimg) {
                Sexy::Transform tr;
                tr.Scale(1.26f, 1.26f);
                g->DrawImageTransformF(bimg, tr,
                    static_cast<float>(pts[i].x), static_cast<float>(pts[i].y));
            }
        }
    }
}

void MapScreen::DrawAnimatedProps(Sexy::Graphics* g) {
    auto& db = MetaDB::Inst();
    const Sexy::Point* p8 = db.GetPointArray(8);
    const Sexy::Point* p199 = db.GetPointArray(0x199);
    const Sexy::Point* p19a = db.GetPointArray(0x19a);
    if (!p8 || !p199 || !p19a) return;

    if (mUnlockedBonuses > 0) {
        if (auto* im = mRes->GetImage("IMAGE_MAP_ANIM_WHEEL")) {
            g->DrawImageCel(im, p199[0].x + p8[0].x, p199[0].y + p8[0].y,
                            static_cast<int>(mWheelFrame) % im->GetCelCount());
        }
    }
    if (mUnlockedBonuses > 3) {
        if (auto* im = mRes->GetImage("IMAGE_MAP_ANIM_WIND_FLAG")) {
            int cel = static_cast<int>(mWindFlagFrame) % im->GetCelCount();
            Sexy::Rect src = im->GetCelRect(cel);
            g->DrawImageRotatedF(im,
                static_cast<float>(p199[3].x + p8[1].x),
                static_cast<float>(p199[3].y + p8[1].y),
                db.GetFloat(4), &src);
        }
        if (auto* im = mRes->GetImage("IMAGE_ANIM_BONUS04")) {
            Sexy::Graphics g2(*g);
            float sc = db.GetFloat(1); // 0.76
            if (sc <= 0.0f) sc = 0.76f;
            g2.SetScale(sc, sc, static_cast<float>(p8[2].x), static_cast<float>(p8[2].y));
            g2.DrawImageCel(im, p199[3].x + p8[2].x, p199[3].y + p8[2].y,
                            static_cast<int>(mBonus04Frame) % im->GetCelCount());
        }
    }
    if (auto* im = mRes->GetImage("IMAGE_MAP_ANIM_FLAG_01")) {
        g->DrawImageCel(im, p8[3].x, p8[3].y, static_cast<int>(mFlagFrame[0]) % im->GetCelCount());
    }
    if (mUnlockedBonuses > 6) {
        if (auto* im = mRes->GetImage("IMAGE_MAP_ANIM_FLAG_02")) {
            g->DrawImageCel(im, p199[6].x + p8[4].x, p199[6].y + p8[4].y,
                            static_cast<int>(mFlagFrame[1]) % im->GetCelCount());
        }
    }
    if (mUnlockedBonuses > 2) {
        if (auto* im = mRes->GetImage("IMAGE_MAP_ANIM_FLAG_03")) {
            int cel = static_cast<int>(mFlagFrame[2]) % im->GetCelCount();
            Sexy::Rect src = im->GetCelRect(cel);
            g->DrawImageRotatedF(im,
                static_cast<float>(p199[2].x + p8[5].x),
                static_cast<float>(p199[2].y + p8[5].y),
                db.GetFloat(3), &src); // 0.2
        }
    }
    if (auto* im = mRes->GetImage("IMAGE_MAP_ANIM_SHEEPS_01")) {
        g->DrawImageCel(im, p8[6].x, p8[6].y, static_cast<int>(mSheepFrame[0]) % im->GetCelCount());
    }
    if (auto* im = mRes->GetImage("IMAGE_MAP_ANIM_SHEEPS_02")) {
        g->DrawImageCel(im, p8[7].x, p8[7].y, static_cast<int>(mSheepFrame[1]) % im->GetCelCount());
    }
    if (auto* im = mRes->GetImage("IMAGE_MAP_SHIP")) {
        auto piv = db.GetFPoint(0x24); // (40, 80)
        g->DrawImageRotatedF(im, static_cast<float>(p8[8].x), static_cast<float>(p8[8].y),
                             mShipAngle, static_cast<float>(piv.x), static_cast<float>(piv.y));
    }
    if (mUnlockedBonuses > 1) {
        if (auto* im = mRes->GetImage("IMAGE_MAP_MAP_LIGHTHOUSE_EFF")) {
            g->SetColorizeImages(true);
            g->SetDrawMode(Sexy::DRAWMODE_ADDITIVE);
            g->SetColor(Sexy::Color(255, 255, 255, static_cast<int>(mLightAlpha)));
            g->DrawImage(im, p199[1].x + p8[9].x, p199[1].y + p8[9].y);
            g->SetDrawMode(Sexy::DRAWMODE_NORMAL);
            g->SetColorizeImages(false);
        }
    }
    for (int i = 0; i < 3; ++i) {
        if (mFishDelay[i] <= 0.0f) {
            const char* fid = (mFishKind[i] == 0) ? "IMAGE_MAP_ANIM_FISH_01" : "IMAGE_MAP_ANIM_FISH_02";
            if (auto* im = mRes->GetImage(fid)) {
                g->DrawImageCel(im, p19a[i].x, p19a[i].y,
                                static_cast<int>(mFishFrame[i]) % im->GetCelCount());
            }
        }
    }
    if (mUnlockedBonuses > 4) {
        if (auto* im = mRes->GetImage("IMAGE_MAP_MAP_TAVERN_EFF")) {
            g->SetColorizeImages(true);
            g->SetDrawMode(Sexy::DRAWMODE_ADDITIVE);
            g->SetColor(Sexy::Color(255, 255, 255, static_cast<int>(mLightAlpha)));
            g->DrawImage(im, p199[4].x + p8[13].x, p199[4].y + p8[13].y);
            g->SetDrawMode(Sexy::DRAWMODE_NORMAL);
            g->SetColorizeImages(false);
        }
    }
}

void MapScreen::Draw(Sexy::Graphics* g) {
    auto& ren = Renderer::Inst();
    ren.DrawMapBG(g);
    DrawBonusLandmarks(g);
    DrawPins(g);
    DrawStartButtonEffects(g);
    DrawAnimatedProps(g);
    if (mShowConfirmDialog || mShowNoticeDialog) {
        DrawModalDialog(g);
    }
}

void MapScreen::DrawModalDialog(Sexy::Graphics* g) {
    g->SetColor(Sexy::Color(0, 0, 0, 140));
    g->FillRect(Sexy::Rect(0, 0, 1024, 768));

    auto* box = mRes->GetImage("IMAGE_DIALOG_BOX");
    if (box) {
        g->DrawImage(box, 512 - box->GetWidth() / 2, 384 - box->GetHeight() / 2);
    }
    auto* hdrFont = mRes->GetFont("FONT_HEADER");
    g->SetFont(hdrFont ? hdrFont : mRes->GetFont("FONT_BUTTON"));
    g->SetColor(Sexy::Color(255, 245, 210, 255));
    g->WriteWordWrapped(Sexy::Rect(320, 210, 384, 60), mShowConfirmDialog ? u"重玩关卡" : u"提示", -1, 0);
    std::u16string msg = mShowConfirmDialog ? MetaDB::Inst().GetStr(0xfb) : mNoticeText;
    g->WriteWordWrapped(Sexy::Rect(310, 355, 404, 120), msg, -1, 0);
}

void MapScreen::DrawOverlay(Sexy::Graphics* g) {
    if (mShowConfirmDialog || mShowNoticeDialog) {
        return;
    }
    Renderer::Inst().DrawMapLevelTooltip(g);
}

} // namespace Game

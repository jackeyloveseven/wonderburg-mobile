#include "MainScreen.h"
#include "WonderburgApp.h"
#include "MeowburgTheme.h"
#include "MetaDB.h"
#include "Renderer.h"
#include "EffectsMgr.h"
#include "ProfileMgr.h"
#include <algorithm>
#include <cmath>

namespace Game {

MainScreen::MainScreen(WonderburgApp* app) : mApp(app) {
    mRes = &app->mResourceMgr;
    Resize(0, 0, 1024, 768);
    InitIntro(false, true);
}

MainScreen::~MainScreen() {
    for (int i = 0; i < 4; ++i) {
        delete mMenuButtons[i];
        mMenuButtons[i] = nullptr;
    }
    delete mProfileBtn;
    mProfileBtn = nullptr;
    delete mThemeBtn;
    mThemeBtn = nullptr;
}

void MainScreen::InitIntro(bool fadeIn, bool playIntro) {
    auto& ren = Renderer::Inst();
    for (int i = 0; i < 4; ++i) ren.mPlankHover[i] = 0.0f;

    mFadingIn = fadeIn;
    mFadingOut = false;
    mLabelAlpha = fadeIn ? 0 : 255;
    mIntroActive = playIntro;
    mSlideParam = 1.0f;
    mHoverTimer = 0;
    mFadeTick = 0;
    mSteadyTick = 0;
    mPendingAction = -1;
    mActionDelay = 0.0f;
    mShowingCredits = false;
    mCreditsTick = 0;

    if (playIntro) {
        auto& db = MetaDB::Inst();
        auto fpt30 = db.GetFPoint(0x30); // stone start pos
        auto fpt2f = db.GetFPoint(0x2f); // (1.5, -4.2)
        mStoneX = fpt30.x;
        mStoneY = fpt30.y;
        mStoneScaleY = db.GetFloat(0x147); // 1.0
        mStoneVelX = fpt2f.x;
        mStoneVelY = fpt2f.y;
        mStoneRot = db.GetFloat(0x142);    // -4.71
        mStoneBounceTimer = 0.0f;
        mIntroPhase = 0;

        const Sexy::FPoint* pStart = db.GetFPointArray(0x1b8); // [(834,-60),(824,-60),(848,-60),(850,-60)]
        const Sexy::FPoint* pVel = db.GetFPointArray(0x1b7);   // [(0,6),(0,6),(0,6),(0,6)]
        for (int i = 0; i < 4; ++i) {
            mPlanks[i] = IntroPlank{};
            mPlanks[i].x = pStart ? pStart[i].x : (830.0 + i * 6.0);
            mPlanks[i].y = pStart ? pStart[i].y : -60.0;
            mPlanks[i].vx = pVel ? pVel[i].x : 0.0;
            mPlanks[i].vy = pVel ? pVel[i].y : 6.0;
        }
        mIntroElapsed = 0.0f;
        mTextAlpha = 0;
    }

    mApp->mSoundMgr.PlayMusic("Music/Menu.ogg", true);
    EffectsMgr::Inst().InitMainScreenEffects();
}

void MainScreen::AddedToManager(Sexy::WidgetManager* wm) {
    Widget::AddedToManager(wm);
    auto& db = MetaDB::Inst();

    auto* hdrFont = mRes->GetFont("FONT_HEADER");
    auto* btnFont = mRes->GetFont("FONT_BUTTON");
    const std::u16string* labels = db.GetStrArray(0x2d9); // ['进入游戏','选项设置','项目组','退出']
    const Sexy::Point* plankOff = db.GetPointArray(0x11b);
    const Sexy::Point* btnOff = db.GetPointArray(0x107);
    auto pt5f = db.GetPoint(0x5f); // (810, 390)

    auto* b1Img = mRes->GetImage("IMAGE_ROADMARK_B1");
    int bw = b1Img ? b1Img->GetWidth() : 280;
    int bh = b1Img ? b1Img->GetHeight() : 84;

    for (int i = 0; i < 4; ++i) {
        mMenuButtons[i] = new Sexy::ButtonWidget(i + 1, this);
        mMenuButtons[i]->SetFont(hdrFont);
        if (labels) mMenuButtons[i]->mLabel = labels[i];
        mMenuButtons[i]->mFrameNoDraw = true;
        mMenuButtons[i]->mVisible = !mIntroActive;

        int ox = plankOff ? plankOff[i].x : 0;
        int oy = plankOff ? plankOff[i].y : 0;
        int bx = btnOff ? btnOff[i].x : 0;
        int by = btnOff ? btnOff[i].y : 0;
        int x = pt5f.x + (bx - bw / 2) + ox;
        int y = pt5f.y + (by - (bh * 3) / 6) + oy;
        mMenuButtons[i]->Resize(x, y, bw, (bh * 2) / 3);
        wm->AddWidget(mMenuButtons[i]);
    }
    ApplyButtonColors(mLabelAlpha);

    // Profile switch button (labels[4] = "更换") on bottom-left welcome plaque
    mProfileBtn = new Sexy::ButtonWidget(6, this);
    mProfileBtn->SetFont(btnFont);
    mProfileBtn->mLabel = (db.GetArrayLen(0x2d9) > 4 && labels) ? labels[4] : u"更换";
    mProfileBtn->mButtonImage = mRes->GetImage("IMAGE_DIALOG_BUTTON_NORMAL");
    mProfileBtn->mOverImage = mRes->GetImage("IMAGE_DIALOG_BUTTON_OVER");
    mProfileBtn->mDownImage = mRes->GetImage("IMAGE_DIALOG_BUTTON_DOWN");
    mProfileBtn->mTextOffsetY = db.GetInt(0x52); // -4
    const Sexy::Rect* r28 = &db.GetRect(0x28);
    const Sexy::Rect* r27 = &db.GetRect(0x27);
    mProfileBtn->SetColor(Sexy::ButtonWidget::COLOR_LABEL, Sexy::Color(r28->mX, r28->mY, r28->mWidth, r28->mHeight));
    mProfileBtn->SetColor(Sexy::ButtonWidget::COLOR_LABEL_HILITE, Sexy::Color(r27->mX, r27->mY, r27->mWidth, r27->mHeight));
    auto pt5e = db.GetPoint(0x5e); // (15, 535)
    auto pt3d = db.GetPoint(0x3d); // (-590, 64)
    auto pt56 = db.GetPoint(0x56); // (750, 50)
    int pbx = pt3d.x + (pt56.x - (mProfileBtn->mButtonImage ? mProfileBtn->mButtonImage->GetWidth() / 4 : 40));
    int pby = (pt3d.y - pt56.y) + 0x298;
    int pbw = mProfileBtn->mButtonImage ? mProfileBtn->mButtonImage->GetWidth() : 160;
    int pbh = mProfileBtn->mButtonImage ? mProfileBtn->mButtonImage->GetHeight() : 46;
    if (pbx < 0 || pbx > 400) pbx = pt5e.x + 110;
    if (pby < 500 || pby > 740) pby = pt5e.y + 150;
    mProfileBtn->Resize(pbx, pby, pbw, pbh);
    mProfileBtn->mVisible = !mIntroActive;
    wm->AddWidget(mProfileBtn);

    mThemeBtn = new Sexy::ButtonWidget(7, this);
    mThemeBtn->SetFont(btnFont);
    mThemeBtn->mLabel = MeowburgTheme::Inst().mEnabled ? u"模式: MEOWBURG" : u"模式: 奇迹小镇";
    mThemeBtn->mButtonImage = mRes->GetImage("IMAGE_DIALOG_BUTTON_NORMAL");
    mThemeBtn->mOverImage = mRes->GetImage("IMAGE_DIALOG_BUTTON_OVER");
    mThemeBtn->mDownImage = mRes->GetImage("IMAGE_DIALOG_BUTTON_DOWN");
    mThemeBtn->mTextOffsetY = -4;
    mThemeBtn->mFontScale = 1.08f;
    mThemeBtn->SetColor(Sexy::ButtonWidget::COLOR_LABEL, Sexy::Color(r28->mX, r28->mY, r28->mWidth, r28->mHeight));
    mThemeBtn->SetColor(Sexy::ButtonWidget::COLOR_LABEL_HILITE, Sexy::Color(r27->mX, r27->mY, r27->mWidth, r27->mHeight));
    mThemeBtn->Resize(24, 20, 260, 52);
    wm->AddWidget(mThemeBtn);
}

void MainScreen::RemovedFromManager(Sexy::WidgetManager* wm) {
    Widget::RemovedFromManager(wm);
    for (int i = 0; i < 4; ++i) {
        if (mMenuButtons[i]) wm->RemoveWidget(mMenuButtons[i]);
    }
    if (mProfileBtn) wm->RemoveWidget(mProfileBtn);
    if (mThemeBtn) wm->RemoveWidget(mThemeBtn);
}

void MainScreen::ApplyButtonColors(int alpha) {
    auto& db = MetaDB::Inst();
    const Sexy::Rect* arr115 = db.GetRectArray(0x115);
    Sexy::Color c0 = arr115 ? Sexy::Color(arr115[0].mX, arr115[0].mY, arr115[0].mWidth, alpha) : Sexy::Color(255,255,255,alpha);
    Sexy::Color c1 = arr115 ? Sexy::Color(arr115[1].mX, arr115[1].mY, arr115[1].mWidth, alpha) : Sexy::Color(255,255,0,alpha);
    for (int i = 0; i < 4; ++i) {
        if (mMenuButtons[i]) {
            mMenuButtons[i]->SetColor(Sexy::ButtonWidget::COLOR_LABEL, c0);
            mMenuButtons[i]->SetColor(Sexy::ButtonWidget::COLOR_LABEL_HILITE, c1);
        }
    }
}

void MainScreen::Update() {
    auto& ren = Renderer::Inst();
    if (mShowingCredits) {
        for (int i = 0; i < 4; ++i) if (mMenuButtons[i]) mMenuButtons[i]->mVisible = false;
        if (mThemeBtn) mThemeBtn->mVisible = false;
        ++mSteadyTick;
        ++mCreditsTick;
        return;
    }
    if (mThemeBtn) mThemeBtn->mVisible = true;

    ++mSteadyTick;
    ++mHoverTimer;

    if (mPendingAction >= 0) {
        mActionDelay -= 1.0f;
        if (mActionDelay < 0.0f) {
            if (mPendingAction == 1) {
                mShowingCredits = true;
            } else if (mPendingAction == 3) {
                mApp->Quit();
            }
            mPendingAction = -1;
            mActionDelay = 0.0f;
        }
    }

    UpdateHoverPlanks();
    EffectsMgr::Inst().Update(1.0f);
    ++Renderer::Inst().mSwayTick;
}

void MainScreen::UpdateF(float frac) {
    auto& ren = Renderer::Inst();
    auto& db = MetaDB::Inst();

    bool playHovered = mMenuButtons[0] && mMenuButtons[0]->mIsOver;
    ren.UpdateMainDragon(frac, playHovered);
    ren.UpdateMainClouds(frac);

    float spd = db.GetFloat(0x141); // 1.8
    float dt = spd * frac;

    if (mIntroActive) {
        UpdateIntroStone(dt);
        UpdateIntroPlanks(dt);
        mIntroElapsed += dt;
        float textStart = db.GetFloat(0x140); // 300.0
        if (mIntroElapsed > textStart) {
            int fadeStep = db.GetInt(0x9e); // 4
            mTextAlpha += static_cast<int>(std::round(fadeStep * dt));
            if (mTextAlpha >= 255) {
                mTextAlpha = 255;
                mIntroActive = false;
                for (int i = 0; i < 4; ++i) {
                    if (mMenuButtons[i]) mMenuButtons[i]->mVisible = true;
                }
                if (mProfileBtn) mProfileBtn->mVisible = true;
                ApplyButtonColors(mLabelAlpha);
            }
        }
    }
}

void MainScreen::UpdateIntroStone(float dt) {
    auto& db = MetaDB::Inst();
    auto pt5f = db.GetPoint(0x5f); // (810, 390)
    switch (mIntroPhase) {
    case 0: {
        if (mStoneY >= static_cast<double>(pt5f.y)) {
            mIntroPhase = 1;
            mStoneX = static_cast<double>(pt5f.x);
            mStoneY = static_cast<double>(pt5f.y);
            mStoneRot = 0.0f;
            mStoneScaleY = 1.0f;
            return;
        }
        mStoneX += mStoneVelX * dt;
        mStoneY += mStoneVelY * dt;
        mStoneRot += db.GetFloat(0x144) * dt;   // -0.022
        mStoneScaleY += db.GetFloat(0x148) * dt; // 0.0
        break;
    }
    case 1: {
        mStoneScaleY -= db.GetFloat(0x143) * dt; // 0.021
        if (mStoneScaleY < db.GetFloat(0x146)) { // 0.85
            mIntroPhase = 2;
            mStoneBounceTimer = 0.0f;
        }
        auto fpt2e = db.GetFPoint(0x2e); // (0, -4.2)
        mStoneY -= fpt2e.y * dt;
        break;
    }
    case 2: {
        mStoneBounceTimer += dt;
        mStoneScaleY += db.GetFloat(0x143) * dt;
        auto fpt2f = db.GetFPoint(0x2f); // (1.5, -4.2)
        mStoneX += fpt2f.x * dt;
        mStoneY += fpt2f.y * dt;
        mStoneRot += db.GetFloat(0x145) * dt; // -0.007
        if (mStoneScaleY > 1.0f) {
            mStoneScaleY = 1.0f;
            mIntroPhase = 3;
            mStoneBounceTimer *= 0.8f;
        }
        break;
    }
    case 3: {
        if (mStoneBounceTimer <= 0.0f) {
            mIntroPhase = 4;
            return;
        }
        mStoneBounceTimer -= dt;
        mStoneRot -= db.GetFloat(0x145) * dt;
        auto fpt2f = db.GetFPoint(0x2f);
        mStoneX -= fpt2f.x * dt;
        break;
    }
    case 4: {
        mStoneRot += (db.GetFloat(0x145) * dt) * 0.5f;
        auto fpt2f = db.GetFPoint(0x2f);
        mStoneX += (fpt2f.x * dt) * 0.5;
        if (mStoneRot <= 0.0f) {
            mIntroPhase = 5;
            mStoneX = static_cast<double>(pt5f.x);
            mStoneY = static_cast<double>(pt5f.y);
            mStoneRot = 0.0f;
            mStoneScaleY = 1.0f;
        }
        break;
    }
    default:
        break;
    }
}

void MainScreen::UpdateIntroPlanks(float dt) {
    auto& db = MetaDB::Inst();
    const float* thresholds = db.GetFloatArray(0x1b9); // [210, 170, 120, 80]
    const float* rotSpds = db.GetFloatArray(0x1b6);    // [-0.025, 0.022, 0.023, 0.026]
    const Sexy::Point* plankOff = db.GetPointArray(0x11b);
    auto pt5f = db.GetPoint(0x5f);
    float maxRot = db.GetFloat(0x149); // 0.7

    for (int i = 0; i < 4; ++i) {
        float thr = thresholds ? thresholds[i] : (210.0f - i * 40.0f);
        if (mIntroElapsed > thr) mPlanks[i].active = true;
        if (!mPlanks[i].active) continue;

        auto& p = mPlanks[i];
        float rSpd = rotSpds ? rotSpds[i] : 0.023f;

        if (!p.landed) {
            p.x += p.vx * dt;
            p.y += p.vy * dt;
            if (p.swingDir == 0) {
                p.swingTime += dt;
                p.rot += rSpd * dt;
                if (std::abs(p.rot) > maxRot) {
                    p.swingTime *= 2.0f;
                    p.swingDir = 1;
                }
            } else if (p.swingDir == 1) {
                p.swingTime -= dt;
                if (p.swingTime <= 0.0f) {
                    p.swingDir = 0;
                    p.swingTime = 0.0f;
                } else {
                    p.rot -= rSpd * dt;
                }
            }
        } else {
            if (p.swingDir == 0) {
                p.rot += rSpd * dt;
                if ((p.rot <= 0.0f && rSpd < 0.0f) || (p.rot >= 0.0f && rSpd > 0.0f)) p.rot = 0.0f;
            } else if (p.swingDir == 1) {
                p.rot -= rSpd * dt;
                if ((p.rot >= 0.0f && rSpd < 0.0f) || (p.rot <= 0.0f && rSpd > 0.0f)) p.rot = 0.0f;
            }
        }

        int targetX = pt5f.x + (plankOff ? plankOff[i].x : 0);
        int targetY = pt5f.y + (plankOff ? plankOff[i].y : 0);
        if (!p.bouncing) {
            if (p.y > static_cast<double>(targetY)) {
                p.landed = true;
                p.x = static_cast<double>(targetX);
                p.y = static_cast<double>(targetY);
                if (i != 3) {
                    for (int j = i + 1; j < 4; ++j) {
                        mPlanks[j].swingTime = 0.0f;
                        mPlanks[j].bouncing = true;
                    }
                }
            }
        } else {
            p.swingTime += dt;
            p.y += std::sin(p.swingTime * db.GetFloat(0x13f)) * db.GetFloat(0x13e);
            if (p.y <= static_cast<double>(targetY)) {
                p.landed = true;
                p.bouncing = false;
                p.x = static_cast<double>(targetX);
                p.y = static_cast<double>(targetY);
            }
        }
    }
}

void MainScreen::UpdateHoverPlanks() {
    if (mIntroActive) return;
    auto& db = MetaDB::Inst();
    auto& ren = Renderer::Inst();
    float step = db.GetFloat(0x3f);   // 0.8
    float maxH = db.GetFloat(0x40);   // 10.0
    const Sexy::Point* plankOff = db.GetPointArray(0x11b);
    const Sexy::Point* btnOff = db.GetPointArray(0x107);
    auto pt5f = db.GetPoint(0x5f);
    auto* b1Img = mRes->GetImage("IMAGE_ROADMARK_B1");
    int bh = b1Img ? b1Img->GetHeight() : 84;

    for (int i = 0; i < 4; ++i) {
        if (!mMenuButtons[i]) continue;
        if (!mMenuButtons[i]->mIsOver) {
            if (ren.mPlankHover[i] > 0.0f) {
                ren.mPlankHover[i] = std::max(0.0f, ren.mPlankHover[i] - step);
            }
        } else {
            if (ren.mPlankHover[i] <= 1.0f) {
                mApp->mSoundMgr.PlaySound(mRes->GetSound("SOUND_UI_MENU_MOUSE_OVER"));
            }
            if (ren.mPlankHover[i] < maxH) {
                ren.mPlankHover[i] = std::min(maxH, ren.mPlankHover[i] + step);
            }
        }
        int oy = plankOff ? plankOff[i].y : 0;
        int by = btnOff ? btnOff[i].y : 0;
        mMenuButtons[i]->mY = pt5f.y + (by - bh / 2) + oy - static_cast<int>(ren.mPlankHover[i]);
    }
}

void MainScreen::Draw(Sexy::Graphics* g) {
    auto& ren = Renderer::Inst();
    if (mShowingCredits) {
        ren.DrawCredits(g, mCreditsTick, 1600);
        return;
    }

    ren.DrawMainClouds(g);

    if (!mIntroActive) {
        if (MeowburgTheme::Inst().mEnabled) {
            if (auto* tbg = mRes->GetImage("IMAGE_MEOW_TITLE_BG")) {
                g->DrawImage(tbg, 0, 0);
            } else {
                ren.DrawMainMenuScene(g);
            }
            // Cozy stitched-journal title plaque
            g->SetColor(Sexy::Color(248, 237, 214, 240));
            g->FillRect(Sexy::Rect(28, 86, 420, 126));
            g->SetColor(Sexy::Color(115, 76, 44, 255));
            g->DrawRect(Sexy::Rect(28, 86, 420, 126));
            if (auto* fHdr = mRes->GetFont("FONT_HEADER")) {
                g->SetFont(fHdr);
                g->SetColor(Sexy::Color(76, 42, 18, 255));
                g->DrawFittedString(u"MEOWBURG", 40, 396, 146, 0, 4, 0.90f);
            }
            if (auto* fBtn = mRes->GetFont("FONT_BUTTON")) {
                g->SetFont(fBtn);
                g->SetColor(Sexy::Color(145, 78, 32, 255));
                g->DrawFittedString(u"手风小动物小镇 · AI 智能版", 40, 396, 190, 0, 4, 0.72f);
            }
            // Draw right-side wooden menu planks
            auto& db = MetaDB::Inst();
            auto pt5f = db.GetPoint(0x5f);
            const Sexy::Point* plankOff = db.GetPointArray(0x11b);
            const Sexy::Point* textOff = db.GetPointArray(0x106);
            const std::u16string* labels = db.GetStrArray(0x2d9);
            const char* plankIds[4] = {"IMAGE_ROADMARK_B1", "IMAGE_ROADMARK_B2", "IMAGE_ROADMARK_B3", "IMAGE_ROADMARK_B4"};
            for (int i = 0; i < 4; ++i) {
                if (auto* img = mRes->GetImage(plankIds[i])) {
                    int ox = plankOff ? plankOff[i].x : 0;
                    int oy = plankOff ? plankOff[i].y : 0;
                    g->DrawImage(img, pt5f.x - img->GetWidth() / 2 + ox, pt5f.y - img->GetHeight() / 2 + oy);
                }
            }
            if (auto* hdrFont = mRes->GetFont("FONT_HEADER")) {
                const auto& r28 = db.GetRect(0x28);
                g->SetFont(hdrFont);
                g->SetColor(Sexy::Color(r28.mX, r28.mY, r28.mWidth, 255));
                auto* b1Img = mRes->GetImage("IMAGE_ROADMARK_B1");
                int bw = b1Img ? b1Img->GetWidth() : 280;
                int bh = b1Img ? b1Img->GetHeight() : 84;
                for (int i = 0; i < 4 && labels; ++i) {
                    int tx = pt5f.x + ((textOff ? textOff[i].x : 0) - bw / 2) + (plankOff ? plankOff[i].x : 0);
                    int ty = pt5f.y + ((textOff ? textOff[i].y : 0) - (bh * 3) / 6) + (plankOff ? plankOff[i].y : 0);
                    g->WriteString(labels[i], tx, ty, -1, 0, true);
                }
            }
            return;
        }
        ren.DrawMainMenuScene(g);
        float sp = 80.1f;
        if (mHoverTimer < 120) sp = static_cast<float>(mHoverTimer);
        if (mSlideParam != 1.0f) sp = mSlideParam * 80.1f;
        ren.DrawMainWelcomePanel(g, sp);
        ren.DrawMainLogos(g);
        return;
    }

    // Intro animation drawing matching 0x0047da70
    ren.DrawMainSway(g, false);
    auto& db = MetaDB::Inst();
    auto pt5f = db.GetPoint(0x5f); // (810, 390)
    auto pt61 = db.GetPoint(0x61); // (-100, 120)
    auto pt60 = db.GetPoint(0x60); // (-20, 190)

    if (mTextAlpha != 0) {
        if (auto* shadow = mRes->GetImage("IMAGE_ROADMARK_SHADOW")) {
            g->SetColorizeImages(true);
            g->SetColor(Sexy::Color(255, 255, 255, mTextAlpha));
            g->DrawImage(shadow,
                pt61.x + (pt5f.x - shadow->GetWidth() / 2),
                pt61.y + (pt5f.y - shadow->GetHeight() / 2));
            g->SetColorizeImages(false);
        }
    }

    ren.DrawMainDragon(g);

    if (auto* stone = mRes->GetImage("IMAGE_ROADMARK_STONE")) {
        if (mIntroPhase == 5) {
            g->DrawImageF(stone,
                static_cast<float>(mStoneX - stone->GetWidth() / 2),
                static_cast<float>(mStoneY - stone->GetHeight() / 2));
        } else {
            Sexy::Transform tr;
            tr.Scale(mIntroPhase == 0 ? mStoneScaleY : 1.0f, mStoneScaleY);
            tr.RotateRad(mStoneRot);
            g->DrawImageTransformF(stone, tr, static_cast<float>(mStoneX), static_cast<float>(mStoneY));
        }
    }

    const char* plankIds[4] = {
        "IMAGE_ROADMARK_B1", "IMAGE_ROADMARK_B2", "IMAGE_ROADMARK_B3", "IMAGE_ROADMARK_B4"
    };
    for (int i = 0; i < 4; ++i) {
        if (!mPlanks[i].active) continue;
        if (auto* img = mRes->GetImage(plankIds[i])) {
            g->DrawImageRotatedF(img,
                static_cast<float>(mPlanks[i].x - img->GetWidth() / 2),
                static_cast<float>(mPlanks[i].y - img->GetHeight() / 2),
                mPlanks[i].rot);
        }
    }

    if (mTextAlpha != 0) {
        auto* hdrFont = mRes->GetFont("FONT_HEADER");
        const auto& r28 = db.GetRect(0x28);
        g->SetFont(hdrFont);
        g->SetColor(Sexy::Color(r28.mX, r28.mY, r28.mWidth, mTextAlpha));

        const Sexy::Point* plankOff = db.GetPointArray(0x11b);
        const Sexy::Point* textOff = db.GetPointArray(0x106); // [(148,51),(162,70),(137,59),(132,67)]
        const std::u16string* labels = db.GetStrArray(0x2d9);
        auto* b1Img = mRes->GetImage("IMAGE_ROADMARK_B1");
        int bw = b1Img ? b1Img->GetWidth() : 280;
        int bh = b1Img ? b1Img->GetHeight() : 84;
        for (int i = 0; i < 4; ++i) {
            if (!labels) break;
            int tx = pt5f.x + ((textOff ? textOff[i].x : 0) - bw / 2) + (plankOff ? plankOff[i].x : 0);
            int ty = pt5f.y + ((textOff ? textOff[i].y : 0) - (bh * 3) / 6) + (plankOff ? plankOff[i].y : 0);
            g->WriteString(labels[i], tx, ty, -1, 0, true);
        }
    }

    if (auto* mush = mRes->GetImage("IMAGE_ROADMARK_MUSHROOM")) {
        g->DrawImage(mush,
            pt60.x + (pt5f.x - mush->GetWidth() / 2),
            pt60.y + (pt5f.y - mush->GetHeight() / 2));
    }

    int panelDelay = db.GetInt(0x9d); // 20
    int panelTick = mSteadyTick - panelDelay;
    if (panelTick >= 0) {
        float sp = panelTick < 120 ? static_cast<float>(panelTick) : 80.1f;
        ren.DrawMainWelcomePanel(g, sp);
        if (mProfileBtn) {
            mProfileBtn->mVisible = true;
            auto pt5e = db.GetPoint(0x5e);
            int slideY = (sp != 80.1f) ? static_cast<int>(std::exp(-db.GetFloat(0xd8) * sp) * db.GetInt(0x90)) : 0;
            mProfileBtn->mY = pt5e.y + 150 + slideY;
        }
    }
    ren.DrawMainLogos(g);
}

void MainScreen::DrawOverlay(Sexy::Graphics* g) {
    if (MeowburgTheme::Inst().mEnabled && !mShowingCredits) return;
    EffectsMgr::Inst().DrawLayer(g, 4);
}

void MainScreen::MouseMove(int x, int y) {
    if ((mSteadyTick % 3) == 0) {
        EffectsMgr::Inst().SpawnMouseSparkle(static_cast<float>(x), static_cast<float>(y));
    }
}

void MainScreen::ButtonDepress(int id) {
    mApp->mSoundMgr.PlaySound(mRes->GetSound("SOUND_UI_CLICK_WOOD"));
    if (id == 3) {
        mShowingCredits = true;
        mCreditsTick = 0;
    } else if (id == 4) {
        mApp->Quit();
    } else if (id == 1) {
        mApp->ShowMapScreen();
    } else if (id == 2) {
        SDL_Log("MainScreen: Options pressed");
    } else if (id == 6) {
        SDL_Log("MainScreen: Profile switch pressed");
    } else if (id == 7) {
        MeowburgTheme::Inst().mEnabled = !MeowburgTheme::Inst().mEnabled;
        if (mThemeBtn) {
            mThemeBtn->mLabel = MeowburgTheme::Inst().mEnabled ? u"模式: MEOWBURG" : u"模式: 奇迹小镇";
        }
    }
}

} // namespace Game

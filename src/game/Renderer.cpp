#include "Renderer.h"
#include "MetaDB.h"
#include "ProfileMgr.h"
#include "EffectsMgr.h"
#include <cmath>
#include <cstdlib>
#include <algorithm>

namespace Game {

Renderer& Renderer::Inst() {
    static Renderer inst;
    return inst;
}

void Renderer::Init(Sexy::ResourceManager* res) {
    mRes = res;
    LoadLogos();
}

void Renderer::LoadLogos() {
    if (!mRes) return;
    mLogoImages[0] = mRes->GetImage("IMAGE_LOGO_01");
    mLogoImages[1] = mRes->GetImage("IMAGE_LOGO_02");
    mLogoImages[2] = mRes->GetImage("IMAGE_LOGO_03");
}

void Renderer::UpdateMainClouds(float dtFrac) {
    if (!mRes) return;
    auto& db = MetaDB::Inst();
    const float* speeds = db.GetFloatArray(0x164); // [0.008, 0.02, 0.05]
    auto* skyBack = mRes->GetImage("IMAGE_COMICS_SKY_BACK");
    int w = skyBack ? skyBack->GetWidth() : 1024;
    for (int i = 0; i < 3; ++i) {
        float spd = speeds ? speeds[i] : (i == 0 ? 0.008f : (i == 1 ? 0.02f : 0.05f));
        mCloudOffset[i] += spd * dtFrac;
        if (mCloudOffset[i] > static_cast<float>(w)) {
            mCloudOffset[i] = 0.0f;
        }
    }
}

void Renderer::DrawMainClouds(Sexy::Graphics* g) {
    if (!mRes || !g) return;
    if (auto* mainBg = mRes->GetImage("IMAGE_MAIN_BG")) {
        g->DrawImage(mainBg, 0, 0);
    }
    auto& db = MetaDB::Inst();
    const int32_t* ys = db.GetIntArray(0x191); // [200, 100, 0]
    int baseOffY = db.GetInt(0x92);            // -10

    const char* imgIds[3] = {"IMAGE_COMICS_SKY_BACK", "IMAGE_COMICS_SKY_MIDLE", "IMAGE_COMICS_SKY_FRONT"};
    const int alphas[3] = {255, 0xB3, 255};

    g->SetColorizeImages(true);
    for (int i = 0; i < 3; ++i) {
        auto* img = mRes->GetImage(imgIds[i]);
        if (!img) continue;
        g->SetColor(Sexy::Color(255, 255, 255, alphas[i]));
        float y = static_cast<float>(baseOffY + (ys ? ys[i] : (200 - i * 100)));
        float w = static_cast<float>(img->GetWidth());
        float off = mCloudOffset[i];
        g->DrawImageF(img, -off, y);
        g->DrawImageF(img, (w - 1.0f) - off, y);
        g->DrawImageF(img, (w * 2.0f - 2.0f) - off, y);
    }
    g->SetColorizeImages(false);
    if (auto* p3 = mRes->GetImage("IMAGE_MENU_P3")) {
        g->DrawImage(p3, 0, 0);
    }
}

void Renderer::UpdateMainDragon(float dtFrac, bool playHovered) {
    if (!mRes) return;
    auto& db = MetaDB::Inst();
    const float* speeds = db.GetFloatArray(0x117); // [0.09, 0.2]
    float bodySpd = speeds ? speeds[0] : 0.09f;
    float eyeSpd = speeds ? speeds[1] : 0.2f;
    int pauseFrame = db.GetInt(0x61); // 4
    int pauseDur = db.GetInt(0x60);   // 2
    auto pt54 = db.GetPoint(0x54);    // (100, 120)

    auto* bodyImg = mRes->GetImage("IMAGE_DRAGON_BODY");
    auto* eyeImg = mRes->GetImage("IMAGE_DRAGON_EYE");
    int bodyCels = bodyImg ? bodyImg->mNumRows : 8;
    int eyeCels = eyeImg ? eyeImg->mNumRows : 8;

    if (mDragonBodyTimer <= 0.0f) {
        mDragonBodyFrame += bodySpd * dtFrac;
        int curFrame = static_cast<int>(mDragonBodyFrame);
        if (curFrame == pauseFrame) {
            mDragonBodyTimer = static_cast<float>(pauseDur);
            mDragonSmokePending = true;
        } else if (mDragonBodyFrame < static_cast<float>(bodyCels)) {
            if (mDragonSmokePending) {
                EffectsMgr::Inst().SpawnMainDragonSmoke(360.0f, 380.0f);
                mDragonSmokePending = false;
            }
        } else {
            mDragonBodyFrame = 0.0f;
            int span = std::max(1, pt54.y - pt54.x);
            mDragonBodyTimer = static_cast<float>(pt54.x + (std::rand() % span));
            mDragonState = 0;
        }
    } else {
        mDragonBodyTimer -= dtFrac;
    }

    if (mDragonEyeTimer <= 0.0f) {
        if (playHovered) {
            if (mDragonEyeFrame <= static_cast<float>(pauseFrame)) {
                mDragonEyeFrame += eyeSpd * dtFrac;
                if (mDragonEyeFrame > static_cast<float>(pauseFrame)) {
                    mDragonEyeFrame = static_cast<float>(pauseFrame);
                }
            }
        } else if (mDragonEyeFrame != 0.0f) {
            mDragonEyeFrame += eyeSpd * dtFrac;
            if (mDragonEyeFrame >= static_cast<float>(eyeCels)) {
                mDragonEyeFrame = 0.0f;
            }
        }
    } else {
        mDragonEyeTimer -= dtFrac;
    }
}

void Renderer::DrawMainDragon(Sexy::Graphics* g) {
    if (!mRes || !g) return;
    auto& db = MetaDB::Inst();
    float sc = db.GetFloat(0x43); // 0.8
    if (sc <= 0.0f) sc = 0.8f;

    auto base = db.GetPoint(0x52);  // (90, 125)
    auto back = db.GetPoint(0x53);  // (222, 328)
    auto body = db.GetPoint(0x4f);  // (346, 340)
    auto front = db.GetPoint(0x51); // (177, 474)
    auto eye = db.GetPoint(0x50);   // (302, 519)

    Sexy::Graphics g2(*g);
    g2.SetScale(sc, sc, 0.0f, 0.0f);

    if (auto* img = mRes->GetImage("IMAGE_DRAGON_BACK")) {
        g2.DrawImage(img, base.x + back.x, base.y + back.y);
    }
    if (auto* img = mRes->GetImage("IMAGE_DRAGON_BODY")) {
        int cel = std::clamp(static_cast<int>(mDragonBodyFrame), 0, std::max(0, img->GetCelCount() - 1));
        g2.DrawImageCel(img, base.x + body.x, base.y + body.y, cel);
    }
    if (auto* img = mRes->GetImage("IMAGE_DRAGON_FRONT")) {
        g2.DrawImage(img, base.x + front.x, base.y + front.y);
    }
    if (auto* img = mRes->GetImage("IMAGE_DRAGON_EYE")) {
        int cel = std::clamp(static_cast<int>(mDragonEyeFrame), 0, std::max(0, img->GetCelCount() - 1));
        g2.DrawImageCel(img, base.x + eye.x, base.y + eye.y, cel);
    }
}

void Renderer::DrawMainSway(Sexy::Graphics* g, bool incTick) {
    if (!mRes || !g) return;
    auto& db = MetaDB::Inst();
    float freq = db.GetFloat(0x47); // 0.02
    float amp = db.GetFloat(0x46);  // 0.05
    auto pt5d = db.GetPoint(0x5d);  // (146, 94)

    double rot = static_cast<double>(amp) * std::sin(static_cast<double>(mSwayTick) * static_cast<double>(freq));
    if (auto* p2 = mRes->GetImage("IMAGE_MENU_P2")) {
        g->DrawImageRotatedF(p2, static_cast<float>(pt5d.x), static_cast<float>(pt5d.y), rot);
    }
    if (auto* p1 = mRes->GetImage("IMAGE_MENU_P1")) {
        g->DrawImage(p1, 0, 0);
    }
    if (incTick) {
        ++mSwayTick;
    }
}

void Renderer::DrawMainMenuScene(Sexy::Graphics* g) {
    if (!mRes || !g) return;
    auto& db = MetaDB::Inst();
    DrawMainSway(g, false);

    auto pt5f = db.GetPoint(0x5f); // (810, 390)
    auto pt61 = db.GetPoint(0x61); // (-100, 120)
    auto pt60 = db.GetPoint(0x60); // (-20, 190)
    const Sexy::Point* bOff = db.GetPointArray(0x11b); // [(24,-70),(10,-24),(38,58),(40,124)]

    if (auto* shadow = mRes->GetImage("IMAGE_ROADMARK_SHADOW")) {
        g->DrawImage(shadow,
            pt61.x + (pt5f.x - shadow->GetWidth() / 2),
            pt61.y + (pt5f.y - shadow->GetHeight() / 2));
    }

    DrawMainDragon(g);

    if (auto* stone = mRes->GetImage("IMAGE_ROADMARK_STONE")) {
        g->DrawImage(stone, pt5f.x - stone->GetWidth() / 2, pt5f.y - stone->GetHeight() / 2);
    }

    const char* plankIds[4] = {
        "IMAGE_ROADMARK_B1", "IMAGE_ROADMARK_B2", "IMAGE_ROADMARK_B3", "IMAGE_ROADMARK_B4"
    };
    for (int i = 0; i < 4; ++i) {
        auto* plank = mRes->GetImage(plankIds[i]);
        if (!plank) continue;
        int ox = bOff ? bOff[i].x : 0;
        int oy = bOff ? bOff[i].y : 0;
        int hoverOff = static_cast<int>(mPlankHover[i]);
        g->DrawImage(plank,
            pt5f.x + ox - plank->GetWidth() / 2,
            pt5f.y + oy - hoverOff - plank->GetHeight() / 2);
    }

    if (auto* mush = mRes->GetImage("IMAGE_ROADMARK_MUSHROOM")) {
        g->DrawImage(mush,
            pt60.x + (pt5f.x - mush->GetWidth() / 2),
            pt60.y + (pt5f.y - mush->GetHeight() / 2));
    }
}

void Renderer::DrawMainWelcomePanel(Sexy::Graphics* g, float slideParam) {
    if (!mRes || !g) return;
    auto& db = MetaDB::Inst();
    int slideY = 0;
    if (slideParam != 80.1f) {
        float k = db.GetFloat(0xd8); // 0.09
        int maxH = db.GetInt(0x90);  // 228
        slideY = static_cast<int>(std::exp(-k * slideParam) * static_cast<float>(maxH));
    }

    auto pt5e = db.GetPoint(0x5e); // (15, 535)
    if (auto* panel = mRes->GetImage("IMAGE_MAIN_PANEL_BOTTOM")) {
        g->DrawImageF(panel, static_cast<float>(pt5e.x), static_cast<float>(pt5e.y + slideY));
    }

    auto* btnFont = mRes->GetFont("FONT_BUTTON");
    auto* textFont = mRes->GetFont("FONT_TEXT");
    if (!btnFont) return;

    g->SetColor(Sexy::Color(255, 255, 255, 255));
    g->SetFont(btnFont);

    const auto& welcomePrefix = db.GetStr(0x107); // '欢迎你,'
    const auto& playerName = ProfileMgr::Inst().mPlayerName;
    std::u16string fullLine = welcomePrefix + playerName;

    int textW = textFont ? textFont->StringWidth(fullLine) : btnFont->StringWidth(fullLine);
    int maxW = db.GetInt(0x69); // 200
    if (textW > maxW) {
        const Sexy::Point* twoLineOff = db.GetPointArray(0x11d); // [(178, 99), (178, 130)]
        Sexy::Point p0 = twoLineOff ? twoLineOff[0] : Sexy::Point(178, 99);
        Sexy::Point p1 = twoLineOff ? twoLineOff[1] : Sexy::Point(178, 130);
        g->WriteString(welcomePrefix, pt5e.x + p0.x, pt5e.y + p0.y + slideY, -1, 0, true);
        g->WriteString(playerName, pt5e.x + p1.x, pt5e.y + p1.y + slideY, -1, 0, true);
    } else {
        auto pt62 = db.GetPoint(0x62); // (178, 112)
        g->WriteString(fullLine, pt5e.x + pt62.x, pt5e.y + pt62.y + slideY, -1, 0, true);
    }
}

void Renderer::DrawMainLogos(Sexy::Graphics* g) {
    if (!g) return;
    auto& db = MetaDB::Inst();
    auto pt4e = db.GetPoint(0x4e); // (805, 685)
    const int32_t* arr116 = db.GetIntArray(0x116); // [0, 10]
    int gap = arr116 ? arr116[1] : 10;

    int count = 0;
    for (int i = 0; i < 3; ++i) {
        if (mLogoImages[i]) ++count;
    }
    if (count == 0) return;

    if (count == 1) {
        for (int i = 0; i < 3; ++i) {
            if (mLogoImages[i]) {
                g->DrawImage(mLogoImages[i],
                    pt4e.x - mLogoImages[i]->GetWidth() / 2,
                    pt4e.y - mLogoImages[i]->GetHeight() / 2);
            }
        }
    } else if (count == 2) {
        int w0 = mLogoImages[0] ? mLogoImages[0]->GetWidth() : 0;
        int w1 = mLogoImages[1] ? mLogoImages[1]->GetWidth() : (mLogoImages[2] ? mLogoImages[2]->GetWidth() : 0);
        int totalW = w0 + w1 + gap;
        int startX = pt4e.x - totalW / 2;
        for (int i = 0; i < 3; ++i) {
            if (!mLogoImages[i]) continue;
            g->DrawImage(mLogoImages[i], startX, pt4e.y - mLogoImages[i]->GetHeight() / 2);
            startX += mLogoImages[i]->GetWidth() + gap;
        }
    } else {
        int w0 = mLogoImages[0]->GetWidth();
        int w1 = mLogoImages[1]->GetWidth();
        int w2 = mLogoImages[2]->GetWidth();
        (void)w2;
        int x0 = pt4e.x - (w0 + w1 / 2 + gap);
        int x1 = pt4e.x - w1 / 2;
        int x2 = pt4e.x + w1 / 2 + gap;
        int xs[3] = {x0, x1, x2};
        for (int i = 0; i < 3; ++i) {
            g->DrawImage(mLogoImages[i], xs[i], pt4e.y - mLogoImages[i]->GetHeight() / 2);
        }
    }
}

void Renderer::DrawCredits(Sexy::Graphics* g, int scrollOffset, int maxScroll) {
    if (!mRes || !g) return;
    if (maxScroll > 0) scrollOffset %= maxScroll;

    DrawMainClouds(g);
    DrawMainMenuScene(g);

    g->SetColor(Sexy::Color(255, 255, 255, 255));
    g->SetFont(mRes->GetFont("FONT_HEADER"));

    auto& db = MetaDB::Inst();
    int len = db.GetArrayLen(0x2d2);
    const std::u16string* lines = db.GetStrArray(0x2d2);
    if (!lines) return;

    int y = 768 - scrollOffset / 2;
    for (int i = 0; i < len; ++i) {
        g->WriteWordWrapped(Sexy::Rect(40, y, 500, 1000), lines[i], -1, 0);
        y += 30;
    }
}

} // namespace Game

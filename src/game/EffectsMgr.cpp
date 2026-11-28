#include "EffectsMgr.h"
#include "MetaDB.h"
#include "sexy/SexyAppBase.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace Game {

EffectsMgr& EffectsMgr::Inst() {
    static EffectsMgr inst;
    return inst;
}

void EffectsMgr::ClearAll() {
    mDragonSmoke.clear();
    mChimneySmoke.clear();
    mMouseTrain.clear();
    mLogoPieces.clear();
    mLogoTime = 0.0f;
    mChimneyTimer = 0.0f;
}

void EffectsMgr::InitMainScreenEffects() {
    ClearAll();
    auto& db = MetaDB::Inst();
    int count = db.GetInt(0xb8); // 11
    if (count <= 0) count = 11;
    const Sexy::FPoint* pts = db.GetFPointArray(0x1be);
    auto baseOff = db.GetFPoint(0x3f); // (-20.0, 0.0)

    mLogoPieces.resize(count);
    for (int i = 0; i < count; ++i) {
        mLogoPieces[i].phaseIdx = i;
    }
    for (int i = 0; i < count; ++i) {
        int j = std::rand() % count;
        std::swap(mLogoPieces[i].phaseIdx, mLogoPieces[j].phaseIdx);
    }
    for (int i = 0; i < count; ++i) {
        double px = pts ? pts[i].x : (150.0 + i * 75.0);
        double py = pts ? pts[i].y : 30.0;
        mLogoPieces[i].x = px + baseOff.x;
        mLogoPieces[i].y = py + baseOff.y;
        mLogoPieces[i].rot = 0.0f;
    }
}

void EffectsMgr::SpawnMainDragonSmoke(float x, float y) {
    for (int i = 0; i < 6; ++i) {
        SmokePuff p;
        p.x = x + static_cast<float>((std::rand() % 14) - 7);
        p.y = y + static_cast<float>((std::rand() % 8) - 4);
        p.vx = -0.35f + static_cast<float>(std::rand() % 100) * 0.007f;
        p.vy = -0.7f - static_cast<float>(std::rand() % 100) * 0.005f;
        p.alpha = 180.0f;
        p.scale = 0.25f + static_cast<float>(std::rand() % 20) * 0.01f;
        p.life = 0.0f;
        p.maxLife = 45.0f + static_cast<float>(std::rand() % 25);
        mDragonSmoke.push_back(p);
    }
}

void EffectsMgr::SpawnMouseSparkle(float x, float y) {
    SmokePuff p;
    p.x = x + static_cast<float>((std::rand() % 8) - 4);
    p.y = y + static_cast<float>((std::rand() % 8) - 4);
    p.vx = static_cast<float>((std::rand() % 100) - 50) * 0.01f;
    p.vy = -0.2f + static_cast<float>(std::rand() % 50) * 0.01f;
    p.alpha = 220.0f;
    p.scale = 0.7f;
    p.life = 0.0f;
    p.maxLife = 24.0f;
    mMouseTrain.push_back(p);
    if (mMouseTrain.size() > 64) {
        mMouseTrain.erase(mMouseTrain.begin());
    }
}

void EffectsMgr::Update(float dtFrac) {
    for (size_t i = 0; i < mDragonSmoke.size();) {
        auto& p = mDragonSmoke[i];
        p.life += dtFrac;
        p.x += p.vx * dtFrac;
        p.y += p.vy * dtFrac;
        p.scale += 0.012f * dtFrac;
        p.alpha = 180.0f * (1.0f - p.life / p.maxLife);
        if (p.life >= p.maxLife) mDragonSmoke.erase(mDragonSmoke.begin() + i);
        else ++i;
    }
    for (size_t i = 0; i < mMouseTrain.size();) {
        auto& p = mMouseTrain[i];
        p.life += dtFrac;
        p.x += p.vx * dtFrac;
        p.y += p.vy * dtFrac;
        p.alpha = 220.0f * (1.0f - p.life / p.maxLife);
        if (p.life >= p.maxLife) mMouseTrain.erase(mMouseTrain.begin() + i);
        else ++i;
    }

    // CEffectMainSmoke from chimney at FPoint(0x1e) = (467, 222)
    mChimneyTimer += dtFrac;
    if (mChimneyTimer >= 12.0f) {
        mChimneyTimer = 0.0f;
        auto chPos = MetaDB::Inst().GetFPoint(0x1e);
        SmokePuff p;
        p.x = static_cast<float>(chPos.x) + static_cast<float>((std::rand() % 6) - 3);
        p.y = static_cast<float>(chPos.y);
        p.vx = 0.25f + static_cast<float>(std::rand() % 30) * 0.01f;
        p.vy = -0.45f - static_cast<float>(std::rand() % 20) * 0.01f;
        p.alpha = 110.0f;
        p.scale = 0.18f;
        p.life = 0.0f;
        p.maxLife = 90.0f;
        mChimneySmoke.push_back(p);
    }
    for (size_t i = 0; i < mChimneySmoke.size();) {
        auto& p = mChimneySmoke[i];
        p.life += dtFrac;
        p.x += p.vx * dtFrac;
        p.y += p.vy * dtFrac;
        p.scale += 0.006f * dtFrac;
        p.alpha = 110.0f * (1.0f - p.life / p.maxLife);
        if (p.life >= p.maxLife) mChimneySmoke.erase(mChimneySmoke.begin() + i);
        else ++i;
    }

    // CEffectWonderburg (0x0041a3d0)
    if (!mLogoPieces.empty()) {
        auto& db = MetaDB::Inst();
        auto fpt41 = db.GetFPoint(0x41); // (0.05, 0.08)
        auto fpt42 = db.GetFPoint(0x42); // (0.008, 0.009)
        mLogoTime += dtFrac;
        for (size_t i = 0; i < mLogoPieces.size(); ++i) {
            float phase = mLogoTime + static_cast<float>(mLogoPieces[i].phaseIdx) * 1.1f;
            float s1 = std::sin(phase * static_cast<float>(fpt42.x));
            float c1 = std::cos(phase * static_cast<float>(fpt42.y));
            mLogoPieces[i].rot = static_cast<float>(fpt41.x * fpt41.x) * s1 * c1 * 2.5f;
            mLogoPieces[i].y += static_cast<float>(fpt41.y) * std::sin(phase * static_cast<float>(fpt42.y)) * dtFrac;
        }
    }
}

void EffectsMgr::DrawLayer(Sexy::Graphics* g, int layer) {
    if (layer != 4 || !g || !mRes) return;
    auto* smokeImg = mRes->GetImage("IMAGE_SMOKE");
    if (smokeImg) {
        g->SetColorizeImages(true);
        for (const auto& p : mChimneySmoke) {
            int a = static_cast<int>(p.alpha);
            if (a <= 0) continue;
            g->SetColor(Sexy::Color(255, 255, 255, a));
            Sexy::Transform tr;
            tr.Scale(p.scale, p.scale);
            g->DrawImageTransformF(smokeImg, tr, p.x, p.y);
        }
        for (const auto& p : mDragonSmoke) {
            int a = static_cast<int>(p.alpha);
            if (a <= 0) continue;
            g->SetColor(Sexy::Color(255, 255, 255, a));
            Sexy::Transform tr;
            tr.Scale(p.scale, p.scale);
            g->DrawImageTransformF(smokeImg, tr, p.x, p.y);
        }
        g->SetColorizeImages(false);
    }

    // CEffectWonderburg title logo (0x0041a540)
    if (mLogoPieces.size() >= 2) {
        auto* wordImg = mRes->GetImage("IMAGE_MENU_LOGO_WORD");
        if (wordImg) {
            int celH = wordImg->GetCelHeight();
            int imgW = wordImg->GetWidth();
            for (int i = static_cast<int>(mLogoPieces.size()) - 2; i >= 0; --i) {
                Sexy::Rect src(0, celH * i, imgW, celH);
                g->DrawImageRotatedF(wordImg,
                    static_cast<float>(mLogoPieces[i].x),
                    static_cast<float>(mLogoPieces[i].y),
                    mLogoPieces[i].rot, &src);
            }
        }
        auto* tmImg = mRes->GetImage("IMAGE_MENU_LOGO_TM");
        if (tmImg) {
            const auto& last = mLogoPieces.back();
            g->DrawImageRotatedF(tmImg,
                static_cast<float>(last.x),
                static_cast<float>(last.y),
                last.rot);
        }
    }

    auto* sparkImg = mRes->GetImage("IMAGE_MAIN_MOUSETRAIN");
    if (sparkImg) {
        g->SetColorizeImages(true);
        for (const auto& p : mMouseTrain) {
            int a = static_cast<int>(p.alpha);
            if (a <= 0) continue;
            g->SetColor(Sexy::Color(255, 255, 255, a));
            g->DrawImageF(sparkImg, p.x - sparkImg->GetWidth() * 0.5f, p.y - sparkImg->GetHeight() * 0.5f);
        }
        g->SetColorizeImages(false);
    }
}

} // namespace Game

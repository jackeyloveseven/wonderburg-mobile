#include "game/Renderer.h"
#include "game/GameLogic.h"
#include "game/MetaDB.h"
#include "sexy/ImageFont.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace Game {

namespace {

static std::u16string AsciiU16(const std::string& s) {
    std::u16string out;
    out.reserve(s.size());
    for (unsigned char c : s) out.push_back((char16_t)c);
    return out;
}

static Sexy::Image* GetImg(Sexy::ResourceManager* res, const std::string& id) {
    return res ? res->GetImage(id) : nullptr;
}

static Sexy::ImageFont* GetFnt(Sexy::ResourceManager* res, const std::string& id) {
    return res ? res->GetFont(id) : nullptr;
}

static void DrawShadowString(Sexy::Graphics* g, const std::u16string& text, int x, int y, const Sexy::Color& col) {
    g->SetColor(Sexy::Color(0, 0, 0, 140));
    g->DrawString(text, x + 1, y + 1);
    g->SetColor(col);
    g->DrawString(text, x, y);
}

static Sexy::Color LerpColor(const Sexy::Color& a, const Sexy::Color& b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return Sexy::Color(
        (int)(a.mRed + (b.mRed - a.mRed) * t),
        (int)(a.mGreen + (b.mGreen - a.mGreen) * t),
        (int)(a.mBlue + (b.mBlue - a.mBlue) * t),
        (int)(a.mAlpha + (b.mAlpha - a.mAlpha) * t)
    );
}

static void DrawBuildingSprite(Sexy::Graphics* g, Sexy::ResourceManager* res, const PlotState& p) {
    int x = (int)p.pos.x;
    int y = (int)p.pos.y;

    if (p.hoverAlpha > 0.02f || p.selectAlpha > 0.02f) {
        if (Sexy::Image* sel = GetImg(res, "IMAGE_EMPTYSLOT_SELECTION")) {
            float a = std::max(p.hoverAlpha * 0.65f, p.selectAlpha);
            g->SetColorizeImages(true);
            g->SetColor(Sexy::Color(255, 255, 255, (int)(a * 255.0f)));
            g->DrawImage(sel, x, y);
            g->SetColorizeImages(false);
        }
    }

    if (p.buildingType == 0 && p.jobType != PlotJobType::BUILD) {
        Sexy::Image* slotImg = GetImg(res, p.isOwned ? "IMAGE_EMPTYSLOT_PLAYER" : "IMAGE_EMPTYSLOT_NONPLAYER");
        if (slotImg) g->DrawImage(slotImg, x, y);

        if (p.isForSale) {
            if (Sexy::Image* sale = GetImg(res, "IMAGE_BUILDING_ONSALE")) {
                int cel = ((int)p.onSaleAnim) % 2;
                g->DrawImageCel(sale, x + 93, y + 85, cel);
            }
        }
        return;
    }

    int bType = (p.jobType == PlotJobType::BUILD) ? p.targetBuildingType : p.buildingType;
    std::string bId = "IMAGE_BUILDING_" + std::to_string(bType);
    Sexy::Image* bImg = GetImg(res, bId);

    if (bImg) {
        if (p.jobType == PlotJobType::BUILD) {
            int stage = std::clamp((int)(p.jobProgress / 100.0f * 5.0f), 0, 4);
            g->DrawImageCel(bImg, x, y, stage);
        } else if (p.isBroken) {
            g->DrawImageCel(bImg, x, y, 5);
            if (Sexy::Image* broken = GetImg(res, "IMAGE_BUILDING_BROKEN")) {
                g->DrawImage(broken, x + 98, y + 40);
            }
        } else {
            int cel = (!p.isOwned && bImg->mNumRows >= 15) ? 14 : 5;
            g->DrawImageCel(bImg, x, y, cel);
        }
    }

    if (p.buildingType > 0 && p.upgradeLevel > 0 && p.jobType != PlotJobType::BUILD) {
        if (Sexy::Image* star = GetImg(res, "IMAGE_BUILDING_UPGRADE")) {
            int totalW = p.upgradeLevel * 22;
            int sx = x + 128 - totalW / 2;
            int sy = y + 36;
            for (int s = 0; s < p.upgradeLevel; ++s) {
                g->DrawImage(star, sx + s * 22, sy);
            }
        }
    }

    if (p.isForSale) {
        if (Sexy::Image* sale = GetImg(res, "IMAGE_BUILDING_ONSALE")) {
            int cel = ((int)p.onSaleAnim) % 2;
            g->DrawImageCel(sale, x + 93, y + 120, cel);
        }
    }

    if (p.jobType != PlotJobType::NONE) {
        Sexy::Image* barFill = GetImg(res, "IMAGE_EFFECT_INDICATE_BAR");
        Sexy::Image* barBg = GetImg(res, "IMAGE_EFFECT_INDICATE_BAR_BG");
        if (barFill && barBg) {
            int bx = x + 128 - barBg->mWidth / 2;
            int by = y + 28;
            float frac = std::clamp(p.jobProgress / 100.0f, 0.0f, 1.0f);
            int fillW = (int)(barFill->mWidth * frac);
            if (fillW > 0) {
                g->SetColorizeImages(true);
                g->SetColor(Sexy::Color(200, 230, 120, 255));
                g->DrawImage(barFill, bx, by, Sexy::Rect(0, 0, fillW, barFill->mHeight));
                g->SetColorizeImages(false);
            }
            g->DrawImage(barBg, bx, by);
        }
        if (p.arrivedWorkers > 0) {
            if (Sexy::Image* hummer = GetImg(res, "IMAGE_EFFECT_HUMMER")) {
                float bob = std::sin(p.onSaleAnim * 6.0f) * 4.0f;
                g->DrawImage(hummer, x + 114, (int)(y + 62 + bob));
            }
        }
    }
}

static void DrawCharacterSprite(Sexy::Graphics* g, Sexy::ResourceManager* res, const CharacterAgent& a) {
    const char* dirSuffix = "BOTTOM";
    switch (a.dir) {
        case CharDir::BOTTOM: dirSuffix = "BOTTOM"; break;
        case CharDir::RIGHT:  dirSuffix = "RIGHT"; break;
        case CharDir::TOP:    dirSuffix = "TOP"; break;
        case CharDir::LEFT:   dirSuffix = "LEFT"; break;
    }
    char idBuf[64];
    std::snprintf(idBuf, sizeof(idBuf), "IMAGE_C%02d_%s", a.variant, dirSuffix);
    Sexy::Image* img = GetImg(res, idBuf);
    if (!img) return;

    int cel = ((int)a.animFrame) % std::max(1, img->mNumRows * img->mNumCols);
    int dx = (int)std::round(a.pos.x) - img->GetCelWidth() / 2;
    int dy = (int)std::round(a.pos.y) - img->GetCelHeight() + 6;
    g->DrawImageCel(img, dx, dy, cel);
}

} // namespace

void Renderer::DrawBoardWorld(Sexy::Graphics* g, float /*gearAngle*/) {
    auto& gl = GameLogic::Inst();
    const auto& cfg = gl.mConfig;

    char bgId[32];
    int bgIdx = (cfg.levelIdx < 32) ? (cfg.levelIdx + 1) : ((cfg.levelIdx % 32) + 1);
    std::snprintf(bgId, sizeof(bgId), "IMAGE_BG_%02d", bgIdx);
    if (Sexy::Image* bg = GetImg(mRes, bgId)) {
        g->DrawImage(bg, 0, 0);
    }

    struct RenderItem {
        float sortY = 0.0f;
        bool isPlot = true;
        int idx = 0;
    };
    std::vector<RenderItem> items;
    items.reserve(gl.mPlots.size() + gl.mAgents.size());
    for (int i = 0; i < (int)gl.mPlots.size(); ++i) {
        items.push_back({gl.mPlots[i].pos.y + 160.0f, true, i});
    }
    for (int i = 0; i < (int)gl.mAgents.size(); ++i) {
        if (!gl.mAgents[i].active) continue;
        items.push_back({gl.mAgents[i].pos.y, false, i});
    }
    std::stable_sort(items.begin(), items.end(), [](const RenderItem& a, const RenderItem& b) {
        return a.sortY < b.sortY;
    });

    for (const auto& it : items) {
        if (it.isPlot) {
            DrawBuildingSprite(g, mRes, gl.mPlots[it.idx]);
        } else {
            DrawCharacterSprite(g, mRes, gl.mAgents[it.idx]);
        }
    }

    Sexy::Image* coinImg = GetImg(mRes, "IMAGE_EFFECT_RENT");
    Sexy::ImageFont* fntText = GetFnt(mRes, "FONT_TEXT");
    for (const auto& fx : gl.mRentEffects) {
        float t = fx.age / fx.duration;
        int alpha = (int)(std::clamp(1.0f - std::max(0.0f, (t - 0.5f) * 2.0f), 0.0f, 1.0f) * 255.0f);
        if (coinImg) {
            g->SetColorizeImages(true);
            g->SetColor(Sexy::Color(255, 255, 255, alpha));
            int cel = ((int)fx.coinFrame) % std::max(1, coinImg->mNumRows);
            g->DrawImageCel(coinImg, (int)fx.pos.x - 20, (int)fx.pos.y - 24, cel);
            g->SetColorizeImages(false);
        }
        if (fntText) {
            g->SetFont(fntText);
            std::u16string s = u"+$" + gl.FormatMoney(fx.amount);
            int tw = fntText->StringWidth(s);
            DrawShadowString(g, s, (int)fx.pos.x - tw / 2, (int)fx.pos.y, Sexy::Color(255, 240, 80, alpha));
        }
    }
}

void Renderer::DrawBoardRadialTimer(Sexy::Graphics* g) {
    auto& gl = GameLogic::Inst();
    const auto& db = MetaDB::Inst();

    int nSegs = std::max(1, db.GetInt(0x71)); // 16
    int nRed = std::max(1, db.GetInt(0x70));  // 2
    int elapsedAlpha = db.GetInt(0x72);       // 80
    Sexy::Point center = db.GetPoint(0x31);   // (40, 40)

    float timeLimit = std::max(1.0f, (float)gl.mConfig.levelTimeSec);
    float frac = std::clamp(gl.mElapsedTime / timeLimit, 0.0f, 1.0f);
    float segSpan = 1.0f / (float)nSegs;
    const double twoPi = 6.283185307179586;

    Sexy::Image* c1 = GetImg(mRes, "IMAGE_TOPUI_COUNT1");
    Sexy::Image* c2 = GetImg(mRes, "IMAGE_TOPUI_COUNT2");
    Sexy::Image* c3 = GetImg(mRes, "IMAGE_TOPUI_COUNT3");
    Sexy::Image* cArrow = GetImg(mRes, "IMAGE_TOPUI_ARROW");
    Sexy::Image* cFront = GetImg(mRes, "IMAGE_TOPUI_FRONT");
    Sexy::Image* cOrn = GetImg(mRes, "IMAGE_TOPUI_COUNT_ORNAMENT");

    int greenLimit = nSegs - 5;
    Sexy::Image* activeCol = (frac * nSegs < greenLimit) ? c1 : ((frac * nSegs < nSegs - nRed) ? c2 : c3);

    g->SetColorizeImages(true);
    for (int i = 0; i < nSegs; ++i) {
        double rot = -(double)i * twoPi / (double)nSegs;
        float segEnd = (float)(nSegs - i) * segSpan;
        int alpha = (frac >= segEnd) ? elapsedAlpha : 255;
        g->SetColor(Sexy::Color(255, 255, 255, alpha));
        Sexy::Image* segImg = activeCol ? activeCol : c1;
        if (segImg) {
            g->DrawImageRotatedF(segImg, (float)(center.x - segImg->mWidth / 2), (float)(center.y - segImg->mHeight / 2), rot);
        }
    }
    g->SetColorizeImages(false);

    if (cArrow) {
        double arrowRot = -(double)frac * twoPi;
        g->DrawImageRotatedF(cArrow, (float)(center.x - cArrow->mWidth / 2), (float)(center.y - cArrow->mHeight / 2), arrowRot);
    }
    if (cFront) {
        g->DrawImage(cFront, center.x - cFront->mWidth / 2, center.y - cFront->mHeight / 2);
    }
    if (cOrn) {
        g->DrawImage(cOrn, 0, 0);
    }
}

void Renderer::DrawBoardTopUI(Sexy::Graphics* g) {
    auto& gl = GameLogic::Inst();
    const auto& db = MetaDB::Inst();

    if (Sexy::Image* topBack = GetImg(mRes, "IMAGE_TOPUI_BACK")) {
        g->DrawImage(topBack, 0, 0);
    }

    if (Sexy::ImageFont* fnt = GetFnt(mRes, "FONT_TEXT")) {
        g->SetFont(fnt);
        Sexy::Rect colR = db.GetRect(0x39); // (255, 255, 137, 255)
        Sexy::Color col(colR.mX, colR.mY, colR.mWidth, colR.mHeight);
        const Sexy::Rect* boxes = db.GetRectArray(0x14);
        int nBoxes = db.GetArrayLen(0x14);
        if (boxes && nBoxes >= 3) {
            std::u16string strs[3] = {
                u"$" + gl.FormatMoney(gl.mMoney),
                AsciiU16(std::to_string(gl.mWood)),
                AsciiU16(std::to_string(gl.mFreeWorkers) + "/" + std::to_string(gl.mTotalWorkers))
            };
            for (int i = 0; i < 3; ++i) {
                const Sexy::Rect& r = boxes[i];
                int tw = fnt->StringWidth(strs[i]);
                int tx = r.mX + (r.mWidth - tw) / 2;
                int ty = r.mY + (r.mHeight - fnt->GetHeight()) / 2 + fnt->GetAscent() - 4;
                DrawShadowString(g, strs[i], tx, ty, col);
            }
        }
    }

    DrawBoardRadialTimer(g);
}

void Renderer::DrawBoardRentClock(Sexy::Graphics* g) {
    auto& gl = GameLogic::Inst();
    const auto& db = MetaDB::Inst();

    Sexy::Point pt = db.GetPoint(0x27); // (27, 641)
    Sexy::Image* rBack = GetImg(mRes, "IMAGE_RENT_BACK");
    Sexy::Image* rDot = GetImg(mRes, "IMAGE_RENT_DOT");
    Sexy::Image* rArrow = GetImg(mRes, "IMAGE_RENT_ARROW");
    Sexy::Image* rFront = GetImg(mRes, "IMAGE_RENT_FRONT");

    if (rBack) g->DrawImage(rBack, pt.x, pt.y);

    int nDots = std::max(2, db.GetInt(0x31)); // 9
    Sexy::FPoint dotSpan = db.GetFPoint(0x2); // (-1.7, 1.7)
    Sexy::FPoint arrowSpan = db.GetFPoint(0x1); // (-1.8, 1.8)
    float dotOff = db.GetFloat(0x1d); // -0.02
    const Sexy::Rect* cols = db.GetRectArray(0x21); // 4 colors: orange, red, green, yellow

    if (rDot && cols) {
        Sexy::Color cStart = (gl.mRentIncomePerCycle > 0)
            ? Sexy::Color(cols[2].mX, cols[2].mY, cols[2].mWidth, cols[2].mHeight)
            : Sexy::Color(cols[0].mX, cols[0].mY, cols[0].mWidth, cols[0].mHeight);
        Sexy::Color cEnd = (gl.mRentIncomePerCycle > 0)
            ? Sexy::Color(cols[3].mX, cols[3].mY, cols[3].mWidth, cols[3].mHeight)
            : Sexy::Color(cols[1].mX, cols[1].mY, cols[1].mWidth, cols[1].mHeight);

        g->SetColorizeImages(true);
        for (int i = 0; i < nDots; ++i) {
            float t = (float)i / (float)(nDots - 1);
            double ang = dotOff + (dotSpan.y - (dotSpan.y - dotSpan.x) * (double)t);
            bool active = (gl.mRentIncomePerCycle > 0) ? (gl.mRentProgress >= t) : true;
            Sexy::Color c = active ? LerpColor(cStart, cEnd, t) : Sexy::Color(255, 255, 255, 70);
            g->SetColor(c);
            g->DrawImageRotatedF(rDot, (float)pt.x, (float)pt.y, ang);
        }
        g->SetColorizeImages(false);
    }

    if (rArrow) {
        double ang = arrowSpan.y - (arrowSpan.y - arrowSpan.x) * (double)gl.mRentProgress;
        g->DrawImageRotatedF(rArrow, (float)pt.x, (float)pt.y, ang);
    }
    if (rFront) g->DrawImage(rFront, pt.x, pt.y);

    if (Sexy::ImageFont* fnt = GetFnt(mRes, "FONT_LABEL")) {
        g->SetFont(fnt);
        std::u16string s = u"+$" + gl.FormatMoney(gl.mRentIncomePerCycle);
        int tw = fnt->StringWidth(s);
        DrawShadowString(g, s, pt.x + 60 - tw / 2, pt.y + 106, Sexy::Color(255, 235, 130, 255));
    }
}

void Renderer::DrawBoardGoals(Sexy::Graphics* g) {
    auto& gl = GameLogic::Inst();
    const auto& db = MetaDB::Inst();

    Sexy::ImageFont* fntBtn = GetFnt(mRes, "FONT_BUTTON");
    Sexy::ImageFont* fntTxt = GetFnt(mRes, "FONT_TEXT");
    Sexy::Image* cbImg = GetImg(mRes, "IMAGE_GOAL_CHECKBOX");

    int startX = 312;
    int headerY = 648;
    if (fntBtn) {
        g->SetFont(fntBtn);
        DrawShadowString(g, db.GetStr(0x44), startX, headerY, Sexy::Color::White);
    }

    int rowY = 678;
    int rowH = cbImg ? (cbImg->mHeight + 4) : 30;
    for (const auto& goal : gl.mGoals) {
        if (goal.hidden) continue;
        if (cbImg) {
            int cel = goal.completed ? 1 : 0;
            g->DrawImageCel(cbImg, startX, rowY - 20, cel);
        }
        if (fntTxt) {
            g->SetFont(fntTxt);
            std::u16string line = gl.FormatGoalText(goal);
            Sexy::Color col = goal.completed ? Sexy::Color(150, 255, 150, 255) : Sexy::Color::White;
            DrawShadowString(g, line, startX + 34, rowY, col);
        }
        rowY += rowH;
    }
}

void Renderer::DrawBoardHUD(Sexy::Graphics* g, float gearAngle, float bounceTime) {
    auto& gl = GameLogic::Inst();
    const auto& db = MetaDB::Inst();

    g->SetColor(Sexy::Color(62, 42, 24, 255));
    g->FillRect(Sexy::Rect(0, 630, 1024, 138));

    if (Sexy::Image* wl = GetImg(mRes, "IMAGE_WIDESCREEN_LINE")) {
        Sexy::Point p0 = db.GetPoint(0x1f);
        Sexy::Point p1 = db.GetPoint(0x20);
        g->DrawImage(wl, p0.x, p0.y);
        g->DrawImage(wl, p1.x + 1024, p1.y);
    }

    if (Sexy::Image* bp = GetImg(mRes, "IMAGE_BACK_PANEL")) {
        int tabH = 170;
        if (Sexy::Image* tmg = GetImg(mRes, "IMAGE_TABMONEYGOALS")) tabH = tmg->mHeight;
        int y = db.GetInt(0x16) + ((0 - tabH) - bp->mHeight) + 768;
        g->DrawImage(bp, 0, y);
    }

    const char* tabPanelId = "IMAGE_TABMONEYGOALS";
    switch (gl.mActiveTab) {
        case BottomTab::GOALS: tabPanelId = "IMAGE_TABMONEYGOALS"; break;
        case BottomTab::SPELLS: tabPanelId = "IMAGE_TABSPELLS"; break;
        case BottomTab::MATERIALS: tabPanelId = "IMAGE_TABMATERIALS"; break;
        case BottomTab::BLUEPRINTS: tabPanelId = "IMAGE_TABBLUPRINTS"; break;
        default: tabPanelId = "IMAGE_TABSLOT"; break;
    }
    if (Sexy::Image* panel = GetImg(mRes, tabPanelId)) {
        int xOff = db.GetInt(0x1b); // -14
        g->DrawImage(panel, xOff, 768 - panel->mHeight);
    }

    if (gl.mActiveTab == BottomTab::GOALS) {
        DrawBoardGoals(g);
    }

    // Bottom-right Avatar portrait centered inside AVATAR_HOLDER circle (holder at 784, 538 -> circle center (904, 628))
    const char* avId = "IMAGE_AVATAR_EMPTY";
    if (gl.mActiveTab == BottomTab::GOALS) avId = "IMAGE_AVATAR_MONEY";
    else if (gl.mActiveTab == BottomTab::SPELLS) avId = "IMAGE_AVATAR_SPELLS";
    else if (gl.mActiveTab == BottomTab::MATERIALS) avId = "IMAGE_AVATAR_MATERIALS";
    else if (gl.mActiveTab == BottomTab::BLUEPRINTS) avId = "IMAGE_AVATAR_BLUEPRINTS";
    else if (gl.mSelectedPlot >= 0 && gl.mSelectedPlot < (int)gl.mPlots.size() && gl.mPlots[gl.mSelectedPlot].buildingType > 0) {
        avId = "IMAGE_AVATAR_MONEY";
    }
    if (Sexy::Image* av = GetImg(mRes, avId)) {
        g->DrawImage(av, 904 - av->mWidth / 2, 628 - av->mHeight / 2);
    }

    if (Sexy::Image* holder = GetImg(mRes, "IMAGE_AVATAR_HOLDER")) {
        g->DrawImage(holder, 1024 - holder->mWidth, 768 - holder->mHeight);
    }

    if (gl.mActiveTab == BottomTab::GOALS) {
        DrawBoardRentClock(g);
    }

    if (Sexy::Image* corn = GetImg(mRes, "IMAGE_PANEL_CORN")) {
        Sexy::Point cp = db.GetPoint(0x13); // (267, 602)
        g->DrawImage(corn, cp.x, cp.y);
    }
    if (Sexy::Image* gear = GetImg(mRes, "IMAGE_PANEL_GEAR")) {
        const Sexy::Point* gp = db.GetPointArray(0x16); // [(-10, 609), (274, 609)]
        if (gp) {
            g->DrawImageRotatedF(gear, (float)gp[0].x, (float)gp[0].y, (double)gearAngle);
            g->DrawImageRotatedF(gear, (float)gp[1].x, (float)gp[1].y, (double)(6.2831853f - gearAngle));
        }
    }

    std::u16string hint = gl.mStatusHint;
    if (hint.empty() && gl.mSelectedPlot >= 0 && gl.mSelectedPlot < (int)gl.mPlots.size()) {
        const auto& p = gl.mPlots[gl.mSelectedPlot];
        int nameIdx = (p.jobType == PlotJobType::BUILD) ? p.targetBuildingType : p.buildingType;
        if (nameIdx >= 0 && nameIdx < (int)gl.mEcon.buildingNames.size()) {
            hint = gl.mEcon.buildingNames[nameIdx];
            if (!p.isOwned) hint += db.GetStr(0x3c);
            else if (p.isBroken) hint += db.GetStr(0x39);
        }
    }
    if (!hint.empty()) {
        if (Sexy::ImageFont* fntBtn = GetFnt(mRes, "FONT_BUTTON")) {
            g->SetFont(fntBtn);
            int tw = fntBtn->StringWidth(hint);
            int hx = 290 + (490 - tw) / 2;
            DrawShadowString(g, hint, hx, 622, Sexy::Color(255, 255, 190, 255));
        }
    }

    DrawBoardTopUI(g);

    if (gl.mTutorial.active) {
        DrawBoardTutorial(g, bounceTime);
    }
}

void Renderer::DrawBoardTutorial(Sexy::Graphics* g, float bounceTime) {
    auto& gl = GameLogic::Inst();
    const auto& tut = gl.mTutorial;

    if (Sexy::Image* adv = GetImg(mRes, "IMAGE_DIALOG_AVATAR_ARCHIVIST")) {
        g->DrawImage(adv, -12, 360);
    }

    Sexy::Rect boxR(184, 434, 590, 96);
    DrawDialogTextBox(g, boxR);
    if (Sexy::ImageFont* fnt = GetFnt(mRes, "FONT_TEXT")) {
        g->SetFont(fnt);
        g->SetColor(Sexy::Color(55, 35, 15, 255));
        g->WriteWordWrapped(Sexy::Rect(boxR.mX + 18, boxR.mY + 14, boxR.mWidth - 36, boxR.mHeight - 24), tut.text, 22, -1);
        if (tut.waitingClick) {
            g->SetColor(Sexy::Color(150, 90, 20, 255));
            g->DrawString(u"[点击继续]", boxR.mX + boxR.mWidth - 115, boxR.mY + boxR.mHeight - 14);
        }
    }

    if (Sexy::Image* arrow = GetImg(mRes, "IMAGE_EFFECT_ARROW")) {
        int tx = -1, ty = -1;
        switch (tut.step) {
            case 2:  tx = 62;  ty = 540; break;
            case 3:
            case 16: tx = 690; ty = 435; break;
            case 4:
            case 5:  tx = 406; ty = 665; break;
            case 10: tx = 144; ty = 540; break;
            case 11: tx = 350; ty = 665; break;
            case 13: tx = 228; ty = 540; break;
            case 14: tx = 368; ty = 665; break;
            case 17: tx = 406; ty = 665; break;
            case 18: tx = 310; ty = 665; break;
            case 21: tx = 463; ty = 240; break;
            case 22: tx = 480; ty = 665; break;
            case 24: tx = 384; ty = 665; break;
            case 27: tx = 40;  ty = 65;  break;
            case 28: tx = 220; ty = 38;  break;
            default: break;
        }
        if (tx >= 0) {
            float bob = std::sin(bounceTime * 6.0f) * 8.0f;
            g->DrawImage(arrow, tx - arrow->mWidth / 2, (int)(ty - arrow->mHeight + bob));
        }
    }
}

void Renderer::DrawBoardModal(Sexy::Graphics* g, const std::u16string& title, const std::u16string& body) {
    g->SetColor(Sexy::Color(0, 0, 0, 150));
    g->FillRect(Sexy::Rect(0, 0, 1024, 768));

    Sexy::Image* box = GetImg(mRes, "IMAGE_DIALOG_BOX");
    int bx = 325, by = 169, bw = 374, bh = 430;
    if (box) {
        bw = box->mWidth;
        bh = box->mHeight;
        bx = (1024 - bw) / 2;
        by = (768 - bh) / 2;
        g->DrawImage(box, bx, by);
    }

    if (Sexy::ImageFont* fntHdr = GetFnt(mRes, "FONT_HEADER")) {
        g->SetFont(fntHdr);
        int tw = fntHdr->StringWidth(title);
        DrawShadowString(g, title, bx + (bw - tw) / 2, by + 56, Sexy::Color(255, 245, 200, 255));
    }
    if (Sexy::ImageFont* fntTxt = GetFnt(mRes, "FONT_TEXT")) {
        g->SetFont(fntTxt);
        g->SetColor(Sexy::Color(60, 38, 18, 255));
        g->WriteWordWrapped(Sexy::Rect(bx + 54, by + 162, bw - 108, 120), body, 24, 0);
    }
}

} // namespace Game

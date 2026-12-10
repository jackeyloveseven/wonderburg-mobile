#include "game/Renderer.h"
#include "game/GameLogic.h"
#include "game/MeowburgTheme.h"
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
    g->SetColor(Sexy::Color(0, 0, 0, 145));
    g->DrawString(text, x + 1, y + 1);
    g->SetColor(col);
    g->DrawString(text, x, y);
}

static void DrawFittedShadowString(Sexy::Graphics* g, const std::u16string& text, int boxX, int boxW, int baselineY,
                                 const Sexy::Color& col, int justification = -1, int padX = 2, float minScale = 0.58f) {
    g->SetColor(Sexy::Color(0, 0, 0, 145));
    g->DrawFittedString(text, boxX + 1, boxW, baselineY + 1, justification, padX, minScale);
    g->SetColor(col);
    g->DrawFittedString(text, boxX, boxW, baselineY, justification, padX, minScale);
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

// Shared entrance curve for both modal skins (themed paper card + classic dialog):
// ease-out with a small overshoot that lands exactly on 1.0. The old formulas were
// 0.76 + 0.28 * sin(...) / 0.72 + 0.34 * sin(...): they peaked at 1.04 / 1.06 and then
// snapped to the rest value on the next frame, a visible 4-6% card pop.
static float ModalEntranceEase(float t) {
    // Lands exactly on 1.0 at 85% of the entrance and holds it: the old curve lingered on a
    // fractional scale for the last frames, where the squashed nine-slice art left a 1px
    // vertical seam through the card.
    t = std::clamp(t / 0.85f, 0.0f, 1.0f);
    const float u = t - 1.0f;
    const float back = 1.0f + 2.70158f * u * u * u + 1.70158f * u * u;
    return 0.76f + 0.24f * back;
}

static void DrawHorizontalPill(Sexy::Graphics* g, Sexy::Image* img, const Sexy::Rect& dst) {
    if (!img || dst.mWidth <= 0 || dst.mHeight <= 0) return;
    int iw = img->mWidth, ih = img->mHeight;
    int srcCap = std::min(ih / 2, iw / 2);
    int dstCap = std::min(dst.mHeight / 2, dst.mWidth / 2);
    int dstMid = std::max(0, dst.mWidth - dstCap * 2);
    int srcMid = std::max(1, iw - srcCap * 2);
    g->DrawImageStretched(img, Sexy::Rect(dst.mX, dst.mY, dstCap, dst.mHeight), Sexy::Rect(0, 0, srcCap, ih));
    if (dstMid > 0) {
        g->DrawImageStretched(img, Sexy::Rect(dst.mX + dstCap, dst.mY, dstMid, dst.mHeight), Sexy::Rect(srcCap, 0, srcMid, ih));
    }
    g->DrawImageStretched(img, Sexy::Rect(dst.mX + dst.mWidth - dstCap, dst.mY, dstCap, dst.mHeight), Sexy::Rect(iw - srcCap, 0, srcCap, ih));
}

static void DrawNineSlice(Sexy::Graphics* g, Sexy::Image* img, const Sexy::Rect& dst, int corner) {
    if (!img || dst.mWidth <= 0 || dst.mHeight <= 0) return;
    int iw = img->mWidth;
    int ih = img->mHeight;
    int c = std::min({corner, iw / 2, ih / 2, dst.mWidth / 2, dst.mHeight / 2});
    int mw = std::max(0, dst.mWidth - c * 2);
    int mh = std::max(0, dst.mHeight - c * 2);
    int smw = std::max(1, iw - c * 2);
    int smh = std::max(1, ih - c * 2);

    // 4 corners
    g->DrawImageStretched(img, Sexy::Rect(dst.mX, dst.mY, c, c), Sexy::Rect(0, 0, c, c));
    g->DrawImageStretched(img, Sexy::Rect(dst.mX + dst.mWidth - c, dst.mY, c, c), Sexy::Rect(iw - c, 0, c, c));
    g->DrawImageStretched(img, Sexy::Rect(dst.mX, dst.mY + dst.mHeight - c, c, c), Sexy::Rect(0, ih - c, c, c));
    g->DrawImageStretched(img, Sexy::Rect(dst.mX + dst.mWidth - c, dst.mY + dst.mHeight - c, c, c), Sexy::Rect(iw - c, ih - c, c, c));

    // 4 edges
    if (mw > 0) {
        g->DrawImageStretched(img, Sexy::Rect(dst.mX + c, dst.mY, mw, c), Sexy::Rect(c, 0, smw, c));
        g->DrawImageStretched(img, Sexy::Rect(dst.mX + c, dst.mY + dst.mHeight - c, mw, c), Sexy::Rect(c, ih - c, smw, c));
    }
    if (mh > 0) {
        g->DrawImageStretched(img, Sexy::Rect(dst.mX, dst.mY + c, c, mh), Sexy::Rect(0, c, c, smh));
        g->DrawImageStretched(img, Sexy::Rect(dst.mX + dst.mWidth - c, dst.mY + c, c, mh), Sexy::Rect(iw - c, c, c, smh));
    }
    // center
    if (mw > 0 && mh > 0) {
        g->DrawImageStretched(img, Sexy::Rect(dst.mX + c, dst.mY + c, mw, mh), Sexy::Rect(c, c, smw, smh));
    }
}

static int GetPlotCel(const PlotState& p, const Sexy::Image* bImg) {
    int maxCel = bImg ? std::max(0, bImg->mNumRows - 1) : 0;
    if (p.jobType == PlotJobType::BUILD) {
        return std::clamp((int)(p.jobProgress / 100.0f * 5.0f), 0, std::min(4, maxCel));
    }
    if (p.jobType == PlotJobType::DEMOLISH && p.jobProgress >= 50.0f && bImg && bImg->mNumRows >= 10) {
        return 9;
    }
    if (!p.isOwned && bImg && bImg->mNumRows >= 15) {
        return 14;
    }
    return std::min(5, maxCel);
}

static void DrawBuildingSprite(Sexy::Graphics* g, Sexy::ResourceManager* res, const PlotState& p, float bounceTime) {
    const auto& db = MetaDB::Inst();
    int x = (int)p.pos.x;
    int y = (int)p.pos.y;

    // Empty plot
    if (p.buildingType == 0 && p.jobType != PlotJobType::BUILD) {
        Sexy::Image* slotImg = GetImg(res, p.isOwned ? "IMAGE_EMPTYSLOT_PLAYER" : "IMAGE_EMPTYSLOT_NONPLAYER");
        if (slotImg) g->DrawImage(slotImg, x, y);

        if (p.hoverAlpha > 0.02f || p.selectAlpha > 0.02f) {
            if (Sexy::Image* sel = GetImg(res, "IMAGE_EMPTYSLOT_SELECTION")) {
                float a = std::max(p.hoverAlpha * 0.7f, p.selectAlpha);
                g->SetColorizeImages(true);
                g->SetColor(Sexy::Color(255, 255, 255, (int)(a * 255.0f)));
                g->DrawImage(sel, x, y);
                g->SetColorizeImages(false);
            }
        }

        if (p.isForSale) {
            if (Sexy::Image* sale = GetImg(res, "IMAGE_BUILDING_ONSALE")) {
                const Sexy::Point* saleArr = db.GetPointArray(0x1a3);
                Sexy::Point off = (saleArr && db.GetArrayLen(0x1a3) > 0) ? saleArr[0] : Sexy::Point{0, 50};
                int sx = x + (256 - sale->GetCelWidth()) / 2 + off.x;
                int sy = y + (256 - sale->mHeight) / 2 + off.y;
                g->DrawImageCel(sale, sx, sy, p.isOwned ? 1 : 0);
            }
        }
        return;
    }

    int bType = (p.jobType == PlotJobType::BUILD) ? p.targetBuildingType : p.buildingType;
    std::string bId = "IMAGE_BUILDING_" + std::to_string(bType);
    Sexy::Image* bImg = GetImg(res, bId);

    if (bImg) {
        int cel = GetPlotCel(p, bImg);
        if (p.jobType == PlotJobType::BUILD) {
            float stage = std::clamp(p.jobProgress / 100.0f, 0.0f, 1.0f) * 5.0f;
            int c0 = std::clamp((int)std::floor(stage), 0, std::min(4, bImg->mNumRows - 1));
            int c1 = std::min(c0 + 1, std::min(5, bImg->mNumRows - 1));
            float blend = stage - (float)c0;
            g->DrawImageCel(bImg, x, y, c0);
            if (c1 != c0 && blend > 0.02f) {
                g->SetColorizeImages(true);
                g->SetColor(Sexy::Color(255, 255, 255, (int)(blend * 255.0f)));
                g->DrawImageCel(bImg, x, y, c1);
                g->SetColorizeImages(false);
            }
        } else if (p.jobType == PlotJobType::DEMOLISH) {
            g->DrawImageCel(bImg, x, y, cel);
            if (Sexy::Image* destImg = GetImg(res, "IMAGE_DESTROING")) {
                int maxRow = std::max(0, destImg->mNumRows - 1);
                int dCel = std::clamp((int)(p.jobProgress / 100.0f * (float)(maxRow + 1)), 0, maxRow);
                g->DrawImageCel(destImg, x, y, dCel);
            }
        } else if (p.isCursed && bImg->mNumRows >= 11) {
            int curseCel = std::clamp(10 + ((p.curseKind - 1) % 4), 10, bImg->mNumRows - 1);
            g->DrawImageCel(bImg, x, y, cel);
            g->SetColorizeImages(true);
            g->SetColor(Sexy::Color(255, 255, 255, 210));
            g->DrawImageCel(bImg, x, y, curseCel);
            g->SetColorizeImages(false);
        } else if (p.isCursed) {
            g->SetColorizeImages(true);
            g->SetColor(Sexy::Color(180, 150, 235, 255));
            g->DrawImageCel(bImg, x, y, cel);
            g->SetColorizeImages(false);
        } else {
            g->DrawImageCel(bImg, x, y, cel);
        }

        // Protected charm shimmer
        if (p.isProtected) {
            if (Sexy::Image* sp = GetImg(res, "IMAGE_BUILDING_SPELLED")) {
                int a = (int)(110.0f + 70.0f * (0.5f + 0.5f * std::sin(bounceTime * 3.5f)));
                g->SetColorizeImages(true);
                g->SetColor(Sexy::Color(255, 255, 255, a));
                g->DrawImage(sp, x + 128 - sp->mWidth / 2, y + 60);
                g->SetColorizeImages(false);
            }
        }

        // Hover / Selection yellow building outline (cel 7)
        if ((p.hoverAlpha > 0.02f || p.selectAlpha > 0.02f) && bImg->mNumRows >= 8) {
            float a = std::max(p.hoverAlpha * 0.75f, p.selectAlpha);
            g->SetColorizeImages(true);
            g->SetColor(Sexy::Color(255, 255, 255, (int)(a * 255.0f)));
            g->DrawImageCel(bImg, x, y, 7);
            g->SetColorizeImages(false);
        }
    }

    // Floating chapter curse monster / effect overlay
    if (p.isCursed && p.jobType == PlotJobType::NONE) {
        const char* fxIds[6] = {
            "IMAGE_ANIM_GHOST", "IMAGE_EFFECT_PIRATE", "IMAGE_EFFECT_TROLL",
            "IMAGE_EFFECT_SNOWMAN", "IMAGE_EFFECT_WIZARD_CLOUD", "IMAGE_DRAGONFIRE"
        };
        int ck = std::clamp(p.curseKind - 1, 0, 5);
        if (Sexy::Image* cImg = GetImg(res, fxIds[ck])) {
            int cels = std::max(1, cImg->mNumRows * cImg->mNumCols);
            int cCel = ((int)p.curseAnim) % cels;
            int bob = (int)(std::sin(p.curseAnim * 0.7f) * 5.0f);
            g->DrawImageCel(cImg, x + 128 - cImg->GetCelWidth() / 2, y + 70 + bob, cCel);
        }
    }

    // Upgrade stars along front-bottom base (MetaDB 0x80 = (-7, 190), step = 29 per FUN_0044dab0)
    if (p.buildingType > 0 && p.upgradeLevel > 0 && p.jobType != PlotJobType::BUILD) {
        if (Sexy::Image* star = GetImg(res, "IMAGE_BUILDING_UPGRADE")) {
            Sexy::Point starOff = db.GetPoint(0x80);
            const int step = 29;
            int sx = x + 128 - (step * p.upgradeLevel) / 2 + starOff.x;
            int sy = y + starOff.y;
            for (int s = 0; s < p.upgradeLevel; ++s) {
                if (s == p.upgradeLevel - 1 && p.starPopTimer > 0.0f) {
                    float t = p.starPopTimer / 0.75f; // 1 -> 0
                    float sc = 1.0f + 0.65f * std::sin(t * 3.1415926f);
                    float cx = (float)(sx + s * step) + (float)star->mWidth * 0.5f;
                    float cy = (float)sy + (float)star->mHeight * 0.5f;
                    g->PushState();
                    g->SetScale(sc, sc, cx, cy);
                    g->DrawImage(star, sx + s * step, sy);
                    g->PopState();
                } else {
                    g->DrawImage(star, sx + s * step, sy);
                }
            }
            if (p.hasPermit) {
                if (Sexy::Image* perm = GetImg(res, "IMAGE_BUILDING_PERMITED")) {
                    Sexy::Point pOff = db.GetPoint(0x7e); // (-15, -13)
                    g->DrawImage(perm, sx + p.upgradeLevel * step + pOff.x, sy + pOff.y);
                }
            }
        }
    }

    // Broken icon at front base (fades smoothly during REPAIR per FUN_0044cb20)
    if (p.isBroken && (p.jobType == PlotJobType::NONE || p.jobType == PlotJobType::REPAIR)) {
        if (Sexy::Image* broken = GetImg(res, "IMAGE_BUILDING_BROKEN")) {
            int alpha = (p.jobType == PlotJobType::REPAIR)
                ? (int)(std::clamp(1.0f - p.jobProgress / 100.0f, 0.0f, 1.0f) * 255.0f)
                : 255;
            if (alpha > 4) {
                int by = y + db.GetPoint(0x80).y + db.GetPoint(0x7d).y + (int)(std::sin(bounceTime * 4.0f) * 2.0f);
                g->SetColorizeImages(true);
                g->SetColor(Sexy::Color(255, 255, 255, alpha));
                g->DrawImage(broken, x + 128 - broken->mWidth / 2, by);
                g->SetColorizeImages(false);
            }
        }
    }

    // FOR SALE sign in front yard (non-flickering cel 0/1, MetaDB slice 0x1a3, FUN_0044cb20)
    if (p.isForSale) {
        if (Sexy::Image* sale = GetImg(res, "IMAGE_BUILDING_ONSALE")) {
            const Sexy::Point* saleArr = db.GetPointArray(0x1a3);
            int saleLen = db.GetArrayLen(0x1a3);
            int bIdx = std::clamp(p.buildingType, 0, std::max(0, saleLen - 1));
            Sexy::Point off = (saleArr && saleLen > 0) ? saleArr[bIdx] : Sexy::Point{6, 70};
            int sx = x + (256 - sale->GetCelWidth()) / 2 + off.x;
            int sy = y + (256 - sale->mHeight) / 2 + off.y;
            g->DrawImageCel(sale, sx, sy, p.isOwned ? 1 : 0);
        }
    }

    // Buyer offer speech bubble (FUN_0044cb20: IMAGE_BUILDING_BUY_MESSAGE + '价格$%s')
    if (p.isOwned && p.hasOffer) {
        if (Sexy::Image* buyMsg = GetImg(res, "IMAGE_BUILDING_BUY_MESSAGE")) {
            int bx = x + 128 - buyMsg->mWidth / 2;
            int by = y + 48 + (int)(std::sin(bounceTime * 4.0f) * 3.0f);
            g->DrawImage(buyMsg, bx, by);
            if (Sexy::ImageFont* fnt = GetFnt(res, "FONT_TEXT")) {
                g->SetFont(fnt);
                std::u16string priceTxt = u"价格$" + GameLogic::Inst().FormatMoney(p.offerPrice);
                DrawFittedShadowString(g, priceTxt, bx - 20, buyMsg->mWidth + 40, by + buyMsg->mHeight + 14,
                                       Sexy::Color(255, 238, 121, 255), 0, 2, 0.72f);
            }
        }
    }

    // Job progress bar + authentic construction/upgrade/repair tool animations (2_effects.c:9120-9245)
    if (p.jobType != PlotJobType::NONE) {
        Sexy::Image* barFill = GetImg(res, "IMAGE_EFFECT_INDICATE_BAR");
        Sexy::Image* barBg = GetImg(res, "IMAGE_EFFECT_INDICATE_BAR_BG");
        if (barFill && barBg) {
            int bx = x + 128 - barBg->mWidth / 2;
            int by = y + 204;
            float frac = std::clamp(p.jobProgress / 100.0f, 0.0f, 1.0f);
            int fillW = (int)(barFill->mWidth * frac);
            if (fillW > 0) {
                Sexy::Color fillCol = (frac < 0.5f)
                    ? LerpColor(Sexy::Color(240, 110, 40, 255), Sexy::Color(245, 225, 60, 255), frac * 2.0f)
                    : LerpColor(Sexy::Color(245, 225, 60, 255), Sexy::Color(80, 235, 90, 255), (frac - 0.5f) * 2.0f);
                g->SetColorizeImages(true);
                g->SetColor(fillCol);
                g->DrawImage(barFill, bx, by, Sexy::Rect(0, 0, fillW, barFill->mHeight));
                g->SetColorizeImages(false);
            }
            g->DrawImage(barBg, bx, by);
        }
        if (p.arrivedWorkers > 0) {
            float cx = (float)x + 128.0f;
            float cy = (float)y + 112.0f;
            if (p.jobType == PlotJobType::UPGRADE) {
                if (Sexy::Image* h2 = GetImg(res, "IMAGE_EFFECT_HUMMER2")) {
                    double ang = std::sin(p.hammerPhase * 1.1f) * 0.55;
                    g->DrawImageRotatedF(h2, cx - 36.0f, cy - 26.0f, ang, 45.0f, 39.0f);
                }
                if (Sexy::Image* brush = GetImg(res, "IMAGE_EFFECT_BRUSH")) {
                    float sw = std::sin(p.hammerPhase * 0.85f) * 14.0f;
                    float sh = std::cos(p.hammerPhase * 1.7f) * 5.0f;
                    g->DrawImageRotatedF(brush, cx + 2.0f + sw, cy - 12.0f + sh, std::sin(p.hammerPhase * 0.85f) * 0.25);
                }
            } else {
                if (Sexy::Image* hummer = GetImg(res, "IMAGE_EFFECT_HUMMER")) {
                    double ang = std::sin(p.hammerPhase) * 0.55;
                    g->DrawImageRotatedF(hummer, cx - 36.0f, cy - 24.0f, ang, 45.0f, 39.0f);
                }
                if (p.jobType == PlotJobType::BUILD || p.jobType == PlotJobType::REPAIR) {
                    if (Sexy::Image* saw = GetImg(res, "IMAGE_EFFECT_SAW")) {
                        float dx = std::sin(p.hammerPhase * 0.9f) * 10.0f;
                        float dy = -std::sin(p.hammerPhase * 0.9f) * 6.0f;
                        g->DrawImageF(saw, cx + 6.0f + dx, cy - 10.0f + dy);
                    }
                }
            }
        }
    }
}

static void DrawCharacterSprite(Sexy::Graphics* g, Sexy::ResourceManager* res, const CharacterAgent& a) {
    // Dwarves inside the house working must not be drawn floating on top of the building
    if (a.kind == AgentKind::WORKER && a.state == WorkerState::WORKING) return;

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

    int cx = (int)std::round(a.pos.x);
    int cy = (int)std::round(a.pos.y);
    int hopY = 0;
    if (a.jumpTimer > 0.0f) {
        hopY = (int)(std::sin((a.jumpTimer / 0.45f) * 3.1415926f) * 14.0f);
    }

    // Subtle tight foot-contact shadow right beneath planted feet
    g->SetColor(Sexy::Color(0, 0, 0, 28));
    g->FillRect(Sexy::Rect(cx - 7, cy, 14, 2));
    g->SetColor(Sexy::Color(0, 0, 0, 42));
    g->FillRect(Sexy::Rect(cx - 5, cy - 1, 10, 3));

    int cel = ((int)a.animFrame) % std::max(1, img->mNumRows * img->mNumCols);
    Sexy::Rect ob = img->GetOpaqueBounds(cel);
    int dx = cx - (ob.mX + ob.mWidth / 2);
    int dy = cy - (ob.mY + ob.mHeight) - hopY;
    g->DrawImageCel(img, dx, dy, cel);
}

static void DrawSelectedPlotAvatar(Sexy::Graphics* g, Sexy::ResourceManager* res, const PlotState& p,
                                   float gearAngle, int previewBldgType, int cx = 904, int cy = 626) {
    // Measured AvatarCircle transparent hole center offset from AvatarEmpty (830,552) is (+74, +74)
    const int ax = cx - 74;
    const int ay = cy - 74;

    if (Sexy::Image* avEmpty = GetImg(res, "IMAGE_AVATAR_EMPTY")) {
        g->DrawImage(avEmpty, ax, ay);
    }
    if (Sexy::Image* eff = GetImg(res, "IMAGE_AVATAR_EMPTY_EFF")) {
        g->DrawImageRotatedF(eff, (float)ax, (float)ay, (double)(gearAngle * 0.45f));
    }

    int bType = (previewBldgType >= 1) ? previewBldgType
              : ((p.jobType == PlotJobType::BUILD) ? p.targetBuildingType : p.buildingType);
    Sexy::Image* sprite = nullptr;
    int cel = 0;
    if (MeowburgTheme::Inst().mEnabled) {
        sprite = (previewBldgType >= 1)
            ? MeowburgTheme::Inst().GetHouseImage(res, previewBldgType)
            : MeowburgTheme::Inst().GetPlotImage(res, p);
    } else if (bType == 0) {
        sprite = GetImg(res, p.isOwned ? "IMAGE_EMPTYSLOT_PLAYER" : "IMAGE_EMPTYSLOT_NONPLAYER");
    } else {
        sprite = GetImg(res, "IMAGE_BUILDING_" + std::to_string(bType));
        if (sprite) {
            cel = (previewBldgType >= 1) ? 5 : GetPlotCel(p, sprite);
        }
    }

    if (sprite) {
        Sexy::Rect src = sprite->GetCelRect(cel);
        Sexy::Rect ob = sprite->GetOpaqueBounds(cel);
        float maxContent = (float)std::max({1, ob.mWidth, ob.mHeight});
        float scale = std::min(1.0f, 96.0f / maxContent);

        int dw = std::max(1, (int)std::round((float)src.mWidth * scale));
        int dh = std::max(1, (int)std::round((float)src.mHeight * scale));
        float obCenterX = ((float)ob.mX + (float)ob.mWidth * 0.5f) * scale;
        float obCenterY = ((float)ob.mY + (float)ob.mHeight * 0.5f) * scale;
        int dx = cx - (int)std::round(obCenterX);
        int dy = cy - (int)std::round(obCenterY);

        g->PushState();
        g->SetClipRect(cx - 76, cy - 74, 152, 146);
        g->DrawImageStretched(sprite, Sexy::Rect(dx, dy, dw, dh), src);
        if (bType > 0 && p.isBroken && previewBldgType < 1) {
            if (Sexy::Image* broken = GetImg(res, "IMAGE_BUILDING_BROKEN")) {
                g->DrawImageStretched(broken, Sexy::Rect(ax + 88, ay + 88, 38, 38),
                                      Sexy::Rect(0, 0, broken->mWidth, broken->mHeight));
            }
        }
        g->PopState();
    }
}

static void DrawBoardLeftInfo(Sexy::Graphics* g, Sexy::ResourceManager* res, const LeftPanelInfo& info,
                              int boxX = 18, int boxW = 184, int startY = 666, float txtScale = 1.0f) {
    if (info.title.empty() && info.descLines.empty() && info.costRows.empty()) return;
    Sexy::ImageFont* fntTxt = GetFnt(res, "FONT_TEXT");
    Sexy::ImageFont* fntLbl = GetFnt(res, "FONT_LABEL");
    if (!fntLbl) fntLbl = fntTxt;

    g->PushState();
    if (txtScale != 1.0f) {
        g->SetScale(txtScale, txtScale, (float)boxX, (float)(startY - 14));
        boxW = std::max(60, (int)std::round((float)boxW / txtScale));
    }

    int y = startY;
    if (fntTxt && !info.title.empty()) {
        g->SetFont(fntTxt);
        DrawFittedShadowString(g, info.title, boxX, boxW, y, Sexy::Color(255, 240, 175, 255), -1, 2, 0.65f);
        y += 22;
    }
    if (fntLbl) {
        g->SetFont(fntLbl);
        for (const auto& line : info.descLines) {
            DrawFittedShadowString(g, line, boxX, boxW, y, Sexy::Color::White, -1, 2, 0.65f);
            y += 20;
        }
        for (const auto& row : info.costRows) {
            if (Sexy::Image* icon = GetImg(res, row.iconId)) {
                g->DrawImage(icon, boxX + 2, y - 19);
            }
            if (Sexy::Image* mark = GetImg(res, row.met ? "IMAGE_ICON_OVER_OK" : "IMAGE_ICON_OVER_NO")) {
                g->DrawImage(mark, boxX + 2, y - 19);
            }
            Sexy::Color col = row.met ? Sexy::Color::White : Sexy::Color(255, 82, 52, 255);
            DrawFittedShadowString(g, row.text, boxX + 34, std::max(40, boxW - 34), y, col, -1, 2, 0.65f);
            y += 24;
        }
    }
    g->PopState();
}

} // namespace

void Renderer::DrawBoardWorld(Sexy::Graphics* g, float gearAngle) {
    auto& gl = GameLogic::Inst();
    const auto& cfg = gl.mConfig;

    char bgId[32];
    int bgIdx = std::clamp(cfg.levelIdx + 1, 1, 39);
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
        items.push_back({gl.mPlots[i].doorPos.y, true, i});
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
            DrawBuildingSprite(g, mRes, gl.mPlots[it.idx], gearAngle);
        } else {
            DrawCharacterSprite(g, mRes, gl.mAgents[it.idx]);
        }
    }

    // Construction dust puffs
    Sexy::Image* smokeImg = GetImg(mRes, "IMAGE_EFFECT_SMOKE");
    for (const auto& dp : gl.mDustPuffs) {
        float t = std::clamp(dp.age / std::max(0.01f, dp.duration), 0.0f, 1.0f);
        int alpha = (int)((1.0f - t) * 145.0f);
        if (smokeImg) {
            int sz = (int)(smokeImg->mWidth * dp.scale);
            g->SetColorizeImages(true);
            g->SetColor(Sexy::Color(235, 220, 195, alpha));
            g->DrawImageStretched(smokeImg, Sexy::Rect((int)dp.x - sz / 2, (int)dp.y - sz / 2, sz, sz),
                                  Sexy::Rect(0, 0, smokeImg->mWidth, smokeImg->mHeight));
            g->SetColorizeImages(false);
        } else {
            int r = (int)(8.0f + t * 8.0f);
            g->SetColor(Sexy::Color(230, 215, 190, alpha));
            g->FillRect(Sexy::Rect((int)dp.x - r, (int)dp.y - r / 2, r * 2, r));
        }
    }

    // Floating rent coins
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

    // Victory fireworks celebration particles
    if (!gl.mFireworks.empty()) {
        Sexy::Image* fwImg = GetImg(mRes, "IMAGE_EFFECT_FIREWORK");
        Sexy::Image* stImg = GetImg(mRes, "IMAGE_EFFECT_EUPHORIA_STAR");
        g->SetDrawMode(Sexy::DRAWMODE_ADDITIVE);
        g->SetColorizeImages(true);
        for (const auto& fw : gl.mFireworks) {
            float t = std::clamp(fw.age / std::max(0.01f, fw.life), 0.0f, 1.0f);
            int alpha = (int)((1.0f - t) * 255.0f);
            Sexy::Image* spr = (fw.isStar && stImg) ? stImg : fwImg;
            if (!spr) continue;
            g->SetColor(Sexy::Color(fw.r, fw.g, fw.b, alpha));
            float sc = fw.scale * (1.0f - t * 0.45f);
            g->DrawImageScaledF(spr, fw.x - (float)spr->mWidth * 0.5f, fw.y - (float)spr->mHeight * 0.5f, sc, sc);
        }
        g->SetColorizeImages(false);
        g->SetDrawMode(Sexy::DRAWMODE_NORMAL);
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

    if (MeowburgTheme::Inst().mEnabled) {
        Sexy::Image* pill = GetImg(mRes, "IMAGE_MEOW_PILL_HUD");
        Sexy::ImageFont* fntBtn = GetFnt(mRes, "FONT_MEOW_BTN");
        Sexy::ImageFont* fntTxt = GetFnt(mRes, "FONT_MEOW_TXT");
        const auto& mtTop = MeowburgTheme::Inst();
        const float hudNight = std::clamp(std::max(mtTop.GetWeatherFactor(CatWeatherType::STARLIGHT),
            (LevelConfig::GetEpisodeForLevel(gl.mConfig.levelIdx) == 6) ? 0.55f : 0.0f), 0.0f, 1.0f);
        auto lerpCol = [&](Sexy::Color a, Sexy::Color b, float t) -> Sexy::Color {
            return Sexy::Color(
                std::clamp((int)std::round(a.mRed + (b.mRed - a.mRed) * t), 0, 255),
                std::clamp((int)std::round(a.mGreen + (b.mGreen - a.mGreen) * t), 0, 255),
                std::clamp((int)std::round(a.mBlue + (b.mBlue - a.mBlue) * t), 0, 255),
                std::clamp((int)std::round(a.mAlpha + (b.mAlpha - a.mAlpha) * t), 0, 255));
        };
        auto drawPillBg = [&](const Sexy::Rect& r) {
            if (pill) {
                if (hudNight > 0.02f) {
                    g->SetColorizeImages(true);
                    g->SetColor(lerpCol(Sexy::Color(255, 255, 255, 255), Sexy::Color(58, 76, 118, 245), hudNight));
                }
                // Two passes: the pill art is ~92% alpha, so the curse vignette tinted the HUD
                // while the rest of the screen stayed neutral.
                DrawHorizontalPill(g, pill, r);
                DrawHorizontalPill(g, pill, r);
                g->SetColorizeImages(false);
            } else {
                g->SetColor(lerpCol(Sexy::Color(252, 244, 226, 245), Sexy::Color(48, 64, 102, 242), hudNight));
                g->FillRect(r);
            }
        };

        auto drawPill = [&](int x, int y, int w, int h, Sexy::Image* ic, const std::u16string& txt, float barFrac = -1.0f, Sexy::Color barCol = Sexy::Color::White) {
            drawPillBg(Sexy::Rect(x, y, w, h));
            int tx = x + 14;
            if (ic) {
                g->DrawImageStretched(ic, Sexy::Rect(x + 12, y + (h - 32) / 2, 32, 32),
                                      Sexy::Rect(0, 0, ic->mWidth, ic->mHeight));
                tx = x + 48;
            } else if (barFrac >= 0.0f) {
                // Cozy pocket-watch icon for countdown timer pill
                int cx = x + 28, cy = y + h / 2 - 1;
                g->SetColor(lerpCol(Sexy::Color(124, 78, 38, 255), Sexy::Color(214, 178, 108, 255), hudNight));
                g->FillRect(Sexy::Rect(cx - 11, cy - 11, 22, 22));
                g->SetColor(lerpCol(Sexy::Color(255, 248, 232, 255), Sexy::Color(36, 48, 82, 255), hudNight));
                g->FillRect(Sexy::Rect(cx - 8, cy - 8, 16, 16));
                g->SetColor(lerpCol(Sexy::Color(124, 78, 38, 255), Sexy::Color(254, 242, 206, 255), hudNight));
                g->FillRect(Sexy::Rect(cx - 1, cy - 6, 2, 7));
                g->FillRect(Sexy::Rect(cx - 1, cy - 1, 6, 2));
                tx = x + 46;
            }
            if (fntBtn) {
                g->SetFont(fntBtn);
                g->SetColor(lerpCol(Sexy::Color(66, 38, 16, 255), Sexy::Color(254, 246, 224, 255), hudNight));
                g->DrawFittedString(txt, tx, x + w - tx - 12, y + h / 2 + 7, 0, 2, 0.72f);
            }
            if (barFrac >= 0.0f) {
                // Keep the bar inside the capsule's rounded caps: the old 16px inset still let
                // the green fill cover the pill outline at the bottom curve.
                const int inset = h / 2 + 6;
                int bw = std::max(8, w - inset * 2);
                int fw = std::max(2, (int)(bw * barFrac));
                // 4px higher: at -13 the 5px bar pressed the capsule's bottom outline (QA on 10
                // frames). The pill art's visual body is inset from its rect.
                const int barY = y + h - 17;
                g->SetColor(lerpCol(Sexy::Color(150, 116, 78, 88), Sexy::Color(30, 44, 74, 175), hudNight));
                g->FillRect(Sexy::Rect(x + inset, barY, bw, 5));
                g->SetColor(barCol);
                g->FillRect(Sexy::Rect(x + inset, barY, fw, 5));
                if (fw > 4) {
                    g->SetColor(Sexy::Color(255, 255, 244, 58));
                    g->FillRect(Sexy::Rect(x + inset + 1, barY, fw - 2, 1));
                }
            }
        };

        int rem = std::max(0, gl.mConfig.levelTimeSec - (int)gl.mElapsedTime);
        char tBuf[24];
        std::snprintf(tBuf, sizeof(tBuf), "%02d:%02d", rem / 60, rem % 60);
        float remFrac = std::clamp((float)rem / std::max(1.0f, (float)gl.mConfig.levelTimeSec), 0.0f, 1.0f);
        Sexy::Color tCol = (remFrac > 0.45f) ? Sexy::Color(104, 186, 108, 230)
                         : (remFrac > 0.20f ? Sexy::Color(232, 174, 72, 230) : Sexy::Color(216, 92, 76, 230));

        int px = 0;
        drawPill(px, 10, 142, 50, nullptr, AsciiU16(tBuf), remFrac, tCol);
        px += 150;
        drawPill(px, 10, 184, 50, GetImg(mRes, "IMAGE_MEOW_ICON_COIN"), u"$" + gl.FormatMoney(gl.mMoney));
        px += 192;
        drawPill(px, 10, 128, 50, GetImg(mRes, "IMAGE_MEOW_ICON_WOOD"), AsciiU16(std::to_string(gl.mWood)));
        px += 136;
        drawPill(px, 10, 134, 50, GetImg(mRes, "IMAGE_MEOW_ICON_HARDHAT"),
                 AsciiU16(std::to_string(gl.mFreeWorkers) + "/" + std::to_string(gl.mTotalWorkers)));
        px += 144;

        if (MeowburgTheme::Inst().mIsCustomAILevel && fntTxt && !MeowburgTheme::Inst().mCustomLevelTitle.empty()) {
            int tw = fntTxt->StringWidth(MeowburgTheme::Inst().mCustomLevelTitle) + 32;
            drawPillBg(Sexy::Rect(px, 12, tw, 46));
            g->SetFont(fntTxt);
            g->SetColor(lerpCol(Sexy::Color(148, 68, 16, 255), Sexy::Color(252, 214, 128, 255), hudNight));
            g->DrawString(MeowburgTheme::Inst().mCustomLevelTitle, px + 16, 41);
        }

        const int cw = Sexy::Graphics::sCanvasW;
        // Wide screens park the weather pill left of the top-right utility cluster [cw-320..cw].
        // 4:3 only leaves 64px between the resource pills and that cluster - less than this 158px
        // capsule - so the pill drops to a second row under the cluster instead of the old
        // cw>=1180 gate dropping the weather read. It starts at the cluster's left edge (not
        // right-aligned) because the tutorial's "跳过教学" button sits at [cw-156, 96..152].
        const int wpw = 158, wph = 50;
        auto drawWeatherPill = [&](int wpx, int wpy) {
            drawPillBg(Sexy::Rect(wpx, wpy, wpw, wph));
            const auto& mt = MeowburgTheme::Inst();
            int icx = wpx + 22, icy = wpy + wph / 2;
            if (Sexy::Image* wBadge = GetImg(mRes, "IMAGE_MEOW_CARD_SLOT")) {
                g->SetColorizeImages(true);
                // Warm paper badge that blends into the cream pill instead of a white
                // "slider knob" plate that read as leftover chrome from the old HUD.
                g->SetColor(lerpCol(Sexy::Color(247, 234, 210, 190), Sexy::Color(68, 92, 146, 200), hudNight));
                g->DrawImageStretched(wBadge, Sexy::Rect(icx - 13, icy - 13, 26, 26),
                                      Sexy::Rect(0, 0, wBadge->mWidth, wBadge->mHeight));
                g->SetColorizeImages(false);
            }
            switch (mt.mWeather) {
                case CatWeatherType::SUNNY:
                    if (Sexy::Image* glw = GetImg(mRes, "IMAGE_MEOW_WEATHER_GLOW")) {
                        g->DrawImageStretched(glw, Sexy::Rect(icx - 13, icy - 13, 26, 26), Sexy::Rect(0, 0, glw->mWidth, glw->mHeight));
                    }
                    break;
                case CatWeatherType::PETAL_BREEZE:
                    if (Sexy::Image* pt = GetImg(mRes, "IMAGE_MEOW_WEATHER_PETAL")) {
                        g->DrawImageStretched(pt, Sexy::Rect(icx - 11, icy - 11, 22, 22), Sexy::Rect(0, 0, pt->mWidth, pt->mHeight));
                    }
                    break;
                case CatWeatherType::DRIZZLE:
                    if (Sexy::Image* cld = GetImg(mRes, "IMAGE_MEOW_LEAKY_CLOUD")) {
                        g->DrawImageStretched(cld, Sexy::Rect(icx - 12, icy - 11, 24, 22), Sexy::Rect(0, 0, cld->mWidth, cld->mHeight));
                    }
                    break;
                case CatWeatherType::MAPLE_WIND:
                    if (Sexy::Image* lf = GetImg(mRes, "IMAGE_MEOW_WEATHER_LEAF")) {
                        g->DrawImageStretched(lf, Sexy::Rect(icx - 11, icy - 11, 22, 22), Sexy::Rect(0, 0, lf->mWidth, lf->mHeight));
                    }
                    break;
                case CatWeatherType::SNOWFALL:
                    if (Sexy::Image* cld = GetImg(mRes, "IMAGE_MEOW_WEATHER_CLOUD")) {
                        g->DrawImageStretched(cld, Sexy::Rect(icx - 12, icy - 8, 24, 14), Sexy::Rect(0, 0, cld->mWidth, cld->mHeight));
                    }
                    break;
                case CatWeatherType::STARLIGHT:
                    if (Sexy::Image* st = GetImg(mRes, "IMAGE_MEOW_WEATHER_GLOW")) {
                        g->DrawImageStretched(st, Sexy::Rect(icx - 12, icy - 12, 24, 24), Sexy::Rect(0, 0, st->mWidth, st->mHeight));
                    }
                    break;
            }
            if (fntTxt) {
                g->SetFont(fntTxt);
                g->SetColor(lerpCol(Sexy::Color(72, 42, 18, 255), Sexy::Color(254, 246, 224, 255), hudNight));
                g->DrawFittedString(mt.GetWeatherLabel(), wpx + 38, wpw - 48, wpy + wph / 2 + 6, 0, 2, 0.72f);
            }
        };
        if (cw >= 1180) drawWeatherPill(cw - 510 - 16, 10);
        else drawWeatherPill(cw - 348, 70);
        return;
    }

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
                int ty = r.mY + (r.mHeight - fnt->GetHeight()) / 2 + fnt->GetAscent() + 1;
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
    const Sexy::Rect* cols = db.GetRectArray(0x21);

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

void Renderer::DrawBoardGoals(Sexy::Graphics* g, int startX, int headerY) {
    auto& gl = GameLogic::Inst();
    const auto& db = MetaDB::Inst();

    Sexy::ImageFont* fntBtn = GetFnt(mRes, "FONT_BUTTON");
    Sexy::ImageFont* fntTxt = GetFnt(mRes, "FONT_TEXT");
    Sexy::Image* cbImg = GetImg(mRes, "IMAGE_GOAL_CHECKBOX");

    if (fntBtn) {
        g->SetFont(fntBtn);
        DrawShadowString(g, db.GetStr(0x44), startX, headerY, Sexy::Color::White);
    }

    int rowY = headerY + 30;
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

void Renderer::DrawBoardHUD(Sexy::Graphics* g, float gearAngle, float bounceTime, bool hudHidden) {
    auto& gl = GameLogic::Inst();
    const auto& db = MetaDB::Inst();
    const int cw = Sexy::Graphics::sCanvasW;
    // Meowburg's floating HUD needs the extra horizontal room, so it always uses the wide
    // composition; 4:3 used to fall back to the legacy docked HUD with 36px chips.
    const bool wide = (cw >= 1180) || MeowburgTheme::Inst().mEnabled;

    if (wide) {
        const int lW = 148;
        const int rX = cw - 148;
        const int hudY = 608;
        const bool meow = MeowburgTheme::Inst().mEnabled;

        if (meow) {
            // While a modal owns the screen the floating HUD is hidden, but the classic
            // wing/HUD path must never take over: fall-through drew the old wooden HUD under
            // the settlement cards.
            if (hudHidden) return;
            const auto& mtDock = MeowburgTheme::Inst();
            const float hudNight = std::clamp(std::max(mtDock.GetWeatherFactor(CatWeatherType::STARLIGHT),
                (LevelConfig::GetEpisodeForLevel(gl.mConfig.levelIdx) == 6) ? 0.55f : 0.0f), 0.0f, 1.0f);
            auto lerpCol = [&](Sexy::Color a, Sexy::Color b, float t) -> Sexy::Color {
                return Sexy::Color(
                    std::clamp((int)std::round(a.mRed + (b.mRed - a.mRed) * t), 0, 255),
                    std::clamp((int)std::round(a.mGreen + (b.mGreen - a.mGreen) * t), 0, 255),
                    std::clamp((int)std::round(a.mBlue + (b.mBlue - a.mBlue) * t), 0, 255),
                    std::clamp((int)std::round(a.mAlpha + (b.mAlpha - a.mAlpha) * t), 0, 255));
            };

            // Full-bleed ACNH floating HUD: no side wings, no bottom wallpaper strip, no almanac wall.
            if (mtDock.mBottomDockLeft >= 0 && mtDock.mBottomDockWidth > 0) {
                int trayL = std::max(348, mtDock.mBottomDockLeft - 14);
                int trayR = std::min(cw - 148, mtDock.mBottomDockLeft + mtDock.mBottomDockWidth + 14);
                if (trayR > trayL + 40) {
                    Sexy::Rect trayRect(trayL, 616, trayR - trayL, 140);
                    if (Sexy::Image* pCream = GetImg(mRes, "IMAGE_MEOW_PANEL_CREAM")) {
                        g->SetColorizeImages(true);
                        g->SetColor(lerpCol(Sexy::Color(255, 252, 244, 224), Sexy::Color(34, 48, 82, 238), hudNight));
                        // Two passes: one pass of the ~88% alpha paper let the curse vignette tint
                        // the HUD panel while the rest of the HUD stayed neutral.
                        DrawNineSlice(g, pCream, trayRect, 22);
                        DrawNineSlice(g, pCream, trayRect, 22);
                        g->SetColorizeImages(false);
                    }
                }
            }

            // Compact floating frosted Goals / Item Info bubble at bottom-left
            Sexy::Rect cardR(16, 610, 326, 142);
            if (Sexy::Image* pCream = GetImg(mRes, "IMAGE_MEOW_PANEL_CREAM")) {
                g->SetColorizeImages(true);
                g->SetColor(lerpCol(Sexy::Color(255, 252, 244, 232), Sexy::Color(34, 48, 82, 238), hudNight));
                DrawNineSlice(g, pCream, cardR, 24);
                DrawNineSlice(g, pCream, cardR, 24);
                g->SetColorizeImages(false);
            }
            Sexy::ImageFont* fntBtn = GetFnt(mRes, "FONT_MEOW_BTN");
            Sexy::ImageFont* fntTxt = GetFnt(mRes, "FONT_MEOW_TXT");

            if (gl.mActiveTab == BottomTab::GOALS) {
                if (fntBtn) {
                    g->SetFont(fntBtn);
                    g->SetColor(lerpCol(Sexy::Color(66, 38, 16, 255), Sexy::Color(255, 248, 228, 255), hudNight));
                    g->DrawString(u"本关筑梦目标", cardR.mX + 16, cardR.mY + 34);
                }
                // Cozy Rent Progress Pill on top-right of Goals card (smooth capsule, zero corner pinching)
                int rx = cardR.mX + 174, ry = cardR.mY + 12, rw = 140, rh = 28;
                if (Sexy::Image* pill = GetImg(mRes, "IMAGE_MEOW_PILL_HUD")) {
                    g->SetColorizeImages(true);
                    g->SetColor(lerpCol(Sexy::Color(246, 234, 208, 240), Sexy::Color(48, 66, 108, 235), hudNight));
                    g->DrawImageStretched(pill, Sexy::Rect(rx, ry, rw, rh), Sexy::Rect(0, 0, pill->mWidth, pill->mHeight));
                    g->SetColorizeImages(false);
                }
                // Same cap-aware inset as the other HUD variant: the old 12px inset let a green
                // sliver peek out under the capsule's rounded bottom.
                // A gauge, not a sliver: a warm track across the capsule's flat part plus a 4px fill.
                const int rentInsetA = rh / 2 + 6;
                const int rentWA = std::max(8, rw - rentInsetA * 2);
                const int rentBarY = ry + rh - 10;
                g->SetColor(Sexy::Color(150, 118, 88, 110));
                g->FillRect(Sexy::Rect(rx + rentInsetA, rentBarY, rentWA, 4));
                const int barW = std::max(0, (int)(rentWA * std::clamp(gl.mRentProgress, 0.0f, 1.0f)));
                if (barW >= 8) {   // a 2px fill read as a leftover green streak next to the "收" glyph
                    g->SetColor(Sexy::Color(112, 196, 84, 235));
                    g->FillRect(Sexy::Rect(rx + rentInsetA, rentBarY, barW, 4));
                }
                if (fntTxt) {
                    g->SetFont(fntTxt);
                    g->SetColor(lerpCol(Sexy::Color(138, 68, 16, 255), Sexy::Color(246, 210, 128, 255), hudNight));
                    std::u16string rStr = u"收租 +$" + gl.FormatMoney(gl.mRentIncomePerCycle);
                    g->DrawFittedString(rStr, rx + 8, rw - 16, ry + 19, 0, 2, 0.70f);
                }

                int visGoals = 0;
                for (const auto& gg : gl.mGoals) {
                    if (!gg.hidden) ++visGoals;
                }
                int topOff = (visGoals >= 4) ? 54 : 60;
                int availH = cardR.mHeight - topOff - 10;
                int stepY = (visGoals > 1) ? std::min(30, std::max(18, availH / visGoals)) : 30;
                int cbSz = (stepY <= 22) ? 18 : 22;
                int gy = cardR.mY + topOff;
                for (const auto& goal : gl.mGoals) {
                    if (goal.hidden) continue;
                    // Soft candy pill check badge
                    int cbx = cardR.mX + 18, cby = gy - (cbSz == 18 ? 14 : 17);
                    if (Sexy::Image* slot = GetImg(mRes, "IMAGE_MEOW_CARD_SLOT")) {
                        g->SetColorizeImages(true);
                        g->SetColor(goal.completed
                            ? Sexy::Color(116, 206, 94, 255)
                            : lerpCol(Sexy::Color(238, 224, 198, 255), Sexy::Color(62, 82, 124, 240), hudNight));
                        g->DrawImageStretched(slot, Sexy::Rect(cbx, cby, cbSz, cbSz), Sexy::Rect(0, 0, slot->mWidth, slot->mHeight));
                        g->SetColorizeImages(false);
                    }
                    if (goal.completed) {
                        g->SetColor(Sexy::Color::White);
                        int ox = cbx + (cbSz - 12) / 2;
                        int oy = cby + (cbSz - 10) / 2;
                        for (int k = 0; k < 4; ++k) g->FillRect(Sexy::Rect(ox + k, oy + 4 + k, 2, 3));
                        for (int k = 0; k < 8; ++k) g->FillRect(Sexy::Rect(ox + 4 + k, oy + 7 - k, 2, 3));
                    }
                    if (fntTxt) {
                        g->SetFont(fntTxt);
                        std::u16string line = gl.FormatGoalText(goal);
                        g->SetColor(goal.completed
                            ? lerpCol(Sexy::Color(44, 128, 46, 255), Sexy::Color(138, 232, 134, 255), hudNight)
                            : lerpCol(Sexy::Color(72, 42, 18, 255), Sexy::Color(236, 242, 255, 255), hudNight));
                        g->DrawFittedString(line, cbx + cbSz + 8, cardR.mWidth - (cbSz + 42), gy, -1, 2, 0.68f);
                    }
                    gy += stepY;
                }
            } else {
                const auto& info = gl.mLeftInfo;
                int iy = cardR.mY + 32;
                if (fntBtn && !info.title.empty()) {
                    g->SetFont(fntBtn);
                    g->SetColor(lerpCol(Sexy::Color(66, 38, 16, 255), Sexy::Color(255, 248, 228, 255), hudNight));
                    g->DrawFittedString(info.title, cardR.mX + 18, cardR.mWidth - 36, iy, -1, 2, 0.72f);
                    iy += 28;
                }
                if (fntTxt) {
                    g->SetFont(fntTxt);
                    for (const auto& line : info.descLines) {
                        g->SetColor(lerpCol(Sexy::Color(102, 66, 36, 255), Sexy::Color(236, 242, 255, 255), hudNight));
                        g->DrawFittedString(line, cardR.mX + 18, cardR.mWidth - 36, iy, -1, 2, 0.72f);
                        iy += 24;
                    }
                    for (const auto& row : info.costRows) {
                        if (Sexy::Image* ic = GetImg(mRes, row.iconId)) {
                            g->DrawImageStretched(ic, Sexy::Rect(cardR.mX + 18, iy - 19, 24, 24),
                                                  Sexy::Rect(0, 0, ic->mWidth, ic->mHeight));
                        }
                        g->SetColor(row.met
                            ? lerpCol(Sexy::Color(44, 128, 46, 255), Sexy::Color(138, 232, 134, 255), hudNight)
                            : lerpCol(Sexy::Color(198, 56, 36, 255), Sexy::Color(255, 132, 118, 255), hudNight));
                        g->DrawFittedString(row.text + (row.met ? u"" : u" (不足)"),
                                            cardR.mX + 48, cardR.mWidth - 66, iy, -1, 2, 0.70f);
                        iy += 26;
                    }
                }
            }

            // Right-wing portrait card removed in modern layout so the right half of the village breathes open.

            // Cozy Status Hint Pill floating cleanly above the dock
            std::u16string hint = gl.mStatusHint;
            if (hint.empty() && gl.mSelectedPlot >= 0 && gl.mSelectedPlot < (int)gl.mPlots.size()) {
                const auto& p = gl.mPlots[gl.mSelectedPlot];
                int nameIdx = (p.jobType == PlotJobType::BUILD) ? p.targetBuildingType : p.buildingType;
                if (nameIdx >= 0 && nameIdx < (int)gl.mEcon.buildingNames.size()) {
                    hint = gl.mEcon.buildingNames[nameIdx];
                    if (!p.isOwned) hint += u" · 待售中";
                    else if (p.isBroken) hint += u" · 屋顶漏雨待修";
                    else if (p.buildingType > 0) {
                        int r = gl.mEcon.GetRent(p.buildingType, p.upgradeLevel);
                        hint += u" · 每轮租金 $" + gl.FormatMoney(r);
                    }
                }
            }
            if (!hint.empty() && fntTxt) {
                int targetCx = (MeowburgTheme::Inst().mBottomDockCenterX > 0)
                    ? MeowburgTheme::Inst().mBottomDockCenterX
                    : (cw / 2);
                int pw = std::clamp(fntTxt->StringWidth(hint) + 42, 132, 460);
                int px = std::clamp(targetCx - pw / 2, lW + 16, rX - 16 - pw);
                int py = 564;
                if (Sexy::Image* pill = GetImg(mRes, "IMAGE_MEOW_PILL_HUD")) {
                    if (hudNight > 0.02f) {
                        g->SetColorizeImages(true);
                        g->SetColor(lerpCol(Sexy::Color(255, 255, 255, 255), Sexy::Color(58, 76, 118, 245), hudNight));
                    }
                    DrawHorizontalPill(g, pill, Sexy::Rect(px, py, pw, 38));
                    DrawHorizontalPill(g, pill, Sexy::Rect(px, py, pw, 38));
                    g->SetColorizeImages(false);
                }
                g->SetFont(fntTxt);
                g->SetColor(lerpCol(Sexy::Color(66, 38, 16, 255), Sexy::Color(254, 246, 224, 255), hudNight));
                g->DrawFittedString(hint, px + 16, pw - 32, py + 25, 0, 2, 0.72f);
            }

            // Meowburg Top HUD Pills aligned crisply at (16, 0). Hidden together with the right
            // hand cluster when a modal owns the screen: leaving the pills up while the buttons
            // vanish made the modal state look lopsided.
            if (!hudHidden) {
                g->PushState();
                g->Translate(16, 0);
                DrawBoardTopUI(g);
                g->PopState();
            }

            if (gl.mTutorial.active) {
                DrawBoardTutorial(g, bounceTime);
            }
            return;
        } else {
            // Textured dark-oak side wings
            g->SetColor(Sexy::Color(54, 34, 18, 255));
            g->FillRect(Sexy::Rect(0, 0, lW, 768));
            g->FillRect(Sexy::Rect(rX, 0, 148, 768));
            if (Sexy::Image* tabTex = GetImg(mRes, "IMAGE_TABMONEYGOALS")) {
                g->SetColorizeImages(true);
                g->SetColor(Sexy::Color(150, 122, 96, 120));
                g->DrawImageStretched(tabTex, Sexy::Rect(0, 0, lW, 768), Sexy::Rect(0, 0, tabTex->mWidth, tabTex->mHeight));
                g->DrawImageStretched(tabTex, Sexy::Rect(rX, 0, 148, 768), Sexy::Rect(0, 0, tabTex->mWidth, tabTex->mHeight));
                g->SetColorizeImages(false);
            }
            if (Sexy::Image* wl = GetImg(mRes, "IMAGE_WIDESCREEN_LINE")) {
                g->DrawImageStretched(wl, Sexy::Rect(lW - wl->mWidth, 0, wl->mWidth, 768), Sexy::Rect(0, 0, wl->mWidth, wl->mHeight));
                g->DrawImageStretched(wl, Sexy::Rect(rX, 0, wl->mWidth, 768), Sexy::Rect(0, 0, wl->mWidth, wl->mHeight));
            }

            // Wide bottom HUD panel
            g->SetColor(Sexy::Color(62, 42, 24, 255));
            g->FillRect(Sexy::Rect(lW, hudY, rX - lW, 768 - hudY));
            if (Sexy::Image* bp = GetImg(mRes, "IMAGE_BACK_PANEL")) {
                g->DrawImageStretched(bp, Sexy::Rect(lW, hudY, rX - lW, 768 - hudY), Sexy::Rect(0, 0, bp->mWidth, bp->mHeight));
            }
            if (Sexy::Image* leftCard = GetImg(mRes, "IMAGE_TABMONEYGOALS")) {
                g->DrawImageStretched(leftCard, Sexy::Rect(lW, hudY, 362, 768 - hudY),
                                      Sexy::Rect(0, 0, leftCard->mWidth, leftCard->mHeight));
            }
            if (Sexy::Image* corn = GetImg(mRes, "IMAGE_PANEL_CORN")) {
                g->DrawImage(corn, 502, hudY + 6);
            }
            if (Sexy::Image* gear = GetImg(mRes, "IMAGE_PANEL_GEAR")) {
                g->DrawImageRotatedF(gear, 506.0f, (float)(hudY + 12), (double)gearAngle);
            }
        }

        if (gl.mActiveTab == BottomTab::GOALS) {
            g->PushState();
            g->Translate(132, -4);
            DrawBoardRentClock(g);
            g->PopState();

            g->PushState();
            g->SetScale(1.18f, 1.18f, 288.0f, 642.0f);
            DrawBoardGoals(g, 288, 642);
            g->PopState();
        } else {
            DrawBoardLeftInfo(g, mRes, gl.mLeftInfo, 168, 326, 650, 1.24f);
        }

        // Right Wing magnifying glass / avatar preview centered at (cw - 74, 248)
        int avCx = cw - 74;
        int avCy = 248;
        if (gl.mSelectedPlot >= 0 && gl.mSelectedPlot < (int)gl.mPlots.size() &&
            gl.mActiveTab >= BottomTab::PLOT_ROOT) {
            DrawSelectedPlotAvatar(g, mRes, gl.mPlots[gl.mSelectedPlot], gearAngle, gl.mLeftInfo.previewBldgType, avCx, avCy);
        } else {
            const char* avId = "IMAGE_AVATAR_MONEY";
            if (gl.mActiveTab == BottomTab::SPELLS) avId = "IMAGE_AVATAR_SPELLS";
            else if (gl.mActiveTab == BottomTab::MATERIALS) avId = "IMAGE_AVATAR_MATERIALS";
            else if (gl.mActiveTab == BottomTab::BLUEPRINTS) avId = "IMAGE_AVATAR_BLUEPRINTS";
            if (Sexy::Image* avEmpty = GetImg(mRes, "IMAGE_AVATAR_EMPTY")) {
                g->DrawImage(avEmpty, avCx - avEmpty->mWidth / 2, avCy - avEmpty->mHeight / 2);
            }
            if (Sexy::Image* av = GetImg(mRes, avId)) {
                g->DrawImage(av, avCx - av->mWidth / 2, avCy - av->mHeight / 2);
            }
        }
        g->SetColor(Sexy::Color(235, 195, 95, 220));
        g->DrawRect(Sexy::Rect(avCx - 74, avCy - 74, 148, 148));

        // Status Hint Banner centered above action buttons [516, cw - 166]
        std::u16string hint = gl.mStatusHint;
        if (hint.empty() && gl.mSelectedPlot >= 0 && gl.mSelectedPlot < (int)gl.mPlots.size()) {
            const auto& p = gl.mPlots[gl.mSelectedPlot];
            int nameIdx = (p.jobType == PlotJobType::BUILD) ? p.targetBuildingType : p.buildingType;
            if (nameIdx >= 0 && nameIdx < (int)gl.mEcon.buildingNames.size()) {
                hint = gl.mEcon.buildingNames[nameIdx];
                if (!p.isOwned) hint += db.GetStr(0x3c);
                else if (p.isBroken) hint += db.GetStr(0x39);
                else if (p.buildingType > 0) {
                    int r = gl.mEcon.GetRent(p.buildingType, p.upgradeLevel);
                    hint += u"  租金: $" + gl.FormatMoney(r);
                }
            }
        }
        if (!hint.empty()) {
            if (Sexy::ImageFont* fntBtn = GetFnt(mRes, "FONT_BUTTON")) {
                g->SetFont(fntBtn);
                int areaL = 516;
                int areaW = std::max(200, (cw - 166) - areaL);
                g->SetColor(Sexy::Color(28, 16, 8, 185));
                g->FillRect(Sexy::Rect(areaL + areaW / 2 - 220, 588, 440, 34));
                g->SetColor(Sexy::Color(225, 185, 90, 190));
                g->DrawRect(Sexy::Rect(areaL + areaW / 2 - 220, 588, 440, 34));
                g->PushState();
                g->SetScale(1.22f, 1.22f, (float)(areaL + areaW / 2), 611.0f);
                int fW = (int)(areaW / 1.22f);
                DrawFittedShadowString(g, hint, areaL + (areaW - fW) / 2, fW, 612, Sexy::Color(255, 250, 185, 255), 0, 4, 0.72f);
                g->PopState();
            }
        }

        // Top UI scaled 1.30x at (156, 0)
        g->PushState();
        g->Translate(156, 0);
        g->SetScale(1.30f, 1.30f, 0.0f, 0.0f);
        DrawBoardTopUI(g);
        g->PopState();

        // Active Spell Buff HUD (top-right inside world viewport)
        {
            struct BuffDraw { float timer; float maxDur; const char* iconId; const char* glowId; };
            BuffDraw buffs[3] = {
                {gl.mSpeedSpellTimer, 25.0f, "IMAGE_SPELL_SPEED", "IMAGE_SPELL_SPEED_GLOW"},
                {gl.mEuphoriaSpellTimer, 25.0f, "IMAGE_SPELL_EUPHORIA", "IMAGE_SPELL_EUPHORIA_GLOW"},
                {gl.mCharmSpellTimer, 35.0f, "IMAGE_SPELL_EUPHORIA", "IMAGE_SPELL_EUPHORIA_GLOW"}
            };
            int bx = cw - 148 - 76;
            for (int i = 0; i < 3; ++i) {
                if (buffs[i].timer <= 0.0f) continue;
                g->PushState();
                g->SetScale(1.22f, 1.22f, (float)bx + 24.0f, 34.0f);
                if (Sexy::Image* glow = GetImg(mRes, buffs[i].glowId)) {
                    int a = (int)(130.0f + 100.0f * (0.5f + 0.5f * std::sin(bounceTime * 6.0f)));
                    g->SetColorizeImages(true);
                    g->SetColor(Sexy::Color(255, 255, 255, a));
                    g->DrawImage(glow, bx - (glow->mWidth - 48) / 2, 10 - (glow->mHeight - 48) / 2);
                    g->SetColorizeImages(false);
                }
                if (Sexy::Image* ic = GetImg(mRes, buffs[i].iconId)) g->DrawImage(ic, bx, 10);
                float frac = std::clamp(buffs[i].timer / buffs[i].maxDur, 0.0f, 1.0f);
                if (Sexy::Image* bg = GetImg(mRes, "IMAGE_SPELL_READY_TIME_BG")) g->DrawImage(bg, bx - 4, 62);
                if (Sexy::Image* act = GetImg(mRes, "IMAGE_SPELL_READY_TIME_ACT")) {
                    int fw = (int)(act->mWidth * frac);
                    if (fw > 0) g->DrawImage(act, bx - 4, 62, Sexy::Rect(0, 0, fw, act->mHeight));
                }
                g->PopState();
                bx -= 82;
            }
        }

        if (gl.mTutorial.active) {
            DrawBoardTutorial(g, bounceTime);
        }
        return;
    }

    if (MeowburgTheme::Inst().mEnabled) {
        auto& mtDock = MeowburgTheme::Inst();
        const float hudNight = std::clamp(std::max(mtDock.GetWeatherFactor(CatWeatherType::STARLIGHT),
            (LevelConfig::GetEpisodeForLevel(gl.mConfig.levelIdx) == 6) ? 0.55f : 0.0f), 0.0f, 1.0f);
        auto lerpCol = [&](Sexy::Color a, Sexy::Color b, float t) -> Sexy::Color {
            return Sexy::Color(
                std::clamp((int)std::round(a.mRed + (b.mRed - a.mRed) * t), 0, 255),
                std::clamp((int)std::round(a.mGreen + (b.mGreen - a.mGreen) * t), 0, 255),
                std::clamp((int)std::round(a.mBlue + (b.mBlue - a.mBlue) * t), 0, 255),
                std::clamp((int)std::round(a.mAlpha + (b.mAlpha - a.mAlpha) * t), 0, 255));
        };
        if (mtDock.mBottomDockLeft >= 0 && mtDock.mBottomDockWidth > 0) {
            int trayL = std::max(348, mtDock.mBottomDockLeft - 14);
            int trayR = std::min(cw - 16, mtDock.mBottomDockLeft + mtDock.mBottomDockWidth + 14);
            if (trayR > trayL + 40) {
                Sexy::Rect trayRect(trayL, 616, trayR - trayL, 140);
                if (Sexy::Image* pCream = GetImg(mRes, "IMAGE_MEOW_PANEL_CREAM")) {
                    g->SetColorizeImages(true);
                    g->SetColor(lerpCol(Sexy::Color(255, 252, 244, 224), Sexy::Color(34, 48, 82, 238), hudNight));
                    DrawNineSlice(g, pCream, trayRect, 22);
                    g->SetColorizeImages(false);
                }
            }
        }
        Sexy::Rect cardR(16, 616, 326, 140);
        if (Sexy::Image* pCream = GetImg(mRes, "IMAGE_MEOW_PANEL_CREAM")) {
            g->SetColorizeImages(true);
            g->SetColor(lerpCol(Sexy::Color(255, 252, 244, 232), Sexy::Color(34, 48, 82, 238), hudNight));
            DrawNineSlice(g, pCream, cardR, 24);
            g->SetColorizeImages(false);
        }
        Sexy::ImageFont* fntBtn = GetFnt(mRes, "FONT_MEOW_BTN");
        Sexy::ImageFont* fntTxt = GetFnt(mRes, "FONT_MEOW_TXT");
        if (gl.mActiveTab == BottomTab::GOALS) {
            if (fntBtn) {
                g->SetFont(fntBtn);
                g->SetColor(lerpCol(Sexy::Color(66, 38, 16, 255), Sexy::Color(255, 248, 228, 255), hudNight));
                g->DrawString(u"本关筑梦目标", cardR.mX + 16, cardR.mY + 34);
            }
            int rx = cardR.mX + 174, ry = cardR.mY + 12, rw = 140, rh = 28;
            if (Sexy::Image* pill = GetImg(mRes, "IMAGE_MEOW_PILL_HUD")) {
                g->SetColorizeImages(true);
                g->SetColor(lerpCol(Sexy::Color(246, 234, 208, 240), Sexy::Color(48, 66, 108, 235), hudNight));
                g->DrawImageStretched(pill, Sexy::Rect(rx, ry, rw, rh), Sexy::Rect(0, 0, pill->mWidth, pill->mHeight));
                g->SetColorizeImages(false);
            }
            const int rentBarInset = rh / 2 + 6;
            const int rentBarW = std::max(8, rw - rentBarInset * 2);
            int barW = std::max(0, (int)(rentBarW * std::clamp(gl.mRentProgress, 0.0f, 1.0f)));
            if (barW > 0) {
                g->SetColor(Sexy::Color(112, 202, 86, 225));
                g->FillRect(Sexy::Rect(rx + rentBarInset, ry + rh - 11, barW, 3));
            }
            if (fntTxt) {
                g->SetFont(fntTxt);
                g->SetColor(lerpCol(Sexy::Color(138, 68, 16, 255), Sexy::Color(246, 210, 128, 255), hudNight));
                g->DrawFittedString(u"收租 +$" + gl.FormatMoney(gl.mRentIncomePerCycle), rx + 8, rw - 16, ry + 19, 0, 2, 0.70f);
            }
            int visGoals = 0;
            for (const auto& gg : gl.mGoals) if (!gg.hidden) ++visGoals;
            int topOff = (visGoals >= 4) ? 54 : 60;
            int availH = cardR.mHeight - topOff - 10;
            int stepY = (visGoals > 1) ? std::min(30, std::max(18, availH / visGoals)) : 30;
            int cbSz = (stepY <= 22) ? 18 : 22;
            int gy = cardR.mY + topOff;
            for (const auto& goal : gl.mGoals) {
                if (goal.hidden) continue;
                int cbx = cardR.mX + 18, cby = gy - (cbSz == 18 ? 14 : 17);
                if (Sexy::Image* slot = GetImg(mRes, "IMAGE_MEOW_CARD_SLOT")) {
                    g->SetColorizeImages(true);
                    g->SetColor(goal.completed ? Sexy::Color(116, 206, 94, 255)
                        : lerpCol(Sexy::Color(238, 224, 198, 255), Sexy::Color(62, 82, 124, 240), hudNight));
                    g->DrawImageStretched(slot, Sexy::Rect(cbx, cby, cbSz, cbSz), Sexy::Rect(0, 0, slot->mWidth, slot->mHeight));
                    g->SetColorizeImages(false);
                }
                if (goal.completed) {
                    g->SetColor(Sexy::Color::White);
                    int ox = cbx + (cbSz - 12) / 2, oy = cby + (cbSz - 10) / 2;
                    for (int k = 0; k < 4; ++k) g->FillRect(Sexy::Rect(ox + k, oy + 4 + k, 2, 3));
                    for (int k = 0; k < 8; ++k) g->FillRect(Sexy::Rect(ox + 4 + k, oy + 7 - k, 2, 3));
                }
                if (fntTxt) {
                    g->SetFont(fntTxt);
                    g->SetColor(goal.completed
                        ? lerpCol(Sexy::Color(44, 128, 46, 255), Sexy::Color(138, 232, 134, 255), hudNight)
                        : lerpCol(Sexy::Color(72, 42, 18, 255), Sexy::Color(236, 242, 255, 255), hudNight));
                    g->DrawFittedString(gl.FormatGoalText(goal), cbx + cbSz + 8, cardR.mWidth - (cbSz + 42), gy, -1, 2, 0.68f);
                }
                gy += stepY;
            }
        } else {
            const auto& info = gl.mLeftInfo;
            int iy = cardR.mY + 32;
            if (fntBtn && !info.title.empty()) {
                g->SetFont(fntBtn);
                g->SetColor(lerpCol(Sexy::Color(66, 38, 16, 255), Sexy::Color(255, 248, 228, 255), hudNight));
                g->DrawFittedString(info.title, cardR.mX + 18, cardR.mWidth - 36, iy, -1, 2, 0.72f);
                iy += 28;
            }
            if (fntTxt) {
                g->SetFont(fntTxt);
                for (const auto& line : info.descLines) {
                    g->SetColor(lerpCol(Sexy::Color(102, 66, 36, 255), Sexy::Color(236, 242, 255, 255), hudNight));
                    g->DrawFittedString(line, cardR.mX + 18, cardR.mWidth - 36, iy, -1, 2, 0.72f);
                    iy += 24;
                }
            }
        }
        DrawBoardTopUI(g);
        if (gl.mTutorial.active) DrawBoardTutorial(g, bounceTime);
        return;
    }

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
    } else {
        DrawBoardLeftInfo(g, mRes, gl.mLeftInfo);
    }

    // Bottom-right Avatar portrait or centered selected plot preview (FUN_004552e0 / FUN_004553c0)
    if (gl.mSelectedPlot >= 0 && gl.mSelectedPlot < (int)gl.mPlots.size() &&
        gl.mActiveTab >= BottomTab::PLOT_ROOT) {
        DrawSelectedPlotAvatar(g, mRes, gl.mPlots[gl.mSelectedPlot], gearAngle, gl.mLeftInfo.previewBldgType);
    } else {
        const char* avId = "IMAGE_AVATAR_MONEY";
        if (gl.mActiveTab == BottomTab::SPELLS) avId = "IMAGE_AVATAR_SPELLS";
        else if (gl.mActiveTab == BottomTab::MATERIALS) avId = "IMAGE_AVATAR_MATERIALS";
        else if (gl.mActiveTab == BottomTab::BLUEPRINTS) avId = "IMAGE_AVATAR_BLUEPRINTS";
        if (Sexy::Image* av = GetImg(mRes, avId)) {
            g->DrawImage(av, 830, 556);
        }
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
            else if (p.buildingType > 0) {
                int r = gl.mEcon.GetRent(p.buildingType, p.upgradeLevel);
                hint += u"  租金: $" + gl.FormatMoney(r);
            }
        }
    }
    if (!hint.empty()) {
        if (Sexy::ImageFont* fntBtn = GetFnt(mRes, "FONT_BUTTON")) {
            g->SetFont(fntBtn);
            int tw = fntBtn->StringWidth(hint);
            int hx = 280 + (500 - tw) / 2;
            DrawShadowString(g, hint, hx, 622, Sexy::Color(255, 255, 190, 255));
        }
    }

    DrawBoardTopUI(g);

    // Active Spell Buff HUD (top-right)
    {
        struct BuffDraw { float timer; float maxDur; const char* iconId; const char* glowId; };
        BuffDraw buffs[3] = {
            {gl.mSpeedSpellTimer, 25.0f, "IMAGE_SPELL_SPEED", "IMAGE_SPELL_SPEED_GLOW"},
            {gl.mEuphoriaSpellTimer, 25.0f, "IMAGE_SPELL_EUPHORIA", "IMAGE_SPELL_EUPHORIA_GLOW"},
            {gl.mCharmSpellTimer, 35.0f, "IMAGE_SPELL_EUPHORIA", "IMAGE_SPELL_EUPHORIA_GLOW"}
        };
        int bx = 950;
        for (int i = 0; i < 3; ++i) {
            if (buffs[i].timer <= 0.0f) continue;
            if (Sexy::Image* glow = GetImg(mRes, buffs[i].glowId)) {
                int a = (int)(130.0f + 100.0f * (0.5f + 0.5f * std::sin(bounceTime * 6.0f)));
                g->SetColorizeImages(true);
                g->SetColor(Sexy::Color(255, 255, 255, a));
                g->DrawImage(glow, bx - (glow->mWidth - 48) / 2, 10 - (glow->mHeight - 48) / 2);
                g->SetColorizeImages(false);
            }
            if (Sexy::Image* ic = GetImg(mRes, buffs[i].iconId)) {
                g->DrawImage(ic, bx, 10);
            }
            float frac = std::clamp(buffs[i].timer / buffs[i].maxDur, 0.0f, 1.0f);
            if (Sexy::Image* bg = GetImg(mRes, "IMAGE_SPELL_READY_TIME_BG")) {
                g->DrawImage(bg, bx - 4, 62);
            }
            if (Sexy::Image* act = GetImg(mRes, "IMAGE_SPELL_READY_TIME_ACT")) {
                int fw = (int)(act->mWidth * frac);
                if (fw > 0) g->DrawImage(act, bx - 4, 62, Sexy::Rect(0, 0, fw, act->mHeight));
            }
            bx -= 68;
        }
    }

    if (gl.mTutorial.active) {
        DrawBoardTutorial(g, bounceTime);
    }
}

void Renderer::DrawBoardTutorial(Sexy::Graphics* g, float bounceTime) {
    auto& gl = GameLogic::Inst();
    const auto& db = MetaDB::Inst();
    const auto& tut = gl.mTutorial;
    const int cw = Sexy::Graphics::sCanvasW;
    const bool wide = (cw >= 1180) || MeowburgTheme::Inst().mEnabled;

    if (MeowburgTheme::Inst().mEnabled) {
        Sexy::ImageFont* fnt = GetFnt(mRes, "FONT_MEOW_BTN");
        Sexy::ImageFont* fntTxt = GetFnt(mRes, "FONT_MEOW_TXT");
        if (!fnt) fnt = fntTxt;

        const int boxW = wide ? 600 : 480;
        const int padX = 28;
        const int padY = 22;
        const int lineH = 28;
        int textW = boxW - padX * 2;
        int wrappedH = 56;
        if (fnt) {
            g->SetFont(fnt);
            wrappedH = std::max(52, g->WriteWordWrapped(Sexy::Rect(0, 0, textW, 240), tut.text, lineH, -1, false));
        }
        int extraClickH = tut.waitingClick ? 26 : 0;
        int boxH = std::max(112, wrappedH + extraClickH + padY * 2);
        int boxX = wide ? 326 : 188;
        int boxY = std::min(438, 548 - boxH);
        Sexy::Rect boxR(boxX, boxY, boxW, boxH);

        if (Sexy::Image* pCream = GetImg(mRes, "IMAGE_MEOW_PANEL_CREAM")) {
            // Two passes: the cream paper asset is ~88% alpha and a single pass let the
            // bright meadow ghost through the tutorial copy.
            DrawNineSlice(g, pCream, boxR, 26);
            DrawNineSlice(g, pCream, boxR, 26);
        }

        // Cheerful Mayor Orange Cat standing beside the speech card
        if (Sexy::Image* catHero = GetImg(mRes, "IMAGE_MEOW_CAT_HERO")) {
            int bob = (int)(std::sin(bounceTime * 4.2f) * 3.0f);
            int hx = boxR.mX - 148;
            int hy = boxR.mY + boxR.mHeight - 154 + bob;
            g->DrawImage(catHero, hx, hy);
        }

        if (fnt) {
            g->SetFont(fnt);
            g->SetColor(Sexy::Color(64, 36, 16, 255));
            g->WriteWordWrapped(Sexy::Rect(boxR.mX + padX, boxR.mY + padY, textW, 240), tut.text, lineH, -1);
            if (tut.waitingClick && fntTxt) {
                g->SetFont(fntTxt);
                std::u16string cont = u"点击任意处继续 >>";
                int tw = fntTxt->StringWidth(cont);
                int pulseA = (int)(230.0f + 25.0f * (0.5f + 0.5f * std::sin(bounceTime * 5.0f)));
                g->SetColor(Sexy::Color(88, 42, 14, pulseA));
                g->DrawString(cont, boxR.mX + boxR.mWidth - tw - 24, boxR.mY + boxR.mHeight - 22);
            }
        }

        if (Sexy::Image* arrow = GetImg(mRes, "IMAGE_EFFECT_ARROW")) {
            int tx = gl.mTutorialArrowTarget.x;
            int ty = gl.mTutorialArrowTarget.y;
            if (tx >= 0 && ty >= 0) {
                float bob = std::sin(bounceTime * 6.0f) * 8.0f;
                // The arrow art is a flat red/gold vector, which reads as a foreign asset next to
                // the paper-and-coffee UI. Emitting it four times with a dark multiply at +-1px
                // first gives it the same 1px coffee outline every other element has.
                auto emitArrow = [&](float ox, float oy) {
                    if (gl.mTutorialArrowDir == 1) {
                        // Journal cards live in the left column: rotate the downward arrow to
                        // point left and park it just right of the card (never over the top HUD).
                        Sexy::Transform tr;
                        tr.RotateRad(1.5707963f);
                        g->DrawImageTransformF(arrow, tr,
                                               (float)tx + (float)arrow->mWidth * 0.5f + 12.0f + ox,
                                               (float)ty + std::cos(bounceTime * 6.0f) * 6.0f + oy);
                    } else if (ty < 88) {
                        // Point upward toward Top HUD pills so arrow is never clipped off top!
                        Sexy::Transform tr;
                        tr.Scale(1.0f, -1.0f);
                        g->DrawImageTransformF(arrow, tr, (float)tx + ox,
                                               (float)ty + (float)arrow->mHeight * 0.5f + 4.0f - bob + oy);
                    } else {
                        int drawY = std::max(8, (int)(ty - arrow->mHeight + bob));
                        g->DrawImage(arrow, tx - arrow->mWidth / 2 + (int)ox, drawY + (int)oy);
                    }
                };
                // The 4x offset "outline" was invisible under the art's own black shadow, so it
                // read as a fake rim. A single warm amber-brown tint sits the arrow inside the
                // paper palette instead (the sprite already has its own dark drop shadow).
                g->SetColorizeImages(true);
                g->SetColor(Sexy::Color(224, 176, 132, 255));
                emitArrow(0.0f, 0.0f);
                g->SetColorizeImages(false);
            }
        }
        return;
    }

    if (wide) {
        if (Sexy::Image* adv = GetImg(mRes, "IMAGE_DIALOG_AVATAR_ARCHIVIST")) {
            g->PushState();
            g->SetScale(1.18f, 1.18f, 156.0f, 360.0f);
            g->DrawImage(adv, 156, 360);
            g->PopState();
        }
    } else {
        Sexy::Point advPt = db.GetPoint(9); // (-12, 409)
        if (Sexy::Image* adv = GetImg(mRes, "IMAGE_DIALOG_AVATAR_ARCHIVIST")) {
            g->DrawImage(adv, advPt.x, advPt.y);
        }
    }

    Sexy::ImageFont* fnt = GetFnt(mRes, "FONT_GEORGIA");
    if (!fnt) fnt = GetFnt(mRes, "FONT_TEXT");

    const float txtSc = wide ? 1.26f : 1.0f;
    const int boxW = wide ? 620 : 480;
    const int padX = wide ? 36 : 32;
    const int padY = wide ? 24 : 22;
    const int lineH = 24;
    int textW = std::max(120, (int)std::round((float)(boxW - padX * 2) / txtSc));
    int wrappedH = 48;
    if (fnt) {
        g->SetFont(fnt);
        wrappedH = std::max(48, g->WriteWordWrapped(Sexy::Rect(0, 0, textW, 240), tut.text, lineH, -1, false));
    }
    int extraClickH = tut.waitingClick ? 24 : 0;
    int boxH = std::max(104, (int)std::round((float)(wrappedH + extraClickH) * txtSc) + padY * 2);
    int boxX = wide ? 340 : 192;
    int boxY = std::min(434, 524 - boxH);
    Sexy::Rect boxR(boxX, boxY, boxW, boxH);

    // Pulsing glow around bubble when waiting for click (FUN_0045cd60)
    if (tut.waitingClick) {
        if (Sexy::Image* glow = GetImg(mRes, "IMAGE_DIALOG_TEXT_BOX_GLOW")) {
            int alpha = (int)(130.0f + 90.0f * (0.5f + 0.5f * std::sin(bounceTime * 5.0f)));
            g->SetColorizeImages(true);
            g->SetColor(Sexy::Color(255, 255, 255, alpha));
            DrawNineSlice(g, glow, Sexy::Rect(boxR.mX - 10, boxR.mY - 10, boxR.mWidth + 20, boxR.mHeight + 20), 34);
            g->SetColorizeImages(false);
        }
    }

    if (Sexy::Image* boxImg = GetImg(mRes, "IMAGE_DIALOG_TEXT_BOX")) {
        DrawNineSlice(g, boxImg, boxR, 28);
    } else {
        DrawDialogTextBox(g, boxR);
    }

    if (Sexy::Image* corner = GetImg(mRes, "IMAGE_DIALOG_CORNER")) {
        g->DrawImage(corner, boxR.mX - 28, boxR.mY + boxR.mHeight / 2 - corner->mHeight / 2);
    }

    if (fnt) {
        g->SetFont(fnt);
        Sexy::Rect cR = db.GetRect(0x2f);
        Sexy::Color txtCol = (cR.mHeight > 0)
            ? Sexy::Color(cR.mX, cR.mY, cR.mWidth, cR.mHeight)
            : Sexy::Color(60, 35, 15, 255);
        g->SetColor(txtCol);
        g->PushState();
        if (txtSc != 1.0f) g->SetScale(txtSc, txtSc, (float)(boxR.mX + padX), (float)(boxR.mY + padY));
        g->WriteWordWrapped(Sexy::Rect(boxR.mX + padX, boxR.mY + padY, textW, 260), tut.text, lineH, -1);
        g->PopState();

        if (tut.waitingClick) {
            std::u16string cont = db.GetStr(0x42);
            if (cont.empty()) cont = u"点击继续...";
            int cw = fnt->StringWidth(cont);
            int pulseA = (int)(175.0f + 75.0f * (0.5f + 0.5f * std::sin(bounceTime * 5.0f)));
            g->SetColor(Sexy::Color(150, 82, 18, pulseA));
            g->DrawString(cont, boxR.mX + boxR.mWidth - cw - 20, boxR.mY + boxR.mHeight - 14);
        }
    }

    // Bouncing pointer arrow computed dynamically from live button/plot rects
    if (Sexy::Image* arrow = GetImg(mRes, "IMAGE_EFFECT_ARROW")) {
        int tx = gl.mTutorialArrowTarget.x;
        int ty = gl.mTutorialArrowTarget.y;
        if (tx >= 0 && ty >= 0) {
            float bob = std::sin(bounceTime * 6.0f) * 8.0f;
            int drawY = std::max(8, (int)(ty - arrow->mHeight + bob));
            g->DrawImage(arrow, tx - arrow->mWidth / 2, drawY);
        }
    }
}

void Renderer::DrawBoardModal(Sexy::Graphics* g, const std::u16string& title, const std::u16string& body, int medalTier) {
    auto& gl = GameLogic::Inst();
    const int cw = Sexy::Graphics::sCanvasW;

    // Tier-0 loss copy wrapped as "…或开启" / "AI 喵管家…": the second line opened with the
    // orphan word AI. Break the clause at "或开启" so line 2 starts with 或 and "AI 喵管家" stays on one
    // line (measured 246px / 306px inside the 356px theme body column).
    std::u16string bodyTxt = body;
    if (medalTier == 0) {
        const std::u16string::size_type orPos = bodyTxt.find(u"或开启 AI 喵管家");
        if (orPos != std::u16string::npos) bodyTxt.insert(orPos, u"\n");
    }

    if (MeowburgTheme::Inst().mEnabled) {
        float modalScale = 1.0f;
        int bgAlpha = 148;
        if (medalTier > 0) {
            float t = gl.mOutcomeTimer;
            if (t < 0.85f) return;
            float ent = std::clamp((t - 0.85f) / 0.40f, 0.0f, 1.0f);
            bgAlpha = (int)(148.0f * ent);
            modalScale = ModalEntranceEase(ent);
        }
        g->SetColor(Sexy::Color(36, 20, 8, bgAlpha));
        g->FillRect(Sexy::Rect(0, 0, cw, 768));

        int bw = 440;
        int bh = 456;
        int bx = (cw - bw) / 2;
        int by = (768 - bh) / 2;

        g->PushState();
        if (modalScale != 1.0f) {
            g->SetScale(modalScale, modalScale, (float)cw * 0.5f, 384.0f);
        }

        if (Sexy::Image* pCream = GetImg(mRes, "IMAGE_MEOW_PANEL_CREAM")) {
            // Two passes: the paper asset is ~88% alpha and a single pass let the dimmed
            // village silhouette ghost through the modal.
            DrawNineSlice(g, pCream, Sexy::Rect(bx, by, bw, bh), 30);
            DrawNineSlice(g, pCream, Sexy::Rect(bx, by, bw, bh), 30);
        }
        if (Sexy::Image* catHero = GetImg(mRes, "IMAGE_MEOW_CAT_HERO")) {
            // Sit fully beside the card: at -108 the sprite overlapped the card's lower-left
            // corner and read as an un-dimmed cut-out on top of the paper.
            g->DrawImage(catHero, bx - 152, by + bh - 168);
        }

        Sexy::ImageFont* fntHdr = GetFnt(mRes, "FONT_MEOW_HDR");
        Sexy::ImageFont* fntBtn = GetFnt(mRes, "FONT_MEOW_BTN");
        Sexy::ImageFont* fntTxt = GetFnt(mRes, "FONT_MEOW_TXT");

        if (fntHdr) {
            g->SetFont(fntHdr);
            g->SetColor(Sexy::Color(66, 38, 16, 255));
            // Tier-0 modals (pause / loss) carry less content than the medal card, so their
            // title starts lower to keep the card visually centred.
            g->DrawFittedString(title, bx + 28, bw - 56, by + (medalTier > 0 ? 56 : 86), 0, 4, 0.72f);
        }

        if (medalTier > 0) {
            bool isGold = (medalTier == 1);
            float tStars = std::max(0.0f, gl.mOutcomeTimer - 1.20f);
            if (Sexy::Image* star = GetImg(mRes, "IMAGE_BUILDING_UPGRADE")) {
                int nStars = isGold ? 3 : 2;
                int step = 32;
                int sx = bx + (bw - (nStars - 1) * step - star->mWidth) / 2;
                for (int i = 0; i < nStars; ++i) {
                    float st = std::clamp((tStars - (float)i * 0.10f) / 0.22f, 0.0f, 1.0f);
                    if (st <= 0.01f) continue;
                    float sc = (st < 1.0f) ? (1.45f - 0.45f * st) : 1.0f;
                    int xPos = sx + i * step;
                    int yPos = by + 76;
                    g->PushState();
                    g->SetScale(sc, sc, (float)xPos + (float)star->mWidth * 0.5f, (float)yPos + (float)star->mHeight * 0.5f);
                    g->DrawImage(star, xPos, yPos);
                    g->PopState();
                }
            }
            if (fntBtn) {
                g->SetFont(fntBtn);
                g->SetColor(isGold ? Sexy::Color(186, 102, 14, 255) : Sexy::Color(92, 106, 128, 255));
                g->DrawFittedString(isGold ? u"★ 金爪章过关 ★" : u"☆ 银爪章过关 ☆", bx + 40, bw - 80, by + 124, 0, 4, 0.80f);
            }
            if (fntTxt) {
                // The bold button face merges dense glyphs (累/建/线 read as blobs at 0.75x);
                // the regular text face with more side padding stays crisp.
                g->SetFont(fntTxt);
                int el = (int)gl.mElapsedTime;
                int ex = gl.mConfig.expertTimeSec;
                char elBuf[16], exBuf[16];
                std::snprintf(elBuf, sizeof(elBuf), "%02d:%02d", el / 60, el % 60);
                std::snprintf(exBuf, sizeof(exBuf), "%02d:%02d", ex / 60, ex % 60);
                std::u16string rows[4] = {
                    u"本关用时: " + AsciiU16(elBuf) + u" (金爪线 " + AsciiU16(exBuf) + u")",
                    u"结余金爪币: $" + gl.FormatMoney(gl.mMoney),
                    u"累计收租: $" + gl.FormatMoney(gl.mTotalRentCollected),
                    u"建成猫屋: " + AsciiU16(std::to_string(gl.GetOwnedHouseCount())) + u" 座"
                };
                g->SetColor(Sexy::Color(68, 40, 18, 255));
                for (int i = 0; i < 4; ++i) {
                    g->DrawFittedString(rows[i], bx + 34, bw - 68, by + 160 + i * 28, 0, 6, 0.80f);
                }
            }
            if (fntTxt) {
                g->SetFont(fntTxt);
                // QA measured 2.4:1 for this 12-14px line; darker ink + one step bigger.
                g->SetColor(Sexy::Color(96, 52, 16, 255));
                g->DrawFittedString(MeowburgTheme::Inst().BuildCatDiaryLine(gl), bx + 34, bw - 68, by + 270, 0, 4, 0.66f);
            }
            g->PopState();
            return;
        }

        if (fntBtn) {
            g->SetFont(fntBtn);
            g->SetColor(Sexy::Color(72, 42, 18, 255));
            g->WriteWordWrapped(Sexy::Rect(bx + 42, by + (medalTier > 0 ? 104 : 132), bw - 84, 96), bodyTxt, 28, 0);
        }
        g->PopState();
        return;
    }

    const float wideScale = (cw >= 1180) ? 1.16f : 1.0f;

    // For victory, celebrate with fireworks for the first 0.85s before bouncing the modal in!
    float modalScale = wideScale;
    int bgAlpha = 155;
    if (medalTier > 0) {
        float t = gl.mOutcomeTimer;
        if (t < 0.85f) return;
        float ent = std::clamp((t - 0.85f) / 0.40f, 0.0f, 1.0f);
        bgAlpha = (int)(155.0f * ent);
        modalScale = wideScale * ModalEntranceEase(ent);
    }

    g->SetColor(Sexy::Color(0, 0, 0, bgAlpha));
    g->FillRect(Sexy::Rect(0, 0, cw, 768));

    Sexy::Image* box = GetImg(mRes, "IMAGE_DIALOG_BOX");
    int bw = box ? box->mWidth : 374;
    int bh = box ? box->mHeight : 430;
    int bx = (cw - bw) / 2;
    int by = (768 - bh) / 2;

    g->PushState();
    if (modalScale != 1.0f) {
        g->SetScale(modalScale, modalScale, (float)cw * 0.5f, 384.0f);
    }

    if (box) {
        g->DrawImage(box, bx, by);
    }

    if (Sexy::ImageFont* fntHdr = GetFnt(mRes, "FONT_HEADER")) {
        g->SetFont(fntHdr);
        DrawFittedShadowString(g, title, bx + 28, bw - 56, by + 56, Sexy::Color(255, 245, 195, 255), 0, 4, 0.68f);
    }

    // Use FONT_GEORGIA (clean dark-ink serif designed for parchment, never blurry!) for modal body text
    Sexy::ImageFont* fntBody = GetFnt(mRes, "FONT_GEORGIA");
    if (!fntBody) fntBody = GetFnt(mRes, "FONT_TEXT");

    if (medalTier > 0) {
        bool isGold = (medalTier == 1);
        float tStars = std::max(0.0f, gl.mOutcomeTimer - 1.20f);
        if (Sexy::Image* star = GetImg(mRes, "IMAGE_BUILDING_UPGRADE")) {
            int nStars = isGold ? 3 : 2;
            int step = 30;
            int sx = bx + (bw - (nStars - 1) * step - star->mWidth) / 2;
            for (int i = 0; i < nStars; ++i) {
                float st = std::clamp((tStars - (float)i * 0.20f) / 0.28f, 0.0f, 1.0f);
                if (st <= 0.01f) continue;
                float sc = (st < 1.0f) ? (1.45f - 0.45f * st) : 1.0f;
                int xPos = sx + i * step;
                int yPos = by + 84;
                g->PushState();
                g->SetScale(sc, sc, (float)xPos + (float)star->mWidth * 0.5f, (float)yPos + (float)star->mHeight * 0.5f);
                if (!isGold) {
                    g->SetColorizeImages(true);
                    g->SetColor(Sexy::Color(210, 225, 245, 255));
                }
                g->DrawImage(star, xPos, yPos);
                g->SetColorizeImages(false);
                g->PopState();
            }
        }
        if (Sexy::ImageFont* fntBtn = GetFnt(mRes, "FONT_BUTTON")) {
            g->SetFont(fntBtn);
            std::u16string badge = isGold ? u"金牌通关" : u"银牌通关";
            Sexy::Color bCol = isGold ? Sexy::Color(255, 225, 80, 255) : Sexy::Color(220, 232, 248, 255);
            DrawFittedShadowString(g, badge, bx + 40, bw - 80, by + 132, bCol, 0, 4, 0.75f);
        }
        if (fntBody) {
            g->SetFont(fntBody);
            int el = (int)gl.mElapsedTime;
            int ex = gl.mConfig.expertTimeSec;
            char elBuf[16], exBuf[16];
            std::snprintf(elBuf, sizeof(elBuf), "%02d:%02d", el / 60, el % 60);
            std::snprintf(exBuf, sizeof(exBuf), "%02d:%02d", ex / 60, ex % 60);
            std::u16string rows[4] = {
                u"用时: " + AsciiU16(elBuf) + u" (金牌 " + AsciiU16(exBuf) + u")",
                u"最终金币: $" + gl.FormatMoney(gl.mMoney),
                u"收取租金: $" + gl.FormatMoney(gl.mTotalRentCollected),
                u"拥有住宅: " + AsciiU16(std::to_string(gl.GetOwnedHouseCount())) + u" 座"
            };
            g->SetColor(Sexy::Color(55, 32, 14, 255));
            for (int i = 0; i < 4; ++i) {
                g->DrawFittedString(rows[i], bx + 34, bw - 68, by + 168 + i * 26, 0, 4, 0.72f);
            }
            if (MeowburgTheme::Inst().mEnabled) {
                g->SetColor(Sexy::Color(136, 68, 22, 255));
                g->DrawFittedString(MeowburgTheme::Inst().BuildCatDiaryLine(gl), bx + 24, bw - 48, by + 266, 0, 4, 0.60f);
            }
        }
        g->PopState();
        return;
    }

    if (fntBody) {
        g->SetFont(fntBody);
        g->SetColor(Sexy::Color(55, 32, 14, 255));
        g->WriteWordWrapped(Sexy::Rect(bx + 48, by + 158, bw - 96, 120), bodyTxt, 24, 0);
    }
    g->PopState();
}

} // namespace Game

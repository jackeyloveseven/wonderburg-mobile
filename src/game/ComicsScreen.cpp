#include "game/ComicsScreen.h"
#include "game/WonderburgApp.h"
#include "game/MeowburgTheme.h"
#include "game/MetaDB.h"
#include "game/Renderer.h"
#include "sexy/ResourceManager.h"
#include "sexy/SoundManager.h"
#include "sexy/ImageFont.h"
#include <SDL.h>
#include <algorithm>
#include <cmath>

namespace Game {

namespace {

// Meow story page geometry. Draw() pastes the illustration at this fixed spot on the 1024x768
// sheet; the cream nine-slice overhangs it by 26px, so the paper card's right edge sits at
// kMeowCardRight (962) inside the sheet. 「跳过」 is parked from that edge, never from a
// 1024-absolute x, so one rule holds on every canvas width.
constexpr int kMeowPageX = 88;
constexpr int kMeowPageY = 96;
constexpr int kMeowPageW = 848;
constexpr int kMeowPageH = 487;
constexpr int kMeowCardOutset = 26;                              // nine-slice overhang
constexpr int kMeowCardRight = kMeowPageX + kMeowPageW + kMeowCardOutset;   // 962 (sheet-relative)
constexpr int kSkipCardInset = 24;      // CTA right edge = paper card right edge - 24px
constexpr int kSkipScreenInset = 26;    // never closer than this to the screen's right edge
constexpr int kSkipDeskGap = 7;         // breathing gap under the mount rim (kept)
constexpr int kSkipY = kMeowPageY + kMeowPageH + 46 + kSkipDeskGap;         // 636 (kept)

// Horizontal park of the skip CTA: one paper-relative rule, then two guards.
//  (a) Keep the whole pill inside the canvas and at least kSkipScreenInset from the screen's
//      right edge, so a future wing width can never swallow the only CTA.
//  (b) If that paper-relative spot sits outside the bottom-right thumb arc (farther than
//      0.75 x screen height from the screen corner), slide it to the screen-right thumb arc.
//      Measured today: 20:9 lands 521px (0.679H) from the corner, so the shared rule holds at
//      all three aspects; the guard only fires for canvases wider than this build needs.
int SkipParkX(int canvasW, int sheetX, int bw, int bh) {
    int x = sheetX + kMeowCardRight - kSkipCardInset - bw;
    const int screenEdgeX = canvasW - kSkipScreenInset - bw;
    const int dx = canvasW - (x + bw / 2);
    const int dy = Sexy::SexyAppBase::LOGICAL_H - (kSkipY + bh / 2);
    const int arcR = (Sexy::SexyAppBase::LOGICAL_H * 3) / 4;    // 0.75 x screen height
    if (x > screenEdgeX || dx * dx + dy * dy > arcR * arcR) x = screenEdgeX;
    return std::max(0, x);
}

static std::string U16ToAscii(const std::u16string& s) {
    std::string out;
    out.reserve(s.size());
    for (char16_t c : s) out.push_back((char)(c & 0x7F));
    return out;
}

static void DrawComicNineSlice(Sexy::Graphics* g, Sexy::Image* img, const Sexy::Rect& dst, int corner) {
    if (!img || dst.mWidth <= 0 || dst.mHeight <= 0) return;
    int iw = img->mWidth, ih = img->mHeight;
    int c = std::min({corner, iw / 2, ih / 2, dst.mWidth / 2, dst.mHeight / 2});
    int mw = std::max(0, dst.mWidth - c * 2);
    int mh = std::max(0, dst.mHeight - c * 2);
    int smw = std::max(1, iw - c * 2);
    int smh = std::max(1, ih - c * 2);

    g->DrawImageStretched(img, Sexy::Rect(dst.mX, dst.mY, c, c), Sexy::Rect(0, 0, c, c));
    g->DrawImageStretched(img, Sexy::Rect(dst.mX + dst.mWidth - c, dst.mY, c, c), Sexy::Rect(iw - c, 0, c, c));
    g->DrawImageStretched(img, Sexy::Rect(dst.mX, dst.mY + dst.mHeight - c, c, c), Sexy::Rect(0, ih - c, c, c));
    g->DrawImageStretched(img, Sexy::Rect(dst.mX + dst.mWidth - c, dst.mY + dst.mHeight - c, c, c), Sexy::Rect(iw - c, ih - c, c, c));
    if (mw > 0) {
        g->DrawImageStretched(img, Sexy::Rect(dst.mX + c, dst.mY, mw, c), Sexy::Rect(c, 0, smw, c));
        g->DrawImageStretched(img, Sexy::Rect(dst.mX + c, dst.mY + dst.mHeight - c, mw, c), Sexy::Rect(c, ih - c, smw, c));
    }
    if (mh > 0) {
        g->DrawImageStretched(img, Sexy::Rect(dst.mX, dst.mY + c, c, mh), Sexy::Rect(0, c, c, smh));
        g->DrawImageStretched(img, Sexy::Rect(dst.mX + dst.mWidth - c, dst.mY + c, c, mh), Sexy::Rect(iw - c, c, c, smh));
    }
    if (mw > 0 && mh > 0) {
        g->DrawImageStretched(img, Sexy::Rect(dst.mX + c, dst.mY + c, mw, mh), Sexy::Rect(c, c, smw, smh));
    }
}

} // namespace

ComicsScreen::ComicsScreen(WonderburgApp* app, int comicIdx, int nextLevelIdx)
    : mApp(app), mComicIdx(std::clamp(comicIdx, 0, 19)), mNextLevelIdx(nextLevelIdx) {
    Resize(0, 0, 1024, 768);
    const auto& db = MetaDB::Inst();

    // Load comic dialogue. Slice 0x24e is an INT array (20 entries) and never holds
    // dialogue, so GetStrArray(0x24e + idx) always returned nullptr and every comic
    // fell back to one hardcoded line. The real dialogue lives in the string slices
    // starting at 0x2a9, one slice per comic.
    constexpr int kComicTextBase = 0x2a9;
    constexpr int kComicCount = 20;
    int textSlice = kComicTextBase + mComicIdx;
    if (mComicIdx >= 0 && mComicIdx < kComicCount) {
        int len = db.GetArrayLen(textSlice);
        const std::u16string* arr = db.GetStrArray(textSlice);
        if (arr && len > 0) {
            for (int i = 0; i < len; ++i) {
                if (!arr[i].empty()) mLines.push_back(arr[i]);
            }
        }
    }
    if (mLines.empty()) {
        // Last resort: the 20-entry combined slice, then a fixed line.
        int len = db.GetArrayLen(0x2bd);
        const std::u16string* arr = db.GetStrArray(0x2bd);
        if (arr && len > 0) {
            int pick = std::clamp(mComicIdx, 0, len - 1);
            if (!arr[pick].empty()) mLines.push_back(arr[pick]);
        }
    }
    if (mLines.empty()) {
        mLines.push_back(u"艾丽莎来到了奇迹小镇...");
    }

    const bool meow = MeowburgTheme::Inst().mEnabled;
    if (meow) {
        // Phase-4 copy pass: the story page used to print the classic 奇迹小镇 cast verbatim
        // and used half-width punctuation. Map it onto the 喵喵筑梦镇 cast instead.
        auto replaceAll = [](std::u16string& s, const std::u16string& from, const std::u16string& to) {
            if (from.empty()) return;
            size_t pos = 0;
            while ((pos = s.find(from, pos)) != std::u16string::npos) {
                s.replace(pos, from.size(), to);
                pos += to.size();
            }
        };
        for (auto& line : mLines) {
            replaceAll(line, u"艾丽莎", u"喵镇长");
            replaceAll(line, u"鲁迪", u"团子铲屎官");
            replaceAll(line, u"奇迹小镇", u"喵喵筑梦镇");
            replaceAll(line, u"奇迹镇长", u"喵镇长");
            for (auto& ch : line) {
                if (ch == u',') ch = u'，';
                else if (ch == u'!') ch = u'！';
                else if (ch == u'?') ch = u'？';
                else if (ch == u';') ch = u'；';
                else if (ch == u':') ch = u'：';
            }
        }
    }

    auto* res = &mApp->mResourceMgr;
    auto* fntBtn = res->GetFont(meow ? "FONT_MEOW_BTN" : "FONT_BUTTON");
    mSkipBtn = new Sexy::ButtonWidget(1, this);
    mSkipBtn->SetFont(fntBtn);
    mSkipBtn->mLabel = db.GetStr(0xd4); // 跳过
    if (mSkipBtn->mLabel.empty()) mSkipBtn->mLabel = u"跳过";
    int bw = meow ? 168 : 184;
    int bh = meow ? 56 : 52;
    if (meow) {
        // v1.9.0 chrome: cream paper capsule with coffee ink, never the legacy
        // gold high-gloss gradient button.
        mSkipBtn->mButtonImage = res->GetImage("IMAGE_MEOW_BTN_CREAM");
        mSkipBtn->mOverImage = res->GetImage("IMAGE_MEOW_BTN_CREAM_OVER");
        mSkipBtn->mDownImage = res->GetImage("IMAGE_MEOW_BTN_CREAM_DOWN");
        mSkipBtn->mTextOffsetY = -2;
        mSkipBtn->SetColor(Sexy::ButtonWidget::COLOR_LABEL, Sexy::Color(66, 38, 16, 255));
        mSkipBtn->SetColor(Sexy::ButtonWidget::COLOR_LABEL_HILITE, Sexy::Color(34, 18, 6, 255));
        mSkipBtn->mFontScale = 1.0f;
    } else {
        mSkipBtn->mButtonImage = res->GetImage("IMAGE_DIALOG_BUTTON_NORMAL");
        mSkipBtn->mOverImage = res->GetImage("IMAGE_DIALOG_BUTTON_OVER");
        mSkipBtn->mDownImage = res->GetImage("IMAGE_DIALOG_BUTTON_DOWN");
        mSkipBtn->mTextOffsetY = -4;
        mSkipBtn->SetColor(Sexy::ButtonWidget::COLOR_LABEL, Sexy::Color::White);
        mSkipBtn->SetColor(Sexy::ButtonWidget::COLOR_LABEL_HILITE, Sexy::Color(255, 255, 190));
        mSkipBtn->mFontScale = 1.16f;
    }
    // Park it below the dialogue card and on the desk band below the paper mount. The mount's
    // dark rim ends at wy + wh + 46 = 629, so the old "+26+14" kept the pill's rounded top
    // straddling that rim by ~5px (row 625-629 read the mount brown through the pill's
    // antialiased edge). The 7px gap below that rim is kept; only the horizontal rule changed.
    if (meow) {
        // One paper-relative rule at every aspect: the pill's right edge sits 24px inside the
        // cream paper card's right edge. The old "wing >= 240 -> screen-right corner" branch
        // put 20:9 ~377px past the card (a second, detached corner button) while 16:9/4:3 sat
        // 26px inside; SkipParkX also keeps it off the canvas edge and inside the thumb arc.
        const int canvasW = mApp ? mApp->mLogicalW : Sexy::SexyAppBase::LOGICAL_W;
        const int sheetX = std::max(0, (canvasW - Sexy::SexyAppBase::LOGICAL_W) / 2);
        mSkipBtn->Resize(SkipParkX(canvasW, sheetX, bw, bh), kSkipY, bw, bh);
    } else {
        // Classic keeps the HEAD spot: clear of the 858x646 window frame's bottom-left dialogue
        // (card bottom 686), in the corner of the 1024 canvas.
        mSkipBtn->Resize(1024 - bw - 28, 768 - bh - 22, bw, bh);
    }

    mApp->mSoundMgr.PlayMusic("Music/Storyline.ogg", true);
}

ComicsScreen::~ComicsScreen() {
    delete mSkipBtn;
}

void ComicsScreen::AddedToManager(Sexy::WidgetManager* wm) {
    Widget::AddedToManager(wm);
    if (mSkipBtn) wm->AddWidget(mSkipBtn);
}

void ComicsScreen::RemovedFromManager(Sexy::WidgetManager* wm) {
    Widget::RemovedFromManager(wm);
    if (mSkipBtn) wm->RemoveWidget(mSkipBtn);
}

// Public entry for the resize path: WonderburgApp::OnWindowResized calls it immediately after
// re-centring the sheet, so the first frame after a drag-resize already shows the CTA on the
// paper-relative spot instead of waiting for a next-frame correction.
void ComicsScreen::LayoutSkipButton() {
    if (!mSkipBtn || !MeowburgTheme::Inst().mEnabled) return;
    const int canvasW = mApp ? mApp->mLogicalW : Sexy::SexyAppBase::LOGICAL_W;
    const int x = SkipParkX(canvasW, std::max(0, mX), mSkipBtn->mWidth, mSkipBtn->mHeight);
    if (mSkipBtn->mX != x || mSkipBtn->mY != kSkipY) {
        mSkipBtn->Resize(x, kSkipY, mSkipBtn->mWidth, mSkipBtn->mHeight);
    }
}

void ComicsScreen::UpdateF(float dtFrac) {
    float dt = dtFrac * 0.01f;
    mPulseTime += dt;
    // Belt and braces for any sheet move that does not go through OnWindowResized; the compare
    // inside keeps the steady state free.
    LayoutSkipButton();
    // Wrap each layer by its own image width. The sky sheets are 800px wide, so the
    // old fixed 1024 modulus made the scroll phase jump by (1024 % 800) every cycle.
    static const char* kSkyIds[3] = {
        "IMAGE_COMICS_SKY_BACK", "IMAGE_COMICS_SKY_MIDLE", "IMAGE_COMICS_SKY_FRONT"};
    static const float kSkySpeed[3] = {12.0f, 22.0f, 34.0f};
    for (int i = 0; i < 3; ++i) {
        Sexy::Image* sky = mApp ? mApp->mResourceMgr.GetImage(kSkyIds[i]) : nullptr;
        float period = sky ? static_cast<float>(std::max(1, sky->mWidth)) : 1024.0f;
        mSkyScroll[i] = std::fmod(mSkyScroll[i] + dt * kSkySpeed[i], period);
        if (mSkyScroll[i] < 0.0f) mSkyScroll[i] += period;
    }
}

void ComicsScreen::Draw(Sexy::Graphics* g) {
    auto* res = &mApp->mResourceMgr;
    const auto& db = MetaDB::Inst();

    const bool meow = MeowburgTheme::Inst().mEnabled;
    if (meow) {
        // Warm coffee desk-felt: the old near-black fill (18,12,8) showed up as pure black
        // letterbox bars above and below the story frame on tall/narrow screens.
        g->SetColor(Sexy::Color(54, 37, 23, 255));
        g->FillRect(Sexy::Rect(0, 0, 1024, 768));
    } else {
        g->SetColor(Sexy::Color(18, 12, 8, 255));
        g->FillRect(Sexy::Rect(0, 0, 1024, 768));
    }

    // Clip sky clouds & comic scene strictly inside the comic window frame
    int wx = 112, wy = 116, ww = 800, wh = 460;
    if (Sexy::Image* win = res->GetImage("IMAGE_COMICS_WINDOW")) {
        wx = (1024 - win->mWidth) / 2;
        wy = (768 - win->mHeight) / 2;
        ww = win->mWidth;
        wh = win->mHeight;
    }
    if (meow) {
        // The classic window art is ~605px tall, which left no desk band under the paper for the
        // skip button (it straddled the card edge). A slightly smaller page fits the paper look
        // and leaves a real margin.
        // Fitted to the episode art's 1376x768 aspect (clip = ww-32 x wh-32) so the cover fit no
        // longer slices the globe or the dress hem, while still leaving a desk band for 「跳过」.
        wx = kMeowPageX; wy = kMeowPageY; ww = kMeowPageW; wh = kMeowPageH;
    }

    // Paper mount behind the illustration so the story reads as a page pasted into the
    // journal. It has to be laid down BEFORE the clipped comic art, or it paints over it.
    if (meow) {
        g->SetColor(Sexy::Color(70, 49, 31, 255));
        g->FillRect(Sexy::Rect(wx - 46, wy - 46, ww + 92, wh + 92));
        if (Sexy::Image* panel = res->GetImage("IMAGE_MEOW_PANEL_CREAM")) {
            DrawComicNineSlice(g, panel, Sexy::Rect(wx - 26, wy - 26, ww + 52, wh + 52), 26);
        }
    }

    g->PushState();
    g->SetClipRect(wx + 16, wy + 16, std::max(1, ww - 32), std::max(1, wh - 32));
    // SkyBack/SkyMiddle are ~84% transparent and their left/right edges are fully
    // transparent, so drawing them straight over the near-black FillRect above left
    // ragged dark patches wherever the clouds had holes. Lay down an actual sky
    // gradient first so transparency blends into blue instead of black.
    const int clipX = wx + 16, clipY = wy + 16;
    const int clipW = std::max(1, ww - 32), clipH = std::max(1, wh - 32);
    if (!meow) {
        // SkyBack/SkyMiddle are ~84% transparent and their left/right edges are fully
        // transparent, so drawing them straight over the near-black FillRect above left
        // ragged dark patches wherever the clouds had holes. Lay down an actual sky
        // gradient first so transparency blends into blue instead of black.
        {
            const Sexy::Color skyTop(126, 186, 232, 255);
            const Sexy::Color skyBot(206, 232, 246, 255);
            const int bands = 24;
            const int bandH = std::max(1, clipH / bands);
            for (int b = 0; b < bands; ++b) {
                const float t = static_cast<float>(b) / static_cast<float>(bands - 1);
                g->SetColor(Sexy::Color(
                    static_cast<int>(skyTop.mRed + (skyBot.mRed - skyTop.mRed) * t),
                    static_cast<int>(skyTop.mGreen + (skyBot.mGreen - skyTop.mGreen) * t),
                    static_cast<int>(skyTop.mBlue + (skyBot.mBlue - skyTop.mBlue) * t),
                    255));
                g->FillRect(Sexy::Rect(clipX, clipY + b * bandH, clipW, bandH));
            }
        }
        const char* skyIds[3] = {"IMAGE_COMICS_SKY_BACK", "IMAGE_COMICS_SKY_MIDLE", "IMAGE_COMICS_SKY_FRONT"};
        for (int i = 0; i < 3; ++i) {
            if (Sexy::Image* sky = res->GetImage(skyIds[i])) {
                const int w = std::max(1, sky->mWidth);
                // Normalize the phase into [0,w) so the seam never drifts outside the
                // clip rect, then anchor the run just left of the window.
                const int phase = ((static_cast<int>(mSkyScroll[i]) % w) + w) % w;
                const int startX = wx - phase;
                for (int x = startX; x < wx + ww; x += w) {
                    g->DrawImage(sky, x, wy + 16);
                }
            }
        }

        // Comic background from MetaDB slice 0x24d
        const std::u16string* bgIds = db.GetStrArray(0x24d);
        int nBg = db.GetArrayLen(0x24d);
        std::string bgId = (bgIds && mComicIdx < nBg) ? U16ToAscii(bgIds[mComicIdx]) : "IMAGE_COMICS_BG_EP_0";
        // Classic keeps the HEAD 1:1 centring: the 800x532 episode art (ep0.jpg) is drawn at
        // native size and cropped by the window clip, never scaled to cover.
        if (Sexy::Image* bg = res->GetImage(bgId)) {
            g->DrawImage(bg, (1024 - bg->mWidth) / 2, (768 - bg->mHeight) / 2);
        }
        if (Sexy::Image* mask = res->GetImage(bgId + "_MASK")) {
            g->DrawImage(mask, (1024 - mask->mWidth) / 2, (768 - mask->mHeight) / 2);
        }
    } else {
        // 喵喵筑梦镇手账绘本插画: seasonal hills + meadow + Meowburg cottages/trees/lamp.
        const int sceneKind = ((mComicIdx % 4) + 4) % 4; // 0: spring, 1: maple, 2: snow, 3: night
        const Sexy::Color skyTops[4] = {
            Sexy::Color(138, 200, 238, 255),
            Sexy::Color(186, 198, 224, 255),
            Sexy::Color(164, 198, 228, 255),
            Sexy::Color(34, 52, 92, 255)
        };
        const Sexy::Color skyBots[4] = {
            Sexy::Color(224, 242, 250, 255),
            Sexy::Color(246, 218, 176, 255),
            Sexy::Color(230, 240, 248, 255),
            Sexy::Color(76, 102, 150, 255)
        };
        const Sexy::Color hillBackCols[4] = {
            Sexy::Color(166, 206, 150, 255),
            Sexy::Color(198, 158, 108, 255),
            Sexy::Color(204, 218, 232, 255),
            Sexy::Color(44, 64, 100, 255)
        };
        const Sexy::Color hillFrontCols[4] = {
            Sexy::Color(138, 186, 122, 255),
            Sexy::Color(178, 134, 86, 255),
            Sexy::Color(188, 206, 224, 255),
            Sexy::Color(34, 52, 84, 255)
        };
        const Sexy::Color meadowCols[4] = {
            Sexy::Color(152, 198, 122, 255),
            Sexy::Color(176, 156, 98, 255),
            Sexy::Color(226, 235, 244, 255),
            Sexy::Color(46, 68, 86, 255)
        };

        const int skyH = (int)(clipH * 0.62f);
        const int bands = 24;
        const int bandH = std::max(1, (skyH + bands - 1) / bands);
        for (int b = 0; b < bands; ++b) {
            const float t = static_cast<float>(b) / static_cast<float>(bands - 1);
            g->SetColor(Sexy::Color(
                static_cast<int>(skyTops[sceneKind].mRed + (skyBots[sceneKind].mRed - skyTops[sceneKind].mRed) * t),
                static_cast<int>(skyTops[sceneKind].mGreen + (skyBots[sceneKind].mGreen - skyTops[sceneKind].mGreen) * t),
                static_cast<int>(skyTops[sceneKind].mBlue + (skyBots[sceneKind].mBlue - skyTops[sceneKind].mBlue) * t),
                255));
            g->FillRect(Sexy::Rect(clipX, clipY + b * bandH, clipW, bandH));
        }

        if (sceneKind == 3) {
            // Twinkling stars + warm crescent moon for the night storybook variant
            for (int s = 0; s < 22; ++s) {
                int sx = clipX + 28 + ((s * 97 + mComicIdx * 31) % std::max(1, clipW - 56));
                int sy = clipY + 18 + ((s * 53) % std::max(1, skyH - 72));
                int tw = 160 + (int)(85.0f * (0.5f + 0.5f * std::sin(mPulseTime * 2.4f + s * 0.9f)));
                g->SetColor(Sexy::Color(255, 246, 206, tw));
                g->FillRect(Sexy::Rect(sx, sy, (s % 3 == 0) ? 3 : 2, (s % 3 == 0) ? 3 : 2));
            }
            const int moonX = clipX + clipW - 108;
            const int moonY = clipY + 34;
            g->SetColor(Sexy::Color(255, 240, 186, 235));
            g->FillRect(Sexy::Rect(moonX, moonY, 34, 34));
            g->SetColor(skyTops[3]);
            g->FillRect(Sexy::Rect(moonX + 12, moonY - 4, 28, 28));
        } else {
            // Soft storybook clouds drifting slowly across the sky
            for (int c = 0; c < 4; ++c) {
                int span = clipW + 160;
                int cx = clipX - 80 + ((int)(mSkyScroll[0] * 0.35f + c * 210) % span + span) % span;
                int cy = clipY + 28 + (c % 2) * 34;
                g->SetColor(Sexy::Color(255, 252, 244, (sceneKind == 1) ? 145 : 185));
                g->FillRect(Sexy::Rect(cx, cy, 88, 22));
                g->FillRect(Sexy::Rect(cx + 16, cy - 10, 52, 16));
            }
        }

        // Rolling distant & mid hills
        const int horizonY = clipY + (int)(clipH * 0.56f);
        const int stripW = 8;
        for (int hx = 0; hx < clipW; hx += stripW) {
            float u = (float)hx / (float)std::max(1, clipW);
            int backH = (int)(36.0f + 24.0f * std::sin(u * 4.2f + 0.5f));
            int frontH = (int)(20.0f + 16.0f * std::sin(u * 5.6f + 2.1f));
            g->SetColor(hillBackCols[sceneKind]);
            g->FillRect(Sexy::Rect(clipX + hx, horizonY - backH, stripW, backH + 40));
            g->SetColor(hillFrontCols[sceneKind]);
            g->FillRect(Sexy::Rect(clipX + hx, horizonY - frontH + 14, stripW, frontH + 40));
        }

        // Meadow floor + subtle hand-painted meadow texture tint
        const int groundY = clipY + (int)(clipH * 0.68f);
        g->SetColor(meadowCols[sceneKind]);
        g->FillRect(Sexy::Rect(clipX, horizonY + 14, clipW, clipY + clipH - (horizonY + 14)));
        if (Sexy::Image* meadow = res->GetImage("IMAGE_MEOW_BG_MEADOW")) {
            g->SetColorizeImages(true);
            g->SetColor(Sexy::Color(
                sceneKind == 3 ? 110 : (sceneKind == 2 ? 235 : 255),
                sceneKind == 3 ? 130 : (sceneKind == 1 ? 210 : 255),
                sceneKind == 3 ? 175 : (sceneKind == 1 ? 170 : 255),
                sceneKind == 2 ? 68 : 110));
            g->DrawImageStretched(meadow,
                Sexy::Rect(clipX, horizonY + 14, clipW, clipY + clipH - (horizonY + 14)),
                Sexy::Rect(0, 0, meadow->mWidth, meadow->mHeight));
            g->SetColorizeImages(false);
        }

        // Cozy stone lane across the meadow
        g->SetColor(sceneKind == 3 ? Sexy::Color(64, 74, 96, 210)
                                   : (sceneKind == 2 ? Sexy::Color(186, 194, 206, 215)
                                                     : Sexy::Color(216, 198, 168, 220)));
        g->FillRect(Sexy::Rect(clipX, groundY + 6, clipW, 30));

        auto drawPropAnchored = [&](const char* id, int cx, int footY, int targetH) {
            Sexy::Image* img = res->GetImage(id);
            if (!img || img->mWidth <= 0 || img->mHeight <= 0) return;
            int dh = targetH;
            int dw = std::max(1, (int)std::round((float)img->mWidth * ((float)dh / (float)img->mHeight)));
            g->DrawImageStretched(img, Sexy::Rect(cx - dw / 2, footY - dh, dw, dh),
                                  Sexy::Rect(0, 0, img->mWidth, img->mHeight));
        };
        auto pickTree = [&](int idx) -> const char* {
            if (sceneKind == 1) return (idx == 0) ? "IMAGE_MEOW_TREE_1_MAPLE" : "IMAGE_MEOW_TREE_2_MAPLE";
            if (sceneKind == 2) return (idx == 0) ? "IMAGE_MEOW_TREE_1_SNOW" : "IMAGE_MEOW_TREE_2_SNOW";
            return (idx == 0) ? "IMAGE_MEOW_TREE_1" : "IMAGE_MEOW_TREE_2";
        };
        const char* bushId = (sceneKind == 1) ? "IMAGE_MEOW_BUSH_1_MAPLE"
                           : (sceneKind == 2 ? "IMAGE_MEOW_BUSH_1_SNOW" : "IMAGE_MEOW_BUSH_1");

        // Back-row trees
        drawPropAnchored(pickTree(0), clipX + 108, groundY - 4, 132);
        drawPropAnchored(pickTree(1), clipX + clipW - 110, groundY - 2, 138);

        // 3 Meowburg houses arranged along the storybook lane
        const char* housePool[3] = {"IMAGE_MEOW_HOUSE_1", "IMAGE_MEOW_HOUSE_2", "IMAGE_MEOW_HOUSE_3"};
        const int houseXs[3] = {clipX + 215, clipX + clipW / 2 + 12, clipX + clipW - 225};
        const int houseHs[3] = {124, 136, 120};
        for (int hIdx = 0; hIdx < 3; ++hIdx) {
            const char* hId = housePool[(hIdx + mComicIdx) % 3];
            drawPropAnchored(hId, houseXs[hIdx], groundY + 6, houseHs[hIdx]);
            if (sceneKind == 3) {
                if (Sexy::Image* glow = res->GetImage("IMAGE_MEOW_HOUSE_WARM_GLOW")) {
                    g->SetDrawMode(Sexy::DRAWMODE_ADDITIVE);
                    g->SetColorizeImages(true);
                    g->SetColor(Sexy::Color(255, 224, 156, 120));
                    g->DrawImageStretched(glow, Sexy::Rect(houseXs[hIdx] - 58, groundY - houseHs[hIdx] + 8, 116, 108),
                                          Sexy::Rect(0, 0, glow->mWidth, glow->mHeight));
                    g->SetColorizeImages(false);
                    g->SetDrawMode(Sexy::DRAWMODE_NORMAL);
                }
            }
        }

        // Foreground bushes & street lamp
        drawPropAnchored(bushId, clipX + 148, groundY + 14, 48);
        drawPropAnchored(bushId, clipX + clipW - 154, groundY + 14, 46);
        drawPropAnchored("IMAGE_MEOW_PROP_LAMP", clipX + clipW / 2 - 120, groundY + 12, 92);
        if (sceneKind == 3) {
            if (Sexy::Image* lGlow = res->GetImage("IMAGE_MEOW_PROP_LAMP_GLOW")) {
                g->SetDrawMode(Sexy::DRAWMODE_ADDITIVE);
                g->SetColorizeImages(true);
                g->SetColor(Sexy::Color(255, 228, 160, 155));
                g->DrawImageStretched(lGlow, Sexy::Rect(clipX + clipW / 2 - 160, groundY - 96, 80, 80),
                                      Sexy::Rect(0, 0, lGlow->mWidth, lGlow->mHeight));
                g->SetColorizeImages(false);
                g->SetDrawMode(Sexy::DRAWMODE_NORMAL);
            }
        }

        // Print-on-paper warm veil so the illustration sits naturally inside the journal page.
        g->SetColor(Sexy::Color(255, 232, 196, 22));
        g->FillRect(Sexy::Rect(clipX, clipY, clipW, clipH));
    }
    g->PopState();

    // Outer frame: the classic gold/bevelled window with silver corner ornaments and gems is
    // skipped in meow mode. The cream mount plus a coffee hairline and paper rim carry the
    // v1.9.0 storybook look instead.
    if (!meow) {
        if (Sexy::Image* win = res->GetImage("IMAGE_COMICS_WINDOW")) {
            g->DrawImage(win, wx, wy);
        }
    } else {
        const int rimL = wx + 15, rimT = wy + 15;
        const int rimW = std::max(1, ww - 30), rimH = std::max(1, wh - 30);
        g->SetColor(Sexy::Color(250, 242, 226, 235));
        g->FillRect(Sexy::Rect(rimL, rimT, rimW, 7));
        g->FillRect(Sexy::Rect(rimL, rimT + rimH - 7, rimW, 7));
        g->FillRect(Sexy::Rect(rimL, rimT, 7, rimH));
        g->FillRect(Sexy::Rect(rimL + rimW - 7, rimT, 7, rimH));
        g->SetColor(Sexy::Color(96, 62, 36, 255));
        g->FillRect(Sexy::Rect(wx + 12, wy + 12, ww - 24, 2));
        g->FillRect(Sexy::Rect(wx + 12, wy + wh - 14, ww - 24, 2));
        g->FillRect(Sexy::Rect(wx + 12, wy + 12, 2, wh - 24));
        g->FillRect(Sexy::Rect(wx + ww - 14, wy + 12, 2, wh - 24));
    }

    if (meow) {
        // Foreground Meowburg mascot characters with gentle idle breathing bob, kept inside the
        // paper card and layered under the cardstock dialogue bubble.
        g->SetClipRect(wx - 26, wy - 26, ww + 52, wh + 52);
        const int feetY = wy + wh - 20;
        if (Sexy::Image* hero = res->GetImage("IMAGE_MEOW_CAT_HERO")) {
            if (hero->mWidth > 0 && hero->mHeight > 0) {
                const int bob = (int)std::round(std::sin(mPulseTime * 2.6f) * 3.0f);
                const int dh = 152;
                const int dw = std::max(1, (int)std::round((float)hero->mWidth * ((float)dh / (float)hero->mHeight)));
                g->DrawImageStretched(hero, Sexy::Rect(wx + 38, feetY - dh + bob, dw, dh),
                                      Sexy::Rect(0, 0, hero->mWidth, hero->mHeight));
            }
        }
        if (Sexy::Image* worker = res->GetImage("IMAGE_MEOW_CAT_WORKER")) {
            if (worker->mWidth > 0 && worker->mHeight > 0) {
                const int bob = (int)std::round(std::sin(mPulseTime * 3.1f + 1.2f) * 2.5f);
                const int dh = 116;
                const int dw = std::max(1, (int)std::round((float)worker->mWidth * ((float)dh / (float)worker->mHeight)));
                g->DrawImageStretched(worker, Sexy::Rect(wx + 158, feetY - dh + bob, dw, dh),
                                      Sexy::Rect(0, 0, worker->mWidth, worker->mHeight));
            }
        }
        g->ClearClipRect();
    } else {
        // Character portrait on bottom-left (cel 0 only, sprites are multi-row sheets)
        const char* chIds[7] = {
            "IMAGE_COMICS_CH_ALICE", "IMAGE_COMICS_CH_RUDY", "IMAGE_COMICS_CH_PIRATE",
            "IMAGE_COMICS_CH_BUGABOO_01", "IMAGE_COMICS_CH_SNOWMAN", "IMAGE_COMICS_CH_WIZARD",
            "IMAGE_COMICS_CH_ALICE"
        };
        int ep = std::clamp(mComicIdx / 3, 0, 6);
        if (Sexy::Image* ch = res->GetImage(chIds[ep])) {
            g->DrawImageCel(ch, 54, 768 - ch->GetCelHeight() - 40, 0);
        }
    }

    // Keep the printed-story serif for the dialogue: the meow UI font does not carry every
    // classical glyph (e.g. 嗨 renders as a hole), so story text stays on FONT_GEORGIA.
    Sexy::ImageFont* fnt = res->GetFont("FONT_GEORGIA");
    if (!fnt) fnt = res->GetFont("FONT_BUTTON");
    if (!fnt) fnt = res->GetFont("FONT_TEXT");

    std::u16string cont = db.GetStr(0x42);
    if (cont.empty()) cont = u"点击继续...";

    // Size the speech bubble dynamically to the active line while cleanly covering the frame's bottom bracket
    int boxW = 560;
    int boxH = 124;
    if (fnt && mStep < (int)mLines.size()) {
        int lineW = fnt->StringWidth(mLines[mStep]);
        int cw = fnt->StringWidth(cont);
        if (lineW <= 490) {
            boxW = std::clamp(std::max(lineW + 84, cw + 180), 420, 560);
            boxH = meow ? 96 : 84;
        } else {
            boxW = 560;
            int estLines = std::clamp((lineW + 480) / 480, 2, 4);
            boxH = std::clamp(estLines * 28 + 52, 104, 148);
        }
    }
    int boxX = 270 + (560 - boxW) / 2;
    // Anchor the bubble to the card's bottom edge (min with the classic 686 line) so the smaller
    // meow page never leaves the bubble hanging outside the paper.
    const int cardBottomY = std::min(686, wy + wh - 6);
    Sexy::Rect boxR(boxX, cardBottomY - boxH, boxW, boxH);
    if (meow) {
        // Cream journal card; drawn twice because the paper asset carries ~88% alpha and
        // one pass let the moving scenery ghost through the dialogue.
        if (Sexy::Image* panel = res->GetImage("IMAGE_MEOW_PANEL_CREAM")) {
            DrawComicNineSlice(g, panel, boxR, 24);
            DrawComicNineSlice(g, panel, boxR, 24);
        }
    } else {
        if (Sexy::Image* glow = res->GetImage("IMAGE_COMICS_BOX_GLOW")) {
            int a = (int)(130.0f + 90.0f * (0.5f + 0.5f * std::sin(mPulseTime * 4.5f)));
            g->SetColorizeImages(true);
            g->SetColor(Sexy::Color(255, 255, 255, a));
            DrawComicNineSlice(g, glow, Sexy::Rect(boxR.mX - 10, boxR.mY - 10, boxR.mWidth + 20, boxR.mHeight + 20), 32);
            g->SetColorizeImages(false);
        }
        if (Sexy::Image* box = res->GetImage("IMAGE_COMICS_BOX")) {
            DrawComicNineSlice(g, box, boxR, 28);
        }
        if (Sexy::Image* corner = res->GetImage("IMAGE_COMICS_BOX_CORNER")) {
            g->DrawImage(corner, boxR.mX - 26, boxR.mY + std::max(18, boxR.mHeight / 2 - 18));
        }
    }

    if (fnt && mStep < (int)mLines.size()) {
        g->SetFont(fnt);
        g->SetColor(meow ? Sexy::Color(62, 36, 16, 255) : Sexy::Color(55, 32, 14, 255));
        g->WriteWordWrapped(Sexy::Rect(boxR.mX + 22, boxR.mY + 18, boxR.mWidth - 44, boxR.mHeight - 40),
                            mLines[mStep], 24, -1);

        // The hint only uses characters the UI font carries, so it can wear the v1.9.0 face
        // while the story body keeps the printed serif (which has full glyph coverage).
        Sexy::ImageFont* hintFnt = meow ? res->GetFont("FONT_MEOW_TXT") : nullptr;
        if (!hintFnt) hintFnt = fnt;
        int cw = hintFnt->StringWidth(cont);
        // Raised the alpha floor and darkened the ink: the pulsing hint bottomed out near 3:1 on
        // the cream card, below the 4.5:1 needed for small text.
        const float paFloor = meow ? 226.0f : 175.0f;   // classic keeps the HEAD pulse range
        const float paAmp = meow ? 29.0f : 75.0f;
        int pa = (int)(paFloor + paAmp * (0.5f + 0.5f * std::sin(mPulseTime * 5.0f)));
        g->SetFont(hintFnt);
        g->SetColor(meow ? Sexy::Color(94, 48, 16, pa) : Sexy::Color(150, 82, 18, pa));
        // M5 P1-4：hintInset 拆上下。meow 原先横竖共用 20px，15px 字身墨迹离奶油纸面可见底缘
        // 只剩 7px，贴着 9-slice 的深咖描边读起来像被裁掉；底部独立给 26px 后墨迹底抬到
        // 纸面底上方 13px（≥8px 判据），三比例一致。classic 保持 HEAD 的 14px。
        const int hintInsetX = meow ? 20 : 14;
        const int hintInsetBottom = meow ? 26 : 14;
        g->DrawString(cont, boxR.mX + boxR.mWidth - cw - hintInsetX,
                      boxR.mY + boxR.mHeight - hintInsetBottom);
    }
}

void ComicsScreen::MouseDown(int, int, int btn) {
    if (btn != 0) return;
    mApp->mSoundMgr.PlaySound(mApp->mResourceMgr.GetSound("SOUND_UI_CLICK"));
    mStep++;
    if (mStep >= (int)mLines.size()) {
        Finish();
    }
}

bool ComicsScreen::KeyDown(int keyCode) {
    if (keyCode == SDLK_SPACE || keyCode == SDLK_RETURN) {
        MouseDown(0, 0, 0);
        return true;
    } else if (keyCode == SDLK_ESCAPE) {
        Finish();
        return true;
    }
    return false;
}

void ComicsScreen::ButtonDepress(int id) {
    if (id == 1) {
        mApp->mSoundMgr.PlaySound(mApp->mResourceMgr.GetSound("SOUND_UI_CLICK"));
        Finish();
    }
}

void ComicsScreen::Finish() {
    if (mNextLevelIdx >= 0) {
        mApp->StartLevel(mNextLevelIdx, mApp->mSkipTutorial);
    } else {
        mApp->ShowMapScreen();
    }
}

} // namespace Game

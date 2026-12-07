#include "game/ComicsScreen.h"
#include "game/WonderburgApp.h"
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

    auto* res = &mApp->mResourceMgr;
    auto* fntBtn = res->GetFont("FONT_BUTTON");
    mSkipBtn = new Sexy::ButtonWidget(1, this);
    mSkipBtn->SetFont(fntBtn);
    mSkipBtn->mLabel = db.GetStr(0xd4); // 跳过
    if (mSkipBtn->mLabel.empty()) mSkipBtn->mLabel = u"跳过";
    mSkipBtn->mButtonImage = res->GetImage("IMAGE_DIALOG_BUTTON_NORMAL");
    mSkipBtn->mOverImage = res->GetImage("IMAGE_DIALOG_BUTTON_OVER");
    mSkipBtn->mDownImage = res->GetImage("IMAGE_DIALOG_BUTTON_DOWN");
    mSkipBtn->mTextOffsetY = -4;
    mSkipBtn->SetColor(Sexy::ButtonWidget::COLOR_LABEL, Sexy::Color::White);
    mSkipBtn->SetColor(Sexy::ButtonWidget::COLOR_LABEL_HILITE, Sexy::Color(255, 255, 190));
    int bw = 184;
    int bh = 52;
    mSkipBtn->mFontScale = 1.16f;
    mSkipBtn->Resize(1024 - bw - 28, 768 - bh - 22, bw, bh);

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

void ComicsScreen::UpdateF(float dtFrac) {
    float dt = dtFrac * 0.01f;
    mPulseTime += dt;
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

    g->SetColor(Sexy::Color(18, 12, 8, 255));
    g->FillRect(Sexy::Rect(0, 0, 1024, 768));

    // Clip sky clouds & comic scene strictly inside the comic window frame
    int wx = 112, wy = 116, ww = 800, wh = 460;
    if (Sexy::Image* win = res->GetImage("IMAGE_COMICS_WINDOW")) {
        wx = (1024 - win->mWidth) / 2;
        wy = (768 - win->mHeight) / 2;
        ww = win->mWidth;
        wh = win->mHeight;
    }

    g->PushState();
    g->SetClipRect(wx + 16, wy + 16, std::max(1, ww - 32), std::max(1, wh - 32));
    // SkyBack/SkyMiddle are ~84% transparent and their left/right edges are fully
    // transparent, so drawing them straight over the near-black FillRect above left
    // ragged dark patches wherever the clouds had holes. Lay down an actual sky
    // gradient first so transparency blends into blue instead of black.
    {
        const int skyX = wx + 16, skyY = wy + 16;
        const int skyW = std::max(1, ww - 32), skyH = std::max(1, wh - 32);
        const Sexy::Color skyTop(126, 186, 232, 255);
        const Sexy::Color skyBot(206, 232, 246, 255);
        const int bands = 24;
        const int bandH = std::max(1, skyH / bands);
        for (int b = 0; b < bands; ++b) {
            const float t = static_cast<float>(b) / static_cast<float>(bands - 1);
            g->SetColor(Sexy::Color(
                static_cast<int>(skyTop.mRed + (skyBot.mRed - skyTop.mRed) * t),
                static_cast<int>(skyTop.mGreen + (skyBot.mGreen - skyTop.mGreen) * t),
                static_cast<int>(skyTop.mBlue + (skyBot.mBlue - skyTop.mBlue) * t),
                255));
            g->FillRect(Sexy::Rect(skyX, skyY + b * bandH, skyW, bandH));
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
    if (Sexy::Image* bg = res->GetImage(bgId)) {
        g->DrawImage(bg, (1024 - bg->mWidth) / 2, (768 - bg->mHeight) / 2);
    }
    if (Sexy::Image* mask = res->GetImage(bgId + "_MASK")) {
        g->DrawImage(mask, (1024 - mask->mWidth) / 2, (768 - mask->mHeight) / 2);
    }
    g->PopState();

    // Comic outer window frame
    if (Sexy::Image* win = res->GetImage("IMAGE_COMICS_WINDOW")) {
        g->DrawImage(win, wx, wy);
    }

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
            boxH = 84;
        } else {
            boxW = 560;
            int estLines = std::clamp((lineW + 480) / 480, 2, 4);
            boxH = std::clamp(estLines * 28 + 52, 104, 148);
        }
    }
    int boxX = 270 + (560 - boxW) / 2;
    Sexy::Rect boxR(boxX, 686 - boxH, boxW, boxH);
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

    if (fnt && mStep < (int)mLines.size()) {
        g->SetFont(fnt);
        g->SetColor(Sexy::Color(55, 32, 14, 255));
        g->WriteWordWrapped(Sexy::Rect(boxR.mX + 22, boxR.mY + 18, boxR.mWidth - 44, boxR.mHeight - 40),
                            mLines[mStep], 24, -1);

        int cw = fnt->StringWidth(cont);
        int pa = (int)(175.0f + 75.0f * (0.5f + 0.5f * std::sin(mPulseTime * 5.0f)));
        g->SetColor(Sexy::Color(150, 82, 18, pa));
        g->DrawString(cont, boxR.mX + boxR.mWidth - cw - 20, boxR.mY + boxR.mHeight - 14);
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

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

namespace {

// Button id for the daily-challenge entrance (the other ids are documented in MapScreen.h).
constexpr int kDailyBtnId = 72;

struct ChapterSpan {
    int firstLvl;
    int count;
    const char16_t* name;
    const char* houseImg;
};

static constexpr ChapterSpan kChapters[8] = {
    {0,  4, u"第1章 春樱牧场", "IMAGE_MEOW_HOUSE_1"},
    {4,  5, u"第2章 暖阳木林", "IMAGE_MEOW_HOUSE_2"},
    {9,  5, u"第3章 奶酪溪谷", "IMAGE_MEOW_HOUSE_3"},
    {14, 5, u"第4章 呼噜海岸", "IMAGE_MEOW_SHOP_SPECIAL"},
    {19, 5, u"第5章 薄荷山庄", "IMAGE_MEOW_HOUSE_4"},
    {24, 5, u"第6章 星光猫城", "IMAGE_MEOW_HOUSE_5"},
    {29, 3, u"第7章 皇家喵都", "IMAGE_MEOW_HOUSE_6"},
    {32, 7, u"番外 奇趣工坊",  "IMAGE_MEOW_SHOP_SPECIAL"},
};

static std::u16string AsciiU16(const std::string& s) {
    std::u16string out;
    out.reserve(s.size());
    for (unsigned char c : s) out.push_back((char16_t)c);
    return out;
}

static void DrawMapHorizontalPill(Sexy::Graphics* g, Sexy::Image* img, const Sexy::Rect& dst) {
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

static void DrawMapNineSlice(Sexy::Graphics* g, Sexy::Image* img, const Sexy::Rect& dst, int corner) {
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

static void DrawMapAspectFill(Sexy::Graphics* g, Sexy::Image* img, int dstW, int dstH) {
    if (!img || img->mWidth <= 0 || img->mHeight <= 0) return;
    float sc = std::max((float)dstW / (float)img->mWidth, (float)dstH / (float)img->mHeight);
    int rw = (int)std::ceil(img->mWidth * sc);
    int rh = (int)std::ceil(img->mHeight * sc);
    g->DrawImageStretched(img, Sexy::Rect((dstW - rw) / 2, (dstH - rh) / 2, rw, rh),
                          Sexy::Rect(0, 0, img->mWidth, img->mHeight));
}

} // namespace

MapScreen::MapScreen(WonderburgApp* app) : mApp(app) {
    mRes = &app->mResourceMgr;
    Resize(0, 0, mApp ? mApp->mLogicalW : 1024, 768);
    RefreshProgress();
    int active = std::min(31, ProfileMgr::Inst().GetCurrentActiveLevel());
    mSelectedLevel = active;
    mSelectedChapter = 0;
    for (int c = 0; c < 8; ++c) {
        if (active >= kChapters[c].firstLvl && active < kChapters[c].firstLvl + kChapters[c].count) {
            mSelectedChapter = c;
            break;
        }
    }
    mApp->mSoundMgr.PlaySound(mRes->GetSound("SOUND_UI_MAPENTRY"));
    mApp->mSoundMgr.PlayMusic("Music/Storyline.ogg", true);
}

MapScreen::~MapScreen() {
    delete mPlayBtn;
    delete mMenuBtn;
    delete mThemeBtn;
    delete mAiForgeBtn;
    delete mDailyBtn;
    delete mDialogYesBtn;
    delete mDialogNoBtn;
    delete mDialogOkBtn;
}

void MapScreen::RefreshProgress() {
    auto& db = MetaDB::Inst();
    float restOff = db.GetFloat(0x10a);
    if (restOff <= 0.0f) restOff = 0.145f;
    for (int i = 0; i < 39; ++i) {
        mPinScaleOff[i] = restOff;
    }
    mUnlockedBonuses = ProfileMgr::Inst().GetUnlockedBonusCount();

    auto* sheep2 = mRes->GetImage("IMAGE_MAP_ANIM_SHEEPS_02");
    if (sheep2) {
        mSheepFrame[1] = static_cast<float>(sheep2->GetCelCount()) * 0.5f;
    }
    auto pt7b = db.GetPoint(0x7b);
    int span = std::max(1, pt7b.y - pt7b.x);
    for (int i = 0; i < 3; ++i) {
        mFishDelay[i] = static_cast<float>(pt7b.x + (std::rand() % span));
        mFishFrame[i] = 0.0f;
        mFishKind[i] = std::rand() & 1;
    }
    Renderer::Inst().ResetMapTooltip();
}

void MapScreen::OnViewportChanged(int newW) {
    Resize(0, 0, newW, 768);
    LayoutWidgets();
}

void MapScreen::AddedToManager(Sexy::WidgetManager* wm) {
    Widget::AddedToManager(wm);

    mPlayBtn = new Sexy::ButtonWidget(1, this);
    mMenuBtn = new Sexy::ButtonWidget(2, this);
    mThemeBtn = new Sexy::ButtonWidget(70, this);
    mAiForgeBtn = new Sexy::ButtonWidget(71, this);
    mDailyBtn = new Sexy::ButtonWidget(kDailyBtnId, this);
    mDialogYesBtn = new Sexy::ButtonWidget(101, this);
    mDialogNoBtn  = new Sexy::ButtonWidget(102, this);
    mDialogOkBtn  = new Sexy::ButtonWidget(103, this);

    wm->AddWidget(mPlayBtn);
    wm->AddWidget(mMenuBtn);
    wm->AddWidget(mThemeBtn);
    wm->AddWidget(mAiForgeBtn);
    wm->AddWidget(mDailyBtn);
    wm->AddWidget(mDialogYesBtn);
    wm->AddWidget(mDialogNoBtn);
    wm->AddWidget(mDialogOkBtn);

    LayoutWidgets();

    // A run ends here (win/lose modal or pause menu -> 地图): fold it into the profile right
    // away so the cumulative totals and a daily clear survive quitting from the map. The
    // rollover is done inside Save(), and headless QA stays read-only without WBQA_SAVE.
    ProfileMgr::Inst().HarvestLevelStats();
    ProfileMgr::Inst().Save(mApp->mHeadless);
}

void MapScreen::LayoutWidgets() {
    if (!mPlayBtn) return;
    auto& db = MetaDB::Inst();
    const bool meow = MeowburgTheme::Inst().mEnabled;

    if (meow) {
        auto* fHdr = mRes->GetFont("FONT_MEOW_HDR");
        auto* fBtn = mRes->GetFont("FONT_MEOW_BTN");
        auto* fTxt = mRes->GetFont("FONT_MEOW_TXT");
        if (!fHdr) fHdr = mRes->GetFont("FONT_HEADER");
        if (!fBtn) fBtn = mRes->GetFont("FONT_BUTTON");
        if (!fTxt) fTxt = fBtn;

        Sexy::Color darkInk(66, 38, 16, 255);
        Sexy::Color hiInk(32, 16, 4, 255);
        auto styleBtn = [&](Sexy::ButtonWidget* b, const char* kind, Sexy::ImageFont* fnt, const std::u16string& lbl) {
            std::string k(kind);
            b->SetFont(fnt);
            b->mLabel = lbl;
            b->mButtonImage = mRes->GetImage("IMAGE_MEOW_BTN_" + k);
            b->mOverImage   = mRes->GetImage("IMAGE_MEOW_BTN_" + k + "_OVER");
            b->mDownImage   = mRes->GetImage("IMAGE_MEOW_BTN_" + k + "_DOWN");
            b->mTextOffsetY = -2;
            b->mFontScale = 1.0f;
            const bool isPrimaryCta = (k == "GREEN" || k == "AMBER");
            b->SetColor(Sexy::ButtonWidget::COLOR_LABEL,
                        isPrimaryCta ? Sexy::Color(255, 253, 246, 255) : darkInk);
            b->SetColor(Sexy::ButtonWidget::COLOR_LABEL_HILITE,
                        isPrimaryCta ? Sexy::Color(255, 255, 255, 255) : hiInk);
        };

        std::u16string playLbl = (mSelectedLevel < 32)
            ? (u"出发筑梦 · 第 " + AsciiU16(std::to_string(mSelectedLevel + 1)) + u" 关")
            : (u"出发挑战 · 番外 " + AsciiU16(std::to_string(mSelectedLevel - 31)));
        styleBtn(mPlayBtn, "GREEN", fHdr, playLbl);
        mPlayBtn->mFontScale = 0.86f;
        mPlayBtn->Resize((mWidth - 344) / 2, 682, 344, 68);
        mPlayBtn->mVisible = true;

        styleBtn(mMenuBtn, "CREAM", fBtn, u"< 返回首页");
        mMenuBtn->Resize(28, 18, 178, 52);
        mMenuBtn->mVisible = true;

        styleBtn(mAiForgeBtn, "AMBER", fBtn, u"   AI 随机新喵镇");
        mAiForgeBtn->Resize(mWidth - 442, 18, 204, 52);
        mAiForgeBtn->mFontScale = 0.88f;
        mAiForgeBtn->mVisible = true;

        // 每日喵镇 owns the top-right corner (198x52, 12px clear of the AI pill). The theme
        // toggle moves down beside the bottom CTA: a third top-bar pill pushed the centred
        // title below its 0.80 fitted floor at 4:3 (the title would spill out of its capsule).
        styleBtn(mDailyBtn, "CREAM", fBtn, u"每日喵镇");
        mDailyBtn->Resize(mWidth - 226, 18, 198, 52);
        mDailyBtn->mFontScale = 1.0f;
        mDailyBtn->mVisible = true;

        styleBtn(mThemeBtn, "CREAM", fTxt, u"切换：经典奇迹版");
        mThemeBtn->Resize(mWidth - 226, 690, 198, 52);
#if defined(__ANDROID__)
        mThemeBtn->mVisible = false;
#else
        mThemeBtn->mVisible = true;
#endif

        int dw = 186, dh = 54;
        styleBtn(mDialogYesBtn, "GREEN", fBtn, u"开始重玩");
        styleBtn(mDialogNoBtn,  "CREAM", fBtn, u"取消");
        styleBtn(mDialogOkBtn,  "GREEN", fBtn, u"知道了");
        mDialogYesBtn->Resize(mWidth / 2 - dw - 14, 448, dw, dh);
        mDialogNoBtn->Resize(mWidth / 2 + 14,       448, dw, dh);
        mDialogOkBtn->Resize(mWidth / 2 - dw / 2,   448, dw, dh);

        // Dim the background CTA pills while a modal owns the screen (they are already disabled
        // for input; without the tint the top bar and the bottom CTA stayed at full brightness
        // and the modal screen showed two equally loud green buttons).
        // The tint has to be *cleared* on the way out as well: Open/CloseDialogs both funnel
        // through LayoutWidgets(), and the old code only ever set mUseImageTint, so after
        // tapping 「取消」 the menu / theme / play pills stayed grey for the rest of the visit
        // (20:9 sweep: 0.45-0.53x of their idle brightness, permanent).
        // wb87/P2-1: this also repainted the labels to (126,118,102) on top of a 116/255 tint,
        // which left the cream-pill labels at 1.07-1.09:1 against their own capsule face
        // (measured, 4:3) - unreadable, and inconsistent with the home atlas modal, which only
        // tints the capsule and keeps the idle label colours (5.38:1). Adopt that same 口径:
        // tint 172/170/164 (identical to MainScreen::applyBgDim) and never touch the label
        // colour, so dimmed cream pills stay ~5.4:1 and green/amber CTAs ~9:1, well over the
        // 3:1 large-text floor. Brightening the label alone cannot work at the old tint:
        // (150,144,132) on the (114,108,95) face that 116/255 produces is still only 1.53:1.
        const bool dimBg = mShowConfirmDialog || mShowNoticeDialog;
        auto paintBgPill = [&](Sexy::ButtonWidget* b, bool primary) {
            if (!b) return;
            b->mUseImageTint = dimBg;
            b->mImageTint = Sexy::Color(172, 170, 164, 255);
            b->SetColor(Sexy::ButtonWidget::COLOR_LABEL,
                        primary ? Sexy::Color(255, 253, 246, 255) : darkInk);
            b->SetColor(Sexy::ButtonWidget::COLOR_LABEL_HILITE,
                        primary ? Sexy::Color(255, 255, 255, 255) : hiInk);
        };
        paintBgPill(mPlayBtn, true);
        paintBgPill(mAiForgeBtn, true);
        paintBgPill(mDailyBtn, false);
        paintBgPill(mMenuBtn, false);
        paintBgPill(mThemeBtn, false);
    } else {
        auto* hdrFont = mRes->GetFont("FONT_HEADER");
        auto* btnFont = mRes->GetFont("FONT_BUTTON");
        const auto& r28 = db.GetRect(0x28);
        const auto& r27 = db.GetRect(0x27);
        Sexy::Color cNorm(r28.mX, r28.mY, r28.mWidth, r28.mHeight);
        Sexy::Color cHi(r27.mX, r27.mY, r27.mWidth, r27.mHeight);

        mPlayBtn->SetFont(hdrFont);
        mPlayBtn->mLabel = db.GetStr(0xf7);
        mPlayBtn->mButtonImage = mRes->GetImage("IMAGE_MAP_BTN_NORMAL");
        mPlayBtn->mOverImage = mRes->GetImage("IMAGE_MAP_BTN_OVER");
        mPlayBtn->mDownImage = mRes->GetImage("IMAGE_MAP_BTN_DOWN");
        mPlayBtn->mTextOffsetY = -4;
        mPlayBtn->SetColor(Sexy::ButtonWidget::COLOR_LABEL, cNorm);
        mPlayBtn->SetColor(Sexy::ButtonWidget::COLOR_LABEL_HILITE, cHi);
        int pw = (int)std::round((mPlayBtn->mButtonImage ? mPlayBtn->mButtonImage->GetWidth() : 220) * 1.15f);
        int ph = (int)std::round((mPlayBtn->mButtonImage ? mPlayBtn->mButtonImage->GetHeight() : 70) * 1.15f);
        mPlayBtn->mFontScale = 1.15f;
        auto pt5a = db.GetPoint(0x5a);
        mPlayBtn->Resize((1024 - pw) / 2, pt5a.y - 6, pw, ph);
        mPlayBtn->mVisible = true;

        mMenuBtn->SetFont(btnFont);
        mMenuBtn->mLabel = db.GetStr(0xf8);
        mMenuBtn->mButtonImage = mRes->GetImage("IMAGE_DIALOG_BUTTON_NORMAL");
        mMenuBtn->mOverImage = mRes->GetImage("IMAGE_DIALOG_BUTTON_OVER");
        mMenuBtn->mDownImage = mRes->GetImage("IMAGE_DIALOG_BUTTON_DOWN");
        mMenuBtn->mTextOffsetY = -4;
        mMenuBtn->SetColor(Sexy::ButtonWidget::COLOR_LABEL, cNorm);
        mMenuBtn->SetColor(Sexy::ButtonWidget::COLOR_LABEL_HILITE, cHi);
        mMenuBtn->mFontScale = 1.22f;
        mMenuBtn->Resize((1024 - 204) / 2, 702, 204, 56);
        mMenuBtn->mVisible = true;

        auto styleDlg = [&](Sexy::ButtonWidget* b, const std::u16string& lbl, int x, int y, int w, int h) {
            b->SetFont(btnFont);
            b->mLabel = lbl;
            b->mButtonImage = mRes->GetImage("IMAGE_DIALOG_BUTTON_NORMAL");
            b->mOverImage = mRes->GetImage("IMAGE_DIALOG_BUTTON_OVER");
            b->mDownImage = mRes->GetImage("IMAGE_DIALOG_BUTTON_DOWN");
            b->mTextOffsetY = -4;
            b->mFontScale = 1.12f;
            b->SetColor(Sexy::ButtonWidget::COLOR_LABEL, cNorm);
            b->SetColor(Sexy::ButtonWidget::COLOR_LABEL_HILITE, cHi);
            b->Resize(x, y, w, h);
        };
        int mwBase = mMenuBtn->mButtonImage ? mMenuBtn->mButtonImage->GetWidth() : 160;
        int mhBase = mMenuBtn->mButtonImage ? mMenuBtn->mButtonImage->GetHeight() : 46;
        int dw = (int)std::round((float)mwBase * 1.16f);
        int dh = (int)std::round((float)mhBase * 1.16f);
        styleDlg(mDialogYesBtn, u"是",   512 - dw - 18, 490, dw, dh);
        styleDlg(mDialogNoBtn,  u"否",   512 + 18,      490, dw, dh);
        styleDlg(mDialogOkBtn,  u"确定", 512 - dw / 2,  490, dw, dh);

        styleDlg(mThemeBtn, u"切换：喵喵筑梦镇", 20, 16, 244, 50);
        if (auto* meowBtnFnt = mRes->GetFont("FONT_MEOW_BTN")) {
            mThemeBtn->SetFont(meowBtnFnt);
            mThemeBtn->mFontScale = 1.0f;
            mThemeBtn->mTextOffsetY = -2;
        }
        mThemeBtn->mVisible = true;
        mAiForgeBtn->mVisible = false;
        mDailyBtn->mVisible = false;
    }

    mDialogYesBtn->mVisible = mShowConfirmDialog;
    mDialogNoBtn->mVisible  = mShowConfirmDialog;
    mDialogOkBtn->mVisible  = mShowNoticeDialog;
}

void MapScreen::RemovedFromManager(Sexy::WidgetManager* wm) {
    Widget::RemovedFromManager(wm);
    if (mPlayBtn) wm->RemoveWidget(mPlayBtn);
    if (mMenuBtn) wm->RemoveWidget(mMenuBtn);
    if (mThemeBtn) wm->RemoveWidget(mThemeBtn);
    if (mAiForgeBtn) wm->RemoveWidget(mAiForgeBtn);
    if (mDailyBtn) wm->RemoveWidget(mDailyBtn);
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
    if (mThemeBtn) mThemeBtn->mDisabled = true;
    if (mAiForgeBtn) mAiForgeBtn->mDisabled = true;
    if (mDailyBtn) mDailyBtn->mDisabled = true;
    LayoutWidgets();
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
    if (mThemeBtn) mThemeBtn->mDisabled = true;
    if (mAiForgeBtn) mAiForgeBtn->mDisabled = true;
    if (mDailyBtn) mDailyBtn->mDisabled = true;
    LayoutWidgets();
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
    if (mThemeBtn) mThemeBtn->mDisabled = false;
    if (mAiForgeBtn) mAiForgeBtn->mDisabled = false;
    if (mDailyBtn) mDailyBtn->mDisabled = false;
    LayoutWidgets();
}

void MapScreen::Update() {
    if (MeowburgTheme::Inst().mEnabled) return;

    int tipLevel = (mShowConfirmDialog || mShowNoticeDialog) ? -1 : mHoveredLevel;
    if (tipLevel >= 32 && (tipLevel - 32) >= mUnlockedBonuses) tipLevel = -1;
    Renderer::Inst().UpdateMapTooltip(tipLevel, mMouseX, mMouseY);

    if (mShowConfirmDialog || mShowNoticeDialog) return;

    mPlayGlowAlpha += static_cast<int>(mPlayGlowDir * 3.0f);
    if (mPlayGlowAlpha >= 255) { mPlayGlowAlpha = 255; mPlayGlowDir = -1.0f; }
    else if (mPlayGlowAlpha <= 90) { mPlayGlowAlpha = 90; mPlayGlowDir = 1.0f; }
}

void MapScreen::UpdateF(float frac) {
    if (MeowburgTheme::Inst().mEnabled) {
        mSceneTime += frac * 0.01f;
        return;
    }
    UpdateAnimations(frac);
}

void MapScreen::UpdateAnimations(float frac) {
    auto& db = MetaDB::Inst();
    mHoverTime += frac;
    mSceneTime += frac;
    mShipTime += frac;

    float restOff = db.GetFloat(0x10a);
    float stepOff = db.GetFloat(0x107);
    float kBounce = db.GetFloat(0x108);
    float thrBounce = db.GetFloat(0x109);
    float ampBounce = db.GetFloat(0x10b);
    float freqBounce = db.GetFloat(0x10c);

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

    int active = ProfileMgr::Inst().GetCurrentActiveLevel();
    if (mHoveredLevel == active && !mShowConfirmDialog && !mShowNoticeDialog) {
        mActivePinTime = std::min(db.GetFloat(0x103), mActivePinTime + db.GetFloat(0x102) * frac);
    } else {
        mActivePinTime = std::max(0.0f, mActivePinTime - db.GetFloat(0x102) * frac);
    }
    auto fpt23 = db.GetFPoint(0x23);
    float rockAmp = static_cast<float>(fpt23.x) + mActivePinTime;
    mActivePinAngle = std::sin(mSceneTime * db.GetFloat(0x10d)) * rockAmp;

    mStarAngle[0] += 0.012f * frac;
    mStarAngle[1] -= 0.016f * frac;
    mStarAngle[2] += 0.020f * frac;
    for (int i = 0; i < 3; ++i) {
        mStarScale[i] = 0.05f * std::sin(mSceneTime * 0.04f + i * 2.1f);
    }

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
                mWindFlagWait = static_cast<float>(db.GetInt(9));
            } else {
                const int32_t* pauses = db.GetIntArray(10);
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

    mShipAngle = db.GetFloat(0x110) * std::sin(mShipTime * db.GetFloat(0x111));

    if (mUnlockedBonuses > 1) {
        int maxA = db.GetInt(8);
        mLightAlpha = (std::sin(mSceneTime * db.GetFloat(0xfa)) + 1.0f) * static_cast<float>(maxA) * 0.5f;
    }

    auto pt7b = db.GetPoint(0x7b);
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
    if (MeowburgTheme::Inst().mEnabled) return;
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
    if (mShowConfirmDialog || mShowNoticeDialog) return;

    if (MeowburgTheme::Inst().mEnabled) {
        // 1. Check Chapter Filter Tabs (y in [108, 166])
        int boardX = 28;
        int boardW = mWidth - 56;
        int tabGap = 8;
        int tabW = (boardW - 44 - tabGap * 7) / 8;
        int tabStartX = boardX + 22;
        if (y >= 106 && y <= 168) {
            for (int c = 0; c < 8; ++c) {
                int tx = tabStartX + c * (tabW + tabGap);
                if (x >= tx && x <= tx + tabW) {
                    mSelectedChapter = c;
                    mApp->mSoundMgr.PlaySound(mRes->GetSound("SOUND_UI_CLICK"));
                    return;
                }
            }
        }

        // 2. Check Level Cards in active chapter
        const auto& ch = kChapters[std::clamp(mSelectedChapter, 0, 7)];
        int nCards = ch.count;
        int cardGap = 16;
        int maxCardW = std::min(210, (boardW - 64 - cardGap * std::max(0, nCards - 1)) / std::max(1, nCards));
        int cardH = 268;
        int rowW = nCards * maxCardW + (nCards - 1) * cardGap;
        int rowX = boardX + (boardW - rowW) / 2;
        // Must match the centring used by the draw pass or clicks miss the cards.
        const int kCardsTop = 196;
        const int kCardsBottom = 600;
        int rowY = kCardsTop + ((kCardsBottom - kCardsTop) - cardH) / 2;
        if (rowY < kCardsTop) rowY = kCardsTop;
        int activeLvl = ProfileMgr::Inst().GetCurrentActiveLevel();

        if (y >= rowY && y <= rowY + cardH) {
            for (int k = 0; k < nCards; ++k) {
                int cx = rowX + k * (maxCardW + cardGap);
                if (x >= cx && x <= cx + maxCardW) {
                    int lvl = ch.firstLvl + k;
                    bool unlocked = mCheatEnabled ||
                        (lvl < 32 ? (lvl <= activeLvl) : ((lvl - 32) < mUnlockedBonuses));
                    if (!unlocked) {
                        mApp->mSoundMgr.PlaySound(mRes->GetSound("SOUND_UI_CLICK_BUTTON_BLOCKED"));
                        return;
                    }
                    mApp->mSoundMgr.PlaySound(mRes->GetSound("SOUND_UI_CLICK"));
                    if (mSelectedLevel == lvl) {
                        ProfileMgr::Inst().CancelDailyAttempt();
                        mApp->StartLevel(lvl, false);
                    } else {
                        mSelectedLevel = lvl;
                        LayoutWidgets();
                    }
                    return;
                }
            }
        }
        return;
    }

    UpdateHitTest(x, y);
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

bool MapScreen::KeyDown(int key) {
    static const int seq[6] = {'c', 'h', 'e', 'a', 't', 's'};
    int low = (key >= 'A' && key <= 'Z') ? (key + 32) : key;
    if (low == seq[mCheatIdx]) {
        ++mCheatIdx;
        if (mCheatIdx == 6) {
            mCheatIdx = 0;
            mCheatEnabled = !mCheatEnabled;
            mApp->mSoundMgr.PlaySound(mRes->GetSound(mCheatEnabled ? "SOUND_UI_CLICK" : "SOUND_UI_CLICK_BUTTON_BLOCKED"));
        }
        return true;
    } else {
        mCheatIdx = (low == 'c') ? 1 : 0;
    }

    if (mCheatEnabled && key >= '0' && key <= '7') {
        ProfileMgr::Inst().SetChapterProgress(key - '0');
        RefreshProgress();
        return true;
    }
    return false;
}

void MapScreen::ButtonDepress(int id) {
    // Any non-daily launch from the map abandons a pending daily attempt, so a later win in a
    // story / random AI level can never be credited as today's daily clear.
    if (id != kDailyBtnId) ProfileMgr::Inst().CancelDailyAttempt();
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
        if (MeowburgTheme::Inst().mEnabled) {
            mApp->StartLevel(mSelectedLevel, false);
            return;
        }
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
        ProfileMgr::Inst().mMeowburgTheme = MeowburgTheme::Inst().mEnabled;
        ProfileMgr::Inst().Save(mApp->mHeadless);
        mApp->ShowMapScreen();
    } else if (id == 71) {
        mApp->StartCustomAILevel();
    } else if (id == kDailyBtnId) {
        // Daily challenge: the local date is the seed, so every launch today opens the same
        // 喵镇. BeginDailyAttempt() is what lets ProfileMgr credit the clear and best time.
        const int seed = ProfileMgr::Inst().GetDailySeed();
        ProfileMgr::Inst().BeginDailyAttempt();
        mApp->StartCustomAILevel(seed);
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
        int bonusLvl = id - 5;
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
    const int32_t* alphas = db.GetIntArray(0x193);
    const float* offs = db.GetFloatArray(0x194);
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
        int off = db.GetInt(0x62);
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
    int off = db.GetInt(0x62);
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
            float sc = db.GetFloat(1);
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
                db.GetFloat(3), &src);
        }
    }
    if (auto* im = mRes->GetImage("IMAGE_MAP_ANIM_SHEEPS_01")) {
        g->DrawImageCel(im, p8[6].x, p8[6].y, static_cast<int>(mSheepFrame[0]) % im->GetCelCount());
    }
    if (auto* im = mRes->GetImage("IMAGE_MAP_ANIM_SHEEPS_02")) {
        g->DrawImageCel(im, p8[7].x, p8[7].y, static_cast<int>(mSheepFrame[1]) % im->GetCelCount());
    }
    if (auto* im = mRes->GetImage("IMAGE_MAP_SHIP")) {
        auto piv = db.GetFPoint(0x24);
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

void MapScreen::DrawMeowburgMap(Sexy::Graphics* g) {
    if (auto* tbg = mRes->GetImage("IMAGE_MEOW_TITLE_WIDE_BG")) {
        DrawMapAspectFill(g, tbg, mWidth, 768);
    } else if (auto* mbg = mRes->GetImage("IMAGE_MEOW_BG_MEADOW")) {
        DrawMapAspectFill(g, mbg, mWidth, 768);
    }

    auto* panel = mRes->GetImage("IMAGE_MEOW_PANEL_CREAM");
    auto* pill  = mRes->GetImage("IMAGE_MEOW_PILL_HUD");
    auto* slot  = mRes->GetImage("IMAGE_MEOW_CARD_SLOT");
    auto* btnGr = mRes->GetImage("IMAGE_MEOW_BTN_GREEN");
    auto* btnAm = mRes->GetImage("IMAGE_MEOW_BTN_AMBER");
    auto* btnCr = mRes->GetImage("IMAGE_MEOW_BTN_CREAM");
    auto* fHdr  = mRes->GetFont("FONT_MEOW_HDR");
    auto* fBtn  = mRes->GetFont("FONT_MEOW_BTN");
    auto* fTxt  = mRes->GetFont("FONT_MEOW_TXT");

    // Top-center title pill. The pill is 360 wide and centred on the screen, but the
    // right-hand button cluster occupies [mWidth-442, mWidth-28), so below ~1132px the
    // title slid underneath the "AI 随机喵镇" button. Shrink into the gap only when
    // the centred pill would collide, so wide layouts stay pixel-identical.
    int titleW = 360;
    int titleX = (mWidth - titleW) / 2;
    const int kTitleLeftLimit = 28 + 178 + 24;      // right edge of the back button + gap
    const int kTitleRightLimit = mWidth - 442 - 24; // left edge of the button cluster - gap
    if (titleX + titleW > kTitleRightLimit) {
        int avail = kTitleRightLimit - kTitleLeftLimit;
        titleW = std::min(titleW, avail);
        titleX = kTitleLeftLimit + (avail - titleW) / 2;
    }
    if (pill) DrawMapHorizontalPill(g, pill, Sexy::Rect(titleX, 14, titleW, 56));
    if (fHdr) {
        g->SetFont(fHdr);
        g->SetColor(Sexy::Color(70, 40, 16, 255));
        g->DrawFittedString(u"喵镇章节手账地图", titleX + 18, titleW - 36, 51, 0, 4, 0.80f);
    }

    // Main Cream Journal Map Board
    int boardX = 28;
    int boardY = 86;
    int boardW = mWidth - 56;
    int boardH = 582;
    if (panel) DrawMapNineSlice(g, panel, Sexy::Rect(boardX, boardY, boardW, boardH), 26);

    // 8 Chapter Filter Pills
    int tabGap = 8;
    int tabW = (boardW - 44 - tabGap * 7) / 8;
    int tabStartX = boardX + 22;
    // 4:3 squeezes tabW to 108px: the cream label fits at ~0.759 scale, its glyph cores
    // only carry ~63% ink, and the darkest-5% core washes to (113,100,88) = 5.2:1 on the
    // cream capsule, short of the 5.5:1 chapter-pill target. Only the 4:3 pills get the
    // pure-black ink below; 16:9/20:9 keep 32,16,4 and stay pixel-identical.
    const bool squeezedPill = (tabW <= 112);
    // Raising the fitted floor past the padded box pushes the label outwards; at 4:3 that
    // overhang is only ~2.4px per side and still clears the capsule's ~6px side inset.
    // Below tabW=104 it would eat through that inset, so those narrower pills keep 0.75.
    const bool raisePillFloor = squeezedPill && (tabW >= 104);
    for (int c = 0; c < 8; ++c) {
        int tx = tabStartX + c * (tabW + tabGap);
        bool sel = (c == mSelectedChapter);
        Sexy::Image* bg = sel ? btnAm : btnCr;
        if (bg) DrawMapHorizontalPill(g, bg, Sexy::Rect(tx, 108, tabW, 54));
        if (fTxt) {
            g->SetFont(fTxt);
            g->SetColor(sel ? Sexy::Color(255, 253, 246, 255)
                            : (squeezedPill ? Sexy::Color(0, 0, 0, 255) : Sexy::Color(32, 16, 4, 255)));
            // The amber capsule art carries a gold star on its left shoulder, so the selected
            // label starts further in; the cream pills keep the normal inset.
            const int lx = tx + (sel ? 24 : 8);
            const int lw = tabW - (sel ? 34 : 16);
            // 4:3: raising the fitted floor to 0.80 (the fit alone is ~0.759) adds the last
            // ink-strength step - 92.8px wide, still inside the capsule's 96px inner face
            // (measured ink columns stop ~2px short of the fill edge). Delivered cores:
            // 4:3 unselected 7.4-8.9:1; selected amber stays 0.68/white 6.6:1; narrow
            // (<104px) pills and 16:9/20:9 keep the 0.75 floor and their normal scale.
            g->DrawFittedString(kChapters[c].name, lx, lw, 141, 0, 2,
                                sel ? 0.68f : (raisePillFloor ? 0.80f : 0.75f));
        }
    }

    // Chapter subtitle & progress summary
    const auto& ch = kChapters[std::clamp(mSelectedChapter, 0, 7)];
    int activeLvl = ProfileMgr::Inst().GetCurrentActiveLevel();
    if (fBtn) {
        g->SetFont(fBtn);
        g->SetColor(Sexy::Color(86, 50, 22, 255));
        std::u16string sub = std::u16string(ch.name) + u"  —  点击卡片选择关卡（再次点击直接出发喵！）";
        g->DrawFittedString(sub, boardX + 40, boardW - 80, 206, 0, 4, 0.80f);
    }

    // Level Cards inside selected chapter
    int nCards = ch.count;
    int cardGap = 16;
    int cardW = std::min(210, (boardW - 64 - cardGap * std::max(0, nCards - 1)) / std::max(1, nCards));
    int cardH = 268;
    int rowW = nCards * cardW + (nCards - 1) * cardGap;
    int rowX = boardX + (boardW - rowW) / 2;
    // Centre the card row in the band between the chapter tabs and the footer hint.
    // It used to be pinned at y=232, which left ~135px of dead space above the footer
    // on every chapter and made the board look half-filled.
    const int kCardsTop = 196;    // below the chapter tab row
    const int kCardsBottom = 600; // above the footer hint line
    int rowY = kCardsTop + ((kCardsBottom - kCardsTop) - cardH) / 2;
    if (rowY < kCardsTop) rowY = kCardsTop;

    const char* houseCycle[6] = {
        "IMAGE_MEOW_HOUSE_1", "IMAGE_MEOW_HOUSE_2", "IMAGE_MEOW_HOUSE_3",
        "IMAGE_MEOW_HOUSE_4", "IMAGE_MEOW_HOUSE_5", "IMAGE_MEOW_SHOP_SPECIAL"
    };

    for (int k = 0; k < nCards; ++k) {
        int lvl = ch.firstLvl + k;
        int cx = rowX + k * (cardW + cardGap);
        int st = ProfileMgr::Inst().mLevelStatus[lvl];
        bool unlocked = mCheatEnabled || (lvl < 32 ? (lvl <= activeLvl) : ((lvl - 32) < mUnlockedBonuses));
        bool isSel = (lvl == mSelectedLevel);

        if (isSel && btnGr) {
            DrawMapNineSlice(g, btnGr, Sexy::Rect(cx - 5, rowY - 5, cardW + 10, cardH + 10), 20);
        }
        if (slot) {
            if (!unlocked) {
                g->SetColorizeImages(true);
                g->SetColor(Sexy::Color(215, 208, 196, 230));
            }
            DrawMapNineSlice(g, slot, Sexy::Rect(cx, rowY, cardW, cardH), 18);
            g->SetColorizeImages(false);
        }

        // Level title
        if (fBtn) {
            g->SetFont(fBtn);
            // Locked card titles were 135,118,102 on the dimmed card face (208,198,180):
            // only 2.6:1 true contrast (the delivery audit read 3.84:1) at 12-13px, below the
            // 4.5:1 small-text floor. A darker cocoa 88,70,54 reaches ~5.3:1 on that face
            // while staying clearly lighter/warmer than the unlocked 68,38,16 title, so a
            // locked card still reads as the "quieter" one.
            g->SetColor(unlocked ? Sexy::Color(68, 38, 16, 255) : Sexy::Color(88, 70, 54, 255));
            std::u16string lTitle = (lvl < 32)
                ? (u"第 " + AsciiU16(std::to_string(lvl + 1)) + u" 关")
                : (u"番外 " + AsciiU16(std::to_string(lvl - 31)));
            g->DrawFittedString(lTitle, cx + 10, cardW - 20, rowY + 38, 0, 4, 0.80f);
        }

        // House illustration inside card
        if (auto* hImg = mRes->GetImage(houseCycle[lvl % 6])) {
            int hs = std::min(cardW - 36, 132);
            int hx = cx + (cardW - hs) / 2;
            int hy = rowY + 52;
            if (!unlocked) {
                g->SetColorizeImages(true);
                g->SetColor(Sexy::Color(150, 145, 138, 165));
            }
            g->DrawImageStretched(hImg, Sexy::Rect(hx, hy, hs, hs), Sexy::Rect(0, 0, hImg->mWidth, hImg->mHeight));
            g->SetColorizeImages(false);
        }

        // Status badge pill at bottom of card
        Sexy::Rect badgeR(cx + 16, rowY + cardH - 56, cardW - 32, 38);
        std::u16string badgeTxt = u"未解锁";
        Sexy::Image* badgeBg = btnCr;
        bool readyBadge = false;
        if (st == 2) {
            badgeTxt = u"★ 金爪通关";
            badgeBg = btnAm;
        } else if (st == 1) {
            badgeTxt = u"☆ 顺利过关";
            badgeBg = btnGr;
        } else if (unlocked) {
            badgeTxt = u"可出发";
            // M5 P2-5：原来「可出发」与底部「出发筑梦」两块森林绿实底胶囊并列，一屏两个主 CTA，
            // 主次难分。状态徽章降为 cream 底、只用深森林绿文字保留语义，把唯一的森林绿
            // 实底留给底部主按钮。
            badgeBg = btnCr;
            readyBadge = true;
        }
        if (badgeBg) DrawMapHorizontalPill(g, badgeBg, badgeR);
        if (fTxt) {
            g->SetFont(fTxt);
            // The locked variant used to share one grey-brown ink (130,112,96) for both the
            // "未解锁" label and the pill; measured on the delivered 4:3 render that is
            // 3.79:1 against the cream capsule (ideal for that RGB would be 4.32:1), below the
            // 4.5:1 small-text floor that the accessibility rule in the mobile design skill
            // asks for - the label is the only thing that tells you the card is locked. Darken
            // it to (108,88,70) = 6.1:1 ideal / ~5.4:1 as rendered, still visibly softer than
            // the card title ink (68,38,16) so "locked" keeps reading as "quieter".
            // cream 底两态：未解锁用灰褐 (108,88,70)，可出发用深森林绿 (20,100,60)
            // （对奶油纸面实测 ≥6:1，且不再是一块绿色实底）。
            g->SetColor((badgeBg != btnCr) ? Sexy::Color(255, 253, 246, 255)
                                           : (readyBadge ? Sexy::Color(20, 100, 60, 255)
                                                         : Sexy::Color(108, 88, 70, 255)));
            g->DrawFittedString(badgeTxt, badgeR.mX + 8, badgeR.mWidth - 16, badgeR.mY + 24, 0, 2, 0.72f);
        }
    }

    // Cozy bottom tip strip inside board
    if (fTxt) {
        g->SetFont(fTxt);
        g->SetColor(Sexy::Color(116, 74, 38, 255));
        int cleared = 0, golds = 0;
        for (int i = 0; i < 39; ++i) {
            if (ProfileMgr::Inst().mLevelStatus[i] > 0) ++cleared;
            if (ProfileMgr::Inst().mLevelStatus[i] == 2) ++golds;
        }
        std::u16string summary = u"累计通关：" + AsciiU16(std::to_string(cleared)) +
            u" / 39 关  ·  金爪奖章：" + AsciiU16(std::to_string(golds)) +
            u" 枚  ·  想玩全新地图可点右上角【AI 随机新喵镇】喵！";
        g->DrawFittedString(summary, boardX + 36, boardW - 72, boardY + boardH - 26, 0, 4, 0.75f);
    }
}

void MapScreen::Draw(Sexy::Graphics* g) {
    if (MeowburgTheme::Inst().mEnabled) {
        DrawMeowburgMap(g);
        if (mShowConfirmDialog || mShowNoticeDialog) {
            DrawModalDialog(g);
        }
        return;
    }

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
    g->SetColor(Sexy::Color(0, 0, 0, 145));
    g->FillRect(Sexy::Rect(0, 0, mWidth, 768));

    if (MeowburgTheme::Inst().mEnabled) {
        int bw = 460, bh = 280;
        int bx = (mWidth - bw) / 2;
        int by = 250;
        if (auto* panel = mRes->GetImage("IMAGE_MEOW_PANEL_CREAM")) {
            // Two passes: the ~88% alpha paper let the chapter cards ghost through the modal.
            DrawMapNineSlice(g, panel, Sexy::Rect(bx, by, bw, bh), 24);
            DrawMapNineSlice(g, panel, Sexy::Rect(bx, by, bw, bh), 24);
        }
        if (auto* fHdr = mRes->GetFont("FONT_MEOW_HDR")) {
            g->SetFont(fHdr);
            g->SetColor(Sexy::Color(70, 40, 16, 255));
            g->DrawFittedString(mShowConfirmDialog ? u"重温本关喵？" : u"提示", bx + 24, bw - 48, by + 56, 0, 4, 0.85f);
        }
        if (auto* fBtn = mRes->GetFont("FONT_MEOW_BTN")) {
            g->SetFont(fBtn);
            g->SetColor(Sexy::Color(92, 54, 24, 255));
            std::u16string msg = mShowConfirmDialog ? u"要重新挑战这一关刷新金爪纪录吗？" : mNoticeText;
            g->WriteWordWrapped(Sexy::Rect(bx + 36, by + 96, bw - 72, 100), msg, 28, 0);
        }
        return;
    }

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
    if (MeowburgTheme::Inst().mEnabled) return;
    if (mShowConfirmDialog || mShowNoticeDialog) return;
    Renderer::Inst().DrawMapLevelTooltip(g);
}

} // namespace Game

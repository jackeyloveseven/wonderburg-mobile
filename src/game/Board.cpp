#include "game/Board.h"
#include "game/WonderburgApp.h"
#include "game/MeowburgTheme.h"
#include "game/ProfileMgr.h"
#include "game/Renderer.h"
#include "game/MetaDB.h"
#include "sexy/Widget.h"
#include "sexy/ResourceManager.h"
#include "sexy/SoundManager.h"
#include <SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace Game {

namespace {

// 背景画布的真实边界（MeowburgTheme::DrawChapterBackdrop / DrawWorld 的硬坐标）：
// 天空与地面都横铺 x=-360..1384，天空从 y=-96 起，地面贴图到 y=784（784..840 只剩一条平色）。
// 「任何缩放比下不许露黑边/天空底缝」= 相机永远待在这个盒子内；它同时给出对称余光，
// 双指锚点与惯性橡皮筋只能吃这块余光，绝不吃到画布外。
constexpr float kArtL = -360.0f;
constexpr float kArtR = 1384.0f;
constexpr float kArtT = -96.0f;
constexpr float kArtB = 784.0f;

// 经典主题（--classic / 设置里关掉 meow）的世界画布 = assets/Images/Episodes/BG_01.jpg 的真实
// 尺寸 1024x630（BG_02..BG_39 同尺寸）。来源：Renderer::DrawBoardWorld 在世界坐标 (0,0) 原样
// 绘制这张图 —— BoardRenderer.cpp:599-601 的 g->DrawImage(bg, 0, 0)，不缩放、不铺满视口，
// 所以画布边界 = 图片像素边界，而不是 meow 的 kArt*（-360..1384 / -96..784）。
// 相机边界与 MinZoomNoGap 都必须按主题取画布：classic 若误用 kArt*，拖拽/滑行/双指会把相机
// 推出这张图外（左侧 348、上方 84、下方 142 世界像素的纯黑，4:3 zoom 1 起步即露边）。
// ★换背景图，或改 DrawImage 的尺寸/缩放/锚点时，必须同步这四个常量。★
constexpr float kClassicArtL = 0.0f;
constexpr float kClassicArtT = 0.0f;
constexpr float kClassicArtR = 1024.0f;
constexpr float kClassicArtB = 630.0f;

enum BoardBtnId {
    BTN_MENU = 0,
    BTN_TAB_GOALS = 1,
    BTN_TAB_SPELLS = 2,
    BTN_TAB_MATERIALS = 3,
    BTN_TAB_BLUEPRINTS = 4,
    BTN_HIRE_1 = 5,
    BTN_HIRE_2 = 6,
    BTN_HIRE_3 = 7,
    BTN_SPELL_1 = 8,
    BTN_SPELL_2 = 9,
    BTN_SPELL_3 = 10,
    BTN_MAT_BASE = 11,      // 11..16
    BTN_BP_BASE = 17,       // 17..35
    BTN_PLOT_SELL_ROOT = 40,
    BTN_PLOT_HOUSES = 41,
    BTN_PLOT_SPECIAL = 42,
    BTN_PLOT_BACK = 43,
    BTN_BUILD_BASE = 100,   // 100 + bldgType
    BTN_ACT_SELL = 60,
    BTN_ACT_UPGRADE = 61,
    BTN_ACT_REPAIR = 62,
    BTN_ACT_UNCURSE = 63,
    BTN_ACT_DEMOLISH = 64,
    BTN_ACT_REINFORCE = 65,
    BTN_ACT_PROTECT = 66,
    BTN_ACT_PERMIT = 67,
    BTN_BUY_PLOT = 68,
    BTN_ACT_ACCEPT_OFFER = 69,
    BTN_ACT_DECLINE_OFFER = 70,
    BTN_CANCEL_ORDER = 71,
    BTN_SKIP_TUTORIAL = 0x47,
    BTN_MODAL_1 = 80,
    BTN_MODAL_2 = 81,
    BTN_MODAL_3 = 82,
    BTN_SPEED_TOGGLE = 90,
    BTN_ZOOM_TOGGLE = 91,
    BTN_QUICK_ACT = 92,
    BTN_AI_BUTLER = 93,
};

static std::u16string AsciiU16(const std::string& s) {
    std::u16string out;
    out.reserve(s.size());
    for (unsigned char c : s) out.push_back((char16_t)c);
    return out;
}

static std::u16string ReplaceFirstU16(std::u16string s, const std::u16string& pat, const std::u16string& val) {
    size_t pos = s.find(pat);
    if (pos != std::u16string::npos) s.replace(pos, pat.size(), val);
    return s;
}

// Classic 4:3 keeps 36-38px pill art but must expose a >=52px touch target (M5 P1-2).
// The widget rect is the hit box; Draw() paints the original-size art anchored at the
// widget's top-left, so enlarging Resize()/mHeight never stretches the visible pill.
class HitExpandButton : public Sexy::ButtonWidget {
public:
    HitExpandButton(int id, Sexy::ButtonListener* lst) : Sexy::ButtonWidget(id, lst) {}
    void Draw(Sexy::Graphics* g) override {
        if (!mKeepVisual || mVisualW <= 0 || mVisualH <= 0) {
            Sexy::ButtonWidget::Draw(g);
            return;
        }
        const int w = mWidth, h = mHeight;
        mWidth = mVisualW;
        mHeight = mVisualH;
        Sexy::ButtonWidget::Draw(g);
        mWidth = w;
        mHeight = h;
    }
    bool mKeepVisual = false;
    int mVisualW = 0;
    int mVisualH = 0;
};

static void KeepButtonVisual(Sexy::ButtonWidget* b) {
    if (auto* hb = dynamic_cast<HitExpandButton*>(b)) hb->mKeepVisual = true;
}

static Sexy::ButtonWidget* MakeStyledBtn(int id, Sexy::ButtonListener* lst, Sexy::ImageFont* fnt,
                                         const std::u16string& label, Sexy::Image* norm,
                                         Sexy::Image* over, Sexy::Image* down, bool darkInk = false) {
    auto* b = new HitExpandButton(id, lst);
    b->SetFont(fnt);
    b->mLabel = label;
    b->mButtonImage = norm;
    b->mOverImage = over ? over : norm;
    b->mDownImage = down ? down : norm;
    b->mFrameNoDraw = false;
    if (darkInk) {
        b->SetColor(Sexy::ButtonWidget::COLOR_LABEL, Sexy::Color(66, 38, 16, 255));
        b->SetColor(Sexy::ButtonWidget::COLOR_LABEL_HILITE, Sexy::Color(118, 56, 14, 255));
    } else {
        b->SetColor(Sexy::ButtonWidget::COLOR_LABEL, Sexy::Color::White);
        b->SetColor(Sexy::ButtonWidget::COLOR_LABEL_HILITE, Sexy::Color(255, 255, 190));
    }
    if (norm) {
        b->Resize(0, 0, norm->GetCelWidth(), norm->GetCelHeight());
        b->mVisualW = norm->GetCelWidth();
        b->mVisualH = norm->GetCelHeight();
    }
    return b;
}

// Meowburg 主题在 4:3（1024 逻辑宽）上也走宽屏 HUD 排版，所以 "meow 开启" 与
// "mWidth >= 1180" 合成同一个判断：Board.cpp 里所有 meow 宽屏/窄屏的取舍只认这一处。
// 【恢复 meow 的 4:3 窄屏排版】只改本函数（去掉 mEnabled 项即回到纯比例判断），
// 再按 LayoutHudWidgets() 里 "meow-narrow 恢复点" 注释补回 3 处尺寸覆盖。
inline bool IsMeowWideHud(const Board& b) {
    return MeowburgTheme::Inst().mEnabled || b.IsWideLayout();
}

} // namespace

// --- Mission 2 · Part 2 feedback chain: 视觉特效接口（定义在 BoardRenderer.cpp，纯视觉）------
void FxReset();
void FxUpdateVisual(float realDt);
void FxHitStop(float sec);
void FxSpawnRentCoins(float sx, float sy, int n);
void FxSpawnBuildDebris(float wx, float wy, bool upgraded);
void FxSpawnUncurseHalo(float wx, float wy);
void FxStartPlotLanding(int plotIdx);
float FxPlotLiftPx(int plotIdx);
void FxDrawWorldFx(Sexy::Graphics* g, Sexy::ResourceManager* res);
void FxDrawOverlayFx(Sexy::Graphics* g, Sexy::ResourceManager* res);
float FxCapsulePulseScale();
float FxCapsuleHighlight();
void FxRecordCapsuleScreen(const Sexy::Graphics* g, float lx, float ly, float lw, float lh);
std::string FxQaSummary();

namespace {
// 事件检测快照：只读 GameLogic（每帧 gl.Update 之前抓，之后做 diff），绝不回写模拟状态。
constexpr int kFxPrevCap = 32;
struct FxPrevPlot {
    int bldg = 0;
    int up = 0;
    bool cursed = false;
};
FxPrevPlot sFxPrev[kFxPrevCap];
float sFxPrevRent = 0.0f;
bool sFxPrevValid = false;
bool sFxCanDiff = false;

// WB_FXLOG=1 时把每次特效触发/池占用打到 stdout（验收量化用，默认静默、不影响像素）
bool FxLogOn() {
    static int s = -1;
    if (s < 0) s = (std::getenv("WB_FXLOG") != nullptr) ? 1 : 0;
    return s == 1;
}

void FxPrevReset() {
    sFxPrevRent = 0.0f;
    sFxPrevValid = false;
    sFxCanDiff = false;
    for (int i = 0; i < kFxPrevCap; ++i) sFxPrev[i] = FxPrevPlot();
    FxReset();
}

void FxSnapshotPrev(const GameLogic& gl) {
    const int n = std::min((int)gl.mPlots.size(), kFxPrevCap);
    for (int i = 0; i < n; ++i) {
        sFxPrev[i].bldg = gl.mPlots[i].buildingType;
        sFxPrev[i].up = gl.mPlots[i].upgradeLevel;
        sFxPrev[i].cursed = gl.mPlots[i].isCursed;
    }
    sFxPrevRent = gl.mRentProgress;
    sFxCanDiff = sFxPrevValid;
    sFxPrevValid = true;
}
} // namespace

Board::Board(WonderburgApp* app, int levelIdx, bool skipTutorial, const LevelConfig* customCfg)
    : mApp(app), mIsCustomCfg(customCfg != nullptr), mSkipTutorialOnLaunch(skipTutorial) {
    Resize(0, 0, mApp ? mApp->mLogicalW : 1024, 768);

    GameLogic::Inst().mPlaySfx = [this](const std::string& id) {
        if (!mApp) return;
        int sid = mApp->mResourceMgr.GetSound(id);
        if (sid >= 0) mApp->mSoundMgr.PlaySound(sid);
    };
    if (customCfg) {
        mLaunchConfig = *customCfg;
        mLaunchCustomTitle = MeowburgTheme::Inst().mCustomLevelTitle;
        GameLogic::Inst().InitWithConfig(*customCfg, true);
    } else {
        GameLogic::Inst().InitLevel(levelIdx, skipTutorial);
        mLaunchConfig = GameLogic::Inst().mConfig;
    }
    MeowburgTheme::Inst().ResetLevelRuntime();
    FxPrevReset();   // Mission 2 · Part 2：新关 = 清空视觉特效池与事件快照

    auto* res = (&mApp->mResourceMgr);
    const auto& db = MetaDB::Inst();
    const bool meow = MeowburgTheme::Inst().mEnabled;
    auto* fntLbl = meow ? res->GetFont("FONT_MEOW_TXT") : res->GetFont("FONT_LABEL");
    auto* fntBtn = meow ? res->GetFont("FONT_MEOW_BTN") : res->GetFont("FONT_BUTTON");
    if (!fntLbl) fntLbl = res->GetFont("FONT_LABEL");
    if (!fntBtn) fntBtn = res->GetFont("FONT_BUTTON");

    int initSpd = mApp ? std::clamp(mApp->mGameSpeedMul, 1, 3) : 1;
    std::u16string initSpdLbl = (initSpd == 1) ? u"1x 速度" : (initSpd == 2 ? u"2x 加速" : u"3x 极速");

    if (meow) {
        Sexy::Image* cN = res->GetImage("IMAGE_MEOW_BTN_CREAM");
        Sexy::Image* cO = res->GetImage("IMAGE_MEOW_BTN_CREAM_OVER");
        Sexy::Image* cD = res->GetImage("IMAGE_MEOW_BTN_CREAM_DOWN");
        Sexy::Image* gN = res->GetImage("IMAGE_MEOW_BTN_GREEN");
        Sexy::Image* gO = res->GetImage("IMAGE_MEOW_BTN_GREEN_OVER");
        Sexy::Image* gD = res->GetImage("IMAGE_MEOW_BTN_GREEN_DOWN");
        Sexy::Image* aN = res->GetImage("IMAGE_MEOW_BTN_AMBER");
        Sexy::Image* aO = res->GetImage("IMAGE_MEOW_BTN_AMBER_OVER");
        Sexy::Image* aD = res->GetImage("IMAGE_MEOW_BTN_AMBER_DOWN");
        Sexy::Image* cardImg = res->GetImage("IMAGE_MEOW_CARD_SLOT");

        mMenuBtn = MakeStyledBtn(BTN_MENU, this, fntBtn, u"暂停菜单", cN, cO, cD, true);
        mSkipTutBtn = MakeStyledBtn(BTN_SKIP_TUTORIAL, this, fntBtn, u"跳过教学", aN, aO, aD, true);
        // Midnight-teal pill + coffee ink measured 1.29:1; every other teal pill uses cream ink.
        mSkipTutBtn->SetColor(Sexy::ButtonWidget::COLOR_LABEL, Sexy::Color(255, 253, 246, 255));
        mSkipTutBtn->SetColor(Sexy::ButtonWidget::COLOR_LABEL_HILITE, Sexy::Color(255, 255, 255, 255));
        mSkipTutBtn->mVisible = GameLogic::Inst().mTutorial.active;

        mZoomBtn = MakeStyledBtn(BTN_ZOOM_TOGGLE, this, fntBtn, u"全景视野", cN, cO, cD, true);
        mSpeedBtn = MakeStyledBtn(BTN_SPEED_TOGGLE, this, fntBtn, initSpdLbl, cN, cO, cD, true);

        mQuickActBtn = MakeStyledBtn(BTN_QUICK_ACT, this, fntBtn, u"", gN, gO, gD, true);
        // Coloured CTA pill: white ink (the darkInk flag left coffee text on dark green at
        // roughly 2.3:1 contrast).
        mQuickActBtn->SetColor(Sexy::ButtonWidget::COLOR_LABEL, Sexy::Color(255, 253, 246, 255));
        mQuickActBtn->SetColor(Sexy::ButtonWidget::COLOR_LABEL_HILITE, Sexy::Color(255, 255, 255, 255));
        mQuickActBtn->mVisible = false;

        mAiButlerBtn = MakeStyledBtn(BTN_AI_BUTLER, this, fntBtn,
                                     MeowburgTheme::Inst().mAIButlerEnabled ? u"    AI 代管中" : u"    AI 喵管家",
                                     MeowburgTheme::Inst().mAIButlerEnabled ? gN : aN,
                                     MeowburgTheme::Inst().mAIButlerEnabled ? gO : aO,
                                     MeowburgTheme::Inst().mAIButlerEnabled ? gD : aD, true);
        mAiButlerBtn->SetColor(Sexy::ButtonWidget::COLOR_LABEL, Sexy::Color(255, 253, 246, 255));
        mAiButlerBtn->SetColor(Sexy::ButtonWidget::COLOR_LABEL_HILITE, Sexy::Color(255, 255, 255, 255));
        mAiButlerBtn->mVisible = true;

        for (int i = 0; i < 4; ++i) {
            mTabBtns[i] = MakeStyledBtn(BTN_TAB_GOALS + i, this, fntLbl, u"", cardImg, cardImg, cardImg, true);
            mTabBtns[i]->Resize(12, 16 + i * 136, 124, 122);
            if (i == 3 && GameLogic::Inst().mConfig.levelIdx == 0) {
                mTabBtns[i]->mVisible = false;
            }
        }

        for (int i = 0; i < 3; ++i) {
            mModalBtns[i] = MakeStyledBtn(BTN_MODAL_1 + i, this, fntBtn, u"",
                                          (i == 0) ? gN : cN, (i == 0) ? gO : cO, (i == 0) ? gD : cD, true);
            if (i == 0) {
                mModalBtns[i]->SetColor(Sexy::ButtonWidget::COLOR_LABEL, Sexy::Color(255, 253, 246, 255));
                mModalBtns[i]->SetColor(Sexy::ButtonWidget::COLOR_LABEL_HILITE, Sexy::Color(255, 255, 255, 255));
            }
            mModalBtns[i]->mVisible = false;
        }
    } else {
        // Menu button seated inside bottom-right AVATAR_HOLDER lower silver cutout (0-px match at 871, 695)
        mMenuBtn = MakeStyledBtn(BTN_MENU, this, fntLbl, db.GetStr(0xd3),
                                 res->GetImage("IMAGE_MENU_BUTTON"),
                                 res->GetImage("IMAGE_MENU_BUTTON_OVER"),
                                 res->GetImage("IMAGE_MENU_BUTTON_DOWN"));
        mMenuBtn->Resize(871, 695, mMenuBtn->mWidth, mMenuBtn->mHeight);
        mMenuBtn->mTextOffsetY = -4;

        // Skip tutorial button cleanly below bottom-right of tutorial box
        mSkipTutBtn = MakeStyledBtn(BTN_SKIP_TUTORIAL, this, fntBtn, db.GetStr(0xd4),
                                    res->GetImage("IMAGE_DIALOG_BUTTON_NORMAL"),
                                    res->GetImage("IMAGE_DIALOG_BUTTON_OVER"),
                                    res->GetImage("IMAGE_DIALOG_BUTTON_DOWN"));
        mSkipTutBtn->Resize(534, 540, mSkipTutBtn->mWidth, mSkipTutBtn->mHeight);
        mSkipTutBtn->mVisible = GameLogic::Inst().mTutorial.active;

        // Zoom & Speed & Quick-Action buttons for mobile usability
        mZoomBtn = MakeStyledBtn(BTN_ZOOM_TOGGLE, this, fntBtn, u"视野: 大",
                                 res->GetImage("IMAGE_DIALOG_BUTTON_NORMAL"),
                                 res->GetImage("IMAGE_DIALOG_BUTTON_OVER"),
                                 res->GetImage("IMAGE_DIALOG_BUTTON_DOWN"));
        mZoomBtn->mTextOffsetY = -3;

        mSpeedBtn = MakeStyledBtn(BTN_SPEED_TOGGLE, this, fntBtn, initSpdLbl,
                                  res->GetImage("IMAGE_DIALOG_BUTTON_NORMAL"),
                                  res->GetImage("IMAGE_DIALOG_BUTTON_OVER"),
                                  res->GetImage("IMAGE_DIALOG_BUTTON_DOWN"));
        mSpeedBtn->mTextOffsetY = -3;

        mQuickActBtn = MakeStyledBtn(BTN_QUICK_ACT, this, fntBtn, u"",
                                     res->GetImage("IMAGE_DIALOG_BUTTON_NORMAL"),
                                     res->GetImage("IMAGE_DIALOG_BUTTON_OVER"),
                                     res->GetImage("IMAGE_DIALOG_BUTTON_DOWN"));
        mQuickActBtn->mTextOffsetY = -3;
        mQuickActBtn->mVisible = false;

        mAiButlerBtn = MakeStyledBtn(BTN_AI_BUTLER, this, fntBtn, u"AI 管家",
                                     res->GetImage("IMAGE_DIALOG_BUTTON_NORMAL"),
                                     res->GetImage("IMAGE_DIALOG_BUTTON_OVER"),
                                     res->GetImage("IMAGE_DIALOG_BUTTON_DOWN"));
        mAiButlerBtn->mTextOffsetY = -3;
        mAiButlerBtn->mVisible = false;

        // 4 Tab flags on bottom-left (exact X from MetaDB slice 0x18: 20, 102, 186, 268)
        const char* tabIds[4] = {
            "IMAGE_BTNTAB_MG", "IMAGE_BTNTAB_SPELLS", "IMAGE_BTNTAB_MATERIALS", "IMAGE_BTNTAB_BLUEPRINTS"
        };
        const int tabX[4] = {20, 102, 186, 268};
        for (int i = 0; i < 4; ++i) {
            Sexy::Image* img = res->GetImage(tabIds[i]);
            mTabBtns[i] = MakeStyledBtn(BTN_TAB_GOALS + i, this, fntLbl, u"", img, img, img);
            mTabBtns[i]->Resize(tabX[i], 550, img ? img->mWidth : 84, img ? img->mHeight : 100);
            if (i == 3 && GameLogic::Inst().mConfig.levelIdx == 0) {
                mTabBtns[i]->mVisible = false;
            }
        }

        // Modal buttons
        for (int i = 0; i < 3; ++i) {
            mModalBtns[i] = MakeStyledBtn(BTN_MODAL_1 + i, this, fntBtn, u"",
                                          res->GetImage("IMAGE_DIALOG_BUTTON_NORMAL"),
                                          res->GetImage("IMAGE_DIALOG_BUTTON_OVER"),
                                          res->GetImage("IMAGE_DIALOG_BUTTON_DOWN"));
            mModalBtns[i]->mVisible = false;
        }
    }

    SetZoomMode(0, true);
    if (!(IsWideLayout() && meow)) {
        const auto& gl = GameLogic::Inst();
        float fx = 512.0f, fy = 250.0f;
        for (const auto& p : gl.mPlots) {
            if (p.isOwned) { fx = p.pos.x + 128.0f; fy = p.pos.y + 128.0f; break; }
        }
        FocusWorldPoint(fx, fy, true);
    }

    LayoutHudWidgets();
    UpdateTabPositions();
    RebuildActionButtons();

    GameLogic::Inst().PlaySfx("SOUND_UI_GAMEENTRY");
    mApp->mSoundMgr.PlayMusic(LevelConfig::GetMusicForLevel(levelIdx), true);
}

Board::~Board() {
    GameLogic::Inst().mPlaySfx = nullptr;
    ClearActionButtons();
    delete mMenuBtn;
    delete mSkipTutBtn;
    delete mZoomBtn;
    delete mSpeedBtn;
    delete mQuickActBtn;
    delete mAiButlerBtn;
    for (auto* b : mTabBtns) delete b;
    for (auto* b : mModalBtns) delete b;
}

void Board::ClearActionButtons() {
    if (mWidgetManager) {
        for (auto& a : mActionBtns) {
            if (a.btn) mWidgetManager->RemoveWidget(a.btn);
        }
    }
    for (auto& a : mActionBtns) delete a.btn;
    mActionBtns.clear();
}

void Board::AddedToManager(Sexy::WidgetManager* wm) {
    Widget::AddedToManager(wm);
    for (auto* b : mTabBtns) if (b) wm->AddWidget(b);
    if (mMenuBtn) wm->AddWidget(mMenuBtn);
    if (mSkipTutBtn) wm->AddWidget(mSkipTutBtn);
    if (mZoomBtn) wm->AddWidget(mZoomBtn);
    if (mSpeedBtn) wm->AddWidget(mSpeedBtn);
    if (mQuickActBtn) wm->AddWidget(mQuickActBtn);
    if (mAiButlerBtn) wm->AddWidget(mAiButlerBtn);
    for (auto& a : mActionBtns) if (a.btn) wm->AddWidget(a.btn);
    for (auto* b : mModalBtns) if (b) wm->AddWidget(b);
}

void Board::RemovedFromManager(Sexy::WidgetManager* wm) {
    Widget::RemovedFromManager(wm);
    for (auto* b : mTabBtns) if (b) wm->RemoveWidget(b);
    if (mMenuBtn) wm->RemoveWidget(mMenuBtn);
    if (mSkipTutBtn) wm->RemoveWidget(mSkipTutBtn);
    if (mZoomBtn) wm->RemoveWidget(mZoomBtn);
    if (mSpeedBtn) wm->RemoveWidget(mSpeedBtn);
    if (mQuickActBtn) wm->RemoveWidget(mQuickActBtn);
    if (mAiButlerBtn) wm->RemoveWidget(mAiButlerBtn);
    for (auto& a : mActionBtns) if (a.btn) wm->RemoveWidget(a.btn);
    for (auto* b : mModalBtns) if (b) wm->RemoveWidget(b);
}

ActionSlotBtn& Board::AddActionBtn(int id, const std::u16string& label, const std::u16string& sub,
                                   const std::u16string& hint, Sexy::Image* bgNorm, Sexy::Image* bgOver,
                                   Sexy::Image* bgDown, Sexy::Image* icon, int iconCel, int x, int y,
                                   bool locked, bool affordable) {
    const bool meow = MeowburgTheme::Inst().mEnabled;
    auto* fntLbl = meow ? mApp->mResourceMgr.GetFont("FONT_MEOW_TXT") : mApp->mResourceMgr.GetFont("FONT_LABEL");
    auto* btn = MakeStyledBtn(id, this, fntLbl, u"", bgNorm, bgOver, bgDown, meow);
    if (meow) {
        btn->Resize(x, y, 92, 86);
    } else {
        btn->Resize(x, y, btn->mWidth, btn->mHeight);
    }
    if (mWidgetManager) mWidgetManager->AddWidget(btn);
    ActionSlotBtn item;
    item.btn = btn;
    item.id = id;
    item.titleLabel = label;
    item.subLabel = sub;
    item.hintText = hint;
    item.icon = icon;
    item.iconCel = iconCel;
    item.locked = locked;
    item.affordable = affordable;
    mActionBtns.push_back(item);
    return mActionBtns.back();
}

void Board::RebuildActionButtons() {
    ClearActionButtons();
    auto& gl = GameLogic::Inst();
    auto* res = (&mApp->mResourceMgr);
    const auto& db = MetaDB::Inst();
    const bool meow = MeowburgTheme::Inst().mEnabled;

    const int slotY = 651;
    const int gap = 5;

    if (meow) {
        Sexy::Image* card = res->GetImage("IMAGE_MEOW_CARD_SLOT");
        Sexy::Image* icCoin = res->GetImage("IMAGE_MEOW_ICON_COIN");
        Sexy::Image* icWood = res->GetImage("IMAGE_MEOW_ICON_WOOD");
        Sexy::Image* icHat = res->GetImage("IMAGE_MEOW_ICON_HARDHAT");
        Sexy::Image* icCatnip = res->GetImage("IMAGE_MEOW_ICON_CATNIP");
        Sexy::Image* icFish = res->GetImage("IMAGE_MEOW_ICON_FISH");
        Sexy::Image* icYarn = res->GetImage("IMAGE_MEOW_SPIRIT_YARN");
        Sexy::Image* icInsp = res->GetImage("IMAGE_MEOW_ICON_INSPECT");
        Sexy::Image* icSale = res->GetImage("IMAGE_MEOW_SIGN_SALE");
        Sexy::Image* icMallet = res->GetImage("IMAGE_MEOW_CAT_MALLET");

        int x = 220;
        if (gl.mActiveTab == BottomTab::SPELLS) {
            if (gl.mPendingWorkers > 0) {
                AddActionBtn(BTN_CANCEL_ORDER, u"取消招募", u"", u"取消正在赶来的橘猫木匠", card, card, card, icHat, -1, 690, 654);
            } else {
                const std::u16string catHireNames[3] = {u"1只橘猫", u"2只橘猫", u"3只橘猫"};
                for (int i = 0; i < 3; ++i) {
                    int cost = gl.GetEffectiveWorkerCost(i + 1);
                    AddActionBtn(BTN_HIRE_1 + i, catHireNames[i], u"$" + gl.FormatMoney(cost),
                                 u"招募" + catHireNames[i] + u"木匠帮忙施工", card, card, card, icHat, -1, x, slotY, false, gl.mMoney >= cost);
                    x += 96;
                }
                const std::u16string spellNames[3] = {u"薄荷冲刺", u"鱼干狂欢", u"毛线护符"};
                const std::u16string spellHints[3] = {u"全镇猫工移动与建造2倍速", u"所有猫屋租金翻倍", u"一键安抚毛线精怪并免疫"};
                Sexy::Image* spellIcons[3] = {icCatnip, icFish, icYarn};
                for (int i = 0; i < 3; ++i) {
                    bool unl = gl.IsSpellUnlocked(i);
                    int cost = (3 + i < (int)gl.mEcon.workerSpellCost.size()) ? gl.mEcon.workerSpellCost[3 + i] : 40000;
                    AddActionBtn(BTN_SPELL_1 + i, spellNames[i], unl ? (u"$" + gl.FormatMoney(cost)) : u"",
                                 unl ? spellHints[i] : (spellNames[i] + u" (后续章节解锁)"),
                                 card, card, card, spellIcons[i], -1, x, slotY, !unl, gl.mMoney >= cost);
                    x += 96;
                }
            }
        } else if (gl.mActiveTab == BottomTab::BLUEPRINTS) {
            if (gl.mPendingBlueprint > 0) {
                AddActionBtn(BTN_CANCEL_ORDER, u"取消绘测", u"", u"取消正在解锁的蓝图", card, card, card, icInsp, -1, 690, 654);
            } else {
                std::vector<int> cands;
                for (int b = 2; b <= 18; ++b) if (!gl.mUnlockedBlueprints[b]) cands.push_back(b);
                if (cands.empty()) { for (int b = 2; b <= 7; ++b) cands.push_back(b); }
                int cnt = std::min(6, (int)cands.size());
                for (int i = 0; i < cnt; ++i) {
                    int b = cands[i];
                    bool owned = gl.mUnlockedBlueprints[b];
                    int cost = (b - 1 < (int)gl.mEcon.blueprintCost.size()) ? gl.mEcon.blueprintCost[b - 1] : 13000;
                    std::u16string name = (b < (int)gl.mEcon.buildingNames.size()) ? gl.mEcon.buildingNames[b] : u"蓝图";
                    AddActionBtn(BTN_BP_BASE + b, name, owned ? u"已解锁" : (u"$" + gl.FormatMoney(cost)),
                                 u"解锁蓝图：" + name, card, card, card,
                                 MeowburgTheme::Inst().GetHouseImage(res, b), -1, x, slotY, false, owned || gl.mMoney >= cost);
                    x += 96;
                }
            }
        } else if (gl.mActiveTab == BottomTab::MATERIALS) {
            if (gl.mPendingWood > 0) {
                AddActionBtn(BTN_CANCEL_ORDER, u"取消送木", u"", u"取消当前原木订单", card, card, card, icWood, -1, 690, 654);
            } else {
                int cnt = std::min((int)gl.mEcon.materialPackQty.size(), 6);
                for (int i = 0; i < cnt; ++i) {
                    int qty = gl.mEcon.materialPackQty[i];
                    int cost = gl.GetEffectiveMaterialCost(i);
                    std::u16string lbl = AsciiU16(std::to_string(qty)) + u"原木";
                    AddActionBtn(BTN_MAT_BASE + i, lbl, u"$" + gl.FormatMoney(cost),
                                 u"订购 " + lbl + u" ($" + gl.FormatMoney(cost) + u")", card, card, card, icWood, -1, x, slotY, false, gl.mMoney >= cost);
                    x += 96;
                }
            }
        } else if (gl.mActiveTab == BottomTab::PLOT_ROOT) {
            bool anySpecial = false;
            for (int b = 7; b <= 18; ++b) if (gl.mUnlockedBlueprints[b]) anySpecial = true;
            AddActionBtn(BTN_PLOT_SELL_ROOT, u"挂牌出售", u"", u"出售这块空草地", card, card, card, icSale, -1, x, slotY);
            x += 104;
            AddActionBtn(BTN_PLOT_HOUSES, u"猫屋住宅", u"", u"挑选可爱的猫咪木屋建造",
                         card, card, card, MeowburgTheme::Inst().GetHouseImage(res, 1), -1, x, slotY);
            x += 104;
            AddActionBtn(BTN_PLOT_SPECIAL, u"功能工坊", u"",
                         anySpecial ? u"建造功能工坊" : u"功能工坊 (后续章节解锁)",
                         card, card, card, res->GetImage("IMAGE_MEOW_SHOP_SPECIAL"), -1, x, slotY, !anySpecial);
        } else if (gl.mActiveTab == BottomTab::PLOT_HOUSES) {
            AddActionBtn(BTN_PLOT_BACK, u"< 返回", u"", u"返回上一级", card, card, card, icInsp, -1, x, slotY);
            x += 96;
            for (int b = 1; b <= 6; ++b) {
                bool unl = gl.mUnlockedBlueprints[b];
                std::u16string name = (b < (int)gl.mEcon.buildingNames.size()) ? gl.mEcon.buildingNames[b] : u"猫屋";
                int wood = gl.mEcon.GetBuildWood(b);
                int reqW = (b - 1 < (int)gl.mEcon.workersReqBuild.size()) ? gl.mEcon.workersReqBuild[b - 1] : 1;
                std::u16string sub = unl ? (AsciiU16(std::to_string(wood)) + u"原木") : u"";
                std::u16string hint = unl ? (name + u" (需 " + AsciiU16(std::to_string(wood)) + u" 原木)") : (name + u" (需先解锁蓝图)");
                AddActionBtn(BTN_BUILD_BASE + b, name, sub, hint, card, card, card,
                             MeowburgTheme::Inst().GetHouseImage(res, b), -1, x, slotY, !unl, gl.mWood >= wood && gl.mFreeWorkers >= reqW);
                x += 96;
            }
        } else if (gl.mActiveTab == BottomTab::PLOT_SPECIAL) {
            AddActionBtn(BTN_PLOT_BACK, u"< 返回", u"", u"返回上一级", card, card, card, icInsp, -1, x, slotY);
            x += 96;
            std::vector<int> specials;
            for (int b = 7; b <= 18; ++b) if (gl.mUnlockedBlueprints[b]) specials.push_back(b);
            for (int b = 7; b <= 18 && (int)specials.size() < 6; ++b) if (!gl.mUnlockedBlueprints[b]) specials.push_back(b);
            int cnt = std::min(6, (int)specials.size());
            for (int i = 0; i < cnt; ++i) {
                int b = specials[i];
                bool unl = gl.mUnlockedBlueprints[b];
                std::u16string name = (b < (int)gl.mEcon.buildingNames.size()) ? gl.mEcon.buildingNames[b] : u"工坊";
                int wood = gl.mEcon.GetBuildWood(b);
                int reqW = (b - 1 < (int)gl.mEcon.workersReqBuild.size()) ? gl.mEcon.workersReqBuild[b - 1] : 1;
                AddActionBtn(BTN_BUILD_BASE + b, name, unl ? (AsciiU16(std::to_string(wood)) + u"原木") : u"",
                             unl ? (name + u" (需 " + AsciiU16(std::to_string(wood)) + u" 原木)") : (name + u" (尚未解锁)"),
                             // Per-type sprite (same source as the ground plot + atlas tile), not one
                             // generic SHOP_SPECIAL for every functional building.
                             card, card, card, MeowburgTheme::Inst().GetHouseImage(res, b), -1, x, slotY, !unl, gl.mWood >= wood && gl.mFreeWorkers >= reqW);
                x += 96;
            }
        } else if (gl.mActiveTab == BottomTab::PLOT_BUILDING && gl.mSelectedPlot >= 0 && gl.mSelectedPlot < (int)gl.mPlots.size()) {
            const auto& p = gl.mPlots[gl.mSelectedPlot];
            if (!p.isOwned) {
                int price = gl.mEcon.GetBuyPrice(p.buildingType, false);
                AddActionBtn(BTN_BUY_PLOT, u"买下地产", u"$" + gl.FormatMoney(price),
                             u"买下这块草地/猫屋 ($" + gl.FormatMoney(price) + u")", card, card, card, icSale, -1, 450, slotY, false, gl.mMoney >= price);
            } else if (p.buildingType > 0 && p.jobType == PlotJobType::NONE) {
                if (p.hasOffer) {
                    AddActionBtn(BTN_ACT_ACCEPT_OFFER, u"接受出价", u"+$" + gl.FormatMoney(p.offerPrice),
                                 u"接受猫咪买家出价 +$" + gl.FormatMoney(p.offerPrice), card, card, card, icCoin, -1, x, slotY);
                    x += 96;
                    AddActionBtn(BTN_ACT_DECLINE_OFFER, u"婉拒出价", u"", u"婉拒当前买家", card, card, card, icSale, -1, x, slotY);
                    x += 96;
                } else if (p.isForSale) {
                    AddActionBtn(BTN_ACT_SELL, u"取消出售", u"", u"摘下出售木牌", card, card, card, icSale, -1, x, slotY);
                    x += 96;
                } else {
                    int sellP = gl.mEcon.GetSellPrice(p.buildingType, p.upgradeLevel);
                    AddActionBtn(BTN_ACT_SELL, u"挂牌出售", u"$" + gl.FormatMoney(sellP), u"挂牌出售这座猫屋",
                                 card, card, card, icCoin, -1, x, slotY);
                    x += 96;
                }
                if (!p.isBroken && !p.isCursed && p.buildingType >= 1 && p.buildingType <= 6) {
                    int maxLv = gl.GetMaxUpgradeLevel(p);
                    bool atCap = (p.upgradeLevel >= maxLv);
                    bool needPermit = (atCap && p.upgradeLevel == 3 && gl.HasSpecialBuilding(10) && !p.hasPermit);
                    int uWood = gl.mEcon.GetUpgradeWood(p.buildingType, p.upgradeLevel);
                    int uReqW = gl.mEcon.GetUpgradeWorkers(p.buildingType, p.upgradeLevel);
                    std::u16string uSub = atCap ? (needPermit ? u"需许可证" : u"已满星") : (AsciiU16(std::to_string(uWood)) + u"原木");
                    std::u16string uHint = atCap ? (needPermit ? u"需先签发四星扩建许可" : u"已达当前最高星级") : u"升级猫屋提升每轮租金";
                    AddActionBtn(BTN_ACT_UPGRADE, u"升级猫屋", uSub, uHint, card, card, card,
                                 MeowburgTheme::Inst().GetHouseImage(res, std::min(6, p.buildingType + 1)), -1, x, slotY, atCap, !atCap && gl.mWood >= uWood && gl.mFreeWorkers >= uReqW);
                    x += 96;
                }
                if (p.isBroken) {
                    int rWood = gl.mEcon.GetRepairWood(p.buildingType);
                    int rReqW = (p.buildingType - 1 < (int)gl.mEcon.workersReqRepair.size()) ? gl.mEcon.workersReqRepair[p.buildingType - 1] : 1;
                    AddActionBtn(BTN_ACT_REPAIR, u"修补屋顶", AsciiU16(std::to_string(rWood)) + u"原木",
                                 u"派橘猫木匠修补漏雨屋顶", card, card, card, icWood, -1, x, slotY, false, gl.mWood >= rWood && gl.mFreeWorkers >= rReqW);
                    x += 96;
                }
                if (p.isCursed) {
                    int uCost = gl.GetEffectiveUncurseCost(p.buildingType);
                    AddActionBtn(BTN_ACT_UNCURSE, u"安抚精怪", u"$" + gl.FormatMoney(uCost),
                                 u"安抚毛线团精怪恢复收租", card, card, card, icYarn, -1, x, slotY, false, gl.mMoney >= uCost && gl.mFreeWorkers >= 1);
                    x += 96;
                }
                if (gl.HasSpecialBuilding(7) && !p.isReinforced && p.buildingType <= 6) {
                    int rw = gl.mEcon.GetReinforceWood(p.buildingType);
                    AddActionBtn(BTN_ACT_REINFORCE, u"木屋加固", AsciiU16(std::to_string(rw)) + u"原木",
                                 u"加固屋顶防止漏雨损坏", card, card, card, icInsp, -1, x, slotY, false, gl.mWood >= rw && gl.mFreeWorkers >= 1);
                    x += 96;
                }
                if (gl.HasSpecialBuilding(9) && !p.isProtected && p.buildingType <= 6) {
                    int pc = gl.mEcon.GetProtectCost(p.buildingType);
                    AddActionBtn(BTN_ACT_PROTECT, u"薄荷结界", u"$" + gl.FormatMoney(pc),
                                 u"张贴猫薄荷护符防止捣蛋", card, card, card, icCatnip, -1, x, slotY, false, gl.mMoney >= pc && gl.mFreeWorkers >= 1);
                    x += 96;
                }
                if (gl.HasSpecialBuilding(10) && p.buildingType <= 6 && p.upgradeLevel == 3 && !p.hasPermit) {
                    int pmCost = gl.mEcon.GetPermitCost(p.buildingType);
                    AddActionBtn(BTN_ACT_PERMIT, u"四星许可", u"$" + gl.FormatMoney(pmCost),
                                 u"签发4星猫屋扩建许可", card, card, card, icCoin, -1, x, slotY, false, gl.mMoney >= pmCost);
                    x += 96;
                }
                AddActionBtn(BTN_ACT_DEMOLISH, u"拆除猫屋", u"", u"拆除并还原为空草地", card, card, card, icMallet, -1, x, slotY, false, gl.mFreeWorkers >= 1);
            }
        }
    } else if (gl.mActiveTab == BottomTab::SPELLS) {
        if (gl.mPendingWorkers > 0) {
            AddActionBtn(BTN_CANCEL_ORDER, db.GetStr(0x38), u"", u"取消当前招募",
                         res->GetImage("IMAGE_BTN_BUILDING1U"), res->GetImage("IMAGE_BTN_BUILDING1U_OVER"),
                         res->GetImage("IMAGE_BTN_BUILDING1U_DOWN"), nullptr, -1, 690, 654);
        } else {
            const std::u16string* dwarfNames = db.GetStrArray(0x2d0);
            const std::u16string* hints = db.GetStrArray(0x2ca);
            Sexy::Image* n1 = res->GetImage("IMAGE_BTN_SPELLS1_3_NORMAL");
            Sexy::Image* o1 = res->GetImage("IMAGE_BTN_SPELLS1_3_OVER");
            Sexy::Image* d1 = res->GetImage("IMAGE_BTN_SPELLS1_3_DOWN");
            Sexy::Image* spColor = res->GetImage("IMAGE_BTN_SPELLS_COLORED");
            int x = 208;
            for (int i = 0; i < 3; ++i) {
                int cost = gl.GetEffectiveWorkerCost(i + 1);
                std::u16string lbl = dwarfNames ? dwarfNames[i] : u"矮人";
                std::u16string sub = u"$" + gl.FormatMoney(cost);
                std::u16string h = hints ? hints[i] : u"";
                AddActionBtn(BTN_HIRE_1 + i, lbl, sub, h, n1, o1, d1, spColor, 0, x, slotY, false);
                x += (n1 ? n1->mWidth : 78) + 3;
            }
            // Spells 4..6 (108x78): Speed, Euphoria, Charm
            Sexy::Image* n2 = res->GetImage("IMAGE_BTN_SPELLS4_6_NORMAL");
            Sexy::Image* o2 = res->GetImage("IMAGE_BTN_SPELLS4_6_OVER");
            Sexy::Image* d2 = res->GetImage("IMAGE_BTN_SPELLS4_6_DOWN");
            Sexy::Image* dis2 = res->GetImage("IMAGE_BTN_SPELLS4_6_DISABLED");
            Sexy::Image* spGrey = res->GetImage("IMAGE_BTN_SPELLS_GREY");
            const std::u16string spellFallback[3] = {u"加速咒", u"狂欢咒", u"幸运咒"};
            for (int i = 0; i < 3; ++i) {
                bool unl = gl.IsSpellUnlocked(i);
                int cost = (3 + i < (int)gl.mEcon.workerSpellCost.size()) ? gl.mEcon.workerSpellCost[3 + i] : 40000;
                std::u16string lbl = (dwarfNames && db.GetArrayLen(0x2d0) >= 6) ? dwarfNames[3 + i] : spellFallback[i];
                std::u16string sub = unl ? (u"$" + gl.FormatMoney(cost)) : u"";
                std::u16string h = (hints && db.GetArrayLen(0x2ca) >= 6) ? hints[3 + i] : lbl;
                if (!unl) h += u" (后续关卡解锁)";
                AddActionBtn(BTN_SPELL_1 + i, lbl, sub, h,
                             unl ? n2 : dis2, unl ? o2 : dis2, unl ? d2 : dis2,
                             unl ? spColor : spGrey, 1 + i, x, slotY, !unl);
                x += (n2 ? n2->mWidth : 108) + 3;
            }
        }
    } else if (gl.mActiveTab == BottomTab::BLUEPRINTS) {
        if (gl.mPendingBlueprint > 0) {
            AddActionBtn(BTN_CANCEL_ORDER, db.GetStr(0x38), u"", u"取消开启蓝图",
                         res->GetImage("IMAGE_BTN_BUILDING1U"), res->GetImage("IMAGE_BTN_BUILDING1U_OVER"),
                         res->GetImage("IMAGE_BTN_BUILDING1U_DOWN"), nullptr, -1, 690, 654);
        } else {
            Sexy::Image* nImg = res->GetImage("IMAGE_BTN_EMPTYSLOT");
            Sexy::Image* oImg = res->GetImage("IMAGE_BTN_EMPTYSLOT_OVER");
            Sexy::Image* dImg = res->GetImage("IMAGE_BTN_EMPTYSLOT_DOWN");
            Sexy::Image* disImg = res->GetImage("IMAGE_BTN_EMPTYSLOT_DISABLED");
            Sexy::Image* houses = res->GetImage("IMAGE_BTN_HOUSES_COLORED");
            Sexy::Image* housesGrey = res->GetImage("IMAGE_BTN_HOUSES_GREY");
            std::vector<int> cands;
            for (int b = 2; b <= 18; ++b) {
                if (!gl.mUnlockedBlueprints[b]) cands.push_back(b);
            }
            if (cands.empty()) {
                for (int b = 2; b <= 7; ++b) cands.push_back(b);
            }
            int cnt = std::min(6, (int)cands.size());
            int x = 230;
            int w = nImg ? nImg->mWidth : 78;
            for (int i = 0; i < cnt; ++i) {
                int b = cands[i];
                bool owned = gl.mUnlockedBlueprints[b];
                int cost = (b - 1 < (int)gl.mEcon.blueprintCost.size()) ? gl.mEcon.blueprintCost[b - 1] : 13000;
                std::u16string name = (b < (int)gl.mEcon.buildingNames.size()) ? gl.mEcon.buildingNames[b] : u"蓝图";
                std::u16string sub = owned ? u"已拥有" : (u"$" + gl.FormatMoney(cost));
                AddActionBtn(BTN_BP_BASE + b, name, sub, u"购买蓝图: " + name,
                             owned ? disImg : nImg, owned ? disImg : oImg, owned ? disImg : dImg,
                             owned ? housesGrey : houses, b - 1, x, slotY, false);
                x += w + 5;
            }
        }
    } else if (gl.mActiveTab == BottomTab::MATERIALS) {
        if (gl.mPendingWood > 0) {
            AddActionBtn(BTN_CANCEL_ORDER, db.GetStr(0x38), u"", u"取消订购材料",
                         res->GetImage("IMAGE_BTN_BUILDING1U"), res->GetImage("IMAGE_BTN_BUILDING1U_OVER"),
                         res->GetImage("IMAGE_BTN_BUILDING1U_DOWN"), nullptr, -1, 690, 654);
        } else {
            Sexy::Image* nImg = res->GetImage("IMAGE_BTN_MATERIALS_NORMAL");
            Sexy::Image* oImg = res->GetImage("IMAGE_BTN_MATERIALS_OVER");
            Sexy::Image* dImg = res->GetImage("IMAGE_BTN_MATERIALS_DOWN");
            Sexy::Image* icon = res->GetImage("IMAGE_BTN_MATERIALS_COLORED");
            int cnt = std::min((int)gl.mEcon.materialPackQty.size(), 6);
            int x = 250;
            int w = nImg ? nImg->mWidth : 78;
            for (int i = 0; i < cnt; ++i) {
                int qty = gl.mEcon.materialPackQty[i];
                int cost = gl.GetEffectiveMaterialCost(i);
                std::u16string lbl = AsciiU16(std::to_string(qty));
                std::u16string sub = u"$" + gl.FormatMoney(cost);
                AddActionBtn(BTN_MAT_BASE + i, lbl, sub, lbl + u" 建筑材料 ($" + gl.FormatMoney(cost) + u")",
                             nImg, oImg, dImg, icon, -1, x, slotY);
                x += w + gap;
            }
        }
    } else if (gl.mActiveTab == BottomTab::PLOT_ROOT) {
        const std::u16string* arr = db.GetStrArray(0x2c6); // 出售, 住宅, 功能建筑
        Sexy::Image* lgN = res->GetImage("IMAGE_BTN_BUILDINGS_LG");
        Sexy::Image* lgO = res->GetImage("IMAGE_BTN_BUILDINGS_LG_OVER");
        Sexy::Image* lgD = res->GetImage("IMAGE_BTN_BUILDINGS_LG_DOWN");
        Sexy::Image* lgDis = res->GetImage("IMAGE_BTN_BUILDINGS_LG_DISABLED");
        Sexy::Image* esIcons = res->GetImage("IMAGE_BTN_EMPTYSLOT_ICONS");

        bool anySpecial = false;
        for (int b = 7; b <= 18; ++b) if (gl.mUnlockedBlueprints[b]) anySpecial = true;

        int x = 345;
        AddActionBtn(BTN_PLOT_SELL_ROOT, arr ? arr[0] : u"出售", u"", u"出售空地皮",
                     res->GetImage("IMAGE_BTN_BUILDING1"), res->GetImage("IMAGE_BTN_BUILDING1_OVER"),
                     res->GetImage("IMAGE_BTN_BUILDING1_DOWN"), nullptr, -1, x, slotY);
        x += 78 + 8;
        AddActionBtn(BTN_PLOT_HOUSES, arr ? arr[1] : u"住宅", u"", u"建造住宅建筑",
                     lgN, lgO, lgD, esIcons, 1, x, slotY);
        x += (lgN ? lgN->mWidth : 102) + 8;
        AddActionBtn(BTN_PLOT_SPECIAL, arr ? arr[2] : u"功能建筑", u"",
                     anySpecial ? u"建造功能建筑" : u"功能建筑 (后续关卡解锁)",
                     anySpecial ? lgN : lgDis, anySpecial ? lgO : lgDis, anySpecial ? lgD : lgDis,
                     esIcons, anySpecial ? 2 : 4, x, slotY, !anySpecial);
        // Horizontally center PLOT_ROOT buttons inside [214, 822] (center = 518)
        if (!mActionBtns.empty()) {
            int totalW = 0;
            for (size_t i = 0; i < mActionBtns.size(); ++i) {
                totalW += mActionBtns[i].btn->mWidth + (i + 1 < mActionBtns.size() ? 10 : 0);
            }
            int cx = 518 - totalW / 2;
            for (auto& a : mActionBtns) {
                a.btn->mX = cx;
                cx += a.btn->mWidth + 10;
            }
        }
    } else if (gl.mActiveTab == BottomTab::PLOT_HOUSES) {
        Sexy::Image* smN = res->GetImage("IMAGE_BTN_BUILDINGS_SM");
        Sexy::Image* smO = res->GetImage("IMAGE_BTN_BUILDINGS_SM_OVER");
        Sexy::Image* smD = res->GetImage("IMAGE_BTN_BUILDINGS_SM_DOWN");
        Sexy::Image* nImg = res->GetImage("IMAGE_BTN_EMPTYSLOT");
        Sexy::Image* oImg = res->GetImage("IMAGE_BTN_EMPTYSLOT_OVER");
        Sexy::Image* dImg = res->GetImage("IMAGE_BTN_EMPTYSLOT_DOWN");
        Sexy::Image* disImg = res->GetImage("IMAGE_BTN_EMPTYSLOT_DISABLED");
        Sexy::Image* houses = res->GetImage("IMAGE_BTN_HOUSES_COLORED");
        Sexy::Image* housesGrey = res->GetImage("IMAGE_BTN_HOUSES_GREY");
        Sexy::Image* esIcons = res->GetImage("IMAGE_BTN_EMPTYSLOT_ICONS");

        int x = 212;
        AddActionBtn(BTN_PLOT_BACK, db.GetStr(0xcf), u"", u"返回", smN, smO, smD, esIcons, 0, x, slotY);
        x += (smN ? smN->mWidth : 78) + 3;
        int slotW = nImg ? nImg->mWidth : 78;
        for (int b = 1; b <= 6; ++b) {
            bool unl = gl.mUnlockedBlueprints[b];
            std::u16string name = (b < (int)gl.mEcon.buildingNames.size()) ? gl.mEcon.buildingNames[b] : u"木屋";
            int wood = gl.mEcon.GetBuildWood(b);
            std::u16string hint = unl ? (name + u" (" + AsciiU16(std::to_string(wood)) + u"木)") : (name + u" (尚未解锁)");
            AddActionBtn(BTN_BUILD_BASE + b, name, u"", hint,
                         unl ? nImg : disImg, unl ? oImg : disImg, unl ? dImg : disImg,
                         unl ? houses : housesGrey, b - 1, x, slotY, !unl);
            x += slotW + 3;
        }
    } else if (gl.mActiveTab == BottomTab::PLOT_SPECIAL) {
        Sexy::Image* smN = res->GetImage("IMAGE_BTN_BUILDINGS_SM");
        Sexy::Image* smO = res->GetImage("IMAGE_BTN_BUILDINGS_SM_OVER");
        Sexy::Image* smD = res->GetImage("IMAGE_BTN_BUILDINGS_SM_DOWN");
        Sexy::Image* nImg = res->GetImage("IMAGE_BTN_EMPTYSLOT");
        Sexy::Image* oImg = res->GetImage("IMAGE_BTN_EMPTYSLOT_OVER");
        Sexy::Image* dImg = res->GetImage("IMAGE_BTN_EMPTYSLOT_DOWN");
        Sexy::Image* disImg = res->GetImage("IMAGE_BTN_EMPTYSLOT_DISABLED");
        Sexy::Image* houses = res->GetImage("IMAGE_BTN_HOUSES_COLORED");
        Sexy::Image* housesGrey = res->GetImage("IMAGE_BTN_HOUSES_GREY");
        Sexy::Image* esIcons = res->GetImage("IMAGE_BTN_EMPTYSLOT_ICONS");

        int x = 212;
        AddActionBtn(BTN_PLOT_BACK, db.GetStr(0xcf), u"", u"返回", smN, smO, smD, esIcons, 0, x, slotY);
        x += (smN ? smN->mWidth : 78) + 3;
        int slotW = nImg ? nImg->mWidth : 78;
        std::vector<int> specials;
        for (int b = 7; b <= 18; ++b) if (gl.mUnlockedBlueprints[b]) specials.push_back(b);
        for (int b = 7; b <= 18 && (int)specials.size() < 6; ++b) if (!gl.mUnlockedBlueprints[b]) specials.push_back(b);
        int cnt = std::min(6, (int)specials.size());
        for (int i = 0; i < cnt; ++i) {
            int b = specials[i];
            bool unl = gl.mUnlockedBlueprints[b];
            std::u16string name = (b < (int)gl.mEcon.buildingNames.size()) ? gl.mEcon.buildingNames[b] : u"建筑";
            int wood = gl.mEcon.GetBuildWood(b);
            std::u16string hint = unl ? (name + u" (" + AsciiU16(std::to_string(wood)) + u"木)") : (name + u" (尚未解锁)");
            AddActionBtn(BTN_BUILD_BASE + b, name, u"", hint,
                         unl ? nImg : disImg, unl ? oImg : disImg, unl ? dImg : disImg,
                         unl ? houses : housesGrey, b - 1, x, slotY, !unl);
            x += slotW + 3;
        }
    } else if (gl.mActiveTab == BottomTab::PLOT_BUILDING && gl.mSelectedPlot >= 0 && gl.mSelectedPlot < (int)gl.mPlots.size()) {
        const auto& p = gl.mPlots[gl.mSelectedPlot];
        if (!p.isOwned) {
            int price = gl.mEcon.GetBuyPrice(p.buildingType, false);
            AddActionBtn(BTN_BUY_PLOT, db.GetStr(0x36), u"$" + gl.FormatMoney(price), u"购买此地皮 ($" + gl.FormatMoney(price) + u")",
                         res->GetImage("IMAGE_BTN_BUY"),
                         res->GetImage("IMAGE_BTN_BUY_OVER"),
                         res->GetImage("IMAGE_BTN_BUY_DOWN"), nullptr, -1, 450, slotY);
        } else if (p.buildingType > 0 && p.jobType == PlotJobType::NONE) {
            const std::u16string* acts = db.GetStrArray(0x2c5); // 出售, 升级, 修理, 驱邪, 拆除
            int x = 246;
            if (p.hasOffer) {
                AddActionBtn(BTN_ACT_ACCEPT_OFFER, acts ? acts[0] : u"出售", u"+$" + gl.FormatMoney(p.offerPrice),
                             u"接受买家出价 +$" + gl.FormatMoney(p.offerPrice),
                             res->GetImage("IMAGE_BTN_BUILDING1"), res->GetImage("IMAGE_BTN_BUILDING1_OVER"),
                             res->GetImage("IMAGE_BTN_BUILDING1_DOWN"), nullptr, -1, x, slotY);
                x += 82;
                AddActionBtn(BTN_ACT_DECLINE_OFFER, db.GetStr(0x38), u"", u"拒绝当前出价",
                             res->GetImage("IMAGE_BTN_BUILDING1U"), res->GetImage("IMAGE_BTN_BUILDING1U_OVER"),
                             res->GetImage("IMAGE_BTN_BUILDING1U_DOWN"), nullptr, -1, x, slotY);
                x += 82;
            } else {
                if (p.isForSale) {
                    AddActionBtn(BTN_ACT_SELL, db.GetStr(0x38), u"", u"取消挂牌出售",
                                 res->GetImage("IMAGE_BTN_BUILDING1U"), res->GetImage("IMAGE_BTN_BUILDING1U_OVER"),
                                 res->GetImage("IMAGE_BTN_BUILDING1U_DOWN"), nullptr, -1, x, slotY);
                } else {
                    int sellP = gl.mEcon.GetSellPrice(p.buildingType, p.upgradeLevel);
                    AddActionBtn(BTN_ACT_SELL, acts ? acts[0] : u"出售", u"$" + gl.FormatMoney(sellP), u"挂牌出售住宅",
                                 res->GetImage("IMAGE_BTN_BUILDING1"), res->GetImage("IMAGE_BTN_BUILDING1_OVER"),
                                 res->GetImage("IMAGE_BTN_BUILDING1_DOWN"), nullptr, -1, x, slotY);
                }
                x += 82;
            }
            if (!p.isBroken && !p.isCursed && p.buildingType >= 1 && p.buildingType <= 6) {
                int maxLv = gl.GetMaxUpgradeLevel(p);
                bool atCap = (p.upgradeLevel >= maxLv);
                int uWood = gl.mEcon.GetUpgradeWood(p.buildingType, p.upgradeLevel);
                int uReqW = gl.mEcon.GetUpgradeWorkers(p.buildingType, p.upgradeLevel);
                bool canUp = (!atCap && gl.mWood >= uWood && gl.mFreeWorkers >= uReqW);
                Sexy::Image* uDis = res->GetImage("IMAGE_BTN_BUILDING2_DISABLED");
                std::u16string uSub = atCap ? u"已满级" : (AsciiU16(std::to_string(uWood)) + u"木");
                std::u16string uHint = atCap
                    ? (p.upgradeLevel == 3 && gl.HasSpecialBuilding(10) ? u"需先签发许可证" : u"已达当前最高等级")
                    : u"升级提高租金";
                AddActionBtn(BTN_ACT_UPGRADE, acts ? acts[1] : u"升级", uSub, uHint,
                             canUp ? res->GetImage("IMAGE_BTN_BUILDING2") : (uDis ? uDis : res->GetImage("IMAGE_BTN_BUILDING2")),
                             canUp ? res->GetImage("IMAGE_BTN_BUILDING2_OVER") : (uDis ? uDis : res->GetImage("IMAGE_BTN_BUILDING2")),
                             canUp ? res->GetImage("IMAGE_BTN_BUILDING2_DOWN") : (uDis ? uDis : res->GetImage("IMAGE_BTN_BUILDING2")),
                             nullptr, -1, x, slotY, atCap);
                x += 82;
            }
            if (p.isBroken) {
                int rWood = gl.mEcon.GetRepairWood(p.buildingType);
                AddActionBtn(BTN_ACT_REPAIR, acts ? acts[2] : u"修理", AsciiU16(std::to_string(rWood)) + u"木", u"修理破损住宅",
                             res->GetImage("IMAGE_BTN_BUILDING3"), res->GetImage("IMAGE_BTN_BUILDING3_OVER"),
                             res->GetImage("IMAGE_BTN_BUILDING3_DOWN"), nullptr, -1, x, slotY);
                x += 82;
            }
            if (p.isCursed) {
                int uCost = gl.GetEffectiveUncurseCost(p.buildingType);
                AddActionBtn(BTN_ACT_UNCURSE, acts ? acts[3] : u"驱邪", u"$" + gl.FormatMoney(uCost), u"驱除诅咒恢复收租",
                             res->GetImage("IMAGE_BTN_BUILDING4"), res->GetImage("IMAGE_BTN_BUILDING4_OVER"),
                             res->GetImage("IMAGE_BTN_BUILDING4_DOWN"), nullptr, -1, x, slotY);
                x += 82;
            }
            if (gl.HasSpecialBuilding(7) && !p.isReinforced && p.buildingType <= 6) {
                int rw = gl.mEcon.GetReinforceWood(p.buildingType);
                AddActionBtn(BTN_ACT_REINFORCE, u"加固", AsciiU16(std::to_string(rw)) + u"木", u"加固防止损坏",
                             res->GetImage("IMAGE_BTN_BUILDING6"), res->GetImage("IMAGE_BTN_BUILDING6_OVER"),
                             res->GetImage("IMAGE_BTN_BUILDING6_DOWN"), nullptr, -1, x, slotY);
                x += 82;
            }
            if (gl.HasSpecialBuilding(9) && !p.isProtected && p.buildingType <= 6) {
                int pc = gl.mEcon.GetProtectCost(p.buildingType);
                AddActionBtn(BTN_ACT_PROTECT, u"结界", u"$" + gl.FormatMoney(pc), u"施加结界免疫诅咒",
                             res->GetImage("IMAGE_BTN_BUILDING6"), res->GetImage("IMAGE_BTN_BUILDING6_OVER"),
                             res->GetImage("IMAGE_BTN_BUILDING6_DOWN"), nullptr, -1, x, slotY);
                x += 82;
            }
            if (gl.HasSpecialBuilding(10) && p.buildingType <= 6 && p.upgradeLevel == 3 && !p.hasPermit) {
                int pmCost = gl.mEcon.GetPermitCost(p.buildingType);
                AddActionBtn(BTN_ACT_PERMIT, db.GetStr(0xc1), u"$" + gl.FormatMoney(pmCost), u"签发4级住宅施工许可证",
                             res->GetImage("IMAGE_BTN_BUILDING6"), res->GetImage("IMAGE_BTN_BUILDING6_OVER"),
                             res->GetImage("IMAGE_BTN_BUILDING6_DOWN"), nullptr, -1, x, slotY);
                x += 82;
            }
            AddActionBtn(BTN_ACT_DEMOLISH, acts ? acts[4] : u"拆除", u"", u"拆除建筑",
                         res->GetImage("IMAGE_BTN_BUILDING5"), res->GetImage("IMAGE_BTN_BUILDING5_OVER"),
                         res->GetImage("IMAGE_BTN_BUILDING5_DOWN"), nullptr, -1, x, slotY);
            // Horizontally center PLOT_BUILDING action row inside [214, 822] (center = 518)
            if (!mActionBtns.empty()) {
                int totalW = 0;
                for (size_t i = 0; i < mActionBtns.size(); ++i) {
                    totalW += mActionBtns[i].btn->mWidth + (i + 1 < mActionBtns.size() ? 8 : 0);
                }
                int cx = 518 - totalW / 2;
                for (auto& a : mActionBtns) {
                    a.btn->mX = cx;
                    cx += a.btn->mWidth + 8;
                }
            }
        }
    }
    if (meow && !mActionBtns.empty()) {
        int n = (int)mActionBtns.size();
        // 外层已保证 meow==true，meow 主题恒走宽布局，故原 "IsWideLayout() || meow" 恒真：
        // 其 4:3 窄屏 else（areaL=208 / areaR=826 / cardY=636 / 卡宽 74..110）不可达，已删除。
        // 【恢复 4:3 窄屏】只改匿名命名空间的 IsMeowWideHud() 单点。
        if (IsMeowWideHud(*this)) {
            int areaL = 360;
            // Keep a breathing gap to the bottom-right AI 喵管家 button (mWidth - 164).
            // 4:3 docks 7 cards at 64px: 7*64 + 6*8 = 496 > 488, so the old 12px gaps +
            // mWidth-176 right edge pushed the last card to x=864, under the butler hit
            // box at x=860 (4x54 overlap, M5 P1-1). Pull the 4:3 dock edge in 4px and use
            // 8px gaps: right edge 854 leaves 6px clear of the butler. Wide aspects keep
            // the original 12px rhythm.
            const bool narrow43 = (mWidth < 1180);
            int areaR = mWidth - (narrow43 ? 172 : 176);
            int availW = std::max(200, areaR - areaL);
            int gapW = narrow43 ? 8 : 12;
            int maxCardW = std::max(72, (availW - gapW * (n - 1)) / std::max(1, n));
            int nw = std::clamp(maxCardW, 82, 126);
            if (n * nw + (n - 1) * gapW > availW) {
                // 4:3 docks six cards in ~490px: shrink rather than run under the HUD.
                nw = std::max(64, (availW - gapW * (n - 1)) / std::max(1, n));
            }
            int nh = 124;
            int cardY = 626;
            if (n == 1 && mActionBtns[0].id == BTN_CANCEL_ORDER) {
                int barW = std::clamp(availW - nw - 64, 200, 380);
                int groupW = barW + 18 + nw;
                int idealGX = mWidth / 2 - groupW / 2;
                int gx = (idealGX >= areaL && idealGX + groupW <= areaR)
                    ? idealGX
                    : (areaL + (availW - groupW) / 2);
                mActionBtns[0].btn->Resize(gx + barW + 18, cardY, nw, nh);
                MeowburgTheme::Inst().mBottomDockCenterX = gx + groupW / 2;
                MeowburgTheme::Inst().mBottomDockLeft = gx;
                MeowburgTheme::Inst().mBottomDockWidth = groupW;
            } else {
                int totalW = n * nw + (n - 1) * gapW;
                int idealX = mWidth / 2 - totalW / 2;
                int startX = (idealX >= areaL && idealX + totalW <= areaR)
                    ? idealX
                    : (areaL + (availW - totalW) / 2);
                int cx = startX;
                for (auto& a : mActionBtns) {
                    a.btn->Resize(cx, cardY, nw, nh);
                    cx += nw + gapW;
                }
                MeowburgTheme::Inst().mBottomDockCenterX = startX + totalW / 2;
                MeowburgTheme::Inst().mBottomDockLeft = startX;
                MeowburgTheme::Inst().mBottomDockWidth = totalW;
            }
        }
    } else if (meow) {
        MeowburgTheme::Inst().mBottomDockCenterX = IsWideLayout() ? (mWidth / 2) : 517;
        MeowburgTheme::Inst().mBottomDockLeft = -1;
        MeowburgTheme::Inst().mBottomDockWidth = 0;
    } else if (IsWideLayout() && !mActionBtns.empty()) {
        int areaL = 524;
        int areaR = mWidth - 160;
        int availW = std::max(200, areaR - areaL);
        int gapW = 10;
        float rawW = 0.0f;
        for (size_t i = 0; i < mActionBtns.size(); ++i) {
            rawW += (float)mActionBtns[i].btn->mWidth;
        }
        float maxScale = (availW - (float)gapW * (float)(mActionBtns.size() - 1)) / std::max(1.0f, rawW);
        float btnScale = std::min(1.34f, maxScale);
        int totalW = 0;
        for (size_t i = 0; i < mActionBtns.size(); ++i) {
            auto* b = mActionBtns[i].btn;
            int nw = std::max(44, (int)std::round((float)b->mWidth * btnScale));
            int nh = std::max(44, (int)std::round((float)b->mHeight * btnScale));
            b->Resize(0, 636, nw, nh);
            totalW += nw + (i + 1 < mActionBtns.size() ? gapW : 0);
        }
        int cx = areaL + (availW - totalW) / 2;
        for (auto& a : mActionBtns) {
            a.btn->mX = cx;
            cx += a.btn->mWidth + gapW;
        }
    }
    UpdateLeftPanelInfo();
}

void Board::UpdateLeftPanelInfo() {
    auto& gl = GameLogic::Inst();
    const bool meow = MeowburgTheme::Inst().mEnabled;
    const char* icWood = meow ? "IMAGE_MEOW_ICON_WOOD" : "IMAGE_ICON_MATERIALS";
    const char* icWork = meow ? "IMAGE_MEOW_ICON_HARDHAT" : "IMAGE_ICON_WORKER";
    const char* icCoin = meow ? "IMAGE_MEOW_ICON_COIN" : "IMAGE_ICON_MONEY";
    const std::u16string uWood = meow ? u" 份原木" : u" 建筑材料";
    const std::u16string uWork = meow ? u" 只橘猫" : u" 个矮人";
    LeftPanelInfo info;

    int hid = mHoveredBtnId;
    if (hid >= BTN_BUILD_BASE + 1 && hid <= BTN_BUILD_BASE + 18) {
        int b = hid - BTN_BUILD_BASE;
        std::u16string name = (b < (int)gl.mEcon.buildingNames.size()) ? gl.mEcon.buildingNames[b] : u"建筑";
        info.title = name;
        if (gl.mUnlockedBlueprints[b]) {
            int wood = gl.mEcon.GetBuildWood(b);
            int reqW = (b - 1 < (int)gl.mEcon.workersReqBuild.size()) ? gl.mEcon.workersReqBuild[b - 1] : 1;
            int rent = gl.mEcon.GetRent(b, 0);
            info.descLines.push_back(u"租金: $" + gl.FormatMoney(rent));
            info.costRows.push_back({icWood, AsciiU16(std::to_string(wood)) + uWood, gl.mWood >= wood});
            info.costRows.push_back({icWork, AsciiU16(std::to_string(reqW)) + uWork, gl.mFreeWorkers >= reqW});
        } else {
            info.descLines.push_back(u"尚未解锁");
        }
        info.previewBldgType = b;
    } else if (hid == BTN_ACT_UPGRADE && gl.mSelectedPlot >= 0 && gl.mSelectedPlot < (int)gl.mPlots.size()) {
        const auto& p = gl.mPlots[gl.mSelectedPlot];
        int maxLv = gl.GetMaxUpgradeLevel(p);
        info.title = meow ? u"升级猫屋" : u"升级住宅";
        if (p.upgradeLevel >= maxLv) {
            info.descLines.push_back(p.upgradeLevel == 3 ? u"已达最高3级(需许可证)" : u"已达最高等级");
        } else {
            int wood = gl.mEcon.GetUpgradeWood(p.buildingType, p.upgradeLevel);
            int reqW = gl.mEcon.GetUpgradeWorkers(p.buildingType, p.upgradeLevel);
            int nextRent = gl.mEcon.GetRent(p.buildingType, p.upgradeLevel + 1);
            info.descLines.push_back(u"新租金: $" + gl.FormatMoney(nextRent));
            info.costRows.push_back({icWood, AsciiU16(std::to_string(wood)) + uWood, gl.mWood >= wood});
            info.costRows.push_back({icWork, AsciiU16(std::to_string(reqW)) + uWork, gl.mFreeWorkers >= reqW});
        }
    } else if (hid == BTN_ACT_PERMIT && gl.mSelectedPlot >= 0 && gl.mSelectedPlot < (int)gl.mPlots.size()) {
        const auto& p = gl.mPlots[gl.mSelectedPlot];
        int cost = gl.mEcon.GetPermitCost(p.buildingType);
        info.title = u"施工许可证";
        info.descLines.push_back(u"解锁4级升级");
        info.costRows.push_back({icCoin, u"$" + gl.FormatMoney(cost), gl.mMoney >= cost});
    } else if (hid == BTN_ACT_REPAIR && gl.mSelectedPlot >= 0 && gl.mSelectedPlot < (int)gl.mPlots.size()) {
        const auto& p = gl.mPlots[gl.mSelectedPlot];
        int wood = gl.mEcon.GetRepairWood(p.buildingType);
        int reqW = (p.buildingType - 1 < (int)gl.mEcon.workersReqRepair.size()) ? gl.mEcon.workersReqRepair[p.buildingType - 1] : 1;
        info.title = meow ? u"修补屋顶" : u"修理住宅";
        info.descLines.push_back(u"恢复正常收租");
        info.costRows.push_back({icWood, AsciiU16(std::to_string(wood)) + uWood, gl.mWood >= wood});
        info.costRows.push_back({icWork, AsciiU16(std::to_string(reqW)) + uWork, gl.mFreeWorkers >= reqW});
    } else if (hid == BTN_ACT_DEMOLISH && gl.mSelectedPlot >= 0 && gl.mSelectedPlot < (int)gl.mPlots.size()) {
        const auto& p = gl.mPlots[gl.mSelectedPlot];
        int reqW = (p.buildingType - 1 < (int)gl.mEcon.workersReqDemolish.size()) ? gl.mEcon.workersReqDemolish[p.buildingType - 1] : 1;
        info.title = meow ? u"拆除猫屋" : u"拆除建筑";
        info.descLines.push_back(meow ? u"还原为空草地" : u"清理为空地皮");
        info.costRows.push_back({icWork, AsciiU16(std::to_string(reqW)) + uWork, gl.mFreeWorkers >= reqW});
    } else if (hid == BTN_BUY_PLOT && gl.mSelectedPlot >= 0 && gl.mSelectedPlot < (int)gl.mPlots.size()) {
        const auto& p = gl.mPlots[gl.mSelectedPlot];
        int price = gl.mEcon.GetBuyPrice(p.buildingType, false);
        info.title = meow ? u"买下草地" : u"购买地产";
        info.costRows.push_back({icCoin, u"$" + gl.FormatMoney(price), gl.mMoney >= price});
    } else if (hid == BTN_ACT_UNCURSE && gl.mSelectedPlot >= 0 && gl.mSelectedPlot < (int)gl.mPlots.size()) {
        const auto& p = gl.mPlots[gl.mSelectedPlot];
        int cost = gl.GetEffectiveUncurseCost(p.buildingType);
        info.title = meow ? u"安抚毛线精怪" : u"驱邪仪式";
        info.descLines.push_back(u"恢复安心收租");
        info.costRows.push_back({icCoin, u"$" + gl.FormatMoney(cost), gl.mMoney >= cost});
        info.costRows.push_back({icWork, u"1" + uWork, gl.mFreeWorkers >= 1});
    } else if (hid == BTN_ACT_REINFORCE && gl.mSelectedPlot >= 0 && gl.mSelectedPlot < (int)gl.mPlots.size()) {
        const auto& p = gl.mPlots[gl.mSelectedPlot];
        int wood = gl.mEcon.GetReinforceWood(p.buildingType);
        info.title = meow ? u"加固木屋" : u"加固住宅";
        info.descLines.push_back(u"免疫后续损坏");
        info.costRows.push_back({icWood, AsciiU16(std::to_string(wood)) + uWood, gl.mWood >= wood});
        info.costRows.push_back({icWork, u"1" + uWork, gl.mFreeWorkers >= 1});
    } else if (hid == BTN_ACT_PROTECT && gl.mSelectedPlot >= 0 && gl.mSelectedPlot < (int)gl.mPlots.size()) {
        const auto& p = gl.mPlots[gl.mSelectedPlot];
        int cost = gl.mEcon.GetProtectCost(p.buildingType);
        info.title = meow ? u"薄荷结界" : u"施加结界";
        info.descLines.push_back(u"免疫精怪捣蛋");
        info.costRows.push_back({icCoin, u"$" + gl.FormatMoney(cost), gl.mMoney >= cost});
        info.costRows.push_back({icWork, u"1" + uWork, gl.mFreeWorkers >= 1});
    } else if (hid >= BTN_BP_BASE + 1 && hid <= BTN_BP_BASE + 18) {
        int b = hid - BTN_BP_BASE;
        std::u16string name = (b < (int)gl.mEcon.buildingNames.size()) ? gl.mEcon.buildingNames[b] : u"蓝图";
        int cost = (b - 1 < (int)gl.mEcon.blueprintCost.size()) ? gl.mEcon.blueprintCost[b - 1] : 13000;
        info.title = u"蓝图: " + name;
        info.descLines.push_back(gl.mUnlockedBlueprints[b] ? u"已解锁" : u"购买后可建造");
        if (!gl.mUnlockedBlueprints[b]) {
            info.costRows.push_back({icCoin, u"$" + gl.FormatMoney(cost), gl.mMoney >= cost});
        }
    } else if (hid >= BTN_SPELL_1 && hid <= BTN_SPELL_3) {
        int si = hid - BTN_SPELL_1;
        const std::u16string names[3] = {
            meow ? u"薄荷冲刺" : u"加速咒",
            meow ? u"鱼干狂欢" : u"狂欢咒",
            meow ? u"毛线护符" : u"幸运咒"
        };
        const std::u16string descs[3] = {u"施工与移动2倍速", u"租金收益翻倍", u"全镇免疫精怪"};
        int cost = (3 + si < (int)gl.mEcon.workerSpellCost.size()) ? gl.mEcon.workerSpellCost[3 + si] : 40000;
        info.title = names[si];
        info.descLines.push_back(descs[si]);
        if (gl.IsSpellUnlocked(si)) {
            info.costRows.push_back({icCoin, u"$" + gl.FormatMoney(cost), gl.mMoney >= cost});
        } else {
            info.descLines.push_back(u"后续关卡解锁");
        }
    } else if (hid >= BTN_HIRE_1 && hid <= BTN_HIRE_3) {
        int cnt = hid - BTN_HIRE_1 + 1;
        int cost = gl.GetEffectiveWorkerCost(cnt);
        info.title = AsciiU16(std::to_string(cnt)) + uWork;
        info.descLines.push_back(meow ? u"加快猫屋建造与修补" : u"增加施工劳力");
        info.costRows.push_back({icCoin, u"$" + gl.FormatMoney(cost), gl.mMoney >= cost});
    } else if (hid >= BTN_MAT_BASE && hid < BTN_MAT_BASE + 6) {
        int idx = hid - BTN_MAT_BASE;
        int qty = gl.mEcon.materialPackQty[idx];
        int cost = gl.GetEffectiveMaterialCost(idx);
        info.title = AsciiU16(std::to_string(qty)) + uWood;
        info.costRows.push_back({icCoin, u"$" + gl.FormatMoney(cost), gl.mMoney >= cost});
    } else {
        if (gl.mActiveTab == BottomTab::BLUEPRINTS) {
            // The left journal card used to stay blank on the blueprint tab because this
            // branch only handled PLOT_HOUSES. Always give the tab its own header copy.
            int ownedBp = 0;
            for (int b = 1; b <= 18; ++b) {
                if (gl.mUnlockedBlueprints[b]) ++ownedBp;
            }
            info.title = meow ? u"猫屋蓝图" : u"建筑蓝图";
            info.descLines.push_back(meow ? u"挑一张蓝图解锁新猫屋" : u"解锁蓝图后可建造新建筑");
            info.descLines.push_back(u"已解锁: " + AsciiU16(std::to_string(ownedBp)) + u" / 18");
        } else if (gl.mActiveTab == BottomTab::PLOT_HOUSES) {
            int b = 1;
            for (int k = 1; k <= 6; ++k) { if (gl.mUnlockedBlueprints[k]) { b = k; break; } }
            std::u16string name = (b < (int)gl.mEcon.buildingNames.size()) ? gl.mEcon.buildingNames[b] : u"木屋";
            int wood = gl.mEcon.GetBuildWood(b);
            int reqW = (b - 1 < (int)gl.mEcon.workersReqBuild.size()) ? gl.mEcon.workersReqBuild[b - 1] : 1;
            int rent = gl.mEcon.GetRent(b, 0);
            info.title = name;
            info.descLines.push_back(u"租金: $" + gl.FormatMoney(rent));
            info.costRows.push_back({icWood, AsciiU16(std::to_string(wood)) + uWood, gl.mWood >= wood});
            info.costRows.push_back({icWork, AsciiU16(std::to_string(reqW)) + uWork, gl.mFreeWorkers >= reqW});
        } else if (gl.mActiveTab == BottomTab::SPELLS) {
            info.title = meow ? u"猫工与魔法" : u"矮人与法术";
            info.descLines.push_back((meow ? u"空闲橘猫: " : u"矮人: ") +
                                     AsciiU16(std::to_string(gl.mFreeWorkers)) + u"/" +
                                     AsciiU16(std::to_string(gl.mTotalWorkers)));
        } else if (gl.mActiveTab == BottomTab::MATERIALS) {
            info.title = meow ? u"原木建材铺" : u"建筑材料";
            info.descLines.push_back((meow ? u"库存原木: " : u"当前: ") + AsciiU16(std::to_string(gl.mWood)));
        } else if (gl.mSelectedPlot >= 0 && gl.mSelectedPlot < (int)gl.mPlots.size()) {
            const auto& p = gl.mPlots[gl.mSelectedPlot];
            int bIdx = (p.jobType == PlotJobType::BUILD) ? p.targetBuildingType : p.buildingType;
            info.title = (bIdx >= 0 && bIdx < (int)gl.mEcon.buildingNames.size()) ? gl.mEcon.buildingNames[bIdx] : u"空草地";
            if (!p.isOwned) {
                int price = gl.mEcon.GetBuyPrice(p.buildingType, false);
                info.descLines.push_back(u"待售地产");
                info.costRows.push_back({icCoin, u"$" + gl.FormatMoney(price), gl.mMoney >= price});
            } else if (p.jobType == PlotJobType::BUILD) {
                info.descLines.push_back(u"正在开心建造中...");
            } else if (p.jobType != PlotJobType::NONE) {
                info.descLines.push_back(u"施工进行中...");
            } else if (p.isBroken) {
                info.descLines.push_back(meow ? u"屋顶漏雨，需修补" : u"需要修理");
            } else if (p.buildingType > 0) {
                info.descLines.push_back(u"每轮租金: $" + gl.FormatMoney(gl.mEcon.GetRent(p.buildingType, p.upgradeLevel)));
            } else {
                info.descLines.push_back(meow ? u"已拥有绿茵草地" : u"已拥有空地");
            }
        }
    }

    gl.mLeftInfo = std::move(info);
}

int Board::LeftDockW() const {
    // 反向判断：只有经典（非 meow）宽屏才留 148px 侧翼栏；meow 恒走宽布局且不用侧翼栏。
    // (meow || wide) && !meow 恒等于 wide && !meow，把宽屏半边收敛到 IsMeowWideHud() 单点。
    return (IsMeowWideHud(*this) && !MeowburgTheme::Inst().mEnabled) ? 148 : 0;
}

int Board::RightDockW() const {
    return (IsMeowWideHud(*this) && !MeowburgTheme::Inst().mEnabled) ? 148 : 0;
}

int Board::HudTopY() const {
    if (MeowburgTheme::Inst().mEnabled) {
        return 768;
    }
    return IsWideLayout() ? 608 : 598;
}

void Board::SetZoomMode(int mode, bool instant) {
    mZoomMode = ((mode % 3) + 3) % 3;
    mPinchHold = false;
    const bool meow = MeowburgTheme::Inst().mEnabled;
    float fitW = (float)WorldViewW() / 1024.0f;
    float meowTopY = -66.0f;
    if (meow) {
        const auto& plots = GameLogic::Inst().mPlots;
        for (const auto& p : plots) {
            meowTopY = std::min(meowTopY, p.pos.y - 16.0f);
        }
        meowTopY = std::max(-80.0f, meowTopY);
    }
    if (IsWideLayout()) {
        if (meow) {
            if (mZoomMode == 0) {
                mTargetZoom = std::clamp((float)HudTopY() / (606.0f - meowTopY), 0.98f, 1.08f);
            } else if (mZoomMode == 1) {
                mTargetZoom = std::clamp(fitW * 0.98f, 1.24f, 1.44f);
            } else {
                mTargetZoom = std::clamp(fitW * 1.24f, 1.56f, 1.88f);
            }
        } else {
            float minClassic = std::max(1.0f, fitW);
            if (mZoomMode == 0) mTargetZoom = minClassic;
            else if (mZoomMode == 1) mTargetZoom = std::min(2.0f, minClassic * 1.24f);
            else mTargetZoom = std::min(2.0f, minClassic * 1.48f);
        }
    } else {
        mTargetZoom = (mZoomMode == 0) ? 1.0f : (mZoomMode == 1 ? 1.32f : 1.65f);
    }
    mTargetZoom = std::clamp(mTargetZoom, 0.88f, 2.0f);
    // Re-anchor on the screen centre for BOTH paths. The non-instant path (the zoom
    // button) used to only change mTargetZoom, so drawing scaled about the world
    // origin and the town slid ~264px sideways / ~128px vertically on every press
    // (the zoom: QA hook forces instant=true, so the sweep never saw it).
    const float anchorCx = mCamX + (WorldViewW() / std::max(0.1f, mCamZoom)) * 0.5f;
    const float anchorCy = mCamY + (HudTopY() / std::max(0.1f, mCamZoom)) * 0.5f;
    mTargetCamX = anchorCx - (WorldViewW() / mTargetZoom) * 0.5f;
    mTargetCamY = (meow && IsWideLayout() && mZoomMode == 0) ? meowTopY
                                                             : (anchorCy - (HudTopY() / mTargetZoom) * 0.5f);
    if (instant) {
        // Keep the original hard cut for viewport changes / restarts / the QA hook.
        mCamZoom = mTargetZoom;
        mCamX = mTargetCamX;
        mCamY = mTargetCamY;
    }
    ClampCamera();
    if (mZoomBtn) {
        if (meow && IsWideLayout()) {
            mZoomBtn->mLabel = (mZoomMode == 0) ? u"全景视野" : (mZoomMode == 1 ? u"放大视野" : u"特写视野");
        } else {
            mZoomBtn->mLabel = (mZoomMode == 0) ? u"标准视野" : (mZoomMode == 1 ? u"放大视野" : u"特写视野");
        }
    }
}

float Board::MinZoomNoGap() const {
    // 视口不能比背景画布还宽/还高，否则再怎么夹相机也会露边（黑边 / 底部平色补漆缝）。
    // 竖直方向要用「视野比竖直跨度大时相机被钉在 minY」这个事实来算：
    // 4:3 旧下限 0.88 会给出 visH=873 > 784-minY，底部露出 23px 平色缝 —— 这就是 E 组
    // 像素统计抓到的唯一一处。实测下限（独立复核 wb78，逐位吻合）：4:3 = 0.9165（=768/(784+66-12)）、
    // 20:9 = 0.9850（=1706/1732）；此处写「由 12px 余量反算」而非估计值，改前 0.978 是把余量在分子上
    // 也减了一次的笔误（1694/1732），视觉无差但口径要对。
    const bool meow = MeowburgTheme::Inst().mEnabled;
    float minY = meow ? -66.0f : 0.0f;
    if (meow) {
        for (const auto& p : GameLogic::Inst().mPlots) minY = std::min(minY, p.pos.y - 16.0f);
        minY = std::max(-80.0f, minY);
    }
    // 留 12 屏幕像素余量（与世界单位换算），保证最小缩放静止时四边 12px 带内仍是画布内部。
    // 画布按主题取（与 CameraBox 同一套边界）。classic 的 0.88 兜底是「按 meow 画布算」的旧值，
    // 套在 1024x630 上本身就露边，所以 classic 不再有 0.88：下限完全按 BG_01 反算，且不带 meow 的
    // 12px 余量（classic 紧盒=画布，任何 -12 都会把 idle 构图 1.0 顶到下限之上）：
    //   4:3  = max(1024/1024, 598/630)  = 1.000（横向正好铺满）
    //   16:9 = max(1069/1024, 608/630)  = 1.044（WorldViewW 已去掉两侧 148 停靠栏）
    //   20:9 = max(1410/1024, 608/630)  = 1.377
    // 与 SetZoomMode / ApplyPinchZoomAt 里 classic 的 max(1.0, WorldViewW/1024) 逐位一致。
    const float artW = meow ? (kArtR - kArtL - 12.0f) : (kClassicArtR - kClassicArtL);
    const float artH = meow ? (kArtB - minY - 12.0f) : (kClassicArtB - minY);
    const float padW = (float)WorldViewW() / std::max(1.0f, artW);
    const float padH = (float)HudTopY() / std::max(1.0f, artH);
    return meow ? std::max({0.88f, padW, padH}) : std::max(padW, padH);
}

void Board::ApplyPinchZoomAt(int anchorX, int anchorY, float delta) {
    const bool meow = MeowburgTheme::Inst().mEnabled;
    const float fitW = (float)WorldViewW() / 1024.0f;
    float minZ = meow ? (IsWideLayout() ? 0.88f : 1.0f) : (IsWideLayout() ? std::max(1.0f, fitW) : 1.0f);
    minZ = std::max(minZ, MinZoomNoGap());
    const float z = std::clamp(mTargetZoom + delta, minZ, 2.0f);
    // 两指中点（逻辑屏幕坐标）；<0 表示事件层没给，退回视野中心（滚轮/旧调用点）。
    const float ax = (anchorX >= 0) ? (float)anchorX : (float)(WorldViewX() + WorldViewW() / 2);
    const float ay = (anchorY >= 0) ? (float)anchorY : (float)(HudTopY() / 2);
    // 锚点下的世界点用「目标相机」换算：连续多个 MULTIGESTURE 增量才能精确复合，
    // 换完缩放再把同一个世界点摆回同一个屏幕位置，锚点误差 <1px。
    const float wx = mTargetCamX + (ax - (float)WorldViewX()) / std::max(0.1f, mTargetZoom);
    const float wy = mTargetCamY + ay / std::max(0.1f, mTargetZoom);
    mTargetZoom = z;
    mTargetCamX = wx - (ax - (float)WorldViewX()) / z;
    mTargetCamY = wy - ay / z;
    mManualCam = true;
    mGlideVX = mGlideVY = 0.0f; // 双指一落下就吃掉还没跑完的滑行
    mPinchHold = true; // 锚点位置留在硬盒内，别被拖拽用的停靠盒往回夹
    float loX = 0.0f, hiX = 0.0f, loY = 0.0f, hiY = 0.0f;
    CameraBox(mTargetZoom, 2, loX, hiX, loY, hiY);
    // 只有真的贴到画布边才丢锚点（此时镜头已无处可去）。
    mTargetCamX = std::clamp(mTargetCamX, loX, hiX);
    mTargetCamY = std::clamp(mTargetCamY, loY, hiY);
}

void Board::ApplyPinchZoom(float delta) { ApplyPinchZoomAt(-1, -1, delta); }

void Board::SetZoomAbsolute(float zoom) {
    // QA / 极限验收入口：把缩放硬切到指定比（含 1.0/1.32/1.44/1.65 与极限），
    // 锚点与 SetZoomMode 的 instant 分支一致（视野中心），不做任何视觉效果改动。
    mTargetZoom = std::clamp(zoom, MinZoomNoGap(), 2.0f);
    const float anchorCx = mCamX + (WorldViewW() / std::max(0.1f, mCamZoom)) * 0.5f;
    const float anchorCy = mCamY + (HudTopY() / std::max(0.1f, mCamZoom)) * 0.5f;
    mTargetCamX = anchorCx - (WorldViewW() / mTargetZoom) * 0.5f;
    mTargetCamY = anchorCy - (HudTopY() / mTargetZoom) * 0.5f;
    ClampCamera();
    mCamZoom = mTargetZoom;
    mCamX = mTargetCamX;
    mCamY = mTargetCamY;
    mManualCam = true;
    mGlideVX = mGlideVY = 0.0f;
    mPinchHold = false;
}

void Board::QaProbe(int ax, int ay) const {
    const float wx = mCamX + (float)(ax - WorldViewX()) / std::max(0.1f, mCamZoom);
    const float wy = mCamY + (float)ay / std::max(0.1f, mCamZoom);
    std::printf("PROBE ax=%d ay=%d wx=%.4f wy=%.4f zoom=%.4f cam=%.4f,%.4f tz=%.4f tcam=%.4f,%.4f\n",
                ax, ay, wx, wy, mCamZoom, mCamX, mCamY, mTargetZoom, mTargetCamX, mTargetCamY);
    std::fflush(stdout);
}

void Board::QaCameraLine() const {
    const float gl = std::sqrt(mGlideVX * mGlideVX + mGlideVY * mGlideVY);
    std::printf("CAM t=%.2f x=%.3f y=%.3f z=%.4f glide_pxs=%.2f glide=%.4f,%.4f down=%d drag=%d\n",
                mTouchClock, mCamX, mCamY, mCamZoom, gl * mCamZoom, mGlideVX, mGlideVY,
                (int)mMapPointerDown, (int)mIsDraggingMap);
    std::fflush(stdout);
}

void Board::SetManualCamera(float wx, float wy) {
    mManualCam = true;
    mTargetCamX = wx;
    mTargetCamY = wy;
    mCamX = wx;
    mCamY = wy;
    ClampCamera();
}

void Board::OnViewportChanged(int newW) {
    Resize(0, 0, newW, 768);
    SetZoomMode(mZoomMode, true);
    LayoutHudWidgets();
    UpdateTabPositions();
    RebuildActionButtons();
}

// 橡皮筋：停靠盒内 1:1 跟手，越界后 0.35 倍跟手，硬盒封顶（不瞬移、不露边）。
static float RubberBand(float v, float lo, float hi, float hardLo, float hardHi) {
    if (v < lo) return std::max(hardLo, lo - (lo - v) * 0.35f);
    if (v > hi) return std::min(hardHi, hi + (v - hi) * 0.35f);
    return v;
}

void Board::CameraBox(float z, int mode, float& loX, float& hiX, float& loY, float& hiY) const {
    const bool meow = MeowburgTheme::Inst().mEnabled;
    float minY = meow ? -66.0f : 0.0f;
    if (meow) {
        for (const auto& p : GameLogic::Inst().mPlots) {
            minY = std::min(minY, p.pos.y - 16.0f);
        }
        minY = std::max(-80.0f, minY);
    }
    const float maxBottom = meow ? 614.0f : 630.0f;
    const float spanY = maxBottom - minY;
    const float visW = (float)WorldViewW() / std::max(0.1f, z);
    const float visH = (float)HudTopY() / std::max(0.1f, z);
    // 紧盒 = 基线行为：视野正好装下 1024 宽的世界（装不下就居中），竖直回到地面。
    if (visW >= 1024.0f) {
        loX = hiX = -(visW - 1024.0f) * 0.5f;
    } else {
        loX = 0.0f;
        hiX = 1024.0f - visW;
    }
    if (visH >= spanY) {
        loY = hiY = minY;
    } else {
        loY = minY;
        hiY = maxBottom - visH;
    }
    if (mode <= 0) return;
    // 余光按画布四边各算各的（左右各 360，上 ~30，下 ~170 —— 画布本身就不对称），
    // 再往里收 12 屏幕像素：拖到四角时屏幕四边 12px 带内仍是画布内部的像素，
    // 而不是画布最外那一列/那一行。mode 1 只借 60%，留给松手回弹。
    // 画布四边按主题取（meow 用 kArt*，classic 用 BG_01 的 1024x630）。
    // classic 的紧盒本来就已经贴着画布（横向 0..1024、纵向 0..630），四边余量算出来恒为 0 ——
    // 经典主题不做越界余光，橡皮筋退化成紧盒，相机永远离不开画布，就不会再露纯黑边/底部黑带。
    const float artL = meow ? kArtL : kClassicArtL;
    const float artR = meow ? kArtR : kClassicArtR;
    const float artT = meow ? kArtT : kClassicArtT;
    const float artB = meow ? kArtB : kClassicArtB;
    const float inset = 12.0f / std::max(0.1f, z);
    const float sl = std::max(0.0f, loX - artL - inset);
    const float sr = std::max(0.0f, artR - (hiX + visW) - inset);
    const float st = std::max(0.0f, loY - artT - inset);
    const float sb = std::max(0.0f, artB - (hiY + visH) - inset);
    const float k = (mode == 1) ? 0.6f : 1.0f;
    loX -= sl * k; hiX += sr * k;
    loY -= st * k; hiY += sb * k;
}

void Board::ClampCamera() {
    // 取景、选中聚焦、关卡初始化、QA pan: 等「程序摆位」的路径继续用紧盒，
    // 与基线构图逐像素一致；只有拖拽/滑行/双指锚点才吃余光。
    float loX = 0.0f, hiX = 0.0f, loY = 0.0f, hiY = 0.0f;
    CameraBox(mTargetZoom, 0, loX, hiX, loY, hiY);
    mTargetCamX = std::clamp(mTargetCamX, loX, hiX);
    mTargetCamY = std::clamp(mTargetCamY, loY, hiY);
    CameraBox(mCamZoom, 0, loX, hiX, loY, hiY);
    mCamX = std::clamp(mCamX, loX, hiX);
    mCamY = std::clamp(mCamY, loY, hiY);
}

void Board::FocusWorldPoint(float wx, float wy, bool instant) {
    mManualCam = false;
    mTargetCamX = wx - (WorldViewW() / std::max(0.1f, mTargetZoom)) * 0.5f;
    mTargetCamY = wy - (HudTopY() / std::max(0.1f, mTargetZoom)) * 0.48f;
    ClampCamera();
    if (instant) {
        mCamX = mTargetCamX;
        mCamY = mTargetCamY;
        ClampCamera();
    }
}

void Board::ScreenToWorld(int sx, int sy, float& wx, float& wy) const {
    wx = mCamX + (float)(sx - WorldViewX()) / std::max(0.1f, mCamZoom);
    wy = mCamY + (float)sy / std::max(0.1f, mCamZoom);
}

void Board::WorldToScreen(float wx, float wy, int& sx, int& sy) const {
    sx = WorldViewX() + (int)std::round((wx - mCamX) * mCamZoom);
    sy = (int)std::round((wy - mCamY) * mCamZoom);
}

void Board::LayoutHudWidgets() {
    auto& gl = GameLogic::Inst();
    int activeIdx = -1;
    if (gl.mActiveTab == BottomTab::GOALS) activeIdx = 0;
    else if (gl.mActiveTab == BottomTab::SPELLS) activeIdx = 1;
    else if (gl.mActiveTab == BottomTab::MATERIALS) activeIdx = 2;
    else if (gl.mActiveTab == BottomTab::BLUEPRINTS) activeIdx = 3;

    // meow 主题在 4:3 也走宽屏（IsMeowWideHud）；else 只剩经典主题（--classic / 设置关 meow）的 4:3 路径。
    if (IsMeowWideHud(*this)) {
        const bool meow = MeowburgTheme::Inst().mEnabled;
        for (int i = 0; i < 4; ++i) {
            if (!mTabBtns[i]) continue;
            if (meow) {
                mTabBtns[i]->Resize(16 + (i == activeIdx ? 4 : 0), 78 + i * 96, 86, 86);
            } else {
                mTabBtns[i]->Resize(12 + (i == activeIdx ? 4 : 0), 16 + i * 136, 124, 122);
            }
        }
        if (mSpeedBtn) {
            if (meow) mSpeedBtn->Resize(mWidth - 332, 8, 100, 52);
            else mSpeedBtn->Resize(12, 694, 124, 58);
            mSpeedBtn->mFontScale = meow ? 0.88f : 1.15f;
        }
        if (mMenuBtn) {
            if (meow) mMenuBtn->Resize(mWidth - 116, 8, 100, 52);
            else mMenuBtn->Resize(mWidth - 136, 16, 124, 56);
            mMenuBtn->mFontScale = meow ? 0.90f : 1.25f;
        }
        if (mZoomBtn) {
            if (meow) mZoomBtn->Resize(mWidth - 224, 8, 100, 52);
            else mZoomBtn->Resize(mWidth - 136, 82, 124, 56);
            mZoomBtn->mFontScale = meow ? 0.86f : 1.12f;
        }
        if (mSkipTutBtn) {
            // Tucked under the top-right utility cluster; at 4:3 the old y=368 slot
            // collided with the tutorial speech card.
            if (meow) mSkipTutBtn->Resize(mWidth - 156, 96, 140, 56);
            else mSkipTutBtn->Resize(mWidth - 136, 368, 124, 56);
            mSkipTutBtn->mFontScale = meow ? 1.0f : 1.12f;
        }
        if (mQuickActBtn) {
            mQuickActBtn->Resize(mWidth - 136, meow ? 620 : 682, 124, meow ? 64 : 68);
            mQuickActBtn->mFontScale = meow ? 1.0f : 1.16f;
        }
        if (mAiButlerBtn) {
            if (meow) mAiButlerBtn->Resize(mWidth - 164, 696, 148, 54);
            else mAiButlerBtn->Resize(mWidth - 136, 436, 124, 56);
            mAiButlerBtn->mFontScale = meow ? 0.92f : 1.08f;
        }
    } else {
        // Narrow layout (1024 logical width).
        // The Meowburg skin swapped in much larger art than the classic one
        // (ui_card_slot 180x132 vs BtnTab 84x100, ui_btn_cream 280x74 vs MenuBtn 86x38)
        // but these coordinates were still the ones tuned for the small art, which is
        // why the tab cards overlapped each other by ~96px and the menu button ran
        // 127px off the right edge and under the avatar disc.
        // 进入本分支必为 !meow（上方条件含 mEnabled），原 meowNarrow 专属覆盖恒不执行，已删除：
        // 【meow-narrow 恢复点】tab 84x96；menu 784-min(w,128)-10 / y=768-h-10 / w=min(w,128)；
        // skip 784-sw-10 / y=640（sw=min(w,128)）。改 IsMeowWideHud() 让 meow 走 4:3 后需补回这三处。
        // 92px pitch (was 82-84): the 84px cards overlapped their neighbour by 2px
        // (M5 P1-3: id1 20..104 vs id2 102..186). 92 leaves an 8px gap and keeps the
        // same 84x100 art untouched.
        const int tabX[4] = {20, 112, 204, 296};
        for (int i = 0; i < 4; ++i) {
            if (!mTabBtns[i]) continue;
            int w = mTabBtns[i]->mButtonImage ? mTabBtns[i]->mButtonImage->mWidth : 84;
            int h = mTabBtns[i]->mButtonImage ? mTabBtns[i]->mButtonImage->mHeight : 100;
            // Also lift them above the goals card (top y=617).
            int tabY = std::max(430, 612 - h);
            mTabBtns[i]->Resize(tabX[i], (i == activeIdx) ? tabY - 12 : tabY, w, h);
        }
        // Bottom-right avatar disc occupies [784,1024]x[538,768]; keep the menu button
        // entirely to its left, and never let it run past the canvas edge.
        if (mMenuBtn) {
            int w = mMenuBtn->mButtonImage ? mMenuBtn->mButtonImage->GetCelWidth() : 104;
            int h = mMenuBtn->mButtonImage ? mMenuBtn->mButtonImage->GetCelHeight() : 32;
            int mx = 871;
            // M5 P1-2: 86x38 art, but a 52px-tall hit box (art stays 86x38).
            KeepButtonVisual(mMenuBtn);
            mMenuBtn->Resize(mx, 695, w, std::max(52, h));
            mMenuBtn->mFontScale = 1.0f;
        }
        if (mSkipTutBtn) {
            int w = mSkipTutBtn->mButtonImage ? mSkipTutBtn->mButtonImage->GetCelWidth() : 138;
            int h = mSkipTutBtn->mButtonImage ? mSkipTutBtn->mButtonImage->GetCelHeight() : 36;
            // M5 P1-2: 138x36 art, 52px hit box.
            KeepButtonVisual(mSkipTutBtn);
            mSkipTutBtn->Resize(534, 540, w, std::max(52, h));
            mSkipTutBtn->mFontScale = 1.0f;
        }
        // Compact control row. The HUD pill chain ends at x=622, so start after it.
        int ctlX = 628;
        const int ctlGap = 8;
        if (mZoomBtn) {
            // M5 P1-2: 92x36 art, 52px hit box.
            KeepButtonVisual(mZoomBtn);
            mZoomBtn->Resize(ctlX, 8, 92, 52);
            mZoomBtn->mFontScale = 0.90f;
            ctlX += 92 + ctlGap;
        }
        if (mSpeedBtn) {
            // M5 P1-2: 96x36 art, 52px hit box.
            KeepButtonVisual(mSpeedBtn);
            mSpeedBtn->Resize(ctlX, 8, 96, 52);
            mSpeedBtn->mFontScale = 0.90f;
            ctlX += 96 + ctlGap;
        }
        if (mAiButlerBtn) {
            const int avail = std::max(60, (mWidth - 12) - ctlX);
            KeepButtonVisual(mAiButlerBtn);
            mAiButlerBtn->Resize(ctlX, 8, std::min(128, avail), 52);
            mAiButlerBtn->mFontScale = 0.88f;
        }
        if (mQuickActBtn) mQuickActBtn->mVisible = false;
    }
}

void Board::UpdateTabPositions() {
    LayoutHudWidgets();
}

void Board::UpdateModalButtons() {
    auto& gl = GameLogic::Inst();
    bool showVictory = (gl.mOutcome == LevelOutcome::WON_GOLD || gl.mOutcome == LevelOutcome::WON_SILVER) &&
                       (gl.mOutcomeTimer >= 1.25f);
    bool showLoss = (gl.mOutcome == LevelOutcome::LOST_TIMEOUT);
    bool show = mShowPauseModal || showVictory || showLoss;
    bool hideHud = mShowPauseModal || (gl.mOutcome != LevelOutcome::PLAYING);
    for (int i = 0; i < 4; ++i) {
        if (mTabBtns[i]) mTabBtns[i]->mVisible = !hideHud && (i < 3 || gl.mConfig.levelIdx > 0);
    }
    if (mMenuBtn) mMenuBtn->mVisible = !hideHud;
    if (mZoomBtn) mZoomBtn->mVisible = !hideHud;
    if (mSpeedBtn) mSpeedBtn->mVisible = !hideHud;
    if (mAiButlerBtn) mAiButlerBtn->mVisible = !hideHud && MeowburgTheme::Inst().mEnabled;
    if (mQuickActBtn && hideHud) mQuickActBtn->mVisible = false;
    for (auto& a : mActionBtns) {
        if (a.btn) a.btn->mVisible = !hideHud;
    }
    if (mSkipTutBtn) mSkipTutBtn->mVisible = !hideHud && gl.mTutorial.active;

    for (int i = 0; i < 3; ++i) mModalBtns[i]->mVisible = false;
    if (!show) return;

    if (MeowburgTheme::Inst().mEnabled) {
        int boxW = 440;
        int boxH = 456;
        int bx = (mWidth - boxW) / 2;
        int by = (768 - boxH) / 2;
        int bw = 240;
        int bh = 54;
        int cx = bx + (boxW - bw) / 2;
        for (int i = 0; i < 3; ++i) mModalBtns[i]->mFontScale = 1.0f;
        if (mShowPauseModal) {
            mModalBtns[0]->mLabel = u"继续筑梦";
            mModalBtns[0]->Resize(cx, by + 216, bw, bh);
            mModalBtns[0]->mVisible = true;
            mModalBtns[1]->mLabel = u"重玩本关";
            mModalBtns[1]->Resize(cx, by + 284, bw, bh);
            mModalBtns[1]->mVisible = true;
            mModalBtns[2]->mLabel = u"喵镇地图";
            mModalBtns[2]->Resize(cx, by + 352, bw, bh);
            mModalBtns[2]->mVisible = true;
        } else {
            // The medal card carries four stat rows plus the diary line, so its buttons sit
            // lower than the timeout card's; lifting both broke the win layout (the CTA covered
            // the diary line).
            const bool medalCard = (gl.mOutcome == LevelOutcome::WON_GOLD ||
                                    gl.mOutcome == LevelOutcome::WON_SILVER);
            mModalBtns[0]->mLabel = (gl.mOutcome == LevelOutcome::LOST_TIMEOUT) ? u"再试一次" : u"喵镇地图";
            mModalBtns[0]->Resize(cx, by + (medalCard ? 306 : 280), bw, bh);
            mModalBtns[0]->mVisible = true;
            mModalBtns[1]->mLabel = u"重玩本关";
            mModalBtns[1]->Resize(cx, by + (medalCard ? 372 : 346), bw, bh);
            mModalBtns[1]->mVisible = true;
        }
        return;
    }

    float mSc = IsWideLayout() ? 1.16f : 1.0f;
    int boxW = (int)std::round(374.0f * mSc);
    int boxH = (int)std::round(430.0f * mSc);
    int bx = (mWidth - boxW) / 2;
    int by = (768 - boxH) / 2;
    int baseW = mModalBtns[0]->mButtonImage ? mModalBtns[0]->mButtonImage->GetCelWidth() : 160;
    int baseH = mModalBtns[0]->mButtonImage ? mModalBtns[0]->mButtonImage->GetCelHeight() : 46;
    int bw = (int)std::round((float)baseW * mSc);
    int bh = (int)std::round((float)baseH * mSc);
    // M5 P1-2: classic 4:3 modal pills are 138x36; keep that art but expose 52px targets.
    // Wide classic keeps the 1.16x scaled layout untouched.
    const bool classic43 = !IsWideLayout();
    if (classic43) {
        for (int i = 0; i < 3; ++i) KeepButtonVisual(mModalBtns[i]);
        bh = std::max(52, bh);
    }
    int cx = bx + (boxW - bw) / 2;

    for (int i = 0; i < 3; ++i) mModalBtns[i]->mFontScale = mSc;
    if (mShowPauseModal) {
        mModalBtns[0]->mLabel = u"继续游戏";
        mModalBtns[0]->Resize(cx, by + (int)std::round(210.0f * mSc), bw, bh);
        mModalBtns[0]->mVisible = true;
        mModalBtns[1]->mLabel = u"重新开始";
        mModalBtns[1]->Resize(cx, by + (int)std::round(268.0f * mSc), bw, bh);
        mModalBtns[1]->mVisible = true;
        mModalBtns[2]->mLabel = u"世界地图";
        mModalBtns[2]->Resize(cx, by + (int)std::round(326.0f * mSc), bw, bh);
        mModalBtns[2]->mVisible = true;
    } else {
        mModalBtns[0]->mLabel = (gl.mOutcome == LevelOutcome::LOST_TIMEOUT) ? u"重新挑战" : u"世界地图";
        mModalBtns[0]->Resize(cx, by + (int)std::round(275.0f * mSc), bw, bh);
        mModalBtns[0]->mVisible = true;
        mModalBtns[1]->mLabel = u"重新开始";
        mModalBtns[1]->Resize(cx, by + (int)std::round(332.0f * mSc), bw, bh);
        mModalBtns[1]->mVisible = true;
    }
}

void Board::UpdateF(float dtFrac) {
    float rawDt = dtFrac * 0.01f;
    float dt = rawDt * (float)std::clamp(mApp ? mApp->mGameSpeedMul : 1, 1, 3);
    auto& gl = GameLogic::Inst();
    mGearAngle += dt * 1.4f;
    mBounceTime += rawDt;

    BottomTab prevTab = gl.mActiveTab;
    int prevPlot = gl.mSelectedPlot;
    bool prevBroken = (prevPlot >= 0 && prevPlot < (int)gl.mPlots.size()) ? gl.mPlots[prevPlot].isBroken : false;
    bool prevCursed = (prevPlot >= 0 && prevPlot < (int)gl.mPlots.size()) ? gl.mPlots[prevPlot].isCursed : false;
    bool prevForSale = (prevPlot >= 0 && prevPlot < (int)gl.mPlots.size()) ? gl.mPlots[prevPlot].isForSale : false;
    bool prevOffer = (prevPlot >= 0 && prevPlot < (int)gl.mPlots.size()) ? gl.mPlots[prevPlot].hasOffer : false;
    PlotJobType prevJob = (prevPlot >= 0 && prevPlot < (int)gl.mPlots.size()) ? gl.mPlots[prevPlot].jobType : PlotJobType::NONE;
    bool prevPendW = gl.mPendingWorkers > 0;
    bool prevPendM = gl.mPendingWood > 0;
    bool prevPendB = gl.mPendingBlueprint > 0;

    // Mission 2 · Part 2：只读快照（收租回绕 + 每格完工/驱邪），gl.Update 之后做 diff。
    FxSnapshotPrev(gl);
    gl.Update(dt);
    // Game-feel Pattern 1 (and its Gotcha): shake decay must run on REAL time. The trauma tiers are
    // tuned at 1x (0.30/0.60/0.90 trauma at 2.0/s -> 0.15/0.30/0.45 s), and MeowburgTheme::Update
    // decays them with the dt it is handed. Above 1x that dt is speed-scaled, which used to cut the
    // visible shake to 1/2 and 1/3 of its real duration. The theme still ticks on the scaled dt
    // (weather, particles, butler cadence); only the shake fields are rewound and re-advanced by
    // rawDt. AddShake() fires from GameLogic::Update / OnPlotJobComplete, never from inside
    // Theme::Update, so this snapshot cannot swallow an event. At 1x rawDt == dt exactly, so the
    // block is float-identical there (tier stays 30 ticks).
    auto& mt = MeowburgTheme::Inst();
    const float shakeTraumaBefore = mt.mShakeTrauma;
    const float shakeTimeBefore = mt.mShakeTime;
    mt.Update(gl, dt);
    if (shakeTraumaBefore > 0.0f && mt.mShakeTrauma < shakeTraumaBefore) { // theme's decay ran
        mt.mShakeTrauma = shakeTraumaBefore;
        mt.mShakeTime = shakeTimeBefore + rawDt;
        // 2.0/s is MeowburgTheme::Update's own decay constant: trauma / 2.0 s = tier duration.
        mt.mShakeTrauma = std::max(0.0f, mt.mShakeTrauma - 2.0f * rawDt);
        if (mt.mShakeTrauma == 0.0f) mt.mShakeTime = 0.0f;
    }

    // ==========================================================================================
    // Mission 2 · Part 2 — 高回报反馈链（纯视觉）。所有事件都是「状态 diff」观察出来的：
    // 这里只读 GameLogic/Economy，不写任何一个数值字段，判定与模拟保持逐位一致。
    // ==========================================================================================
    FxUpdateVisual(rawDt);   // hit-stop 由 fx 内部生效：只冻结金币/粒子/光环/胶囊，模拟照常
    if (MeowburgTheme::Inst().mEnabled) {
        // 竣工落震只走视觉字段：meow 主题按 mPlotLiftPx 抬建筑（经典主题在 DrawBuildingSprite 侧位移）
        auto& mtLift = MeowburgTheme::Inst();
        for (int i = 0; i < 32; ++i) mtLift.mPlotLiftPx[i] = FxPlotLiftPx(i);
    }
    if (sFxCanDiff) {
        const int nPlots = std::min((int)gl.mPlots.size(), kFxPrevCap);

        // (1) 收租：mRentProgress 越过 1.0 回绕的那一拍 —— 4–8 枚金币沿二次贝塞尔飞向顶栏胶囊
        if (gl.mRentProgress < sFxPrevRent && gl.mRentProgress < 0.5f) {
            float ox[kFxPrevCap];
            float oy[kFxPrevCap];
            int paying = 0;
            for (int i = 0; i < nPlots; ++i) {
                const auto& p = gl.mPlots[i];
                // 与 GameLogic::UpdateRentCycle 的收租判定同一条过滤（只读复刻，不参与计算）
                if (!p.isOwned || p.buildingType <= 0 || p.isBroken || p.isCursed || p.isForSale ||
                    p.jobType != PlotJobType::NONE) {
                    continue;
                }
                if (gl.mEcon.GetRent(p.buildingType, p.upgradeLevel) <= 0) continue;
                int sx = 0, sy = 0;
                WorldToScreen(p.pos.x + 128.0f, p.pos.y + 64.0f, sx, sy);   // 地块上方
                if (sx < WorldViewX() - 60 || sx > WorldViewX() + WorldViewW() + 60) continue;
                if (sy < -60 || sy > 768 + 60) continue;
                ox[paying] = (float)sx;
                oy[paying] = (float)sy;
                ++paying;
            }
            if (paying > 0) {
                const int total = std::clamp(paying * 2, 4, 8);   // 每回合 4–8 枚
                int spawned = 0;
                for (int k = 0; k < paying && spawned < total; ++k) {
                    const int share = std::max(1, (total - spawned) / (paying - k));
                    FxSpawnRentCoins(ox[k], oy[k], share);
                    spawned += share;
                }
                if (FxLogOn()) {
                    std::printf("FX rent t=%.2f plots=%d coins=%d from=(%.0f,%.0f)\n",
                                gl.mElapsedTime, paying, spawned, ox[0], oy[0]);
                    std::printf("FX pool %s\n", FxQaSummary().c_str());
                    std::fflush(stdout);
                }
            }
        }

        // (2)(3) 逐格 diff：新建/升级竣工 → 木屑+金星+落震；诅咒解除 → 光环+hit-stop+微震
        for (int i = 0; i < nPlots; ++i) {
            const auto& p = gl.mPlots[i];
            const bool justBuilt = (sFxPrev[i].bldg == 0 && p.buildingType > 0);
            const bool justUpgraded = (p.buildingType > 0 && p.upgradeLevel > sFxPrev[i].up);
            if (justBuilt || justUpgraded) {
                FxSpawnBuildDebris(p.pos.x + 128.0f, p.pos.y + 196.0f, justUpgraded);
                FxStartPlotLanding(i);
                if (FxLogOn()) {
                    std::printf("FX build t=%.2f plot=%d upgraded=%d particles=10..16wood+6..10star "
                                "liftMaxPx=6.0 durMs=220\n", gl.mElapsedTime, i, (int)justUpgraded);
                    std::printf("FX pool %s\n", FxQaSummary().c_str());
                    std::fflush(stdout);
                }
            }
            if (sFxPrev[i].cursed && !p.isCursed) {
                FxSpawnUncurseHalo(p.pos.x + 128.0f, p.pos.y + 108.0f);
                FxHitStop(0.08f);   // 80ms：只冻结视觉池时间（GameLogic::Update 已经跑完这一拍）
                auto& mtShake = MeowburgTheme::Inst();
                // AddShake 是叠加的：驱邪本身已有 0.90/7px 大档，硬补 1.5px 会把峰值抬到 8.5px，
                // 所以只在没有大档在跑时补这一记微震（档案里写清）。
                const float traumaBefore = mtShake.mShakeTrauma;
                const bool stacked = (traumaBefore >= 0.35f);
                if (!stacked) mtShake.AddShake(0.30f, 1.5f);
                if (FxLogOn()) {
                    std::printf("FX uncurse t=%.2f plot=%d rings=2 r=40..140 alpha=0.5..0 lifeMs=500 "
                                "hitStopMs=80 shakePeakPx=%.1f shake=%s traumaBefore=%.2f\n",
                                gl.mElapsedTime, i, stacked ? 0.0f : 1.5f,
                                stacked ? "skipped(stacked-on-large-tier)" : "fired",
                                traumaBefore);
                    std::printf("FX pool %s\n", FxQaSummary().c_str());
                    std::fflush(stdout);
                }
            }
        }
    }
    if (mAiButlerBtn && MeowburgTheme::Inst().mEnabled) {
        bool act = MeowburgTheme::Inst().mAIButlerEnabled;
        mAiButlerBtn->mLabel = act ? u"AI 代管中" : u"AI 喵管家";
        mAiButlerBtn->mButtonImage = mApp->mResourceMgr.GetImage(act ? "IMAGE_MEOW_BTN_GREEN" : "IMAGE_MEOW_BTN_AMBER");
        mAiButlerBtn->mOverImage = mApp->mResourceMgr.GetImage(act ? "IMAGE_MEOW_BTN_GREEN_OVER" : "IMAGE_MEOW_BTN_AMBER_OVER");
        mAiButlerBtn->mDownImage = mApp->mResourceMgr.GetImage(act ? "IMAGE_MEOW_BTN_GREEN_DOWN" : "IMAGE_MEOW_BTN_AMBER_DOWN");
    }

    // Smooth camera lerp: 1 - exp(-rate*dt) holds the same time constant if the tick
    // ever becomes variable. min(1, dt*10) only equalled it at the fixed 100 Hz step;
    // rate 10.5 reproduces the previous 0.1/frame at dt = 0.01.
    const float camAlpha = 1.0f - std::exp(-10.5f * rawDt);
    mTouchClock += rawDt;
    // 相机三盒：停靠盒(1)是拖拽/滑行静止后允许待的范围，硬盒(2)是橡皮筋极限，
    // 两者都在背景画布内留了 12 屏幕像素，所以任何缩放比下都不会露黑边/天空底缝。
    float loR = 0.0f, hiR = 0.0f, loRY = 0.0f, hiRY = 0.0f, loH = 0.0f, hiH = 0.0f, loHY = 0.0f, hiHY = 0.0f;
    CameraBox(mCamZoom, 1, loR, hiR, loRY, hiRY);       // 实际相机（可见视野）用的盒子
    CameraBox(mCamZoom, 2, loH, hiH, loHY, hiHY);
    // 目标位置必须按 **目标缩放** 的盒子来夹：缩放动画期间 mCamZoom 还没跟上，
    // 拿旧缩放夹会把双指刚算好的锚点位置直接夹掉（1.0->1.4 时首帧就丢掉 340px）。
    float loRT = 0.0f, hiRT = 0.0f, loRYT = 0.0f, hiRYT = 0.0f;
    CameraBox(mTargetZoom, 1, loRT, hiRT, loRYT, hiRYT);
    const bool dragging = mMapPointerDown && mIsDraggingMap;
    float gSpeed = std::sqrt(mGlideVX * mGlideVX + mGlideVY * mGlideVY) * mCamZoom; // 屏幕 px/s
    if (!mMapPointerDown && gSpeed > 0.0f) {
        // 惯性滑行：位置按世界速度积分，速度 v *= exp(-k·dt)；撞到停靠盒速度 ×0.4
        // 只衰减一次（每跨一次边界），谁都不瞬移。
        mCamX += mGlideVX * rawDt;
        mCamY += mGlideVY * rawDt;
        const float gk = std::exp(-kGlideDecayK * rawDt);
        mGlideVX *= gk;
        mGlideVY *= gk;
        if ((mCamX < loR || mCamX > hiR) && !mGlideHitX) { mGlideVX *= kGlideHitDamp; mGlideHitX = true; }
        if ((mCamY < loRY || mCamY > hiRY) && !mGlideHitY) { mGlideVY *= kGlideHitDamp; mGlideHitY = true; }
        if (mCamX > loR && mCamX < hiR) mGlideHitX = false;
        if (mCamY > loRY && mCamY < hiRY) mGlideHitY = false;
        gSpeed = std::sqrt(mGlideVX * mGlideVX + mGlideVY * mGlideVY) * mCamZoom;
        if (gSpeed < kGlideStopPx) { mGlideVX = mGlideVY = 0.0f; gSpeed = 0.0f; }
    }
    if (dragging) {
        // 拖动中实际位置由 MouseMove 直写（含橡皮筋），目标跟随以免阻尼跟手指打架。
        mTargetCamX = mCamX;
        mTargetCamY = mCamY;
    } else if (gSpeed > 0.0f) {
        // 滑行中：目标夹回停靠盒，越界部分交给下面同一条 1-exp(-10.5·dt) 指数回弹。
        mTargetCamX = std::clamp(mCamX, loR, hiR);
        mTargetCamY = std::clamp(mCamY, loRY, hiRY);
    } else {
        // 双指摆下的位置用硬盒（保锚点），其余（取景/点选/松手回弹）用停靠盒。
        float loX = 0.0f, hiX = 0.0f, loY = 0.0f, hiY = 0.0f;
        if (mPinchHold) {
            CameraBox(mTargetZoom, 2, loX, hiX, loY, hiY);
        } else {
            loX = loRT; hiX = hiRT; loY = loRYT; hiY = hiRYT;
        }
        mTargetCamX = std::clamp(mTargetCamX, loX, hiX);
        mTargetCamY = std::clamp(mTargetCamY, loY, hiY);
    }
    mCamZoom += (mTargetZoom - mCamZoom) * camAlpha;
    mCamX += (mTargetCamX - mCamX) * camAlpha;
    mCamY += (mTargetCamY - mCamY) * camAlpha;
    // 硬盒兜底（画布内再收 12 屏幕像素）：任何路径都不会把画面推出画布。
    // 只在越过边界的那一步生效（位移 <= 一帧滑行量），并把朝外的速度零掉，不抖不瞬移。
    if (mCamX < loH) { mCamX = loH; if (mGlideVX < 0.0f) mGlideVX = 0.0f; }
    if (mCamX > hiH) { mCamX = hiH; if (mGlideVX > 0.0f) mGlideVX = 0.0f; }
    if (mCamY < loHY) { mCamY = loHY; if (mGlideVY < 0.0f) mGlideVY = 0.0f; }
    if (mCamY > hiHY) { mCamY = hiHY; if (mGlideVY > 0.0f) mGlideVY = 0.0f; }

    if (gl.mSelectedPlot != mLastFocusPlot) {
        mLastFocusPlot = gl.mSelectedPlot;
        if (!mManualCam && !(IsWideLayout() && MeowburgTheme::Inst().mEnabled && mZoomMode == 0) &&
            gl.mSelectedPlot >= 0 && gl.mSelectedPlot < (int)gl.mPlots.size()) {
            const auto& sp = gl.mPlots[gl.mSelectedPlot];
            FocusWorldPoint(sp.pos.x + 128.0f, sp.pos.y + 128.0f, false);
        }
    }

    // Update Right Wing Quick-Action button
    if (mQuickActBtn) {
        if (IsMeowWideHud(*this) && !mShowPauseModal && gl.mOutcome == LevelOutcome::PLAYING &&
            gl.mSelectedPlot >= 0 && gl.mSelectedPlot < (int)gl.mPlots.size()) {
            const auto& sp = gl.mPlots[gl.mSelectedPlot];
            std::u16string qLbl;
            int dupActionId = -1;
            if (!sp.isOwned) {
                qLbl = u"购买地产";
                dupActionId = BTN_BUY_PLOT;
            } else if (sp.isBroken && sp.jobType == PlotJobType::NONE) {
                qLbl = u"一键修理";
                dupActionId = BTN_ACT_REPAIR;
            } else if (sp.buildingType >= 1 && sp.buildingType <= 6 && sp.jobType == PlotJobType::NONE &&
                       sp.upgradeLevel < gl.GetMaxUpgradeLevel(sp)) {
                qLbl = u"快速升级";
                dupActionId = BTN_ACT_UPGRADE;
            }
            // The tray already carries this exact action on its card: showing the same verb twice
            // on one screen read as two competing purchase entries.
            bool trayAlreadyHasIt = false;
            if (dupActionId >= 0) {
                for (const auto& ab : mActionBtns) {
                    if (ab.btn && ab.btn->mVisible && ab.id == dupActionId) { trayAlreadyHasIt = true; break; }
                }
            }
            mQuickActBtn->mLabel = qLbl;
            mQuickActBtn->mVisible = !qLbl.empty() && !trayAlreadyHasIt;
        } else {
            mQuickActBtn->mVisible = false;
        }
    }

    bool curBroken = (prevPlot >= 0 && prevPlot < (int)gl.mPlots.size()) ? gl.mPlots[prevPlot].isBroken : false;
    bool curCursed = (prevPlot >= 0 && prevPlot < (int)gl.mPlots.size()) ? gl.mPlots[prevPlot].isCursed : false;
    bool curForSale = (prevPlot >= 0 && prevPlot < (int)gl.mPlots.size()) ? gl.mPlots[prevPlot].isForSale : false;
    bool curOffer = (prevPlot >= 0 && prevPlot < (int)gl.mPlots.size()) ? gl.mPlots[prevPlot].hasOffer : false;
    PlotJobType curJob = (prevPlot >= 0 && prevPlot < (int)gl.mPlots.size()) ? gl.mPlots[prevPlot].jobType : PlotJobType::NONE;
    bool curPendW = gl.mPendingWorkers > 0;
    bool curPendM = gl.mPendingWood > 0;
    bool curPendB = gl.mPendingBlueprint > 0;
    if (prevTab != gl.mActiveTab || prevPlot != gl.mSelectedPlot || prevBroken != curBroken ||
        prevCursed != curCursed || prevForSale != curForSale || prevOffer != curOffer ||
        prevJob != curJob || prevPendW != curPendW || prevPendM != curPendM || prevPendB != curPendB) {
        mHoveredBtnId = -1;
        UpdateTabPositions();
        RebuildActionButtons();
    } else {
        UpdateLeftPanelInfo();
    }

    // Dynamic exact tutorial arrow target computed from live widget & plot positions
    if (gl.mTutorial.active) {
        auto findBtn = [&](int bid) -> const ActionSlotBtn* {
            for (const auto& a : mActionBtns) {
                if (a.id == bid && a.btn && a.btn->mVisible) return &a;
            }
            return nullptr;
        };
        auto findEmptyPlot = [&]() -> int {
            for (int i = 0; i < (int)gl.mPlots.size(); ++i) {
                if (gl.mPlots[i].isOwned && gl.mPlots[i].buildingType == 0 && gl.mPlots[i].jobType == PlotJobType::NONE) {
                    return i;
                }
            }
            return -1;
        };
        auto findBrokenPlot = [&]() -> int {
            for (int i = 0; i < (int)gl.mPlots.size(); ++i) {
                if (gl.mPlots[i].isOwned && gl.mPlots[i].isBroken) return i;
            }
            return -1;
        };
        // Meowburg keeps the tab cards in the left column at every aspect, so the
        // arrow target must use the wide-layout coordinates there too.
        const bool tutWide = IsMeowWideHud(*this);
        int ax = -1, ay = -1;
        int wxTarget = -1, wyTarget = -1;
        int arrowDir = 0;
        auto aimTab = [&](int idx) {
            if (!mTabBtns[idx]) return;
            if (MeowburgTheme::Inst().mEnabled) {
                // Left-wing journal cards: park the arrow right of the card, pointing left,
                // instead of stacking it over the top HUD pills.
                ax = mTabBtns[idx]->mX + mTabBtns[idx]->mWidth;
                ay = mTabBtns[idx]->mY + mTabBtns[idx]->mHeight / 2;
                arrowDir = 1;
            } else if (tutWide) {
                ax = mTabBtns[idx]->mX + mTabBtns[idx]->mWidth / 2;
                ay = mTabBtns[idx]->mY + 14;
            } else {
                ax = mTabBtns[idx]->mX + mTabBtns[idx]->mWidth / 2;
                ay = mTabBtns[idx]->mY;
            }
        };
        switch (gl.mTutorial.step) {
            case 1:
                if (mSkipTutBtn && mSkipTutBtn->mVisible) {
                    ax = mSkipTutBtn->mX + mSkipTutBtn->mWidth / 2;
                    ay = mSkipTutBtn->mY + 6;
                }
                break;
            case 2:
            case 26:
                aimTab(0);
                break;
            case 3:
            case 16: {
                int pi = findEmptyPlot();
                if (pi >= 0) {
                    wxTarget = (int)gl.mPlots[pi].pos.x + 128;
                    wyTarget = (int)gl.mPlots[pi].pos.y + (MeowburgTheme::Inst().mEnabled ? 158 : 128);
                }
                break;
            }
            case 4:
            case 17:
                if (const auto* b = findBtn(BTN_PLOT_HOUSES)) {
                    ax = b->btn->mX + b->btn->mWidth / 2; ay = b->btn->mY;
                } else {
                    int pi = findEmptyPlot();
                    if (pi >= 0) {
                        wxTarget = (int)gl.mPlots[pi].pos.x + 128;
                        wyTarget = (int)gl.mPlots[pi].pos.y + (MeowburgTheme::Inst().mEnabled ? 158 : 128);
                    }
                }
                break;
            case 5:
            case 18:
                if (const auto* b = findBtn(BTN_BUILD_BASE + 1)) {
                    ax = b->btn->mX + b->btn->mWidth / 2; ay = b->btn->mY;
                } else if (const auto* hb = findBtn(BTN_PLOT_HOUSES)) {
                    ax = hb->btn->mX + hb->btn->mWidth / 2; ay = hb->btn->mY;
                }
                break;
            case 10:
                aimTab(1);
                break;
            case 11:
                if (const auto* b = findBtn(BTN_HIRE_1)) {
                    ax = b->btn->mX + b->btn->mWidth / 2; ay = b->btn->mY;
                } else {
                    aimTab(1);
                }
                break;
            case 13:
                aimTab(2);
                break;
            case 14:
                if (const auto* b = findBtn(BTN_MAT_BASE + 1)) {
                    ax = b->btn->mX + b->btn->mWidth / 2; ay = b->btn->mY;
                } else {
                    aimTab(2);
                }
                break;
            case 21: {
                int bi = findBrokenPlot();
                if (bi >= 0) {
                    wxTarget = (int)gl.mPlots[bi].pos.x + 128;
                    wyTarget = (int)gl.mPlots[bi].pos.y + (MeowburgTheme::Inst().mEnabled ? 104 : 62);
                }
                break;
            }
            case 22:
                if (const auto* b = findBtn(BTN_ACT_REPAIR)) {
                    ax = b->btn->mX + b->btn->mWidth / 2; ay = b->btn->mY;
                } else {
                    int bi = findBrokenPlot();
                    if (bi >= 0) {
                        wxTarget = (int)gl.mPlots[bi].pos.x + 128;
                        wyTarget = (int)gl.mPlots[bi].pos.y + (MeowburgTheme::Inst().mEnabled ? 104 : 62);
                    }
                }
                break;
            case 24:
                if (const auto* b = findBtn(BTN_ACT_UPGRADE)) {
                    ax = b->btn->mX + b->btn->mWidth / 2; ay = b->btn->mY;
                }
                break;
            case 27:
                if (IsWideLayout()) {
                    if (MeowburgTheme::Inst().mEnabled) { ax = 160 + 71; ay = 64; }
                    else { ax = 156 + (int)(40 * 1.30f); ay = (int)(68 * 1.30f); }
                } else { ax = 40; ay = 68; }
                break;
            case 28:
                if (IsWideLayout()) {
                    if (MeowburgTheme::Inst().mEnabled) { ax = 160 + 150 + 92; ay = 64; }
                    else { ax = 156 + (int)(220 * 1.30f); ay = (int)(40 * 1.30f); }
                } else { ax = 220; ay = 40; }
                break;
            default: break;
        }
        if (wxTarget >= 0 && wyTarget >= 0) {
            if (gl.mTutorial.step != mLastFocusTutStep) {
                mLastFocusTutStep = gl.mTutorial.step;
                FocusWorldPoint((float)wxTarget, (float)wyTarget, false);
            }
            WorldToScreen((float)wxTarget, (float)wyTarget, ax, ay);
        } else {
            mLastFocusTutStep = gl.mTutorial.step;
        }
        gl.mTutorialArrowDir = arrowDir;
        gl.SetTutorialArrowTarget(ax, ay);
    }

    if (mSkipTutBtn) mSkipTutBtn->mVisible = gl.mTutorial.active && !mShowPauseModal && gl.mOutcome == LevelOutcome::PLAYING;
    UpdateModalButtons();
}

void Board::Draw(Sexy::Graphics* g) {
    auto& gl = GameLogic::Inst();
    auto& r = Renderer::Inst();
    const auto& db = MetaDB::Inst();

    g->PushState();
    g->SetClipRect(WorldViewX(), 0, WorldViewW(), HudTopY());
    g->TranslateF((float)WorldViewX(), 0.0f);
    g->SetScale(mCamZoom, mCamZoom, 0.0f, 0.0f);
    // Visual-only shake: the camera offset never touches simulation coordinates.
    float shakeX = 0.0f, shakeY = 0.0f;
    if (MeowburgTheme::Inst().mEnabled) {
        shakeX = MeowburgTheme::Inst().GetShakeOffsetX();
        shakeY = MeowburgTheme::Inst().GetShakeOffsetY();
    }
    g->TranslateF(-mCamX + shakeX / mCamZoom, -mCamY + shakeY / mCamZoom);
    if (MeowburgTheme::Inst().mEnabled) {
        auto& mtWorld = MeowburgTheme::Inst();
        mtWorld.mWorldScale = mCamZoom;
        mtWorld.mWorldScreenOffX = (float)WorldViewX() - mCamX * mCamZoom;
        mtWorld.mWorldScreenOffY = -mCamY * mCamZoom;
        mtWorld.mHudLeftInset = (mWidth >= 160) ? 110 : 0;
        mtWorld.DrawWorld(g, &mApp->mResourceMgr, mBounceTime);
    } else {
        r.DrawBoardWorld(g, mGearAngle);
    }
    // Mission 2 · Part 2：木屑 / 金星 / 驱邪光环留在世界层（在世界变换内画完，随后才画 HUD，
    // 所以永远压在 HUD 之下，不会穿到顶栏/胶囊上）。
    FxDrawWorldFx(g, &mApp->mResourceMgr);
    g->PopState();

    // Curse mood layer: while any owned house is wrapped by a yarn spirit the town gets a
    // restrained purple vignette plus a status pill, so "cursed" cannot be mistaken for a
    // normal mid-level board (an earlier QA pass flagged the state as visually missing).
    if (MeowburgTheme::Inst().mEnabled) {
        int cursedCount = 0;
        for (const auto& cp : gl.mPlots) {
            if (cp.isOwned && cp.isCursed) ++cursedCount;
        }
        if (cursedCount > 0) {
            const int topH = HudTopY();
            g->SetColor(Sexy::Color(90, 30, 140, 10));
            g->FillRect(Sexy::Rect(0, 0, mWidth, topH));
            // Dark-violet vignette: the old additive rim brightened the border (L 73-77 vs
            // centre 67) and read as a hoop of fog. A graded NORMAL-blend indigo-violet keeps
            // R/B above G (so it still reads violet) while genuinely darkening the perimeter.
            const int steps = 8, th = 46;
            const int bandAlpha[8] = {104, 84, 66, 50, 37, 26, 18, 12};
            for (int i = 0; i < steps; ++i) {
                const int a = bandAlpha[i];
                if (a <= 0) break;
                const int d = i * th;
                g->SetColor(Sexy::Color(58, 16, 118, a));
                g->FillRect(Sexy::Rect(0, d, mWidth, th));
                g->FillRect(Sexy::Rect(0, topH - d - th, mWidth, th));
                g->FillRect(Sexy::Rect(d, 0, th, topH));
                g->FillRect(Sexy::Rect(mWidth - d - th, 0, th, topH));
            }
            // The left tab cards are widgets (drawn after this pass) and their card art is ~85%
            // alpha, so the vignette tinted that column while the hand-drawn pills stayed neutral.
            // Laying the same card art twice under their exact rects makes the column opaque.
            if (Sexy::Image* tabCard = mApp->mResourceMgr.GetImage("IMAGE_MEOW_CARD_SLOT")) {
                for (int t = 0; t < 4; ++t) {
                    const int ty = 78 + t * 96;
                    for (int pass = 0; pass < 2; ++pass) {
                        g->DrawImageStretched(tabCard, Sexy::Rect(16, ty, 86, 86),
                                              Sexy::Rect(0, 0, tabCard->mWidth, tabCard->mHeight));
                    }
                }
            }
            Sexy::Image* pill = mApp->mResourceMgr.GetImage("IMAGE_MEOW_PILL_HUD");
            Sexy::ImageFont* fntPill = mApp->mResourceMgr.GetFont("FONT_MEOW_TXT");
            if (pill) {
                const int pw = 236, ph = 40;
                const int pxp = (mWidth - pw) / 2, pyp = 512;
                const int iw = pill->mWidth, ih = pill->mHeight;
                const int cap = std::min(std::min(ph / 2, iw / 2), pw / 2);
                const int midDst = pw - cap * 2;
                const int midSrc = iw - cap * 2;
                g->SetColorizeImages(true);
                g->SetColor(Sexy::Color(128, 86, 172, 240));
                for (int pass = 0; pass < 2; ++pass) {
                    g->DrawImageStretched(pill, Sexy::Rect(pxp, pyp, cap, ph), Sexy::Rect(0, 0, cap, ih));
                    if (midDst > 0 && midSrc > 0) {
                        g->DrawImageStretched(pill, Sexy::Rect(pxp + cap, pyp, midDst, ph),
                                              Sexy::Rect(cap, 0, midSrc, ih));
                    }
                    g->DrawImageStretched(pill, Sexy::Rect(pxp + pw - cap, pyp, cap, ph),
                                          Sexy::Rect(iw - cap, 0, cap, ih));
                }
                g->SetColorizeImages(false);
                if (fntPill) {
                    std::u16string txt = u"毛线精怪捣蛋中";
                    if (cursedCount > 1) {
                        txt += u" × " + AsciiU16(std::to_string(cursedCount));
                    }
                    g->SetFont(fntPill);
                    g->SetColor(Sexy::Color(255, 248, 232, 255));
                    g->DrawFittedString(txt, pxp + 16, pw - 32, pyp + 26, 0, 2, 0.74f);
                }
            }
        }
    }

    r.DrawBoardHUD(g, mGearAngle, mBounceTime, mShowPauseModal || gl.mOutcome != LevelOutcome::PLAYING);
    if (MeowburgTheme::Inst().mEnabled) {
        const auto& mt = MeowburgTheme::Inst();
        const int ep = LevelConfig::GetEpisodeForLevel(gl.mConfig.levelIdx);
        const float hudNight = std::clamp(std::max(mt.GetWeatherFactor(CatWeatherType::STARLIGHT),
                                                   (ep == 6) ? 0.58f : 0.0f), 0.0f, 1.0f);
        auto lerpHudCol = [](const Sexy::Color& a, const Sexy::Color& b, float t) {
            return Sexy::Color(
                (int)std::round(a.mRed + (b.mRed - a.mRed) * t),
                (int)std::round(a.mGreen + (b.mGreen - a.mGreen) * t),
                (int)std::round(a.mBlue + (b.mBlue - a.mBlue) * t),
                (int)std::round(a.mAlpha + (b.mAlpha - a.mAlpha) * t));
        };
        const bool useNightTint = (hudNight > 0.02f);
        const Sexy::Color cardTint = lerpHudCol(Sexy::Color(255, 255, 255, 255), Sexy::Color(56, 74, 116, 255), hudNight);
        const Sexy::Color pillTint = lerpHudCol(Sexy::Color(255, 255, 255, 255), Sexy::Color(68, 88, 134, 255), hudNight);
        const Sexy::Color pillText = lerpHudCol(Sexy::Color(68, 38, 16, 255), Sexy::Color(246, 240, 224, 255), hudNight);
        const Sexy::Color pillHi   = lerpHudCol(Sexy::Color(44, 24, 8, 255), Sexy::Color(255, 232, 164, 255), hudNight);
        for (int i = 0; i < 4; ++i) {
            if (mTabBtns[i]) {
                mTabBtns[i]->mUseImageTint = useNightTint;
                mTabBtns[i]->mImageTint = cardTint;
            }
        }
        for (auto* pb : {mMenuBtn, mZoomBtn, mSpeedBtn}) {
            if (pb) {
                pb->mUseImageTint = useNightTint;
                pb->mImageTint = pillTint;
                pb->SetColor(Sexy::ButtonWidget::COLOR_LABEL, pillText);
                pb->SetColor(Sexy::ButtonWidget::COLOR_LABEL_HILITE, pillHi);
            }
        }
        for (auto& a : mActionBtns) {
            if (a.btn) {
                a.btn->mUseImageTint = useNightTint;
                a.btn->mImageTint = cardTint;
            }
        }
        MeowburgTheme::Inst().DrawAIButlerToast(g, &mApp->mResourceMgr, mWidth);
    }

    if (mShowPauseModal) {
        if (MeowburgTheme::Inst().mEnabled) {
            r.DrawBoardModal(g, u"游戏暂停", u"喝口热牛奶，随时都能继续筑梦喵！", 0);
        } else {
            r.DrawBoardModal(g, u"游戏暂停", u"你可以继续游戏、重新开始本关，或返回世界地图。", 0);
        }
    } else if (gl.mOutcome == LevelOutcome::WON_GOLD || gl.mOutcome == LevelOutcome::WON_SILVER) {
        int tier = (gl.mOutcome == LevelOutcome::WON_GOLD) ? 1 : 2;
        if (MeowburgTheme::Inst().mEnabled) {
            r.DrawBoardModal(g, tier == 1 ? u"喵呜大丰收！" : u"圆满筑梦成功！", u"", tier);
        } else {
            const std::u16string* titles = db.GetStrArray(0x2cb);
            int idx = (gl.mOutcome == LevelOutcome::WON_GOLD) ? 0 : 1;
            r.DrawBoardModal(g, titles ? titles[idx] : u"妙极了!", u"", tier);
        }
    } else if (gl.mOutcome == LevelOutcome::LOST_TIMEOUT) {
        if (MeowburgTheme::Inst().mEnabled) {
            r.DrawBoardModal(g, u"时间到啦喵~", u"别灰心，多请几位橘猫木匠或开启 AI 喵管家再试一次吧！", 0);
        } else {
            const std::u16string* titles = db.GetStrArray(0x2cb);
            const std::u16string* bodies = db.GetStrArray(0x2d1);
            r.DrawBoardModal(g, titles ? titles[2] : u"失败是成功之母", bodies ? bodies[2] : u"时间到了，再来一次吧!", 0);
        }
    }
}

void Board::DrawOverlay(Sexy::Graphics* g) {
    auto& gl = GameLogic::Inst();
    if (mShowPauseModal || gl.mOutcome != LevelOutcome::PLAYING) return;

    const bool meow = MeowburgTheme::Inst().mEnabled;
    auto* fntLbl = meow ? mApp->mResourceMgr.GetFont("FONT_MEOW_TXT") : mApp->mResourceMgr.GetFont("FONT_LABEL");
    auto* fntMeowBtn = mApp->mResourceMgr.GetFont("FONT_MEOW_BTN");
    Sexy::Image* lockImg = mApp->mResourceMgr.GetImage("IMAGE_BTN_LOCKED");
    bool wide = IsWideLayout();

    if (meow) {
        const auto& mt = MeowburgTheme::Inst();
        const int ep = LevelConfig::GetEpisodeForLevel(gl.mConfig.levelIdx);
        const float hudNight = std::clamp(std::max(mt.GetWeatherFactor(CatWeatherType::STARLIGHT),
                                                   (ep == 6) ? 0.58f : 0.0f), 0.0f, 1.0f);
        auto lerpHudCol = [](const Sexy::Color& a, const Sexy::Color& b, float t) {
            return Sexy::Color(
                (int)std::round(a.mRed + (b.mRed - a.mRed) * t),
                (int)std::round(a.mGreen + (b.mGreen - a.mGreen) * t),
                (int)std::round(a.mBlue + (b.mBlue - a.mBlue) * t),
                (int)std::round(a.mAlpha + (b.mAlpha - a.mAlpha) * t));
        };
        // Cozy hand-drawn Left-Wing Tab Cards (NO medieval PopCap wizard hat!)
        const std::u16string tabNames[4] = {u"目标手账", u"猫工·魔法", u"原木铺", u"猫屋蓝图"};
        const char* tabIcons[4] = {
            "IMAGE_MEOW_ICON_COIN", "IMAGE_MEOW_ICON_HARDHAT", "IMAGE_MEOW_ICON_WOOD", "IMAGE_MEOW_HOUSE_2"
        };
        for (int i = 0; i < 4; ++i) {
            if (!mTabBtns[i] || !mTabBtns[i]->mVisible) continue;
            bool isAct = ((i == 0 && gl.mActiveTab == BottomTab::GOALS) ||
                          (i == 1 && gl.mActiveTab == BottomTab::SPELLS) ||
                          (i == 2 && gl.mActiveTab == BottomTab::MATERIALS) ||
                          (i == 3 && gl.mActiveTab == BottomTab::BLUEPRINTS));
            int bx = mTabBtns[i]->mX;
            int by = mTabBtns[i]->mY;
            int bw = mTabBtns[i]->mWidth;
            int bh = mTabBtns[i]->mHeight;
            if (isAct) {
                g->SetColor(Sexy::Color(52, 188, 118, 235));
                g->FillRect(Sexy::Rect(bx + 6, by + 16, 4, bh - 32));
            }
            if (Sexy::Image* ic = mApp->mResourceMgr.GetImage(tabIcons[i])) {
                int iw = (i == 3) ? 46 : 40;
                int ih = iw;
                g->DrawImageStretched(ic, Sexy::Rect(bx + (bw - iw) / 2, by + 10, iw, ih),
                                      Sexy::Rect(0, 0, ic->mWidth, ic->mHeight));
            }
            if (fntLbl) {
                g->SetFont(fntLbl);
                g->SetColor(isAct
                    ? lerpHudCol(Sexy::Color(32, 148, 86, 255), Sexy::Color(148, 246, 188, 255), hudNight)
                    : lerpHudCol(Sexy::Color(58, 32, 12, 255), Sexy::Color(236, 242, 255, 255), hudNight));
                std::u16string tName = (i == 1) ? u"猫工与魔法" : tabNames[i];
                // 9px side inset (was 6): 「目标手账」 used to touch the card outline.
                g->DrawFittedString(tName, bx + 9, bw - 18, by + bh - 12, 0, 2, 0.65f);
            }
        }

        // Cozy Stitched Action Cards along the bottom dock
        for (const auto& a : mActionBtns) {
            if (!a.btn || !a.btn->mVisible) continue;
            const int bx = a.btn->mX;
            const int by = a.btn->mY;
            const int bw = a.btn->mWidth;
            const int bh = a.btn->mHeight;

            if (a.icon) {
                Sexy::Rect src = (a.iconCel >= 0)
                    ? a.icon->GetCelRect(a.iconCel)
                    : Sexy::Rect(0, 0, a.icon->mWidth, a.icon->mHeight);
                bool hasSub = a.locked || !a.subLabel.empty();
                int maxBoxW = bw - 26;
                int maxBoxH = hasSub ? (bh - 66) : (bh - 48);
                float sc = std::min((float)maxBoxW / std::max(1, src.mWidth),
                                    (float)maxBoxH / std::max(1, src.mHeight));
                int dw = std::max(16, (int)std::round((float)src.mWidth * sc));
                int dh = std::max(16, (int)std::round((float)src.mHeight * sc));
                int ix = bx + (bw - dw) / 2;
                int iy = by + 35 + (maxBoxH - dh) / 2;
                if (a.locked) {
                    g->SetColorizeImages(true);
                    g->SetColor(Sexy::Color(180, 170, 155, 165));
                }
                g->DrawImageStretched(a.icon, Sexy::Rect(ix, iy, dw, dh), src);
                g->SetColorizeImages(false);
            }

            if (fntLbl && !a.titleLabel.empty()) {
                g->SetFont(fntLbl);
                g->SetColor(a.locked
                    ? lerpHudCol(Sexy::Color(84, 66, 50, 255), Sexy::Color(146, 162, 196, 255), hudNight)
                    : lerpHudCol(Sexy::Color(64, 36, 16, 255), Sexy::Color(242, 246, 255, 255), hudNight));
                // +32 instead of +27: the card art's rounded top sits above the widget rect, so
                // the blueprint names were touching the描边 (4:3 tab3 check).
                // M5 P2-4: 4:3 cards are 64px wide and the 0.68 floor overflowed the 48px
                // text box to 3px/1px side padding. 4px insets + 0.62 floor keep >=4px ink
                // clearance on both sides; wide cards keep the original 8px insets.
                const int namePad = wide ? 8 : 4;
                g->DrawFittedString(a.titleLabel, bx + namePad, bw - namePad * 2, by + 32, 0, 2,
                                    wide ? 0.68f : 0.62f);
            }
            if (fntLbl) {
                std::u16string sub = a.locked ? u"未解锁" : a.subLabel;
                if (!sub.empty()) {
                    g->SetFont(fntLbl);
                    // Contrast on the cream slot (#F1EBE0): affordable 7.6:1, unaffordable 5.8:1,
                    // locked 6.9:1 (was 4.9/4.4/4.6 nominal, ~3.4/2.4 once the 0.68 glyph blend is
                    // counted). Same warm-coffee / deep-brown family, one step darker.
                    Sexy::Color subCol = a.locked
                        ? lerpHudCol(Sexy::Color(92, 76, 58, 255), Sexy::Color(146, 162, 196, 255), hudNight)
                        : (a.affordable
                            ? lerpHudCol(Sexy::Color(120, 54, 10, 255), Sexy::Color(255, 214, 124, 255), hudNight)
                            : lerpHudCol(Sexy::Color(168, 44, 26, 255), Sexy::Color(255, 132, 118, 255), hudNight));
                    g->SetColor(subCol);
                    // 4:3 docks 71px cards: the 0.68 floor squeezed "$65,000" down to 9px glyphs
                    // (native is 11px). 1.0f fixed the height but every 8-char price ("$100,000")
                    // then painted 2px past the 1px frame on both sides. 0.875f clears the frame
                    // but its extra downscale blends the glyph to 4.24-4.56:1; 0.9f keeps 63px
                    // ink inside the 66px cream interior with the full 5.4:1 ink. Wide keeps 0.68.
                    g->DrawFittedString(sub, bx + 8, bw - 16, by + bh - 16, 0, 2, wide ? 0.68f : 0.9f);
                }
            }

            float cdFrac = -1.0f;
            if (a.id == BTN_SPELL_1 && gl.mSpeedSpellTimer > 0.0f) cdFrac = std::clamp(gl.mSpeedSpellTimer / 25.0f, 0.0f, 1.0f);
            else if (a.id == BTN_SPELL_2 && gl.mEuphoriaSpellTimer > 0.0f) cdFrac = std::clamp(gl.mEuphoriaSpellTimer / 25.0f, 0.0f, 1.0f);
            else if (a.id == BTN_SPELL_3 && gl.mCharmSpellTimer > 0.0f) cdFrac = std::clamp(gl.mCharmSpellTimer / 35.0f, 0.0f, 1.0f);
            if (cdFrac >= 0.0f) {
                int barW = bw - 18;
                g->SetColor(Sexy::Color(92, 58, 28, 180));
                g->FillRect(Sexy::Rect(bx + 9, by + bh - 26, barW, 6));
                g->SetColor(Sexy::Color(96, 198, 78, 255));
                g->FillRect(Sexy::Rect(bx + 9, by + bh - 26, (int)(barW * cdFrac), 6));
            }
        }

        // Delivery progress bar in warm Meowburg journal style
        float delivFrac = -1.0f;
        std::u16string delivText;
        if (gl.mActiveTab == BottomTab::SPELLS && gl.mPendingWorkers > 0) {
            delivFrac = std::clamp(gl.mWorkerHireTimer / std::max(0.01f, gl.mWorkerHireDuration), 0.0f, 1.0f);
            delivText = u"正在召唤 " + AsciiU16(std::to_string(gl.mPendingWorkers)) + u" 只橘猫木匠赶来小镇...";
        } else if (gl.mActiveTab == BottomTab::MATERIALS && gl.mPendingWood > 0) {
            delivFrac = std::clamp(gl.mWoodDeliveryTimer / std::max(0.01f, gl.mWoodDeliveryDuration), 0.0f, 1.0f);
            delivText = u"原木小推车运送中 (" + AsciiU16(std::to_string(gl.mPendingWood)) + u" 份原木)...";
        } else if (gl.mActiveTab == BottomTab::BLUEPRINTS && gl.mPendingBlueprint > 0) {
            delivFrac = std::clamp(gl.mBlueprintTimer / std::max(0.01f, gl.mBlueprintDuration), 0.0f, 1.0f);
            delivText = u"正在绘制新猫屋蓝图...";
        }
        if (delivFrac >= 0.0f) {
            int barZoneL = wide ? 506 : 210;
            int barZoneR = wide ? (mWidth - 170) : 640;
            if (mActionBtns.size() == 1 && mActionBtns[0].id == BTN_CANCEL_ORDER && mActionBtns[0].btn) {
                barZoneR = mActionBtns[0].btn->mX - 18;
            }
            int availBar = std::max(180, barZoneR - barZoneL);
            int barW = wide ? std::clamp(availBar - 28, 200, 380) : 260;
            int bx = barZoneL + (availBar - barW) / 2;
            int by = wide ? 654 : 662;
            g->SetColor(Sexy::Color(112, 74, 42, 230));
            g->FillRect(Sexy::Rect(bx - 3, by - 3, barW + 6, 28));
            g->SetColor(Sexy::Color(252, 244, 226, 255));
            g->FillRect(Sexy::Rect(bx, by, barW, 22));
            g->SetColor(Sexy::Color(96, 198, 78, 255));
            g->FillRect(Sexy::Rect(bx, by, (int)(barW * delivFrac), 22));
            if (fntMeowBtn && !delivText.empty()) {
                g->SetFont(fntMeowBtn);
                g->SetColor(Sexy::Color(66, 38, 16, 255));
                g->DrawFittedString(delivText, bx - 30, barW + 60, by + 60, 0, 4, 0.75f);
            }
        }
        // Mission 2 · Part 2：收租金币在 DrawOverlay 里画 —— HUD 已经画完，金币因此能「落在」
        // 顶栏金币胶囊之上；模态框（暂停/结算）由本函数开头的 return 挡住，不会穿模态框。
        FxDrawOverlayFx(g, &mApp->mResourceMgr);
        return;
    }

    // Left Wing tab Chinese badges + active highlight
    if (wide) {
        const std::u16string tabNames[4] = {u"目标", u"招募·法术", u"建材", u"蓝图"};
        for (int i = 0; i < 4; ++i) {
            if (!mTabBtns[i] || !mTabBtns[i]->mVisible) continue;
            bool isAct = ((i == 0 && gl.mActiveTab == BottomTab::GOALS) ||
                          (i == 1 && gl.mActiveTab == BottomTab::SPELLS) ||
                          (i == 2 && gl.mActiveTab == BottomTab::MATERIALS) ||
                          (i == 3 && gl.mActiveTab == BottomTab::BLUEPRINTS));
            if (isAct && !MeowburgTheme::Inst().mEnabled) {
                g->SetColor(Sexy::Color(255, 225, 95, 210));
                g->DrawRect(Sexy::Rect(mTabBtns[i]->mX - 3, mTabBtns[i]->mY - 3, mTabBtns[i]->mWidth + 6, mTabBtns[i]->mHeight + 6));
            }
            if (fntLbl) {
                g->SetFont(fntLbl);
                int bx = mTabBtns[i]->mX;
                int bw = mTabBtns[i]->mWidth;
                int by = mTabBtns[i]->mY + mTabBtns[i]->mHeight - 10;
                g->SetColor(Sexy::Color(0, 0, 0, 170));
                g->DrawFittedString(tabNames[i], bx + 1, bw, by + 1, 0, 4, 0.72f);
                g->SetColor(isAct ? Sexy::Color(255, 248, 160, 255) : Sexy::Color::White);
                g->DrawFittedString(tabNames[i], bx, bw, by, 0, 4, 0.72f);
            }
        }
    }

    for (const auto& a : mActionBtns) {
        if (!a.btn || !a.btn->mVisible) continue;
        const int bx = a.btn->mX;
        const int by = a.btn->mY;
        const int bw = a.btn->mWidth;
        const int bh = a.btn->mHeight;

        if (a.icon) {
            Sexy::Rect src = (a.iconCel >= 0)
                ? a.icon->GetCelRect(a.iconCel)
                : Sexy::Rect(0, 0, a.icon->mWidth, a.icon->mHeight);
            float iSc = wide ? 1.32f : 1.0f;
            int dw = (int)std::round((float)src.mWidth * iSc);
            int dh = (int)std::round((float)src.mHeight * iSc);
            int ix = bx + (bw - dw) / 2;
            int iy = by + (bh - dh) / 2;
            if (wide) g->DrawImageStretched(a.icon, Sexy::Rect(ix, iy, dw, dh), src);
            else g->DrawImage(a.icon, ix, iy, src);
        }

        if (a.locked && lockImg) {
            g->DrawImage(lockImg, bx + (bw - lockImg->mWidth) / 2, by + (bh - lockImg->mHeight) / 2);
        }

        float txtSc = wide ? 1.26f : 1.0f;
        if (fntLbl && !a.titleLabel.empty()) {
            g->SetFont(fntLbl);
            int ty = by + (wide ? 25 : 19);
            g->PushState();
            if (wide) g->SetScale(txtSc, txtSc, (float)bx + (float)bw * 0.5f, (float)ty);
            int fitW = wide ? std::max(1, (int)std::round((float)bw / txtSc)) : bw;
            int fitX = bx + (bw - fitW) / 2;
            g->SetColor(Sexy::Color(0, 0, 0, 175));
            g->DrawFittedString(a.titleLabel, fitX + 1, fitW, ty + 1, 0, 3, wide ? 0.68f : 0.56f);
            g->SetColor(a.locked ? Sexy::Color(200, 200, 200, 255) : Sexy::Color::White);
            g->DrawFittedString(a.titleLabel, fitX, fitW, ty, 0, 3, wide ? 0.68f : 0.56f);
            g->PopState();
        }
        if (fntLbl && !a.subLabel.empty()) {
            g->SetFont(fntLbl);
            int ty = by + bh - (wide ? 8 : 6);
            g->PushState();
            if (wide) g->SetScale(txtSc, txtSc, (float)bx + (float)bw * 0.5f, (float)ty);
            int fitW = wide ? std::max(1, (int)std::round((float)bw / txtSc)) : bw;
            int fitX = bx + (bw - fitW) / 2;
            g->SetColor(Sexy::Color(0, 0, 0, 175));
            g->DrawFittedString(a.subLabel, fitX + 1, fitW, ty + 1, 0, 3, wide ? 0.68f : 0.52f);
            g->SetColor(Sexy::Color(255, 240, 140, 255));
            g->DrawFittedString(a.subLabel, fitX, fitW, ty, 0, 3, wide ? 0.68f : 0.52f);
            g->PopState();
        }

        // Individual active spell duration bar (ONLY on that active spell button)
        float cdFrac = -1.0f;
        if (a.id == BTN_SPELL_1 && gl.mSpeedSpellTimer > 0.0f) {
            cdFrac = std::clamp(gl.mSpeedSpellTimer / 25.0f, 0.0f, 1.0f);
        } else if (a.id == BTN_SPELL_2 && gl.mEuphoriaSpellTimer > 0.0f) {
            cdFrac = std::clamp(gl.mEuphoriaSpellTimer / 25.0f, 0.0f, 1.0f);
        } else if (a.id == BTN_SPELL_3 && gl.mCharmSpellTimer > 0.0f) {
            cdFrac = std::clamp(gl.mCharmSpellTimer / 35.0f, 0.0f, 1.0f);
        }
        if (cdFrac >= 0.0f) {
            int barW = bw - 12;
            g->SetColor(Sexy::Color(0, 0, 0, 160));
            g->FillRect(Sexy::Rect(bx + 6, by + bh - 18, barW, 5));
            g->SetColor(Sexy::Color(110, 240, 90, 255));
            g->FillRect(Sexy::Rect(bx + 6, by + bh - 18, (int)(barW * cdFrac), 5));
        }
    }

    // Original single centered delivery progress bar for Spells(Hire), Materials, Blueprints (4_entities_b.c:11765-12023)
    float delivFrac = -1.0f;
    std::u16string delivText;
    if (gl.mActiveTab == BottomTab::SPELLS && gl.mPendingWorkers > 0) {
        delivFrac = std::clamp(gl.mWorkerHireTimer / std::max(0.01f, gl.mWorkerHireDuration), 0.0f, 1.0f);
        const auto& db = MetaDB::Inst();
        const std::u16string* hireStrs = db.GetStrArray(0x2cc);
        int nHire = db.GetArrayLen(0x2cc);
        int idx = std::clamp(gl.mPendingWorkers - 1, 0, std::max(0, nHire - 1));
        delivText = (hireStrs && nHire > 0) ? hireStrs[idx] : u"正在招募矮人...";
    } else if (gl.mActiveTab == BottomTab::MATERIALS && gl.mPendingWood > 0) {
        delivFrac = std::clamp(gl.mWoodDeliveryTimer / std::max(0.01f, gl.mWoodDeliveryDuration), 0.0f, 1.0f);
        delivText = ReplaceFirstU16(MetaDB::Inst().GetStr(0xb5), u"%d", AsciiU16(std::to_string(gl.mPendingWood)));
    } else if (gl.mActiveTab == BottomTab::BLUEPRINTS && gl.mPendingBlueprint > 0) {
        delivFrac = std::clamp(gl.mBlueprintTimer / std::max(0.01f, gl.mBlueprintDuration), 0.0f, 1.0f);
        delivText = MetaDB::Inst().GetStr(0xb4);
    }

    if (delivFrac >= 0.0f) {
        Sexy::Image* barFill = mApp->mResourceMgr.GetImage("IMAGE_EFFECT_INDICATE_BAR");
        Sexy::Image* barBg = mApp->mResourceMgr.GetImage("IMAGE_EFFECT_INDICATE_BAR_BG");
        auto* fntBtn = mApp->mResourceMgr.GetFont("FONT_BUTTON");
        if (!fntBtn) fntBtn = fntLbl;
        const int centerX = wide ? (516 + (mWidth - 166 - 516) / 2) : 480;
        const float barSc = wide ? 1.28f : 1.0f;
        if (barBg && barFill) {
            int bw = (int)std::round((float)barBg->mWidth * barSc);
            int bh = (int)std::round((float)barBg->mHeight * barSc);
            int bx = centerX - bw / 2;
            int by = wide ? 662 : 674;
            int fw = (int)(barFill->mWidth * delivFrac);
            if (fw > 0) {
                g->SetColorizeImages(true);
                g->SetColor(Sexy::Color(90, 235, 95, 255));
                g->DrawImageStretched(barFill, Sexy::Rect(bx, by, (int)(bw * delivFrac), bh),
                                      Sexy::Rect(0, 0, fw, barFill->mHeight));
                g->SetColorizeImages(false);
            }
            g->DrawImageStretched(barBg, Sexy::Rect(bx, by, bw, bh),
                                  Sexy::Rect(0, 0, barBg->mWidth, barBg->mHeight));
        }
        if (fntBtn && !delivText.empty()) {
            g->SetFont(fntBtn);
            int tBoxW = wide ? 560 : 480;
            int tBoxX = centerX - tBoxW / 2;
            int tY = wide ? 726 : 724;
            g->SetColor(Sexy::Color(0, 0, 0, 165));
            g->DrawFittedString(delivText, tBoxX + 1, tBoxW, tY + 1, 0, 8, wide ? 0.85f : 0.7f);
            g->SetColor(Sexy::Color::White);
            g->DrawFittedString(delivText, tBoxX, tBoxW, tY, 0, 8, wide ? 0.85f : 0.7f);
        }
    }

    // Mission 2 · Part 2：经典主题同样在 HUD 之后画金币（终点 = 顶栏金币读数框中心）
    FxDrawOverlayFx(g, &mApp->mResourceMgr);
}

int Board::HitTestPlot(int x, int y) const {
    if (y >= 628 || x < 0 || x >= 1024 || y < 0) return -1;
    const auto& gl = GameLogic::Inst();
    auto* res = (&mApp->mResourceMgr);

    std::vector<int> order;
    order.reserve(gl.mPlots.size());
    for (int i = 0; i < (int)gl.mPlots.size(); ++i) order.push_back(i);
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
        return gl.mPlots[a].doorPos.y > gl.mPlots[b].doorPos.y;
    });

    for (int idx : order) {
        const auto& p = gl.mPlots[idx];
        int lx = x - (int)p.pos.x;
        int ly = y - (int)p.pos.y;
        if (lx < 0 || lx >= 256 || ly < 0 || ly >= 256) continue;

        if (MeowburgTheme::Inst().mEnabled) {
            PlotOrientation ori = MeowburgTheme::Inst().GetPlotOrientation(gl, idx);
            int hitLx = ori.flipX ? (255 - lx) : lx;
            Sexy::Image* mImg = MeowburgTheme::Inst().GetPlotImage(res, p);
            if (mImg && mImg->IsPixelOpaque(hitLx, ly, 0)) return idx;
            continue;
        }

        if (p.buildingType == 0 && p.jobType != PlotJobType::BUILD) {
            Sexy::Image* slotImg = res->GetImage(p.isOwned ? "IMAGE_EMPTYSLOT_PLAYER" : "IMAGE_EMPTYSLOT_NONPLAYER");
            if (slotImg && slotImg->IsPixelOpaque(lx, ly, 0)) return idx;
            if (!slotImg && lx >= 40 && lx <= 216 && ly >= 60 && ly <= 216) return idx;
        } else {
            int bType = (p.jobType == PlotJobType::BUILD) ? p.targetBuildingType : p.buildingType;
            Sexy::Image* bImg = res->GetImage("IMAGE_BUILDING_" + std::to_string(bType));
            int cel = (p.jobType == PlotJobType::BUILD)
                ? std::clamp((int)(p.jobProgress / 100.0f * 5.0f), 0, 4)
                : ((!p.isOwned && bImg && bImg->mNumRows >= 15) ? 14 : 5);
            if (bImg && bImg->IsPixelOpaque(lx, ly, cel)) return idx;
            if (!bImg && lx >= 36 && lx <= 220 && ly >= 40 && ly <= 216) return idx;
        }
    }
    // Touch-friendly fallback for mobile finger taps (compact for Meowburg 110px grid spacing)
    for (int idx : order) {
        const auto& p = gl.mPlots[idx];
        if (MeowburgTheme::Inst().mEnabled) {
            int rx = (int)p.pos.x + 72;
            int ry = (int)p.pos.y + 92;
            if (x >= rx && x < rx + 112 && y >= ry && y < ry + 112) {
                return idx;
            }
        } else {
            int rx = (int)p.pos.x + 42;
            int ry = (int)p.pos.y + 46;
            if (x >= rx && x < rx + 172 && y >= ry && y < ry + 168) {
                return idx;
            }
        }
    }
    return -1;
}

void Board::MouseMove(int x, int y) {
    auto& gl = GameLogic::Inst();
    const auto& db = MetaDB::Inst();

    if (mMapPointerDown) {
        const float dx = (float)(x - mDragStartSX);
        const float dy = (float)(y - mDragStartSY);
        // 11px 迟滞（原 18px）：拇指抖动常常超过旧阈值，干净的点地块被误判成拖图。
        // 位移 <11px 且在 250ms 内松手 = 点选；跨过 11px 才进入拖拽。慢按（>=250ms）后
        // 只要跨 6px 也算拖拽，免得慢速拖图被迟滞整段吞掉。
        if (!mIsDraggingMap) {
            const float need = (mTouchClock - mPressAt >= kTapWindowSec) ? kSlowDragPx : kDragDeadZonePx;
            if (dx * dx + dy * dy >= need * need) {
                mIsDraggingMap = true;
                mManualCam = true;
                mFlingVX = mFlingVY = 0.0f;
            }
        }
        // 松手要用的速度：最后一段位移 / 经过时间，约 20/s 的指数混合抹掉单帧抖动。
        const float dtm = std::max(1.0f / 240.0f, mTouchClock - mLastMoveAt);
        if (mIsDraggingMap) {
            const float blend = 1.0f - std::exp(-20.0f * dtm);
            mFlingVX += ((float)(x - mLastMoveSX) / dtm - mFlingVX) * blend;
            mFlingVY += ((float)(y - mLastMoveSY) / dtm - mFlingVY) * blend;
            const float sp = std::sqrt(mFlingVX * mFlingVX + mFlingVY * mFlingVY);
            if (sp > 4000.0f) { mFlingVX *= 4000.0f / sp; mFlingVY *= 4000.0f / sp; }
        }
        mLastMoveSX = x;
        mLastMoveSY = y;
        mLastMoveAt = mTouchClock;
        if (mIsDraggingMap) {
            const float z = std::max(0.1f, mCamZoom);
            float loR = 0.0f, hiR = 0.0f, loH = 0.0f, hiH = 0.0f, loRY = 0.0f, hiRY = 0.0f, loHY = 0.0f, hiHY = 0.0f;
            CameraBox(z, 1, loR, hiR, loRY, hiRY);
            CameraBox(z, 2, loH, hiH, loHY, hiHY);
            // 停靠盒内 1:1 跟手；越界只给 0.35 倍橡皮筋（硬盒封顶），松手由指数阻尼回弹。
            mCamX = RubberBand(mDragStartCamX - dx / z, loR, hiR, loH, hiH);
            mCamY = RubberBand(mDragStartCamY - dy / z, loRY, hiRY, loHY, hiHY);
            mTargetCamX = mCamX;
            mTargetCamY = mCamY;
            return;
        }
    }

    if (x >= WorldViewX() && x < WorldViewX() + WorldViewW() && y < HudTopY()) {
        float wx = 0.0f, wy = 0.0f;
        ScreenToWorld(x, y, wx, wy);
        gl.mHoveredPlot = HitTestPlot((int)std::round(wx), (int)std::round(wy));
    } else {
        gl.mHoveredPlot = -1;
    }
    gl.mStatusHint.clear();

    // Top-left HUD hover hints
    if (MeowburgTheme::Inst().mEnabled && IsWideLayout()) {
        if (y >= 10 && y <= 60) {
            int lx = x - 160;
            if (lx >= 0 && lx <= 142) {
                int rem = std::max(0, gl.mConfig.levelTimeSec - (int)gl.mElapsedTime);
                char buf[32];
                std::snprintf(buf, sizeof(buf), "%02d:%02d", rem / 60, rem % 60);
                gl.mStatusHint = u"剩余时间: " + AsciiU16(buf);
                return;
            } else if (lx >= 150 && lx <= 334) {
                gl.mStatusHint = u"拥有金爪币: $" + gl.FormatMoney(gl.mMoney);
                return;
            } else if (lx >= 342 && lx <= 470) {
                gl.mStatusHint = u"库存原木: " + AsciiU16(std::to_string(gl.mWood));
                return;
            } else if (lx >= 478 && lx <= 612) {
                gl.mStatusHint = u"橘猫木匠: 空闲 " + AsciiU16(std::to_string(gl.mFreeWorkers)) + u" / " + AsciiU16(std::to_string(gl.mTotalWorkers));
                return;
            } else if (x >= mWidth - 316 && x <= mWidth - 158) {
                gl.mStatusHint = u"天气: " + MeowburgTheme::Inst().GetWeatherLabel() + u" (点击切换)";
                return;
            }
        }
    } else {
        const Sexy::Rect* topRects = db.GetRectArray(0x1a);
        int nTop = db.GetArrayLen(0x1a);
        const std::u16string* topHints = db.GetStrArray(0x2cd);
        int nHints = db.GetArrayLen(0x2cd);
        int topX = IsWideLayout() ? (int)std::round((float)(x - 156) / 1.30f) : x;
        int topY = IsWideLayout() ? (int)std::round((float)y / 1.30f) : y;
        if (topRects && topHints && nTop >= 4 && nHints >= 4) {
            for (int i = 0; i < 4; ++i) {
                if (topRects[i].Contains(topX, topY)) {
                    if (i == 0) {
                        int rem = std::max(0, gl.mConfig.levelTimeSec - (int)gl.mElapsedTime);
                        char buf[32];
                        std::snprintf(buf, sizeof(buf), "%02d:%02d", rem / 60, rem % 60);
                        gl.mStatusHint = topHints[0] + u": " + AsciiU16(buf);
                    } else if (i == 1) {
                        gl.mStatusHint = ReplaceFirstU16(topHints[1], u"%s", gl.FormatMoney(gl.mMoney));
                    } else if (i == 2) {
                        gl.mStatusHint = ReplaceFirstU16(topHints[2], u"%d", AsciiU16(std::to_string(gl.mWood)));
                    } else if (i == 3) {
                        std::u16string s = ReplaceFirstU16(topHints[3], u"%d", AsciiU16(std::to_string(gl.mTotalWorkers)));
                        gl.mStatusHint = ReplaceFirstU16(s, u"%d", AsciiU16(std::to_string(gl.mFreeWorkers)));
                    }
                    return;
                }
            }
        }
    }

    mHoveredBtnId = -1;
    for (const auto& a : mActionBtns) {
        if (a.btn && a.btn->mVisible && a.btn->Contains(x, y)) {
            gl.mStatusHint = a.hintText;
            mHoveredBtnId = a.id;
            UpdateLeftPanelInfo();
            return;
        }
    }
    UpdateLeftPanelInfo();

    if (gl.mHoveredPlot >= 0 && gl.mHoveredPlot < (int)gl.mPlots.size()) {
        const auto& p = gl.mPlots[gl.mHoveredPlot];
        int bIdx = (p.jobType == PlotJobType::BUILD) ? p.targetBuildingType : p.buildingType;
        if (bIdx >= 0 && bIdx < (int)gl.mEcon.buildingNames.size()) {
            std::u16string h = gl.mEcon.buildingNames[bIdx];
            if (!p.isOwned) {
                int price = gl.mEcon.GetBuyPrice(p.buildingType, false);
                h += u" (售价 $" + gl.FormatMoney(price) + u")";
            } else if (p.jobType == PlotJobType::BUILD) {
                h += u" (正在建造...)";
            } else if (p.jobType != PlotJobType::NONE) {
                h += u" (施工进行中...)";
            } else if (p.isBroken) {
                h += u" (需要修理)";
            } else if (p.buildingType > 0) {
                h += u" (租金 $" + gl.FormatMoney(gl.mEcon.GetRent(p.buildingType, p.upgradeLevel)) + u")";
            }
            gl.mStatusHint = h;
        }
    }
}

void Board::MouseDown(int x, int y, int btn) {
    if (btn != 0) return;
    auto& gl = GameLogic::Inst();
    if (mShowPauseModal || gl.mOutcome != LevelOutcome::PLAYING) return;

    if (gl.mTutorial.active && gl.mTutorial.waitingClick) {
        gl.PlaySfx("SOUND_UI_CLICK");
        gl.AdvanceTutorialClick();
        return;
    }

    if (MeowburgTheme::Inst().mEnabled && IsWideLayout() &&
        x >= mWidth - 316 && x <= mWidth - 158 && y >= 10 && y <= 60) {
        MeowburgTheme::Inst().CycleWeather();
        gl.PlaySfx("SOUND_UI_CLICK");
        gl.mStatusHint = u"切换天气: " + MeowburgTheme::Inst().GetWeatherLabel();
        return;
    }

    if (x >= WorldViewX() && x < WorldViewX() + WorldViewW() && y < HudTopY()) {
        mMapPointerDown = true;
        mIsDraggingMap = false;
        mDragStartSX = x;
        mDragStartSY = y;
        mDragStartCamX = mCamX;
        mDragStartCamY = mCamY;
        // 迟滞/惯性的采样起点：用确定性的 mTouchClock 而不是 SDL_GetTicks，
        // 这样 headless 的 wait:N 脚本（1 tick = 0.01s）能精确复现 250ms 窗口与速度。
        mPressAt = mTouchClock;
        mLastMoveAt = mTouchClock;
        mLastMoveSX = x;
        mLastMoveSY = y;
        mFlingVX = mFlingVY = 0.0f;
        mGlideVX = mGlideVY = 0.0f; // 手指按住地图 = 立刻吃掉还没跑完的滑行
        mPinchHold = false;         // 手指接管：双指摆下的位置交还给停靠盒
    }
}

void Board::MouseUp(int x, int y, int btn) {
    if (btn != 0) return;
    bool wasDown = mMapPointerDown;
    bool wasDrag = mIsDraggingMap;
    mMapPointerDown = false;
    mIsDraggingMap = false;

    if (wasDown && wasDrag) {
        // 松手 -> 惯性滑行。速度先按「最后一次移动到现在」的间隔再指数衰减一次：
        // 手指停住再抬起不会让画面自己飘（这也是点按 250ms 窗口的物理含义）。
        const float still = std::max(0.0f, mTouchClock - mLastMoveAt);
        const float damp = std::exp(-kGlideDecayK * still);
        const float z = std::max(0.1f, mCamZoom);
        mGlideVX = -mFlingVX * damp / z; // 手指右滑 = 世界左移 = 相机 x 减小
        mGlideVY = -mFlingVY * damp / z;
        if (std::sqrt(mFlingVX * mFlingVX + mFlingVY * mFlingVY) * damp < kGlideStopPx) {
            mGlideVX = mGlideVY = 0.0f; // <5px/s 直接停，不留「滑一点点」的悬浮尾巴
        }
        mGlideHitX = mGlideHitY = false;
        mFlingVX = mFlingVY = 0.0f;
    }

    auto& gl = GameLogic::Inst();
    if (!wasDown || wasDrag || mShowPauseModal || gl.mOutcome != LevelOutcome::PLAYING) return;
    if (x < WorldViewX() || x >= WorldViewX() + WorldViewW() || y >= HudTopY()) return;

    float wx = 0.0f, wy = 0.0f;
    ScreenToWorld(x, y, wx, wy);
    int iwx = (int)std::round(wx);
    int iwy = (int)std::round(wy);
    int hit = HitTestPlot(iwx, iwy);
    if (hit < 0) {
        // 12px tap halo: on a phone the finger rarely lands inside the exact plot bounds,
        // so probe a small ring around the touch point before treating it as empty grass.
        static const int kHalo[8][2] = {{12, 0}, {-12, 0}, {0, 12}, {0, -12},
                                        {9, 9}, {-9, 9}, {9, -9}, {-9, -9}};
        for (const auto& off : kHalo) {
            int h2 = HitTestPlot(iwx + off[0], iwy + off[1]);
            if (h2 >= 0) { hit = h2; break; }
        }
    }
    // Allow tapping foreground strolling villagers/cats even when standing in front of a plot
    if (hit < 0) {
        if (gl.TapVillagerAt(iwx, iwy)) return;
    } else if (hit < (int)gl.mPlots.size()) {
        for (const auto& a : gl.mAgents) {
            if (a.kind == AgentKind::VILLAGER && a.active && a.tapCooldown <= 0.0f &&
                a.pos.y >= gl.mPlots[hit].doorPos.y - 10.0f) {
                float dx = (float)iwx - a.pos.x;
                float dy = (float)iwy - (a.pos.y - 24.0f);
                if (dx * dx + dy * dy <= 42.0f * 42.0f && gl.TapVillagerAt(iwx, iwy)) return;
            }
        }
    }
    if (hit >= 0) {
        mManualCam = false;
        gl.SelectPlot(hit);
        if (hit < (int)gl.mPlots.size()) {
            FocusWorldPoint(gl.mPlots[hit].pos.x + 128.0f, gl.mPlots[hit].pos.y + 128.0f, false);
        }
        UpdateTabPositions();
        RebuildActionButtons();
    } else if (iwy >= 0 && iwy < 628) {
        gl.SelectPlot(-1);
        UpdateTabPositions();
        RebuildActionButtons();
    }
}

void Board::RestartCurrentLevel() {
    auto& gl = GameLogic::Inst();
    mShowPauseModal = false;
    mHoveredBtnId = -1;
    mLastFocusPlot = -2;
    mLastFocusTutStep = -1;
    mManualCam = false;
    if (mIsCustomCfg) {
        MeowburgTheme::Inst().mIsCustomAILevel = true;
        MeowburgTheme::Inst().mCustomLevelTitle = mLaunchCustomTitle;
        gl.InitWithConfig(mLaunchConfig, true);
    } else {
        gl.InitLevel(gl.mConfig.levelIdx, mSkipTutorialOnLaunch);
    }
    MeowburgTheme::Inst().ResetLevelRuntime();
    FxPrevReset();   // Mission 2 · Part 2：重开 = 清空视觉特效池与事件快照
    SetZoomMode(0, true);
    if (!(IsWideLayout() && MeowburgTheme::Inst().mEnabled)) {
        float fx = 512.0f, fy = 250.0f;
        for (const auto& p : gl.mPlots) {
            if (p.isOwned) { fx = p.pos.x + 128.0f; fy = p.pos.y + 128.0f; break; }
        }
        FocusWorldPoint(fx, fy, true);
    }
    UpdateTabPositions();
    RebuildActionButtons();
    UpdateModalButtons();
}

bool Board::KeyDown(int keyCode) {
    auto& gl = GameLogic::Inst();
    if (keyCode == SDLK_ESCAPE) {
        if (gl.mOutcome == LevelOutcome::PLAYING) {
            mShowPauseModal = !mShowPauseModal;
            gl.mPaused = mShowPauseModal;
            gl.PlaySfx("SOUND_UI_CLICK");
            UpdateModalButtons();
        }
        return true;
    } else if (keyCode == SDLK_SPACE && gl.mTutorial.active && gl.mTutorial.waitingClick) {
        gl.PlaySfx("SOUND_UI_CLICK");
        gl.AdvanceTutorialClick();
        return true;
    } else if (keyCode >= SDLK_1 && keyCode <= SDLK_4) {
        gl.SetTab((BottomTab)(keyCode - SDLK_1));
        gl.PlaySfx("SOUND_UI_CLICK_TAB_BUTTON");
        UpdateTabPositions();
        RebuildActionButtons();
        return true;
    }
    return false;
}

void Board::ButtonDepress(int id) {
    auto& gl = GameLogic::Inst();
    if (id == BTN_MENU) {
        mShowPauseModal = !mShowPauseModal;
        gl.mPaused = mShowPauseModal;
        gl.PlaySfx("SOUND_UI_CLICK");
        UpdateModalButtons();
        return;
    }
    if (id == BTN_SKIP_TUTORIAL) {
        gl.PlaySfx("SOUND_UI_CLICK");
        gl.SkipTutorial();
        if (mSkipTutBtn) mSkipTutBtn->mVisible = false;
        return;
    }
    if (id == BTN_SPEED_TOGGLE) {
        if (mApp) {
            mApp->mGameSpeedMul = (mApp->mGameSpeedMul == 1) ? 2 : (mApp->mGameSpeedMul == 2 ? 3 : 1);
            ProfileMgr::Inst().mGameSpeedMul = mApp->mGameSpeedMul;
            ProfileMgr::Inst().Save(mApp->mHeadless);
            if (mSpeedBtn) {
                mSpeedBtn->mLabel = (mApp->mGameSpeedMul == 1) ? u"1x 速度"
                    : (mApp->mGameSpeedMul == 2 ? u"2x 加速" : u"3x 极速");
            }
        }
        gl.PlaySfx("SOUND_UI_CLICK");
        return;
    }
    if (id == BTN_ZOOM_TOGGLE) {
        SetZoomMode((mZoomMode + 1) % 3, false);
        gl.PlaySfx("SOUND_UI_CLICK");
        return;
    }
    if (id == BTN_QUICK_ACT && gl.mSelectedPlot >= 0 && gl.mSelectedPlot < (int)gl.mPlots.size()) {
        const auto& sp = gl.mPlots[gl.mSelectedPlot];
        if (!sp.isOwned) gl.BuyPlot(gl.mSelectedPlot);
        else if (sp.isBroken && sp.jobType == PlotJobType::NONE) gl.StartRepair(gl.mSelectedPlot);
        else if (sp.buildingType >= 1 && sp.buildingType <= 6 && sp.jobType == PlotJobType::NONE &&
                 sp.upgradeLevel < gl.GetMaxUpgradeLevel(sp)) gl.StartUpgrade(gl.mSelectedPlot);
        RebuildActionButtons();
        return;
    }
    if (id == BTN_AI_BUTLER) {
        auto& mt = MeowburgTheme::Inst();
        mt.mAIButlerEnabled = !mt.mAIButlerEnabled;
        mt.mAIButlerToast = mt.mAIButlerEnabled ? u"AI 喵管家已上线，自动建设小镇中!" : u"AI 喵管家已暂停，交还给你亲手操作~";
        mt.mAIButlerToastTimer = 3.0f;
        if (mAiButlerBtn) mAiButlerBtn->mLabel = mt.mAIButlerEnabled ? u"AI 代管中" : u"AI 喵管家";
        gl.PlaySfx("SOUND_UI_CLICK");
        return;
    }
    if (id >= BTN_MODAL_1 && id <= BTN_MODAL_3) {
        gl.PlaySfx("SOUND_UI_CLICK");
        if (mShowPauseModal) {
            if (id == BTN_MODAL_1) {
                mShowPauseModal = false;
                gl.mPaused = false;
            } else if (id == BTN_MODAL_2) {
                RestartCurrentLevel();
                return;
            } else if (id == BTN_MODAL_3) {
                mApp->ShowMapScreen();
                return;
            }
        } else {
            if (id == BTN_MODAL_1 && gl.mOutcome != LevelOutcome::LOST_TIMEOUT) {
                mApp->ShowMapScreen();
                return;
            } else {
                RestartCurrentLevel();
                return;
            }
        }
        UpdateModalButtons();
        return;
    }

    if (id >= BTN_TAB_GOALS && id <= BTN_TAB_BLUEPRINTS) {
        gl.SetTab((BottomTab)(id - BTN_TAB_GOALS));
        gl.PlaySfx("SOUND_UI_CLICK_TAB_BUTTON");
        UpdateTabPositions();
        RebuildActionButtons();
        return;
    }
    if (id >= BTN_HIRE_1 && id <= BTN_HIRE_3) {
        gl.HireWorkers(id - BTN_HIRE_1 + 1);
        return;
    }
    if (id >= BTN_SPELL_1 && id <= BTN_SPELL_3) {
        gl.CastSpell(id - BTN_SPELL_1);
        RebuildActionButtons();
        return;
    }
    if (id >= BTN_BP_BASE + 1 && id <= BTN_BP_BASE + 18) {
        if (gl.BuyBlueprint(id - BTN_BP_BASE)) {
            RebuildActionButtons();
        }
        return;
    }
    if (id >= BTN_MAT_BASE && id < BTN_MAT_BASE + 6) {
        gl.BuyMaterials(id - BTN_MAT_BASE);
        return;
    }
    if (id == BTN_CANCEL_ORDER) {
        gl.CancelActiveOrder(gl.mActiveTab);
        RebuildActionButtons();
        return;
    }
    if (id == BTN_PLOT_SELL_ROOT) {
        gl.ToggleForSale(gl.mSelectedPlot);
        UpdateTabPositions();
        RebuildActionButtons();
        return;
    }
    if (id == BTN_PLOT_HOUSES) {
        gl.PlaySfx("SOUND_UI_CLICK");
        gl.SetTab(BottomTab::PLOT_HOUSES);
        RebuildActionButtons();
        return;
    }
    if (id == BTN_PLOT_SPECIAL) {
        bool anySpecial = false;
        for (int b = 7; b <= 18; ++b) if (gl.mUnlockedBlueprints[b]) anySpecial = true;
        if (!anySpecial) {
            gl.PlaySfx("SOUND_UI_CLICK_BUTTON_BLOCKED");
            return;
        }
        gl.PlaySfx("SOUND_UI_CLICK");
        gl.SetTab(BottomTab::PLOT_SPECIAL);
        RebuildActionButtons();
        return;
    }
    if (id == BTN_PLOT_BACK) {
        gl.PlaySfx("SOUND_UI_CLICK");
        gl.SetTab(BottomTab::PLOT_ROOT);
        RebuildActionButtons();
        return;
    }
    if (id >= BTN_BUILD_BASE + 1 && id <= BTN_BUILD_BASE + 18) {
        gl.StartBuild(gl.mSelectedPlot, id - BTN_BUILD_BASE);
        RebuildActionButtons();
        return;
    }
    if (id == BTN_BUY_PLOT) {
        gl.BuyPlot(gl.mSelectedPlot);
        RebuildActionButtons();
        return;
    }
    if (id == BTN_ACT_SELL) {
        gl.ToggleForSale(gl.mSelectedPlot);
        UpdateTabPositions();
        RebuildActionButtons();
        return;
    }
    if (id == BTN_ACT_ACCEPT_OFFER) {
        gl.AcceptOffer(gl.mSelectedPlot);
        UpdateTabPositions();
        RebuildActionButtons();
        return;
    }
    if (id == BTN_ACT_DECLINE_OFFER) {
        gl.DeclineOffer(gl.mSelectedPlot);
        RebuildActionButtons();
        return;
    }
    if (id == BTN_ACT_PERMIT) {
        gl.StartPermit(gl.mSelectedPlot);
        RebuildActionButtons();
        return;
    }
    if (id == BTN_ACT_UPGRADE) {
        gl.StartUpgrade(gl.mSelectedPlot);
        RebuildActionButtons();
        return;
    }
    if (id == BTN_ACT_REPAIR) {
        gl.StartRepair(gl.mSelectedPlot);
        RebuildActionButtons();
        return;
    }
    if (id == BTN_ACT_UNCURSE) {
        gl.StartUncurse(gl.mSelectedPlot);
        RebuildActionButtons();
        return;
    }
    if (id == BTN_ACT_REINFORCE) {
        gl.StartReinforce(gl.mSelectedPlot);
        RebuildActionButtons();
        return;
    }
    if (id == BTN_ACT_PROTECT) {
        gl.StartProtect(gl.mSelectedPlot);
        RebuildActionButtons();
        return;
    }
    if (id == BTN_ACT_DEMOLISH) {
        gl.StartDemolish(gl.mSelectedPlot);
        RebuildActionButtons();
        return;
    }
}

} // namespace Game

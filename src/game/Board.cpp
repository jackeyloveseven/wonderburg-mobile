#include "game/Board.h"
#include "game/WonderburgApp.h"
#include "game/Renderer.h"
#include "game/MetaDB.h"
#include "sexy/Widget.h"
#include "sexy/ResourceManager.h"
#include "sexy/SoundManager.h"
#include <SDL.h>
#include <algorithm>
#include <cstdio>

namespace Game {

namespace {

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

static Sexy::ButtonWidget* MakeStyledBtn(int id, Sexy::ButtonListener* lst, Sexy::ImageFont* fnt,
                                         const std::u16string& label, Sexy::Image* norm,
                                         Sexy::Image* over, Sexy::Image* down) {
    auto* b = new Sexy::ButtonWidget(id, lst);
    b->SetFont(fnt);
    b->mLabel = label;
    b->mButtonImage = norm;
    b->mOverImage = over ? over : norm;
    b->mDownImage = down ? down : norm;
    b->mFrameNoDraw = false;
    b->SetColor(Sexy::ButtonWidget::COLOR_LABEL, Sexy::Color::White);
    b->SetColor(Sexy::ButtonWidget::COLOR_LABEL_HILITE, Sexy::Color(255, 255, 190));
    if (norm) b->Resize(0, 0, norm->GetCelWidth(), norm->GetCelHeight());
    return b;
}

} // namespace

Board::Board(WonderburgApp* app, int levelIdx, bool skipTutorial) : mApp(app) {
    Resize(0, 0, 1024, 768);

    GameLogic::Inst().mPlaySfx = [this](const std::string& id) {
        if (!mApp) return;
        int sid = mApp->mResourceMgr.GetSound(id);
        if (sid >= 0) mApp->mSoundMgr.PlaySound(sid);
    };
    GameLogic::Inst().InitLevel(levelIdx, skipTutorial);

    auto* res = (&mApp->mResourceMgr);
    const auto& db = MetaDB::Inst();
    auto* fntLbl = res->GetFont("FONT_LABEL");
    auto* fntBtn = res->GetFont("FONT_BUTTON");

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
    for (auto& a : mActionBtns) if (a.btn) wm->AddWidget(a.btn);
    for (auto* b : mModalBtns) if (b) wm->AddWidget(b);
}

void Board::RemovedFromManager(Sexy::WidgetManager* wm) {
    Widget::RemovedFromManager(wm);
    for (auto* b : mTabBtns) if (b) wm->RemoveWidget(b);
    if (mMenuBtn) wm->RemoveWidget(mMenuBtn);
    if (mSkipTutBtn) wm->RemoveWidget(mSkipTutBtn);
    for (auto& a : mActionBtns) if (a.btn) wm->RemoveWidget(a.btn);
    for (auto* b : mModalBtns) if (b) wm->RemoveWidget(b);
}

ActionSlotBtn& Board::AddActionBtn(int id, const std::u16string& label, const std::u16string& sub,
                                   const std::u16string& hint, Sexy::Image* bgNorm, Sexy::Image* bgOver,
                                   Sexy::Image* bgDown, Sexy::Image* icon, int iconCel, int x, int y,
                                   bool locked) {
    auto* fntLbl = mApp->mResourceMgr.GetFont("FONT_LABEL");
    auto* btn = MakeStyledBtn(id, this, fntLbl, u"", bgNorm, bgOver, bgDown);
    btn->Resize(x, y, btn->mWidth, btn->mHeight);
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
    mActionBtns.push_back(item);
    return mActionBtns.back();
}

void Board::RebuildActionButtons() {
    ClearActionButtons();
    auto& gl = GameLogic::Inst();
    auto* res = (&mApp->mResourceMgr);
    const auto& db = MetaDB::Inst();

    const int slotY = 651;
    const int gap = 5;

    if (gl.mActiveTab == BottomTab::SPELLS) {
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
    UpdateLeftPanelInfo();
}

void Board::UpdateLeftPanelInfo() {
    auto& gl = GameLogic::Inst();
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
            info.costRows.push_back({"IMAGE_ICON_MATERIALS", AsciiU16(std::to_string(wood)) + u" 建筑材料", gl.mWood >= wood});
            info.costRows.push_back({"IMAGE_ICON_WORKER", AsciiU16(std::to_string(reqW)) + u" 个矮人", gl.mFreeWorkers >= reqW});
        } else {
            info.descLines.push_back(u"尚未解锁");
        }
        info.previewBldgType = b;
    } else if (hid == BTN_ACT_UPGRADE && gl.mSelectedPlot >= 0 && gl.mSelectedPlot < (int)gl.mPlots.size()) {
        const auto& p = gl.mPlots[gl.mSelectedPlot];
        int maxLv = gl.GetMaxUpgradeLevel(p);
        info.title = u"升级住宅";
        if (p.upgradeLevel >= maxLv) {
            info.descLines.push_back(p.upgradeLevel == 3 ? u"已达最高3级(需许可证)" : u"已达最高等级");
        } else {
            int wood = gl.mEcon.GetUpgradeWood(p.buildingType, p.upgradeLevel);
            int reqW = gl.mEcon.GetUpgradeWorkers(p.buildingType, p.upgradeLevel);
            int nextRent = gl.mEcon.GetRent(p.buildingType, p.upgradeLevel + 1);
            info.descLines.push_back(u"新租金: $" + gl.FormatMoney(nextRent));
            info.costRows.push_back({"IMAGE_ICON_MATERIALS", AsciiU16(std::to_string(wood)) + u" 建筑材料", gl.mWood >= wood});
            info.costRows.push_back({"IMAGE_ICON_WORKER", AsciiU16(std::to_string(reqW)) + u" 个矮人", gl.mFreeWorkers >= reqW});
        }
    } else if (hid == BTN_ACT_PERMIT && gl.mSelectedPlot >= 0 && gl.mSelectedPlot < (int)gl.mPlots.size()) {
        const auto& p = gl.mPlots[gl.mSelectedPlot];
        int cost = gl.mEcon.GetPermitCost(p.buildingType);
        info.title = u"施工许可证";
        info.descLines.push_back(u"解锁4级升级");
        info.costRows.push_back({"IMAGE_ICON_MONEY", u"$" + gl.FormatMoney(cost), gl.mMoney >= cost});
    } else if (hid == BTN_ACT_REPAIR && gl.mSelectedPlot >= 0 && gl.mSelectedPlot < (int)gl.mPlots.size()) {
        const auto& p = gl.mPlots[gl.mSelectedPlot];
        int wood = gl.mEcon.GetRepairWood(p.buildingType);
        int reqW = (p.buildingType - 1 < (int)gl.mEcon.workersReqRepair.size()) ? gl.mEcon.workersReqRepair[p.buildingType - 1] : 1;
        info.title = u"修理住宅";
        info.descLines.push_back(u"恢复正常收租");
        info.costRows.push_back({"IMAGE_ICON_MATERIALS", AsciiU16(std::to_string(wood)) + u" 建筑材料", gl.mWood >= wood});
        info.costRows.push_back({"IMAGE_ICON_WORKER", AsciiU16(std::to_string(reqW)) + u" 个矮人", gl.mFreeWorkers >= reqW});
    } else if (hid == BTN_ACT_DEMOLISH && gl.mSelectedPlot >= 0 && gl.mSelectedPlot < (int)gl.mPlots.size()) {
        const auto& p = gl.mPlots[gl.mSelectedPlot];
        int reqW = (p.buildingType - 1 < (int)gl.mEcon.workersReqDemolish.size()) ? gl.mEcon.workersReqDemolish[p.buildingType - 1] : 1;
        info.title = u"拆除建筑";
        info.descLines.push_back(u"清理为空地皮");
        info.costRows.push_back({"IMAGE_ICON_WORKER", AsciiU16(std::to_string(reqW)) + u" 个矮人", gl.mFreeWorkers >= reqW});
    } else if (hid == BTN_BUY_PLOT && gl.mSelectedPlot >= 0 && gl.mSelectedPlot < (int)gl.mPlots.size()) {
        const auto& p = gl.mPlots[gl.mSelectedPlot];
        int price = gl.mEcon.GetBuyPrice(p.buildingType, false);
        info.title = u"购买地产";
        info.costRows.push_back({"IMAGE_ICON_MONEY", u"$" + gl.FormatMoney(price), gl.mMoney >= price});
    } else if (hid == BTN_ACT_UNCURSE && gl.mSelectedPlot >= 0 && gl.mSelectedPlot < (int)gl.mPlots.size()) {
        const auto& p = gl.mPlots[gl.mSelectedPlot];
        int cost = gl.GetEffectiveUncurseCost(p.buildingType);
        info.title = u"驱邪仪式";
        info.descLines.push_back(u"解除诅咒恢复收租");
        info.costRows.push_back({"IMAGE_ICON_MONEY", u"$" + gl.FormatMoney(cost), gl.mMoney >= cost});
        info.costRows.push_back({"IMAGE_ICON_WORKER", u"1 个矮人", gl.mFreeWorkers >= 1});
    } else if (hid == BTN_ACT_REINFORCE && gl.mSelectedPlot >= 0 && gl.mSelectedPlot < (int)gl.mPlots.size()) {
        const auto& p = gl.mPlots[gl.mSelectedPlot];
        int wood = gl.mEcon.GetReinforceWood(p.buildingType);
        info.title = u"加固住宅";
        info.descLines.push_back(u"免疫后续损坏");
        info.costRows.push_back({"IMAGE_ICON_MATERIALS", AsciiU16(std::to_string(wood)) + u" 建筑材料", gl.mWood >= wood});
        info.costRows.push_back({"IMAGE_ICON_WORKER", u"1 个矮人", gl.mFreeWorkers >= 1});
    } else if (hid == BTN_ACT_PROTECT && gl.mSelectedPlot >= 0 && gl.mSelectedPlot < (int)gl.mPlots.size()) {
        const auto& p = gl.mPlots[gl.mSelectedPlot];
        int cost = gl.mEcon.GetProtectCost(p.buildingType);
        info.title = u"施加结界";
        info.descLines.push_back(u"免疫章节诅咒");
        info.costRows.push_back({"IMAGE_ICON_MONEY", u"$" + gl.FormatMoney(cost), gl.mMoney >= cost});
        info.costRows.push_back({"IMAGE_ICON_WORKER", u"1 个矮人", gl.mFreeWorkers >= 1});
    } else if (hid >= BTN_BP_BASE + 1 && hid <= BTN_BP_BASE + 18) {
        int b = hid - BTN_BP_BASE;
        std::u16string name = (b < (int)gl.mEcon.buildingNames.size()) ? gl.mEcon.buildingNames[b] : u"蓝图";
        int cost = (b - 1 < (int)gl.mEcon.blueprintCost.size()) ? gl.mEcon.blueprintCost[b - 1] : 13000;
        info.title = u"蓝图: " + name;
        info.descLines.push_back(gl.mUnlockedBlueprints[b] ? u"已解锁" : u"购买后可建造");
        if (!gl.mUnlockedBlueprints[b]) {
            info.costRows.push_back({"IMAGE_ICON_MONEY", u"$" + gl.FormatMoney(cost), gl.mMoney >= cost});
        }
    } else if (hid >= BTN_SPELL_1 && hid <= BTN_SPELL_3) {
        int si = hid - BTN_SPELL_1;
        const std::u16string names[3] = {u"加速咒", u"狂欢咒", u"幸运咒"};
        const std::u16string descs[3] = {u"施工与移动2倍速", u"租金收益翻倍", u"一键驱邪并免疫"};
        int cost = (3 + si < (int)gl.mEcon.workerSpellCost.size()) ? gl.mEcon.workerSpellCost[3 + si] : 40000;
        info.title = names[si];
        info.descLines.push_back(descs[si]);
        if (gl.IsSpellUnlocked(si)) {
            info.costRows.push_back({"IMAGE_ICON_MONEY", u"$" + gl.FormatMoney(cost), gl.mMoney >= cost});
        } else {
            info.descLines.push_back(u"后续关卡解锁");
        }
    } else if (hid >= BTN_HIRE_1 && hid <= BTN_HIRE_3) {
        int cnt = hid - BTN_HIRE_1 + 1;
        int cost = gl.GetEffectiveWorkerCost(cnt);
        info.title = AsciiU16(std::to_string(cnt)) + u" 个矮人";
        info.descLines.push_back(u"增加施工劳力");
        info.costRows.push_back({"IMAGE_ICON_MONEY", u"$" + gl.FormatMoney(cost), gl.mMoney >= cost});
    } else if (hid >= BTN_MAT_BASE && hid < BTN_MAT_BASE + 6) {
        int idx = hid - BTN_MAT_BASE;
        int qty = gl.mEcon.materialPackQty[idx];
        int cost = gl.GetEffectiveMaterialCost(idx);
        info.title = AsciiU16(std::to_string(qty)) + u" 建筑材料";
        info.costRows.push_back({"IMAGE_ICON_MONEY", u"$" + gl.FormatMoney(cost), gl.mMoney >= cost});
    } else {
        // Default info per active tab when not hovering a specific action button
        if (gl.mActiveTab == BottomTab::PLOT_HOUSES) {
            int b = 1;
            for (int k = 1; k <= 6; ++k) { if (gl.mUnlockedBlueprints[k]) { b = k; break; } }
            std::u16string name = (b < (int)gl.mEcon.buildingNames.size()) ? gl.mEcon.buildingNames[b] : u"木屋";
            int wood = gl.mEcon.GetBuildWood(b);
            int reqW = (b - 1 < (int)gl.mEcon.workersReqBuild.size()) ? gl.mEcon.workersReqBuild[b - 1] : 1;
            int rent = gl.mEcon.GetRent(b, 0);
            info.title = name;
            info.descLines.push_back(u"租金: $" + gl.FormatMoney(rent));
            info.costRows.push_back({"IMAGE_ICON_MATERIALS", AsciiU16(std::to_string(wood)) + u" 建筑材料", gl.mWood >= wood});
            info.costRows.push_back({"IMAGE_ICON_WORKER", AsciiU16(std::to_string(reqW)) + u" 个矮人", gl.mFreeWorkers >= reqW});
        } else if (gl.mActiveTab == BottomTab::SPELLS) {
            info.title = u"矮人与法术";
            info.descLines.push_back(u"矮人: " + AsciiU16(std::to_string(gl.mFreeWorkers)) + u"/" + AsciiU16(std::to_string(gl.mTotalWorkers)) + u" 可用");
        } else if (gl.mActiveTab == BottomTab::MATERIALS) {
            info.title = u"建筑材料";
            info.descLines.push_back(u"当前: " + AsciiU16(std::to_string(gl.mWood)) + u" 木材");
        } else if (gl.mSelectedPlot >= 0 && gl.mSelectedPlot < (int)gl.mPlots.size()) {
            const auto& p = gl.mPlots[gl.mSelectedPlot];
            int bIdx = (p.jobType == PlotJobType::BUILD) ? p.targetBuildingType : p.buildingType;
            info.title = (bIdx >= 0 && bIdx < (int)gl.mEcon.buildingNames.size()) ? gl.mEcon.buildingNames[bIdx] : u"空地皮";
            if (!p.isOwned) {
                int price = gl.mEcon.GetBuyPrice(p.buildingType, false);
                info.descLines.push_back(u"待售中");
                info.costRows.push_back({"IMAGE_ICON_MONEY", u"$" + gl.FormatMoney(price), gl.mMoney >= price});
            } else if (p.jobType == PlotJobType::BUILD) {
                info.descLines.push_back(u"正在建造...");
            } else if (p.jobType != PlotJobType::NONE) {
                info.descLines.push_back(u"施工进行中...");
            } else if (p.isBroken) {
                info.descLines.push_back(u"需要修理");
            } else if (p.buildingType > 0) {
                info.descLines.push_back(u"租金: $" + gl.FormatMoney(gl.mEcon.GetRent(p.buildingType, p.upgradeLevel)));
            } else {
                info.descLines.push_back(u"已拥有空地");
            }
        }
    }

    gl.mLeftInfo = std::move(info);
}

void Board::UpdateTabPositions() {
    auto& gl = GameLogic::Inst();
    int activeIdx = -1;
    if (gl.mActiveTab == BottomTab::GOALS) activeIdx = 0;
    else if (gl.mActiveTab == BottomTab::SPELLS) activeIdx = 1;
    else if (gl.mActiveTab == BottomTab::MATERIALS) activeIdx = 2;
    else if (gl.mActiveTab == BottomTab::BLUEPRINTS) activeIdx = 3;

    for (int i = 0; i < 4; ++i) {
        if (!mTabBtns[i]) continue;
        mTabBtns[i]->mY = (i == activeIdx) ? 538 : 550;
    }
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
    for (auto& a : mActionBtns) {
        if (a.btn) a.btn->mVisible = !hideHud;
    }
    if (mSkipTutBtn) mSkipTutBtn->mVisible = !hideHud && gl.mTutorial.active;

    for (int i = 0; i < 3; ++i) mModalBtns[i]->mVisible = false;
    if (!show) return;

    int bx = (1024 - 374) / 2;
    int by = (768 - 430) / 2;
    int bw = mModalBtns[0]->mWidth;
    int bh = mModalBtns[0]->mHeight;
    int cx = bx + (374 - bw) / 2;

    if (mShowPauseModal) {
        mModalBtns[0]->mLabel = u"继续游戏";
        mModalBtns[0]->Resize(cx, by + 210, bw, bh);
        mModalBtns[0]->mVisible = true;
        mModalBtns[1]->mLabel = u"重新开始";
        mModalBtns[1]->Resize(cx, by + 268, bw, bh);
        mModalBtns[1]->mVisible = true;
        mModalBtns[2]->mLabel = u"世界地图";
        mModalBtns[2]->Resize(cx, by + 326, bw, bh);
        mModalBtns[2]->mVisible = true;
    } else {
        mModalBtns[0]->mLabel = (gl.mOutcome == LevelOutcome::LOST_TIMEOUT) ? u"重新挑战" : u"世界地图";
        mModalBtns[0]->Resize(cx, by + 275, bw, bh);
        mModalBtns[0]->mVisible = true;
        mModalBtns[1]->mLabel = u"重新开始";
        mModalBtns[1]->Resize(cx, by + 332, bw, bh);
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

    gl.Update(dt);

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
        int ax = -1, ay = -1;
        switch (gl.mTutorial.step) {
            case 1:
                if (mSkipTutBtn && mSkipTutBtn->mVisible) {
                    ax = mSkipTutBtn->mX + mSkipTutBtn->mWidth / 2;
                    ay = mSkipTutBtn->mY;
                }
                break;
            case 2:
            case 26:
                if (mTabBtns[0]) { ax = mTabBtns[0]->mX + mTabBtns[0]->mWidth / 2; ay = mTabBtns[0]->mY; }
                break;
            case 3:
            case 16: {
                int pi = findEmptyPlot();
                if (pi >= 0) {
                    ax = (int)gl.mPlots[pi].pos.x + 128;
                    ay = (int)gl.mPlots[pi].pos.y + 72;
                }
                break;
            }
            case 4:
            case 17:
                if (const auto* b = findBtn(BTN_PLOT_HOUSES)) {
                    ax = b->btn->mX + b->btn->mWidth / 2; ay = b->btn->mY;
                } else {
                    int pi = findEmptyPlot();
                    if (pi >= 0) { ax = (int)gl.mPlots[pi].pos.x + 128; ay = (int)gl.mPlots[pi].pos.y + 72; }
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
                if (mTabBtns[1]) { ax = mTabBtns[1]->mX + mTabBtns[1]->mWidth / 2; ay = mTabBtns[1]->mY; }
                break;
            case 11:
                if (const auto* b = findBtn(BTN_HIRE_1)) {
                    ax = b->btn->mX + b->btn->mWidth / 2; ay = b->btn->mY;
                } else if (mTabBtns[1]) {
                    ax = mTabBtns[1]->mX + mTabBtns[1]->mWidth / 2; ay = mTabBtns[1]->mY;
                }
                break;
            case 13:
                if (mTabBtns[2]) { ax = mTabBtns[2]->mX + mTabBtns[2]->mWidth / 2; ay = mTabBtns[2]->mY; }
                break;
            case 14:
                if (const auto* b = findBtn(BTN_MAT_BASE + 1)) {
                    ax = b->btn->mX + b->btn->mWidth / 2; ay = b->btn->mY;
                } else if (mTabBtns[2]) {
                    ax = mTabBtns[2]->mX + mTabBtns[2]->mWidth / 2; ay = mTabBtns[2]->mY;
                }
                break;
            case 21: {
                int bi = findBrokenPlot();
                if (bi >= 0) { ax = (int)gl.mPlots[bi].pos.x + 128; ay = (int)gl.mPlots[bi].pos.y + 62; }
                break;
            }
            case 22:
                if (const auto* b = findBtn(BTN_ACT_REPAIR)) {
                    ax = b->btn->mX + b->btn->mWidth / 2; ay = b->btn->mY;
                } else {
                    int bi = findBrokenPlot();
                    if (bi >= 0) { ax = (int)gl.mPlots[bi].pos.x + 128; ay = (int)gl.mPlots[bi].pos.y + 62; }
                }
                break;
            case 24:
                if (const auto* b = findBtn(BTN_ACT_UPGRADE)) {
                    ax = b->btn->mX + b->btn->mWidth / 2; ay = b->btn->mY;
                }
                break;
            case 27: ax = 40; ay = 68; break;
            case 28: ax = 220; ay = 40; break;
            default: break;
        }
        gl.SetTutorialArrowTarget(ax, ay);
    }

    if (mSkipTutBtn) mSkipTutBtn->mVisible = gl.mTutorial.active && !mShowPauseModal && gl.mOutcome == LevelOutcome::PLAYING;
    UpdateModalButtons();
}

void Board::Draw(Sexy::Graphics* g) {
    auto& gl = GameLogic::Inst();
    auto& r = Renderer::Inst();
    const auto& db = MetaDB::Inst();
    r.DrawBoardWorld(g, mGearAngle);
    r.DrawBoardHUD(g, mGearAngle, mBounceTime);

    if (mShowPauseModal) {
        r.DrawBoardModal(g, u"游戏暂停", u"你可以继续游戏、重新开始本关，或返回世界地图。", 0);
    } else if (gl.mOutcome == LevelOutcome::WON_GOLD || gl.mOutcome == LevelOutcome::WON_SILVER) {
        const std::u16string* titles = db.GetStrArray(0x2cb);
        int idx = (gl.mOutcome == LevelOutcome::WON_GOLD) ? 0 : 1;
        int tier = (gl.mOutcome == LevelOutcome::WON_GOLD) ? 1 : 2;
        r.DrawBoardModal(g, titles ? titles[idx] : u"妙极了!", u"", tier);
    } else if (gl.mOutcome == LevelOutcome::LOST_TIMEOUT) {
        const std::u16string* titles = db.GetStrArray(0x2cb);
        const std::u16string* bodies = db.GetStrArray(0x2d1);
        r.DrawBoardModal(g, titles ? titles[2] : u"失败是成功之母", bodies ? bodies[2] : u"时间到了，再来一次吧!", 0);
    }
}

void Board::DrawOverlay(Sexy::Graphics* g) {
    auto& gl = GameLogic::Inst();
    if (mShowPauseModal || gl.mOutcome != LevelOutcome::PLAYING) return;

    auto* fntLbl = mApp->mResourceMgr.GetFont("FONT_LABEL");
    Sexy::Image* lockImg = mApp->mResourceMgr.GetImage("IMAGE_BTN_LOCKED");

    for (const auto& a : mActionBtns) {
        if (!a.btn || !a.btn->mVisible) continue;
        const int bx = a.btn->mX;
        const int by = a.btn->mY;
        const int bw = a.btn->mWidth;
        const int bh = a.btn->mHeight;

        // Icon drawn 1:1 unscaled centered inside button (matching FUN_004777b0)
        if (a.icon) {
            Sexy::Rect src = (a.iconCel >= 0)
                ? a.icon->GetCelRect(a.iconCel)
                : Sexy::Rect(0, 0, a.icon->mWidth, a.icon->mHeight);
            int ix = bx + (bw - src.mWidth) / 2;
            int iy = by + (bh - src.mHeight) / 2;
            g->DrawImage(a.icon, ix, iy, src);
        }

        if (a.locked && lockImg) {
            g->DrawImage(lockImg, bx + (bw - lockImg->mWidth) / 2, by + (bh - lockImg->mHeight) / 2);
        }

        if (fntLbl && !a.titleLabel.empty()) {
            g->SetFont(fntLbl);
            int ty = by + 19;
            g->SetColor(Sexy::Color(0, 0, 0, 160));
            g->DrawFittedString(a.titleLabel, bx + 1, bw, ty + 1, 0, 4, 0.56f);
            g->SetColor(a.locked ? Sexy::Color(200, 200, 200, 255) : Sexy::Color::White);
            g->DrawFittedString(a.titleLabel, bx, bw, ty, 0, 4, 0.56f);
        }
        if (fntLbl && !a.subLabel.empty()) {
            g->SetFont(fntLbl);
            int ty = by + bh - 6;
            g->SetColor(Sexy::Color(0, 0, 0, 160));
            g->DrawFittedString(a.subLabel, bx + 1, bw, ty + 1, 0, 4, 0.52f);
            g->SetColor(Sexy::Color(255, 240, 140, 255));
            g->DrawFittedString(a.subLabel, bx, bw, ty, 0, 4, 0.52f);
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
        const int centerX = 480;
        if (barBg && barFill) {
            int bx = centerX - barBg->mWidth / 2;
            int by = 674;
            int fw = (int)(barFill->mWidth * delivFrac);
            if (fw > 0) {
                g->SetColorizeImages(true);
                g->SetColor(Sexy::Color(90, 235, 95, 255));
                g->DrawImage(barFill, bx, by, Sexy::Rect(0, 0, fw, barFill->mHeight));
                g->SetColorizeImages(false);
            }
            g->DrawImage(barBg, bx, by);
        }
        if (fntBtn && !delivText.empty()) {
            g->SetFont(fntBtn);
            g->SetColor(Sexy::Color(0, 0, 0, 165));
            g->DrawFittedString(delivText, 241, 480, 725, 0, 8, 0.7f);
            g->SetColor(Sexy::Color::White);
            g->DrawFittedString(delivText, 240, 480, 724, 0, 8, 0.7f);
        }
    }
}

int Board::HitTestPlot(int x, int y) const {
    if (y >= 598) return -1;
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
    // 14px touch-friendly radial fallback for mobile finger taps
    for (int idx : order) {
        const auto& p = gl.mPlots[idx];
        int rx = (int)p.pos.x + 42;
        int ry = (int)p.pos.y + 46;
        if (x >= rx && x < rx + 172 && y >= ry && y < ry + 168) {
            return idx;
        }
    }
    return -1;
}

void Board::MouseMove(int x, int y) {
    auto& gl = GameLogic::Inst();
    const auto& db = MetaDB::Inst();
    gl.mHoveredPlot = HitTestPlot(x, y);
    gl.mStatusHint.clear();

    // Top-left HUD hover hints (MetaDB slice 0x1a rects + slice 0x2cd templates)
    const Sexy::Rect* topRects = db.GetRectArray(0x1a);
    int nTop = db.GetArrayLen(0x1a);
    const std::u16string* topHints = db.GetStrArray(0x2cd);
    int nHints = db.GetArrayLen(0x2cd);
    if (topRects && topHints && nTop >= 4 && nHints >= 4) {
        for (int i = 0; i < 4; ++i) {
            if (topRects[i].Contains(x, y)) {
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

    int hit = HitTestPlot(x, y);
    if (hit >= 0) {
        gl.SelectPlot(hit);
        UpdateTabPositions();
        RebuildActionButtons();
    } else if (y < 598) {
        if (gl.TapVillagerAt(x, y)) return;
        gl.SelectPlot(-1);
        UpdateTabPositions();
        RebuildActionButtons();
    }
}

void Board::KeyDown(int keyCode) {
    auto& gl = GameLogic::Inst();
    if (keyCode == SDLK_ESCAPE) {
        if (gl.mOutcome == LevelOutcome::PLAYING) {
            mShowPauseModal = !mShowPauseModal;
            gl.mPaused = mShowPauseModal;
            gl.PlaySfx("SOUND_UI_CLICK");
            UpdateModalButtons();
        }
    } else if (keyCode == SDLK_SPACE && gl.mTutorial.active && gl.mTutorial.waitingClick) {
        gl.PlaySfx("SOUND_UI_CLICK");
        gl.AdvanceTutorialClick();
    } else if (keyCode >= SDLK_1 && keyCode <= SDLK_4) {
        gl.SetTab((BottomTab)(keyCode - SDLK_1));
        gl.PlaySfx("SOUND_UI_CLICK_TAB_BUTTON");
        UpdateTabPositions();
        RebuildActionButtons();
    }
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
    if (id >= BTN_MODAL_1 && id <= BTN_MODAL_3) {
        gl.PlaySfx("SOUND_UI_CLICK");
        if (mShowPauseModal) {
            if (id == BTN_MODAL_1) {
                mShowPauseModal = false;
                gl.mPaused = false;
            } else if (id == BTN_MODAL_2) {
                int lv = gl.mConfig.levelIdx;
                mShowPauseModal = false;
                gl.InitLevel(lv, false);
                UpdateTabPositions();
                RebuildActionButtons();
            } else if (id == BTN_MODAL_3) {
                mApp->ShowMapScreen();
                return;
            }
        } else {
            if (id == BTN_MODAL_1 && gl.mOutcome != LevelOutcome::LOST_TIMEOUT) {
                mApp->ShowMapScreen();
                return;
            } else {
                int lv = gl.mConfig.levelIdx;
                gl.InitLevel(lv, false);
                UpdateTabPositions();
                RebuildActionButtons();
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

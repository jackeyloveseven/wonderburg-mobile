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
    BTN_ACT_DEMOLISH = 64,
    BTN_BUY_PLOT = 68,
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
    GameLogic::Inst().InitLevel(levelIdx, skipTutorial);

    auto* res = (&mApp->mResourceMgr);
    const auto& db = MetaDB::Inst();
    auto* fntLbl = res->GetFont("FONT_LABEL");
    auto* fntBtn = res->GetFont("FONT_BUTTON");

    // Menu button seated inside bottom-right AVATAR_HOLDER silver slot
    mMenuBtn = MakeStyledBtn(BTN_MENU, this, fntLbl, db.GetStr(0xd3),
                             res->GetImage("IMAGE_MENU_BUTTON"),
                             res->GetImage("IMAGE_MENU_BUTTON_OVER"),
                             res->GetImage("IMAGE_MENU_BUTTON_DOWN"));
    mMenuBtn->Resize(861, 710, mMenuBtn->mWidth, mMenuBtn->mHeight);

    // Skip tutorial button cleanly below bottom-right of tutorial box
    mSkipTutBtn = MakeStyledBtn(BTN_SKIP_TUTORIAL, this, fntBtn, db.GetStr(0xd4),
                                res->GetImage("IMAGE_DIALOG_BUTTON_NORMAL"),
                                res->GetImage("IMAGE_DIALOG_BUTTON_OVER"),
                                res->GetImage("IMAGE_DIALOG_BUTTON_DOWN"));
    mSkipTutBtn->Resize(640, 536, mSkipTutBtn->mWidth, mSkipTutBtn->mHeight);
    mSkipTutBtn->mVisible = GameLogic::Inst().mTutorial.active;

    // 4 Tab flags on bottom-left (exact X from MetaDB slice 0x18: 20, 102, 186, 268)
    const char* tabIds[4] = {
        "IMAGE_BTNTAB_MG", "IMAGE_BTNTAB_SPELLS", "IMAGE_BTNTAB_MATERIALS", "IMAGE_BTNTAB_BLUEPRINTS"
    };
    const int tabX[4] = {20, 102, 186, 268};
    for (int i = 0; i < 4; ++i) {
        Sexy::Image* img = res->GetImage(tabIds[i]);
        mTabBtns[i] = MakeStyledBtn(BTN_TAB_GOALS + i, this, fntLbl, u"", img, img, img);
        mTabBtns[i]->Resize(tabX[i], 546, img ? img->mWidth : 84, img ? img->mHeight : 100);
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
}

Board::~Board() {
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
                                   Sexy::Image* bgDown, Sexy::Image* icon, int iconCel, int x, int y) {
    auto* fntLbl = mApp->mResourceMgr.GetFont("FONT_LABEL");
    auto* btn = MakeStyledBtn(id, this, fntLbl, u"", bgNorm, bgOver, bgDown);
    btn->Resize(x, y, btn->mWidth, btn->mHeight);
    if (mWidgetManager) mWidgetManager->AddWidget(btn);
    ActionSlotBtn item; item.btn = btn; item.id = id; item.titleLabel = label; item.subLabel = sub; item.hintText = hint; item.icon = icon; item.iconCel = iconCel; mActionBtns.push_back(item);
    return mActionBtns.back();
}

void Board::RebuildActionButtons() {
    ClearActionButtons();
    auto& gl = GameLogic::Inst();
    auto* res = (&mApp->mResourceMgr);
    const auto& db = MetaDB::Inst();

    int slotY = 654;

    if (gl.mActiveTab == BottomTab::SPELLS) {
        const std::u16string* dwarfNames = db.GetStrArray(0x2d0);
        const std::u16string* hints = db.GetStrArray(0x2ca);
        Sexy::Image* nImg = res->GetImage("IMAGE_BTN_SPELLS1_3_NORMAL");
        Sexy::Image* oImg = res->GetImage("IMAGE_BTN_SPELLS1_3_OVER");
        Sexy::Image* dImg = res->GetImage("IMAGE_BTN_SPELLS1_3_DOWN");
        Sexy::Image* spIcon = res->GetImage("IMAGE_BTN_SPELLS_COLORED");
        int startX = 310;
        for (int i = 0; i < 3; ++i) {
            int cost = (i < (int)gl.mEcon.workerSpellCost.size()) ? gl.mEcon.workerSpellCost[i] : 65000 * (i + 1);
            std::u16string lbl = dwarfNames ? dwarfNames[i] : u"矮人";
            std::u16string sub = u"$" + gl.FormatMoney(cost);
            std::u16string h = hints ? hints[i] : u"";
            AddActionBtn(BTN_HIRE_1 + i, lbl, sub, h, nImg, oImg, dImg, spIcon, 0, startX + i * 116, slotY);
        }
    } else if (gl.mActiveTab == BottomTab::MATERIALS) {
        Sexy::Image* nImg = res->GetImage("IMAGE_BTN_MATERIALS_NORMAL");
        Sexy::Image* oImg = res->GetImage("IMAGE_BTN_MATERIALS_OVER");
        Sexy::Image* dImg = res->GetImage("IMAGE_BTN_MATERIALS_DOWN");
        Sexy::Image* icon = res->GetImage("IMAGE_BTN_MATERIALS_COLORED");
        int cnt = std::min((int)gl.mEcon.materialPackQty.size(), 6);
        int startX = 286;
        for (int i = 0; i < cnt; ++i) {
            int qty = gl.mEcon.materialPackQty[i];
            int cost = gl.mEcon.materialPackCost[i];
            std::u16string lbl = AsciiU16(std::to_string(qty));
            std::u16string sub = u"$" + gl.FormatMoney(cost);
            AddActionBtn(BTN_MAT_BASE + i, lbl, sub, lbl + u" 建筑材料", nImg, oImg, dImg, icon, -1, startX + i * 82, slotY);
        }
    } else if (gl.mActiveTab == BottomTab::PLOT_ROOT) {
        const std::u16string* arr = db.GetStrArray(0x2c6); // 出售, 住宅, 功能建筑
        Sexy::Image* nImg = res->GetImage("IMAGE_BTN_EMPTYSLOT");
        Sexy::Image* oImg = res->GetImage("IMAGE_BTN_EMPTYSLOT_OVER");
        Sexy::Image* dImg = res->GetImage("IMAGE_BTN_EMPTYSLOT_DOWN");
        Sexy::Image* icons = res->GetImage("IMAGE_BTN_EMPTYSLOT_ICONS");
        int startX = 310;
        AddActionBtn(BTN_PLOT_SELL_ROOT, arr ? arr[0] : u"出售", u"", u"出售空地皮", nImg, oImg, dImg, icons, 0, startX, slotY);
        AddActionBtn(BTN_PLOT_HOUSES, arr ? arr[1] : u"住宅", u"", u"建造住宅建筑", nImg, oImg, dImg, icons, 1, startX + 96, slotY);
        AddActionBtn(BTN_PLOT_SPECIAL, arr ? arr[2] : u"功能建筑", u"", u"建造功能建筑", nImg, oImg, dImg, icons, 2, startX + 192, slotY);
    } else if (gl.mActiveTab == BottomTab::PLOT_HOUSES) {
        Sexy::Image* nImg = res->GetImage("IMAGE_BTN_BUILDINGS_LG");
        Sexy::Image* oImg = res->GetImage("IMAGE_BTN_BUILDINGS_LG_OVER");
        Sexy::Image* dImg = res->GetImage("IMAGE_BTN_BUILDINGS_LG_DOWN");
        Sexy::Image* houses = res->GetImage("IMAGE_BTN_HOUSES_COLORED");
        Sexy::Image* housesGrey = res->GetImage("IMAGE_BTN_HOUSES_GREY");
        int x = 200;
        AddActionBtn(BTN_PLOT_BACK, db.GetStr(0xcf), u"", u"返回",
                     res->GetImage("IMAGE_BTN_BUILDINGS_SM"),
                     res->GetImage("IMAGE_BTN_BUILDINGS_SM_OVER"),
                     res->GetImage("IMAGE_BTN_BUILDINGS_SM_DOWN"), nullptr, -1, x, slotY);
        x += 60;
        for (int b = 1; b <= 6; ++b) {
            bool unl = gl.mUnlockedBlueprints[b];
            std::u16string name = (b < (int)gl.mEcon.buildingNames.size()) ? gl.mEcon.buildingNames[b] : u"木屋";
            int wood = gl.mEcon.GetBuildWood(b);
            std::u16string sub = unl ? (AsciiU16(std::to_string(wood)) + u"木") : u"未解锁";
            AddActionBtn(BTN_BUILD_BASE + b, name, sub, name + u" (" + sub + u")",
                         nImg, oImg, dImg, unl ? houses : housesGrey, b - 1, x, slotY);
            x += 84;
        }
    } else if (gl.mActiveTab == BottomTab::PLOT_BUILDING && gl.mSelectedPlot >= 0 && gl.mSelectedPlot < (int)gl.mPlots.size()) {
        const auto& p = gl.mPlots[gl.mSelectedPlot];
        int startX = 290;
        if (!p.isOwned) {
            int price = gl.mEcon.GetBuyPrice(p.buildingType, false);
            AddActionBtn(BTN_BUY_PLOT, db.GetStr(0x36), u"$" + gl.FormatMoney(price), u"购买此地皮",
                         res->GetImage("IMAGE_BTN_BUY"),
                         res->GetImage("IMAGE_BTN_BUY_OVER"),
                         res->GetImage("IMAGE_BTN_BUY_DOWN"), nullptr, -1, startX, slotY);
        } else if (p.buildingType > 0 && p.jobType == PlotJobType::NONE) {
            const std::u16string* acts = db.GetStrArray(0x2c5); // 出售, 升级, 修理, 驱邪, 拆除
            int x = startX;
            int sellP = gl.mEcon.GetSellPrice(p.buildingType, p.upgradeLevel);
            AddActionBtn(BTN_ACT_SELL, acts ? acts[0] : u"出售", u"+$" + gl.FormatMoney(sellP), u"出售住宅",
                         res->GetImage("IMAGE_BTN_BUILDING1"), res->GetImage("IMAGE_BTN_BUILDING1_OVER"),
                         res->GetImage("IMAGE_BTN_BUILDING1_DOWN"), nullptr, -1, x, slotY);
            x += 96;
            if (!p.isBroken && p.upgradeLevel < 3) {
                int uWood = gl.mEcon.GetUpgradeWood(p.buildingType, p.upgradeLevel);
                AddActionBtn(BTN_ACT_UPGRADE, acts ? acts[1] : u"升级", AsciiU16(std::to_string(uWood)) + u"木", u"升级提高租金",
                             res->GetImage("IMAGE_BTN_BUILDING2"), res->GetImage("IMAGE_BTN_BUILDING2_OVER"),
                             res->GetImage("IMAGE_BTN_BUILDING2_DOWN"), nullptr, -1, x, slotY);
                x += 96;
            }
            if (p.isBroken) {
                int rWood = gl.mEcon.GetRepairWood(p.buildingType);
                AddActionBtn(BTN_ACT_REPAIR, acts ? acts[2] : u"修理", AsciiU16(std::to_string(rWood)) + u"木", u"修理破损住宅",
                             res->GetImage("IMAGE_BTN_BUILDING3"), res->GetImage("IMAGE_BTN_BUILDING3_OVER"),
                             res->GetImage("IMAGE_BTN_BUILDING3_DOWN"), nullptr, -1, x, slotY);
                x += 96;
            }
            AddActionBtn(BTN_ACT_DEMOLISH, acts ? acts[4] : u"拆除", u"", u"拆除建筑",
                         res->GetImage("IMAGE_BTN_BUILDING5"), res->GetImage("IMAGE_BTN_BUILDING5_OVER"),
                         res->GetImage("IMAGE_BTN_BUILDING5_DOWN"), nullptr, -1, x, slotY);
        }
    }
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
        int baseY = 546;
        mTabBtns[i]->mY = (i == activeIdx) ? (baseY - 12) : baseY;
    }
}

void Board::UpdateModalButtons() {
    auto& gl = GameLogic::Inst();
    bool show = mShowPauseModal || gl.mOutcome != LevelOutcome::PLAYING;
    for (int i = 0; i < 4; ++i) {
        if (mTabBtns[i]) mTabBtns[i]->mVisible = !show && (i < 3 || gl.mConfig.levelIdx > 0);
    }
    if (mMenuBtn) mMenuBtn->mVisible = !show;
    for (auto& a : mActionBtns) {
        if (a.btn) a.btn->mVisible = !show;
    }
    if (mSkipTutBtn) mSkipTutBtn->mVisible = !show && gl.mTutorial.active;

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
    float dt = dtFrac * 0.01f;
    auto& gl = GameLogic::Inst();
    mGearAngle += dt * 1.4f;
    mBounceTime += dt;

    BottomTab prevTab = gl.mActiveTab;
    int prevPlot = gl.mSelectedPlot;
    bool prevBroken = (prevPlot >= 0 && prevPlot < (int)gl.mPlots.size()) ? gl.mPlots[prevPlot].isBroken : false;
    PlotJobType prevJob = (prevPlot >= 0 && prevPlot < (int)gl.mPlots.size()) ? gl.mPlots[prevPlot].jobType : PlotJobType::NONE;

    gl.Update(dt);

    bool curBroken = (prevPlot >= 0 && prevPlot < (int)gl.mPlots.size()) ? gl.mPlots[prevPlot].isBroken : false;
    PlotJobType curJob = (prevPlot >= 0 && prevPlot < (int)gl.mPlots.size()) ? gl.mPlots[prevPlot].jobType : PlotJobType::NONE;
    if (prevTab != gl.mActiveTab || prevPlot != gl.mSelectedPlot || prevBroken != curBroken || prevJob != curJob) {
        UpdateTabPositions();
        RebuildActionButtons();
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
        r.DrawBoardModal(g, u"游戏暂停", u"你可以继续游戏、重新开始本关，或返回世界地图。");
    } else if (gl.mOutcome == LevelOutcome::WON_GOLD || gl.mOutcome == LevelOutcome::WON_SILVER) {
        const std::u16string* titles = db.GetStrArray(0x2cb);
        const std::u16string* bodies = db.GetStrArray(0x2d1);
        int idx = (gl.mOutcome == LevelOutcome::WON_GOLD) ? 0 : 1;
        r.DrawBoardModal(g, titles ? titles[idx] : u"妙极了!", bodies ? bodies[idx] : u"恭喜通关!");
    } else if (gl.mOutcome == LevelOutcome::LOST_TIMEOUT) {
        const std::u16string* titles = db.GetStrArray(0x2cb);
        const std::u16string* bodies = db.GetStrArray(0x2d1);
        r.DrawBoardModal(g, titles ? titles[2] : u"失败是成功之母", bodies ? bodies[2] : u"时间到了，再来一次吧!");
    }
}

void Board::DrawOverlay(Sexy::Graphics* g) {
    auto& gl = GameLogic::Inst();
    if (mShowPauseModal || gl.mOutcome != LevelOutcome::PLAYING) return;

    // Draw action button icon overlays & sub-cost labels ABOVE child ButtonWidgets!
    auto* fntLbl = mApp->mResourceMgr.GetFont("FONT_LABEL");
    for (const auto& a : mActionBtns) {
        if (!a.btn || !a.btn->mVisible) continue;
        if (a.icon) {
            if (a.iconCel >= 0) {
                int ix = a.btn->mX + (a.btn->mWidth - a.icon->GetCelWidth()) / 2;
                int iy = a.btn->mY + (a.btn->mHeight - a.icon->GetCelHeight()) / 2 - 4;
                g->DrawImageCel(a.icon, ix, iy, a.iconCel);
            } else {
                int ix = a.btn->mX + (a.btn->mWidth - a.icon->mWidth) / 2;
                int iy = a.btn->mY + (a.btn->mHeight - a.icon->mHeight) / 2 - 4;
                g->DrawImage(a.icon, ix, iy);
            }
        }
        if (fntLbl && !a.titleLabel.empty()) {
            g->SetFont(fntLbl);
            int tw = fntLbl->StringWidth(a.titleLabel);
            int tx = a.btn->mX + (a.btn->mWidth - tw) / 2;
            int ty = a.btn->mY + 20;
            g->SetColor(Sexy::Color(0, 0, 0, 150));
            g->DrawString(a.titleLabel, tx + 1, ty + 1);
            g->SetColor(Sexy::Color::White);
            g->DrawString(a.titleLabel, tx, ty);
        }
        if (fntLbl && !a.subLabel.empty()) {
            g->SetFont(fntLbl);
            int tw = fntLbl->StringWidth(a.subLabel);
            int tx = a.btn->mX + (a.btn->mWidth - tw) / 2;
            int ty = a.btn->mY + a.btn->mHeight - 6;
            g->SetColor(Sexy::Color(0, 0, 0, 150));
            g->DrawString(a.subLabel, tx + 1, ty + 1);
            g->SetColor(Sexy::Color(255, 240, 140, 255));
            g->DrawString(a.subLabel, tx, ty);
        }
    }
}

int Board::HitTestPlot(int x, int y) const {
    if (y >= 598) return -1;
    const auto& gl = GameLogic::Inst();
    // Reverse order so foreground (lower Y? higher Y) wins
    int best = -1;
    float bestY = -1e9f;
    for (int i = 0; i < (int)gl.mPlots.size(); ++i) {
        const auto& p = gl.mPlots[i];
        int rx = (int)p.pos.x + 36;
        int ry = (int)p.pos.y + 40;
        int rw = 184;
        int rh = 176;
        if (x >= rx && x < rx + rw && y >= ry && y < ry + rh) {
            if (p.pos.y > bestY) {
                bestY = p.pos.y;
                best = i;
            }
        }
    }
    return best;
}

void Board::MouseMove(int x, int y) {
    auto& gl = GameLogic::Inst();
    gl.mHoveredPlot = HitTestPlot(x, y);
    gl.mStatusHint.clear();
    for (const auto& a : mActionBtns) {
        if (a.btn && a.btn->mVisible && a.btn->Contains(x, y)) {
            gl.mStatusHint = a.hintText;
            break;
        }
    }
}

void Board::MouseDown(int x, int y, int btn) {
    if (btn != 0) return;
    auto& gl = GameLogic::Inst();
    if (mShowPauseModal || gl.mOutcome != LevelOutcome::PLAYING) return;

    if (gl.mTutorial.active && gl.mTutorial.waitingClick) {
        gl.AdvanceTutorialClick();
        return;
    }

    int hit = HitTestPlot(x, y);
    if (hit >= 0) {
        gl.SelectPlot(hit);
        UpdateTabPositions();
        RebuildActionButtons();
    } else if (y < 598) {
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
            UpdateModalButtons();
        }
    } else if (keyCode == SDLK_SPACE && gl.mTutorial.active && gl.mTutorial.waitingClick) {
        gl.AdvanceTutorialClick();
    } else if (keyCode >= SDLK_1 && keyCode <= SDLK_4) {
        gl.SetTab((BottomTab)(keyCode - SDLK_1));
        UpdateTabPositions();
        RebuildActionButtons();
    }
}

void Board::ButtonDepress(int id) {
    auto& gl = GameLogic::Inst();
    if (id == BTN_MENU) {
        mShowPauseModal = !mShowPauseModal;
        gl.mPaused = mShowPauseModal;
        UpdateModalButtons();
        return;
    }
    if (id == BTN_SKIP_TUTORIAL) {
        gl.SkipTutorial();
        if (mSkipTutBtn) mSkipTutBtn->mVisible = false;
        return;
    }
    if (id >= BTN_MODAL_1 && id <= BTN_MODAL_3) {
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
            }
        } else {
            if (id == BTN_MODAL_1 && gl.mOutcome != LevelOutcome::LOST_TIMEOUT) {
                mApp->ShowMapScreen();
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
        UpdateTabPositions();
        RebuildActionButtons();
        return;
    }
    if (id >= BTN_HIRE_1 && id <= BTN_HIRE_3) {
        gl.HireWorkers(id - BTN_HIRE_1 + 1);
        return;
    }
    if (id >= BTN_MAT_BASE && id < BTN_MAT_BASE + 6) {
        gl.BuyMaterials(id - BTN_MAT_BASE);
        return;
    }
    if (id == BTN_PLOT_SELL_ROOT) {
        gl.SellPlot(gl.mSelectedPlot);
        UpdateTabPositions();
        RebuildActionButtons();
        return;
    }
    if (id == BTN_PLOT_HOUSES) {
        gl.SetTab(BottomTab::PLOT_HOUSES);
        RebuildActionButtons();
        return;
    }
    if (id == BTN_PLOT_SPECIAL) {
        gl.SetTab(BottomTab::PLOT_SPECIAL);
        RebuildActionButtons();
        return;
    }
    if (id == BTN_PLOT_BACK) {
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
        gl.SellPlot(gl.mSelectedPlot);
        UpdateTabPositions();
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
    if (id == BTN_ACT_DEMOLISH) {
        gl.StartDemolish(gl.mSelectedPlot);
        RebuildActionButtons();
        return;
    }
}

} // namespace Game

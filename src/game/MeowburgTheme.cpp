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

static void DrawLightOutlineStr(Sexy::Graphics* g, const std::u16string& s, int x, int y, const Sexy::Color& col) {
    g->SetColor(Sexy::Color(52, 28, 10, 185));
    g->DrawString(s, x + 1, y + 1);
    g->SetColor(col);
    g->DrawString(s, x, y);
}

static void DrawFlippedOrNormal(Sexy::Graphics* g, Sexy::Image* img, float cx, float cy,
                                float scaleX, float scaleY, double rotRad = 0.0) {
    if (!img) return;
    Sexy::Transform tr;
    tr.Scale(scaleX, scaleY);
    if (std::fabs(rotRad) > 0.001) tr.RotateRad((float)rotRad);
    g->DrawImageTransformF(img, tr, cx, cy);
}

static void DrawSoftOvalShadow(Sexy::Graphics* g, float cx, float cy, float rx, float ry, int maxAlpha) {
    int rxi = std::max(4, (int)std::round(rx));
    int ryi = std::max(2, (int)std::round(ry));
    g->SetColor(Sexy::Color(28, 46, 16, maxAlpha / 3));
    g->FillRect(Sexy::Rect((int)cx - rxi, (int)cy - ryi, rxi * 2, ryi * 2));
    int irx = std::max(3, (int)std::round(rx * 0.72f));
    int iry = std::max(2, (int)std::round(ry * 0.68f));
    g->SetColor(Sexy::Color(28, 46, 16, maxAlpha));
    g->FillRect(Sexy::Rect((int)cx - irx, (int)cy - iry, irx * 2, iry * 2));
}

static void DrawPill3Slice(Sexy::Graphics* g, Sexy::Image* img, const Sexy::Rect& dst) {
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

} // namespace

MeowburgTheme& MeowburgTheme::Inst() {
    static MeowburgTheme inst;
    return inst;
}

int MeowburgTheme::LoadAssets(Sexy::ResourceManager* res) {
    if (!res) return 0;

    int fontsLoaded = 0;
    if (res->LoadFontDirect("FONT_MEOW_HDR", "meowburg/fonts/MeowHdr.txt")) ++fontsLoaded;
    if (res->LoadFontDirect("FONT_MEOW_BTN", "meowburg/fonts/MeowBtn.txt")) ++fontsLoaded;
    if (res->LoadFontDirect("FONT_MEOW_TXT", "meowburg/fonts/MeowTxt.txt")) ++fontsLoaded;

    struct AssetPair { const char* id; const char* path; };
    const AssetPair pairs[] = {
        {"IMAGE_MEOW_BG_MEADOW", "meowburg/bg_meadow.jpg"},
        {"IMAGE_MEOW_TITLE_BG", "meowburg/title_bg.jpg"},
        {"IMAGE_MEOW_TITLE_WIDE_BG", "meowburg/title_wide_bg.jpg"},
        {"IMAGE_MEOW_SIGNBOARD", "meowburg/ui_signboard.png"},
        {"IMAGE_MEOW_PANEL_CREAM", "meowburg/ui_panel_cream.png"},
        {"IMAGE_MEOW_PILL_HUD", "meowburg/ui_pill_hud.png"},
        {"IMAGE_MEOW_CARD_SLOT", "meowburg/ui_card_slot.png"},
        {"IMAGE_MEOW_BTN_CREAM", "meowburg/ui_btn_cream.png"},
        {"IMAGE_MEOW_BTN_CREAM_OVER", "meowburg/ui_btn_cream_over.png"},
        {"IMAGE_MEOW_BTN_CREAM_DOWN", "meowburg/ui_btn_cream_down.png"},
        {"IMAGE_MEOW_BTN_GREEN", "meowburg/ui_btn_green.png"},
        {"IMAGE_MEOW_BTN_GREEN_OVER", "meowburg/ui_btn_green_over.png"},
        {"IMAGE_MEOW_BTN_GREEN_DOWN", "meowburg/ui_btn_green_down.png"},
        {"IMAGE_MEOW_BTN_AMBER", "meowburg/ui_btn_amber.png"},
        {"IMAGE_MEOW_BTN_AMBER_OVER", "meowburg/ui_btn_amber_over.png"},
        {"IMAGE_MEOW_BTN_AMBER_DOWN", "meowburg/ui_btn_amber_down.png"},
        {"IMAGE_MEOW_PLOT_GLOW", "meowburg/plot_select_glow.png"},
        {"IMAGE_MEOW_PLOT_EMPTY", "meowburg/plot_empty.png"},
        {"IMAGE_MEOW_PLOT_SCAFFOLD", "meowburg/plot_scaffold.png"},
        {"IMAGE_MEOW_HOUSE_1", "meowburg/house_1.png"},
        {"IMAGE_MEOW_HOUSE_2", "meowburg/house_2.png"},
        {"IMAGE_MEOW_HOUSE_3", "meowburg/house_3.png"},
        {"IMAGE_MEOW_HOUSE_4", "meowburg/house_4.png"},
        {"IMAGE_MEOW_HOUSE_5", "meowburg/house_5.png"},
        {"IMAGE_MEOW_HOUSE_6", "meowburg/house_6.png"},
        {"IMAGE_MEOW_SHOP_SPECIAL", "meowburg/shop_special.png"},
        {"IMAGE_MEOW_CAT_HERO", "meowburg/cat_hero_standing.png"},
        {"IMAGE_MEOW_CAT_WORKER", "meowburg/cat_worker.png"},
        {"IMAGE_MEOW_CAT_HEAD", "meowburg/cat_head.png"},
        {"IMAGE_MEOW_CAT_BODY", "meowburg/cat_body.png"},
        {"IMAGE_MEOW_CAT_TAIL", "meowburg/cat_tail.png"},
        {"IMAGE_MEOW_CAT_MALLET", "meowburg/cat_mallet.png"},
        {"IMAGE_MEOW_CAT_V1", "meowburg/cat_villager_1.png"},
        {"IMAGE_MEOW_CAT_V2", "meowburg/cat_villager_2.png"},
        {"IMAGE_MEOW_CAT_V3", "meowburg/cat_villager_3.png"},
        {"IMAGE_MEOW_SPIRIT_YARN", "meowburg/spirit_yarn.png"},
        {"IMAGE_MEOW_ROAD_STONE", "meowburg/road_stone.png"},
        {"IMAGE_MEOW_PROP_TREE", "meowburg/prop_tree.png"},
        {"IMAGE_MEOW_TREE_1", "meowburg/tree_1.png"},
        {"IMAGE_MEOW_TREE_2", "meowburg/tree_2.png"},
        {"IMAGE_MEOW_TREE_3", "meowburg/tree_3.png"},
        {"IMAGE_MEOW_BUSH_1", "meowburg/bush_1.png"},
        {"IMAGE_MEOW_SIGN_SALE", "meowburg/sign_sale.png"},
        {"IMAGE_MEOW_LEAKY_CLOUD", "meowburg/icon_leaky_cloud.png"},
        {"IMAGE_MEOW_ICON_WOOD", "meowburg/icon_wood_log.png"},
        {"IMAGE_MEOW_ICON_CATNIP", "meowburg/icon_catnip.png"},
        {"IMAGE_MEOW_ICON_COIN", "meowburg/icon_paw_coin.png"},
        {"IMAGE_MEOW_ICON_INSPECT", "meowburg/icon_inspect.png"},
        {"IMAGE_MEOW_ICON_HARDHAT", "meowburg/icon_cat_hardhat.png"},
        {"IMAGE_MEOW_ICON_FISH", "meowburg/icon_fishbone.png"},
    };
    int loaded = 0;
    for (const auto& p : pairs) {
        if (res->LoadImageDirect(p.id, p.path)) ++loaded;
    }
    mAssetsLoaded = (loaded >= 36 && fontsLoaded == 3);
    return loaded + fontsLoaded;
}

void MeowburgTheme::ApplyCatEconomyNames(EconomyConfig& econ) const {
    const std::u16string names[19] = {
        u"空草地",
        u"猫抓板木屋",
        u"毛线球小屋",
        u"奶酪双层阁",
        u"花园猫别墅",
        u"猫爬架洋房",
        u"猫薄荷庄园",
        u"橘猫木工坊",
        u"猫薄荷花园",
        u"星月喵神殿",
        u"喵镇市政厅",
        u"金爪储蓄所",
        u"猫咪消防站",
        u"金枪鱼烘焙坊",
        u"咕噜魔法屋",
        u"暖阳猫公寓",
        u"铃铛小筑",
        u"招财金猫像",
        u"喵喵梦幻城堡"
    };
    econ.buildingNames.assign(names, names + 19);
}

std::u16string MeowburgTheme::LocalizeTutorialText(int step, const std::u16string& orig) const {
    switch (step) {
        case 0:  return u"喵呜！欢迎来到《喵喵筑梦镇》！我是大橘镇长，今天起我们一起打造最治愈的猫咪小镇吧！";
        case 1:  return u"如果镇长已经熟悉建造玩法，随时可以点右侧的【跳过教学】自由发挥喵~";
        case 2:  return u"先看左下方手账卡片：这里写着本关的筑梦目标，全部打勾就能顺利过关啦！";
        case 3:  return u"现在点击草地上这块插着小木牌的空草地，准备盖第一座猫屋吧！";
        case 4:  return u"太棒啦！点选下方手账栏里的【猫屋住宅】卡片~";
        case 5:  return u"点击【猫抓板木屋】蓝图，橘猫木匠马上就会拎着小木锤跑来动工喵！";
        case 10: return u"一座猫屋不够住呀~ 点击左侧【猫工与魔法】卡片，多请几位橘猫木匠帮忙吧！";
        case 11: return u"点击【1只橘猫】，招募一位新木匠加入施工队！";
        case 12: return u"新伙伴正在赶来小镇的路上，稍等片刻就好喵~";
        case 13: return u"盖猫屋和修屋顶都需要原木，点击左侧【原木铺】卡片看看吧！";
        case 14: return u"点击购买一批原木建材，提前备好木料就不怕停工啦~";
        case 15: return u"原木小推车正在送货中，马上入库喵！";
        case 16: return u"木料和猫工都充足啦！再选一块空草地，多盖一座新猫屋吧！";
        case 17: return u"同样点击下方的【猫屋住宅】卡片~";
        case 18: return u"点击【猫抓板木屋】，让橘猫木匠热热闹闹开工吧！";
        case 19: return u"看！猫咪居民们住进新木屋后，每隔一会儿就会交上金爪币租金哦~";
        case 20: return u"新猫屋建好啦！不过风吹雨淋久了，屋顶偶尔也会漏雨需要照看喵……";
        case 21: return u"哎呀！这座猫屋飘起漏雨乌云啦！快点击它派橘猫木匠去修补屋顶！";
        case 22: return u"点击下方的【修补屋顶】卡片，修好后猫咪就能继续安心交租啦！";
        case 23: return u"橘猫木匠正在认真修屋顶，马上焕然一新喵~";
        case 24: return u"想让租金涨得更快？点击【升级猫屋】给木屋添上小星星装饰吧！";
        case 25: return u"升级施工中！升级后的猫屋更舒适，每轮收租都会变多哦~";
        case 26: return u"点回左侧【目标手账】卡片，随时查看距离过关还差多少进度！";
        case 27: return u"左上角第一枚胶囊显示本关剩余时间，越快完成越容易拿到金牌猫爪章！";
        case 28: return u"旁边三枚胶囊分别是金爪币、原木库存和空闲橘猫木匠数量~";
        case 29: return u"教学全部完成啦！如果忙不过来，还能随时点右侧【AI 喵管家】帮你自动照看小镇喵！";
        default: return orig;
    }
}

Sexy::Image* MeowburgTheme::GetHouseImage(Sexy::ResourceManager* res, int bldgType) const {
    if (!res) return nullptr;
    if (bldgType >= 1 && bldgType <= 6) {
        char id[32];
        std::snprintf(id, sizeof(id), "IMAGE_MEOW_HOUSE_%d", bldgType);
        if (auto* im = res->GetImage(id)) return im;
    }
    return res->GetImage("IMAGE_MEOW_SHOP_SPECIAL");
}

Sexy::Image* MeowburgTheme::GetPlotImage(Sexy::ResourceManager* res, const PlotState& p) const {
    if (!res) return nullptr;
    if (p.buildingType == 0 && p.jobType != PlotJobType::BUILD) {
        return res->GetImage("IMAGE_MEOW_PLOT_EMPTY");
    }
    int bType = (p.jobType == PlotJobType::BUILD) ? p.targetBuildingType : p.buildingType;
    if (p.jobType == PlotJobType::BUILD && p.jobProgress < 70.0f) {
        return res->GetImage("IMAGE_MEOW_PLOT_SCAFFOLD");
    }
    return GetHouseImage(res, bType);
}

void MeowburgTheme::ResetLevelRuntime() {
    mBubbles.clear();
    mAIButlerToast.clear();
    mAIButlerToastTimer = 0.0f;
    mButlerStepTimer = 0.25f;
    mBubbleSpawnTimer = 1.6f;
}

void MeowburgTheme::OnCatTapped(float x, float y, int variant) {
    static const std::u16string purrs[4] = {
        u"喵呜~ 送镇长一枚金爪币小费！",
        u"团子：摸摸头好舒服喵~",
        u"布偶：喵镇建设基金 +1！",
        u"三花：今天也是元气满满的一天喵！"
    };
    CatBubble b;
    b.x = x;
    b.y = y - 56.0f;
    b.duration = 2.6f;
    b.text = purrs[std::abs(variant) % 4];
    mBubbles.push_back(std::move(b));
    if (mBubbles.size() > 6) mBubbles.erase(mBubbles.begin());
}

void MeowburgTheme::Update(GameLogic& gl, float dt) {
    if (!mEnabled || gl.mPaused || gl.mOutcome != LevelOutcome::PLAYING) return;

    if (mAIButlerToastTimer > 0.0f) {
        mAIButlerToastTimer = std::max(0.0f, mAIButlerToastTimer - dt);
    }
    for (auto it = mBubbles.begin(); it != mBubbles.end();) {
        it->age += dt;
        it->y -= 10.0f * dt;
        if (it->age >= it->duration) it = mBubbles.erase(it);
        else ++it;
    }

    mBubbleSpawnTimer -= dt;
    if (mBubbleSpawnTimer <= 0.0f) {
        mBubbleSpawnTimer = 4.6f;
        bool spawned = false;
        for (const auto& p : gl.mPlots) {
            if (p.isOwned && p.isBroken && p.jobType == PlotJobType::NONE) {
                mBubbles.push_back({p.pos.x + 128.0f, p.pos.y + 42.0f, 0.0f, 3.2f, u"喵呜！屋顶漏雨啦快修修~"});
                spawned = true;
                break;
            }
        }
        if (!spawned) {
            std::vector<const CharacterAgent*> cats;
            for (const auto& a : gl.mAgents) {
                if (a.active && a.kind == AgentKind::VILLAGER) cats.push_back(&a);
            }
            if (!cats.empty()) {
                const auto* c = cats[std::rand() % cats.size()];
                static const std::u16string lines[5] = {
                    u"草地晒太阳好暖和喵~",
                    u"新猫屋好漂亮，想住进去喵！",
                    u"点我可以领金爪币小费哦~",
                    u"橘猫木匠敲木锤真卖力！",
                    u"空气里飘着小鱼干烘焙香~"
                };
                mBubbles.push_back({c->pos.x, c->pos.y - 54.0f, 0.0f, 3.0f, lines[std::rand() % 5]});
            }
        }
        if (mBubbles.size() > 6) mBubbles.erase(mBubbles.begin());
    }

    if (mAIButlerEnabled) {
        mButlerStepTimer -= dt;
        if (mButlerStepTimer <= 0.0f) {
            mButlerStepTimer = 0.65f;
            UpdateAIButler(gl, dt, false);
        }
    }
}

bool MeowburgTheme::UpdateAIButler(GameLogic& gl, float /*dt*/, bool silent) {
    if (gl.mOutcome != LevelOutcome::PLAYING) return false;

    auto setToast = [&](const std::u16string& msg) {
        if (!silent) {
            mAIButlerToast = msg;
            mAIButlerToastTimer = 3.2f;
        }
    };

    auto orderWood = [&](int needed) -> bool {
        if (gl.mPendingWood > 0) return false;
        int bestPack = -1;
        for (int i = 0; i < (int)gl.mEcon.materialPackQty.size(); ++i) {
            int qty = gl.mEcon.materialPackQty[i];
            int cost = gl.GetEffectiveMaterialCost(i);
            if (qty >= needed && gl.mMoney >= cost) {
                bestPack = i;
                break;
            }
        }
        if (bestPack < 0) {
            for (int i = (int)gl.mEcon.materialPackQty.size() - 1; i >= 0; --i) {
                if (gl.mMoney >= gl.GetEffectiveMaterialCost(i)) {
                    bestPack = i;
                    break;
                }
            }
        }
        if (bestPack >= 0 && gl.BuyMaterials(bestPack)) {
            setToast(u"AI 喵管家：已订购 " + AsciiU16(std::to_string(gl.mEcon.materialPackQty[bestPack])) + u" 份原木！");
            return true;
        }
        return false;
    };

    // 1. Ensure at least 1 orange carpenter cat
    if (gl.mTotalWorkers == 0 && gl.mPendingWorkers == 0) {
        if (gl.HireWorkers(1)) {
            setToast(u"AI 喵管家：正在招募第 1 位橘猫木匠！");
            return true;
        }
    }

    // 2. Repair broken owned houses immediately
    for (int i = 0; i < (int)gl.mPlots.size(); ++i) {
        const auto& p = gl.mPlots[i];
        if (p.isOwned && p.isBroken && p.jobType == PlotJobType::NONE) {
            int rw = gl.mEcon.GetRepairWood(p.buildingType);
            if (gl.mWood < rw) {
                if (orderWood(rw - gl.mWood)) return true;
            } else if (gl.mFreeWorkers > 0 && gl.StartRepair(i)) {
                setToast(u"AI 喵管家：已派橘猫木匠去修补屋顶！");
                return true;
            }
        }
    }

    // 3. Uncurse yarn-spirit plots
    for (int i = 0; i < (int)gl.mPlots.size(); ++i) {
        const auto& p = gl.mPlots[i];
        if (p.isOwned && p.isCursed && p.jobType == PlotJobType::NONE && gl.mFreeWorkers >= 1) {
            if (gl.StartUncurse(i)) {
                setToast(u"AI 喵管家：正在安抚调皮的毛线团精灵！");
                return true;
            }
        }
    }

    // 4. Inspect active incomplete goals
    int targetBldgGoal = 0;
    bool needUpgrade = false;
    bool needMoreHouses = false;
    for (const auto& g : gl.mGoals) {
        if (g.hidden || g.completed) continue;
        if (g.type == 0) {
            needMoreHouses = true;
            if (g.paramBldg >= 1 && g.paramBldg <= 18) targetBldgGoal = g.paramBldg;
        } else if (g.type == 2) {
            needUpgrade = true;
        } else if (g.type == 1 || g.type == 4) {
            needMoreHouses = true;
        }
    }

    // 5. Build on empty owned plot
    for (int i = 0; i < (int)gl.mPlots.size(); ++i) {
        const auto& p = gl.mPlots[i];
        if (p.isOwned && p.buildingType == 0 && p.jobType == PlotJobType::NONE) {
            int b = 1;
            if (targetBldgGoal >= 1 && targetBldgGoal <= 18) {
                if (gl.mUnlockedBlueprints[targetBldgGoal]) {
                    b = targetBldgGoal;
                } else if (gl.mPendingBlueprint == 0 && gl.BuyBlueprint(targetBldgGoal)) {
                    setToast(u"AI 喵管家：正在解锁目标猫屋蓝图！");
                    return true;
                }
            } else {
                for (int k = 6; k >= 1; --k) {
                    if (gl.mUnlockedBlueprints[k]) { b = k; break; }
                }
            }
            int bw = gl.mEcon.GetBuildWood(b);
            int reqW = (b - 1 < (int)gl.mEcon.workersReqBuild.size()) ? gl.mEcon.workersReqBuild[b - 1] : 1;
            if (gl.mWood < bw) {
                if (orderWood(bw - gl.mWood)) return true;
            } else if (gl.mFreeWorkers >= reqW && gl.StartBuild(i, b)) {
                std::u16string bname = (b < (int)gl.mEcon.buildingNames.size()) ? gl.mEcon.buildingNames[b] : u"猫屋";
                setToast(u"AI 喵管家：开工建造【" + bname + u"】！");
                return true;
            }
        }
    }

    // 6. Upgrade existing houses when needed or idle
    if (needUpgrade || needMoreHouses) {
        for (int i = 0; i < (int)gl.mPlots.size(); ++i) {
            const auto& p = gl.mPlots[i];
            if (p.isOwned && p.buildingType >= 1 && p.buildingType <= 6 && !p.isBroken && !p.isCursed &&
                p.jobType == PlotJobType::NONE && p.upgradeLevel < gl.GetMaxUpgradeLevel(p)) {
                int uw = gl.mEcon.GetUpgradeWood(p.buildingType, p.upgradeLevel);
                int reqW = gl.mEcon.GetUpgradeWorkers(p.buildingType, p.upgradeLevel);
                if (gl.mWood < uw) {
                    if (orderWood(uw - gl.mWood)) return true;
                } else if (gl.mFreeWorkers >= reqW && gl.StartUpgrade(i)) {
                    setToast(u"AI 喵管家：正在升级猫屋提高租金！");
                    return true;
                }
            }
        }
    }

    // 7. Buy cheapest unowned plot if we have buffer money
    if (needMoreHouses) {
        int bestIdx = -1;
        int bestPrice = 1 << 30;
        for (int i = 0; i < (int)gl.mPlots.size(); ++i) {
            const auto& p = gl.mPlots[i];
            if (!p.isOwned) {
                int pr = gl.mEcon.GetBuyPrice(p.buildingType, p.upgradeLevel);
                if (pr < bestPrice) { bestPrice = pr; bestIdx = i; }
            }
        }
        if (bestIdx >= 0 && gl.mMoney >= bestPrice + 8000) {
            if (gl.BuyPlot(bestIdx)) {
                setToast(u"AI 喵管家：买下一块新草地扩建喵镇！");
                return true;
            }
        }
    }

    // 8. Scale workers up to 3 when busy and rich
    if (gl.mTotalWorkers < 3 && gl.mFreeWorkers == 0 && gl.mPendingWorkers == 0 && gl.mMoney >= 18000) {
        if (gl.HireWorkers(1)) {
            setToast(u"AI 喵管家：增聘橘猫木匠加快施工！");
            return true;
        }
    }
    return false;
}

LevelConfig MeowburgTheme::GenerateVerifiedAILevel(int seed, std::u16string& outTitle) {
    if (seed < 0) seed = mAISeedCounter++;
    int arch = std::abs(seed) % 4;
    static const std::u16string titles[4] = {
        u"AI 喵镇：花影庭院挑战",
        u"AI 喵镇：小鱼干丰收节",
        u"AI 喵镇：橘猫木匠试炼",
        u"AI 喵镇：毛线精灵奇遇"
    };
    outTitle = titles[arch];

    LevelConfig cfg;
    cfg.levelIdx = (arch == 1) ? 4 : (arch == 3 ? 6 : 2);
    cfg.startMoney = (arch == 0) ? 165000 : (arch == 1 ? 190000 : 175000);
    cfg.startWood = (arch == 2) ? 180 : 120;
    cfg.startWorkers = 1;
    cfg.breakMinSec = (arch == 2) ? 42.0f : 65.0f;
    cfg.breakMaxSec = (arch == 2) ? 55.0f : 85.0f;
    for (int i = 0; i < 19; ++i) cfg.initialBlueprints[i] = false;
    cfg.initialBlueprints[1] = true;
    cfg.initialBlueprints[2] = true;
    if (arch == 1 || arch == 3) cfg.initialBlueprints[3] = true;

    // Connected 8-node road network (main horizontal street y=284 + vertical cross street x=512)
    cfg.roadNodes = {
        {-30, 284, {1, -1, -1, -1}},
        {170, 284, {0, 2, -1, -1}},
        {380, 284, {1, 3, -1, -1}},
        {512, 284, {2, 4, 6, 7}},
        {710, 284, {3, 5, -1, -1}},
        {1054, 284, {4, -1, -1, -1}},
        {512, 130, {3, -1, -1, -1}},
        {512, 470, {3, -1, -1, -1}},
    };

    int jx = ((seed * 37) % 28) - 14;
    int jy = ((seed * 53) % 16) - 8;
    cfg.plots = {
        {96 + jx,  96 + jy,  1, false, true,  0},
        {346 + jx, 96 - jy,  0, false, true,  0},
        {666 - jx, 96 + jy,  0, false, false, 0},
        {96 - jx,  346 + jy, 0, false, false, 0},
        {346 + jx, 348 - jy, 1, false, false, 0},
        {666 - jx, 346 + jy, 0, false, false, 0},
    };

    if (arch == 0) {
        cfg.goals = {{0, 1, 3, 3}, {1, 0, 4200, 0}, {2, 1, 1, 2}};
    } else if (arch == 1) {
        cfg.goals = {{0, 2, 2, 2}, {1, 0, 5200, 0}, {4, 0, 180000, 0}};
    } else if (arch == 2) {
        cfg.goals = {{0, 1, 3, 3}, {1, 0, 3800, 0}, {5, 0, 1, 1}};
    } else {
        cfg.goals = {{0, 1, 3, 3}, {1, 0, 4600, 0}, {2, 1, 1, 1}};
    }

    // Headless C++ solvability proof using an isolated GameLogic simulator
    bool savedEnabled = mEnabled;
    mEnabled = false;
    for (int pass = 0; pass < 4; ++pass) {
        GameLogic sim;
        sim.mPlaySfx = nullptr;
        cfg.levelTimeSec = 360;
        cfg.expertTimeSec = 260;
        sim.InitWithConfig(cfg, true);
        for (int step = 0; step < 3600 && sim.mOutcome == LevelOutcome::PLAYING; ++step) {
            if ((step % 7) == 0) UpdateAIButler(sim, 0.1f, true);
            sim.Update(0.1f);
        }
        if (sim.mOutcome == LevelOutcome::WON_GOLD || sim.mOutcome == LevelOutcome::WON_SILVER) {
            cfg.expertTimeSec = std::max(110, (int)std::ceil(sim.mElapsedTime) + 45);
            cfg.levelTimeSec = cfg.expertTimeSec + 90;
            break;
        }
        cfg.startMoney += 30000;
        cfg.startWood += 60;
    }
    mEnabled = savedEnabled;
    return cfg;
}

void MeowburgTheme::DrawCatWorker(Sexy::Graphics* g, Sexy::ResourceManager* res, float cx, float cy,
                                  bool working, float phase, bool flipLeft, float hopY) const {
    Sexy::Image* head = res->GetImage("IMAGE_MEOW_CAT_HEAD");
    Sexy::Image* body = res->GetImage("IMAGE_MEOW_CAT_BODY");
    Sexy::Image* tail = res->GetImage("IMAGE_MEOW_CAT_TAIL");
    Sexy::Image* mallet = res->GetImage("IMAGE_MEOW_CAT_MALLET");
    if (!head || !body || !tail || !mallet) {
        if (Sexy::Image* wk = res->GetImage("IMAGE_MEOW_CAT_WORKER")) {
            float scX = flipLeft ? -0.68f : 0.68f;
            DrawFlippedOrNormal(g, wk, cx, cy - 38.0f - hopY, scX, 0.68f);
        }
        return;
    }

    DrawSoftOvalShadow(g, cx, cy, 17.0f, 4.0f, 46);

    float s = 0.66f;
    float dir = flipLeft ? -1.0f : 1.0f;
    float walkBounce = working ? std::fabs(std::sin(phase * 1.4f)) * 2.5f : std::fabs(std::sin(phase)) * 4.5f;
    float baseY = cy - hopY - walkBounce;

    double tailRot = std::sin(phase * 1.7f) * 0.28 * dir;
    double headRot = std::sin(phase * 0.9f) * 0.08;
    double malletRot = working ? (std::sin(phase * 2.2f) * 0.85 * dir) : (std::sin(phase) * 0.14 * dir);

    DrawFlippedOrNormal(g, tail, cx - 16.0f * dir, baseY - 30.0f, s * dir, s, tailRot);
    DrawFlippedOrNormal(g, body, cx, baseY - 28.0f, s * dir, s, 0.0);
    DrawFlippedOrNormal(g, head, cx + 1.0f * dir, baseY - 54.0f, s * dir, s, headRot);
    DrawFlippedOrNormal(g, mallet, cx + 23.0f * dir, baseY - 35.0f, s * dir, s, malletRot);
}

void MeowburgTheme::DrawWorld(Sexy::Graphics* g, Sexy::ResourceManager* res, float animTime) {
    if (!res) return;
    auto& gl = GameLogic::Inst();

    // Draw widescreen hand-painted meadow spanning [-360..+1384] so wide & overview zoom never show black margins
    if (Sexy::Image* bg = res->GetImage("IMAGE_MEOW_BG_MEADOW")) {
        g->DrawImageStretched(bg, Sexy::Rect(-360, -16, 1744, 720),
                              Sexy::Rect(0, 0, bg->mWidth, bg->mHeight));
    }

    // Procedural sandy stepping-stone paths stamped along RoadGraph, kept outside plot grass pads and distant skyline
    if (Sexy::Image* stone = res->GetImage("IMAGE_MEOW_ROAD_STONE")) {
        auto insideAnyPlotPad = [&](float x, float y, float minR) -> bool {
            for (const auto& p : gl.mPlots) {
                float dx = x - (p.pos.x + 128.0f);
                float dy = y - (p.pos.y + 140.0f);
                if (dx * dx + dy * dy < minR * minR) return true;
            }
            return false;
        };
        auto stampLine = [&](Vec2f a, Vec2f b, float stepPx, float sc, float clearance) {
            float dx = b.x - a.x;
            float dy = b.y - a.y;
            float len = std::sqrt(dx * dx + dy * dy);
            int steps = std::max(1, (int)(len / stepPx));
            for (int k = 0; k <= steps; ++k) {
                float t = (float)k / (float)steps;
                float px = a.x + dx * t;
                float py = a.y + dy * t;
                if (py < 172.0f) continue;
                if (insideAnyPlotPad(px, py, clearance)) continue;
                DrawFlippedOrNormal(g, stone, px, py, sc, sc, 0.0);
            }
        };
        for (int u = 0; u < (int)gl.mRoad.mNodes.size(); ++u) {
            for (int v : gl.mRoad.mAdj[u]) {
                if (u < v) stampLine(gl.mRoad.mNodes[u], gl.mRoad.mNodes[v], 36.0f, 0.78f, 92.0f);
            }
        }
        for (const auto& p : gl.mPlots) {
            RoadProjection rp = gl.mRoad.ProjectPointToRoad(p.doorPos);
            if (rp.distSq < 1e12f) {
                stampLine(p.doorPos, rp.point, 28.0f, 0.56f, 84.0f);
            }
        }
    }

    // Deterministic watercolor trees & bushes placed strictly away from plots and roads
    struct TreeProp { float x; float y; float sc; int kind; };
    std::vector<TreeProp> trees;
    const TreeProp candidates[] = {
        {-76, 150, 0.88f, 0}, {1096, 156, 0.90f, 1}, {-64, 470, 0.86f, 2}, {1088, 486, 0.88f, 0},
        {48, 92, 0.80f, 1},   {974, 96, 0.82f, 2},   {950, 548, 0.84f, 0}, {56, 538, 0.80f, 1},
        {512, 58, 0.74f, 3},  {268, 566, 0.72f, 3},  {778, 564, 0.74f, 2}, {968, 338, 0.76f, 3}
    };
    for (const auto& c : candidates) {
        bool ok = true;
        for (const auto& p : gl.mPlots) {
            float dx = c.x - (p.pos.x + 128.0f);
            float dy = c.y - (p.pos.y + 132.0f);
            if (dx * dx + dy * dy < 164.0f * 164.0f) { ok = false; break; }
        }
        if (ok && !gl.mRoad.IsEmpty()) {
            RoadProjection rp = gl.mRoad.ProjectPointToRoad({c.x, c.y});
            if (rp.distSq < 60.0f * 60.0f) ok = false;
        }
        if (ok) trees.push_back(c);
    }

    struct RenderItem {
        float sortY = 0.0f;
        int kind = 0; // 0=plot, 1=agent, 2=tree
        int idx = 0;
    };
    std::vector<RenderItem> items;
    items.reserve(gl.mPlots.size() + gl.mAgents.size() + trees.size());
    for (int i = 0; i < (int)gl.mPlots.size(); ++i) items.push_back({gl.mPlots[i].doorPos.y, 0, i});
    for (int i = 0; i < (int)gl.mAgents.size(); ++i) {
        if (gl.mAgents[i].active) items.push_back({gl.mAgents[i].pos.y, 1, i});
    }
    for (int i = 0; i < (int)trees.size(); ++i) items.push_back({trees[i].y, 2, i});
    std::stable_sort(items.begin(), items.end(), [](const RenderItem& a, const RenderItem& b) {
        return a.sortY < b.sortY;
    });

    Sexy::Image* treeImgs[4] = {
        res->GetImage("IMAGE_MEOW_TREE_1"),
        res->GetImage("IMAGE_MEOW_TREE_2"),
        res->GetImage("IMAGE_MEOW_TREE_3"),
        res->GetImage("IMAGE_MEOW_BUSH_1")
    };
    Sexy::Image* glowImg = res->GetImage("IMAGE_MEOW_PLOT_GLOW");
    Sexy::Image* signImg = res->GetImage("IMAGE_MEOW_SIGN_SALE");
    Sexy::Image* yarnImg = res->GetImage("IMAGE_MEOW_SPIRIT_YARN");
    Sexy::Image* cloudImg = res->GetImage("IMAGE_MEOW_LEAKY_CLOUD");
    Sexy::Image* coinImg = res->GetImage("IMAGE_MEOW_ICON_COIN");
    Sexy::Image* pillImg = res->GetImage("IMAGE_MEOW_PILL_HUD");

    for (const auto& it : items) {
        if (it.kind == 2) {
            const auto& t = trees[it.idx];
            Sexy::Image* tImg = treeImgs[t.kind % 4];
            if (!tImg) tImg = res->GetImage("IMAGE_MEOW_PROP_TREE");
            if (tImg) {
                float yOff = (t.kind == 3) ? 26.0f : 56.0f;
                DrawFlippedOrNormal(g, tImg, t.x, t.y - yOff * t.sc, t.sc, t.sc);
            }
        } else if (it.kind == 0) {
            const auto& p = gl.mPlots[it.idx];
            int px = (int)p.pos.x;
            int py = (int)p.pos.y;

            // Soft feathered isometric golden glow under hovered/selected plot (ZERO hard yellow rectangle!)
            if ((p.hoverAlpha > 0.02f || p.selectAlpha > 0.02f) && glowImg) {
                float a = std::clamp(std::max(p.hoverAlpha * 0.75f, p.selectAlpha), 0.0f, 1.0f);
                float pulse = 0.92f + 0.08f * std::sin(animTime * 4.5f);
                g->SetColorizeImages(true);
                g->SetColor(Sexy::Color(255, 246, 200, (int)(a * pulse * 245.0f)));
                g->DrawImage(glowImg, px, py + 72);
                g->SetColorizeImages(false);
            }

            if (p.jobType == PlotJobType::BUILD) {
                if (Sexy::Image* scaf = res->GetImage("IMAGE_MEOW_PLOT_SCAFFOLD")) g->DrawImage(scaf, px, py);
                if (p.jobProgress >= 50.0f) {
                    if (Sexy::Image* h = GetHouseImage(res, p.targetBuildingType)) {
                        float blend = std::clamp((p.jobProgress - 50.0f) / 50.0f, 0.0f, 1.0f);
                        g->SetColorizeImages(true);
                        g->SetColor(Sexy::Color(255, 255, 255, (int)(blend * 255.0f)));
                        g->DrawImage(h, px, py);
                        g->SetColorizeImages(false);
                    }
                }
            } else {
                if (Sexy::Image* pImg = GetPlotImage(res, p)) {
                    if (!p.isOwned && p.buildingType > 0) {
                        g->SetColorizeImages(true);
                        g->SetColor(Sexy::Color(225, 220, 210, 238));
                        g->DrawImage(pImg, px, py);
                        g->SetColorizeImages(false);
                    } else {
                        g->DrawImage(pImg, px, py);
                    }
                }
            }

            if ((p.isForSale || !p.isOwned) && signImg) {
                int sx = px + 148, sy = py + 168;
                g->DrawImageStretched(signImg, Sexy::Rect(sx, sy, 54, 56),
                                      Sexy::Rect(0, 0, signImg->mWidth, signImg->mHeight));
                if (Sexy::ImageFont* fntTxt = res->GetFont("FONT_MEOW_TXT")) {
                    std::u16string tag = !p.isOwned ? u"待购" : u"出售";
                    g->SetColor(!p.isOwned ? Sexy::Color(255, 246, 214, 240) : Sexy::Color(255, 220, 128, 245));
                    g->FillRect(Sexy::Rect(sx + 6, sy + 30, 42, 18));
                    g->SetColor(Sexy::Color(120, 74, 34, 230));
                    g->DrawRect(Sexy::Rect(sx + 6, sy + 30, 42, 18));
                    g->SetFont(fntTxt);
                    g->SetColor(!p.isOwned ? Sexy::Color(74, 42, 16, 255) : Sexy::Color(168, 52, 18, 255));
                    g->DrawFittedString(tag, sx + 8, 38, sy + 43, 0, 2, 0.62f);
                }
            }

            // Upgrade stars neatly tucked along front garden rim
            if (p.isOwned && p.buildingType > 0 && p.upgradeLevel > 0) {
                if (Sexy::Image* star = res->GetImage("IMAGE_BUILDING_UPGRADE")) {
                    int n = std::min(4, p.upgradeLevel);
                    int sx = px + 128 - (n * 20) / 2;
                    for (int s = 0; s < n; ++s) g->DrawImage(star, sx + s * 20, py + 196);
                }
            }

            // Broken leaky raincloud
            if (p.isBroken && cloudImg) {
                float bob = std::sin(animTime * 4.5f + it.idx) * 4.0f;
                g->DrawImageF(cloudImg, (float)px + 96.0f, (float)py + 12.0f + bob);
            }

            // Cursed bouncing pastel yarn spirit
            if (p.isCursed && yarnImg) {
                float bob = std::fabs(std::sin(animTime * 5.0f + it.idx)) * 12.0f;
                g->DrawImageF(yarnImg, (float)px + 84.0f, (float)py + 38.0f - bob);
            }

            // Orange Carpenter Cat working ON THE GROUND at doorPos
            if (p.jobType != PlotJobType::NONE && p.arrivedWorkers > 0) {
                DrawCatWorker(g, res, p.doorPos.x - 16.0f, p.doorPos.y + 8.0f, true, p.hammerPhase * 1.3f, false);
            }
        } else {
            const auto& a = gl.mAgents[it.idx];
            if (a.kind == AgentKind::WORKER) {
                if (a.state == WorkerState::WORKING) continue;
                DrawCatWorker(g, res, a.pos.x, a.pos.y, false, a.animFrame * 0.8f, a.dir == CharDir::LEFT);
            } else {
                int vIdx = 1 + (a.variant % 3);
                char vid[32];
                std::snprintf(vid, sizeof(vid), "IMAGE_MEOW_CAT_V%d", vIdx);
                Sexy::Image* vImg = res->GetImage(vid);
                if (!vImg) continue;
                float hop = (a.jumpTimer > 0.0f)
                    ? (std::sin((a.jumpTimer / 0.45f) * 3.1415926f) * 16.0f)
                    : (std::fabs(std::sin(a.animFrame * 0.65f)) * 3.5f);
                DrawSoftOvalShadow(g, a.pos.x, a.pos.y, 15.0f, 3.5f, 44);
                float sc = 0.72f;
                float scX = (a.dir == CharDir::LEFT) ? -sc : sc;
                double rock = std::sin(a.animFrame * 0.65f) * 0.05;
                DrawFlippedOrNormal(g, vImg, a.pos.x, a.pos.y - 28.0f - hop, scX, sc, rock);
            }
        }
    }

    // Plot overlay UI pass (after all plots/cats so foreground lawns never clip progress bars or offer pills)
    Sexy::ImageFont* fntMeowTxt = res->GetFont("FONT_MEOW_TXT");
    for (size_t i = 0; i < gl.mPlots.size(); ++i) {
        const auto& p = gl.mPlots[i];
        int px = (int)std::round(p.pos.x);
        int py = (int)std::round(p.pos.y);
        if (p.isOwned && p.hasOffer && fntMeowTxt) {
            std::u16string offerStr = u"出价 $" + gl.FormatMoney(p.offerPrice);
            int tw = std::max(72, fntMeowTxt->StringWidth(offerStr) + 28);
            int ox = px + 128 - tw / 2;
            int oy = py + 34 + (int)(std::sin(animTime * 4.2f) * 3.0f);
            if (pillImg) DrawPill3Slice(g, pillImg, Sexy::Rect(ox, oy, tw, 30));
            g->SetFont(fntMeowTxt);
            g->SetColor(Sexy::Color(156, 72, 14, 255));
            g->DrawString(offerStr, ox + (tw - fntMeowTxt->StringWidth(offerStr)) / 2, oy + 20);
        }
        if (p.jobType != PlotJobType::NONE) {
            int bx = px + 68, by = py + 216, bw = 120, bh = 12;
            float frac = std::clamp(p.jobProgress / 100.0f, 0.0f, 1.0f);
            g->SetColor(Sexy::Color(68, 40, 18, 220));
            g->FillRect(Sexy::Rect(bx - 2, by - 2, bw + 4, bh + 4));
            g->SetColor(Sexy::Color(250, 240, 218, 245));
            g->FillRect(Sexy::Rect(bx, by, bw, bh));
            g->SetColor(Sexy::Color(96, 198, 78, 255));
            g->FillRect(Sexy::Rect(bx, by, (int)(bw * frac), bh));
            if (fntMeowTxt) {
                std::u16string stLbl = (p.arrivedWorkers == 0)
                    ? u"猫工赶来中..."
                    : (p.jobType == PlotJobType::UPGRADE ? u"升级施工中"
                      : (p.jobType == PlotJobType::REPAIR ? u"修补屋顶中"
                      : (p.jobType == PlotJobType::DEMOLISH ? u"拆建清理中" : u"建造施工中")));
                int stw = fntMeowTxt->StringWidth(stLbl);
                int tagW = std::max(108, stw + 26);
                int tagH = 24;
                int tagX = bx + (bw - tagW) / 2;
                int tagY = by - tagH - 3;
                if (pillImg) {
                    DrawPill3Slice(g, pillImg, Sexy::Rect(tagX, tagY, tagW, tagH));
                } else {
                    g->SetColor(Sexy::Color(86, 52, 24, 235));
                    g->FillRect(Sexy::Rect(tagX - 1, tagY - 1, tagW + 2, tagH + 2));
                    g->SetColor(Sexy::Color(252, 244, 224, 245));
                    g->FillRect(Sexy::Rect(tagX, tagY, tagW, tagH));
                }
                g->SetFont(fntMeowTxt);
                g->SetColor(Sexy::Color(66, 38, 16, 255));
                g->DrawString(stLbl, tagX + (tagW - stw) / 2, tagY + 17);
            }
        }
    }

    // Sawdust puffs
    for (const auto& dp : gl.mDustPuffs) {
        float t = std::clamp(dp.age / std::max(0.01f, dp.duration), 0.0f, 1.0f);
        int alpha = (int)((1.0f - t) * 150.0f);
        int r = (int)(7.0f + t * 9.0f);
        g->SetColor(Sexy::Color(248, 238, 218, alpha));
        g->FillRect(Sexy::Rect((int)dp.x - r, (int)dp.y - r / 2, r * 2, r));
    }

    // Floating golden paw coins
    Sexy::ImageFont* fntMeowBtn = res->GetFont("FONT_MEOW_BTN");
    for (const auto& fx : gl.mRentEffects) {
        float t = fx.age / std::max(0.01f, fx.duration);
        int alpha = (int)(std::clamp(1.0f - std::max(0.0f, (t - 0.5f) * 2.0f), 0.0f, 1.0f) * 255.0f);
        if (coinImg) {
            g->SetColorizeImages(true);
            g->SetColor(Sexy::Color(255, 255, 255, alpha));
            g->DrawImageStretched(coinImg, Sexy::Rect((int)fx.pos.x - 15, (int)fx.pos.y - 34, 30, 30),
                                  Sexy::Rect(0, 0, coinImg->mWidth, coinImg->mHeight));
            g->SetColorizeImages(false);
        }
        if (fntMeowBtn) {
            g->SetFont(fntMeowBtn);
            std::u16string s = u"+$" + gl.FormatMoney(fx.amount);
            int tw = fntMeowBtn->StringWidth(s);
            DrawLightOutlineStr(g, s, (int)fx.pos.x - tw / 2, (int)fx.pos.y + 10, Sexy::Color(255, 240, 102, alpha));
        }
    }

    // Living Cat Tenant speech bubbles rendered with rounded pill + full Chinese font
    if (fntMeowTxt) {
        g->SetFont(fntMeowTxt);
        for (const auto& b : mBubbles) {
            float t = std::clamp(b.age / std::max(0.01f, b.duration), 0.0f, 1.0f);
            int alpha = (t > 0.75f) ? (int)((1.0f - (t - 0.75f) / 0.25f) * 245.0f) : 245;
            int tw = fntMeowTxt->StringWidth(b.text);
            int bw = std::max(56, tw + 28);
            int bh = 32;
            int bx = std::clamp((int)b.x - bw / 2, -80, 1104 - bw);
            int by = std::max(8, (int)b.y - bh);
            if (pillImg) {
                g->SetColorizeImages(true);
                g->SetColor(Sexy::Color(255, 255, 255, alpha));
                DrawPill3Slice(g, pillImg, Sexy::Rect(bx, by, bw, bh));
                g->SetColorizeImages(false);
            } else {
                g->SetColor(Sexy::Color(252, 244, 228, alpha));
                g->FillRect(Sexy::Rect(bx, by, bw, bh));
            }
            g->SetColor(Sexy::Color(66, 38, 16, alpha));
            g->DrawString(b.text, bx + (bw - tw) / 2, by + 21);
        }
    }

    // Victory fireworks
    if (!gl.mFireworks.empty()) {
        Sexy::Image* fwImg = res->GetImage("IMAGE_EFFECT_FIREWORK");
        Sexy::Image* stImg = res->GetImage("IMAGE_EFFECT_EUPHORIA_STAR");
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

void MeowburgTheme::DrawAIButlerToast(Sexy::Graphics* g, Sexy::ResourceManager* res, int canvasW) {
    if (!mEnabled || mAIButlerToastTimer <= 0.0f || mAIButlerToast.empty() || !res) return;
    Sexy::ImageFont* fnt = res->GetFont("FONT_MEOW_BTN");
    if (!fnt) fnt = res->GetFont("FONT_MEOW_TXT");
    if (!fnt) return;
    int tw = std::min(620, std::max(160, fnt->StringWidth(mAIButlerToast) + 52));
    int bx = (canvasW - tw) / 2;
    int by = 68;
    if (Sexy::Image* pill = res->GetImage("IMAGE_MEOW_PILL_HUD")) {
        DrawPill3Slice(g, pill, Sexy::Rect(bx, by, tw, 40));
    } else {
        g->SetColor(Sexy::Color(250, 240, 214, 245));
        g->FillRect(Sexy::Rect(bx, by, tw, 40));
    }
    g->SetFont(fnt);
    g->SetColor(Sexy::Color(66, 38, 16, 255));
    g->DrawFittedString(mAIButlerToast, bx + 20, tw - 40, by + 27, 0, 4, 0.72f);
}

std::u16string MeowburgTheme::BuildCatDiaryLine(const GameLogic& gl) const {
    return u"今日喵喵手账：收租 $" + gl.FormatMoney(gl.mTotalRentCollected) +
           u" · 修屋顶 " + AsciiU16(std::to_string(gl.mTotalRepairs)) +
           u" 次 · 喵镇超暖心！";
}

} // namespace Game

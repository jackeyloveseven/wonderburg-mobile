#include "game/MeowburgTheme.h"
#include "game/MetaDB.h"
#include "game/TownGen.h"
#include "sexy/ImageFont.h"
#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace Game {

namespace {

// Candidate B (land-spend gate), re-tunable in one line: veto a plot while the cash gap is below
// kCash4GapPriceRatio x its price, the time left is below kCash4PaybackSafe x its own payback
// (price / rent per second), and the level is past kCash4EndgameFrac (earlier there is no rent).
constexpr float kCash4GapPriceRatio = 3.0f;
constexpr float kCash4PaybackSafe = 2.0f;
constexpr float kCash4EndgameFrac = 0.5f;

// --- Mission 1 wiring: TownGen (pure-data generator) -> LevelConfig ---------------------------
// TownGen validates against whole-entity AABBs and emits *segments*; LevelConfig wants a
// node/adjacency graph. Endpoints closer than kRoadSnapPx collapse into one node (TownGen emits
// exact shared endpoints at junctions, so this only guards float-free integer noise), and two
// off-canvas stubs are appended so villagers keep walking in from the town edge instead of
// popping in on node 0 (RoadGraph::mEdgeSpawnNodes is "node outside [0..1024]x[0..630]").
constexpr int kRoadSnapPx = 6;
void BuildRoadNodesFromTownGen(const std::vector<TownGen::RoadSpec>& segs,
                               std::vector<RoadNodeInit>& out) {
    out.clear();
    std::vector<std::pair<int, int>> pos;
    std::vector<std::array<int, 4>> adj;
    auto nodeFor = [&](int x, int y) {
        for (size_t i = 0; i < pos.size(); ++i) {
            if (std::abs(pos[i].first - x) <= kRoadSnapPx && std::abs(pos[i].second - y) <= kRoadSnapPx)
                return (int)i;
        }
        pos.push_back({x, y});
        adj.push_back({-1, -1, -1, -1});
        return (int)pos.size() - 1;
    };
    auto link = [&](int a, int b) {
        if (a < 0 || b < 0 || a == b) return;
        for (int k = 0; k < 4; ++k) if (adj[a][k] == b) return;
        for (int k = 0; k < 4; ++k) if (adj[a][k] < 0) { adj[a][k] = b; break; }
        for (int k = 0; k < 4; ++k) if (adj[b][k] < 0) { adj[b][k] = a; break; }
    };
    for (const auto& s : segs) link(nodeFor(s.x1, s.y1), nodeFor(s.x2, s.y2));
    // Spawn stubs: connect one off-canvas node to the westernmost and easternmost on-canvas nodes.
    if (!pos.empty()) {
        int west = 0, east = 0;
        for (size_t i = 1; i < pos.size(); ++i) {
            if (pos[i].first < pos[west].first) west = (int)i;
            if (pos[i].first > pos[east].first) east = (int)i;
        }
        const int wStub = (int)pos.size();
        pos.push_back({-36, pos[west].second});
        adj.push_back({-1, -1, -1, -1});
        link(wStub, west);
        const int eStub = (int)pos.size();
        pos.push_back({1060, pos[east].second});
        adj.push_back({-1, -1, -1, -1});
        link(eStub, east);
    }
    out.resize(pos.size());
    for (size_t i = 0; i < pos.size(); ++i) {
        out[i].x = pos[i].first;
        out[i].y = pos[i].second;
        for (int k = 0; k < 4; ++k) out[i].neighbors[k] = adj[i][k];
    }
}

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
                                float scaleX, float scaleY, double rotRad = 0.0, const Sexy::Rect* src = nullptr) {
    if (!img) return;
    Sexy::Transform tr;
    tr.Scale(scaleX, scaleY);
    if (std::fabs(rotRad) > 0.001) tr.RotateRad((float)rotRad);
    g->DrawImageTransformF(img, tr, cx, cy, src);
}

static void DrawSoftOvalShadow(Sexy::Graphics* g, Sexy::Image* shadowImg, float cx, float cy, float rx, float ry, int maxAlpha) {
    if (shadowImg && shadowImg->mWidth > 0 && shadowImg->mHeight > 0) {
        g->SetColorizeImages(true);
        g->SetColor(Sexy::Color(255, 255, 255, std::clamp((maxAlpha * 3) / 2, 0, 215)));
        DrawFlippedOrNormal(g, shadowImg, cx, cy, (rx * 2.25f) / (float)shadowImg->mWidth,
                            (ry * 2.35f) / (float)shadowImg->mHeight);
        g->SetColorizeImages(false);
        return;
    }
    int rxi = std::max(4, (int)std::round(rx));
    int ryi = std::max(2, (int)std::round(ry));
    g->SetColor(Sexy::Color(28, 46, 16, maxAlpha / 3));
    g->FillRect(Sexy::Rect((int)cx - rxi, (int)cy - ryi, rxi * 2, ryi * 2));
}

// [Mission 2] The villager AI keeps its own seeded PRNG. It must never call std::rand(): that
// stream is shared with GameLogic (curse picks, break/sale timers, worker spawns), so borrowing a
// number there would shift the economy's RNG and change level outcomes.
inline uint32_t CatLifeNextRng(uint64_t& s) {
    s += 0x9E3779B97F4A7C15ull;
    uint64_t z = s;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    z ^= z >> 31;
    return (uint32_t)z;
}

inline float CatLifeNext01(uint64_t& s) {
    return (float)(CatLifeNextRng(s) >> 8) / 16777216.0f;
}

inline float CatLifeDist2(const Vec2f& a, const Vec2f& b) {
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    return dx * dx + dy * dy;
}

// Switch (environment only). The villager AI takes the cats out of GameLogic's random-walk loop, so
// the shared std::rand() stream the economy draws from shifts: enabling it by default measured
// 35 wins / 4 timeouts instead of the 36/3 baseline (level 21 slipped to timeout). Until the
// coupling is fixed properly the machine is therefore OFF by default and opt-in via
// MEOW_CATLIFE=full; the 39-level gate must be re-baselined before that default flips.
bool CatLifeSimEnabled() {
    static const bool enabled = []() {
        const char* v = std::getenv("MEOW_CATLIFE");
        return v != nullptr && (std::strcmp(v, "full") == 0 || std::strcmp(v, "sim") == 0 || std::strcmp(v, "1") == 0);
    }();
    return enabled;
}

// Meet bubble glyph (heart / music note). 1 px rects on a tiny bitmap, so the bubble needs no new
// art asset: it reads as chunky ink inside the existing warm-paper pill.
void DrawMeetGlyph(Sexy::Graphics* g, int kind, int x, int y) {
    static const char* kHeart[6] = {"0110110", "1111111", "1111111", "0111110", "0011100", "0001000"};
    static const char* kNote[7] = {"0000011", "0000011", "0000011", "0001111", "0011111", "0011110",
                                   "0110000"};
    const char** rows = (kind == 2) ? kNote : kHeart;
    const int rowCount = (kind == 2) ? 7 : 6;
    for (int r = 0; r < rowCount; ++r) {
        for (int c = 0; rows[r][c] != 0; ++c) {
            if (rows[r][c] == '1') g->FillRect(Sexy::Rect(x + c, y + r, 1, 1));
        }
    }
}

static void DrawPill3Slice(Sexy::Graphics* g, Sexy::Image* img, const Sexy::Rect& dst) {
    if (!img || dst.mWidth <= 0 || dst.mHeight <= 0) return;
    int iw = img->mWidth, ih = img->mHeight;
    int srcCap = std::min(ih / 2, iw / 2);
    int dstCap = std::min(dst.mHeight / 2, dst.mWidth / 2);
    int dstMid = std::max(0, dst.mWidth - dstCap * 2);
    int srcMid = std::max(1, iw - srcCap * 2);
    // 1px overlap on the middle slice avoids viewport-scale rounding slits between tiles
    if (dstMid > 0) {
        g->DrawImageStretched(img, Sexy::Rect(dst.mX + dstCap - 1, dst.mY, dstMid + 2, dst.mHeight), Sexy::Rect(srcCap, 0, srcMid, ih));
    }
    g->DrawImageStretched(img, Sexy::Rect(dst.mX, dst.mY, dstCap, dst.mHeight), Sexy::Rect(0, 0, srcCap, ih));
    g->DrawImageStretched(img, Sexy::Rect(dst.mX + dst.mWidth - dstCap, dst.mY, dstCap, dst.mHeight), Sexy::Rect(iw - srcCap, 0, srcCap, ih));
}

// QA / solvability constants.
// The AI butler is paced by ONE cadence: the live game (MeowburgTheme::Update) and the
// headless proof (GenerateVerifiedAILevel) must step it at the same rate. The proof used to
// fire every 7 * 0.1s = 0.7s while the game fires every 0.45s, so arch-1 towns that clear in
// replay (240-390s) were recorded as "4 passes lost". 0.45s is the measured peak cadence - do
// not lower it (see the sweep comment in Update()).
constexpr float kAIButlerStepSec = 0.45f;
// The proof advances in 0.05s slices so the butler fires on exact 0.45s boundaries (9 slices).
constexpr float kProofStepSec = 0.05f;
constexpr int kProofStepsPerButler = 9;
// arch-1 used to ship a flat "cash >= 180000" goal against a 190000 start purse: the goal was
// completed at t=0 and the four "+30000 money / +60 wood" retries stacked on top of it, so the
// worst seed handed the player 310000 cash AND a free goal. Anchoring a CASH target to the purse
// does not work either - the butler spends the purse down (190k -> 58k by 360s), so "cash >=
// purse + X" is unreachable. The third goal is therefore cumulative RENT (type 1, monotonic from
// 0): target = purse + 60000 = 250000 on the base purse. Measured rent curve on the proof clock:
// 187k at 250s, 354k at 360s, i.e. the goal lands around 300s and the level stays winnable.
constexpr int kArchOneEarnBonus = 60000;
// Highest accepted forge seed. Layout math below is unsigned now, so any non-negative int is
// safe; seeds above this only exist to make the parser reject rather than wrap.
constexpr int kMaxForgeSeed = 2147483647;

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
        {"IMAGE_MEOW_SHOP_WORKSHOP", "meowburg/shop_workshop.png"},
        {"IMAGE_MEOW_SHOP_GARDEN", "meowburg/shop_garden.png"},
        {"IMAGE_MEOW_SHOP_TEMPLE", "meowburg/shop_temple.png"},
        {"IMAGE_MEOW_CAT_HERO", "meowburg/cat_hero_standing.png"},
        {"IMAGE_MEOW_CAT_WORKER", "meowburg/cat_worker.png"},
        {"IMAGE_MEOW_CAT_HEAD", "meowburg/cat_head.png"},
        {"IMAGE_MEOW_CAT_BODY", "meowburg/cat_body.png"},
        {"IMAGE_MEOW_CAT_TAIL", "meowburg/cat_tail.png"},
        {"IMAGE_MEOW_CAT_MALLET", "meowburg/cat_mallet.png"},
        {"IMAGE_MEOW_CAT_V1", "meowburg/cat_villager_1.png"},
        {"IMAGE_MEOW_CAT_V2", "meowburg/cat_villager_2.png"},
        {"IMAGE_MEOW_CAT_V3", "meowburg/cat_villager_3.png"},
        {"IMAGE_MEOW_CAT_V1_FRONT", "meowburg/cat_v1_front.png"},
        {"IMAGE_MEOW_CAT_V2_FRONT", "meowburg/cat_v2_front.png"},
        {"IMAGE_MEOW_CAT_V3_FRONT", "meowburg/cat_v3_front.png"},
        {"IMAGE_MEOW_CAT_V1_BACK", "meowburg/cat_v1_back.png"},
        {"IMAGE_MEOW_CAT_V2_BACK", "meowburg/cat_v2_back.png"},
        {"IMAGE_MEOW_CAT_V3_BACK", "meowburg/cat_v3_back.png"},
        {"IMAGE_MEOW_CAT_V1_SIDE_WALK", "meowburg/cat_v1_side_walk.png"},
        {"IMAGE_MEOW_CAT_V2_SIDE_WALK", "meowburg/cat_v2_side_walk.png"},
        {"IMAGE_MEOW_CAT_V3_SIDE_WALK", "meowburg/cat_v3_side_walk.png"},
        {"IMAGE_MEOW_CAT_V1_FRONT_WALK", "meowburg/cat_v1_front_walk.png"},
        {"IMAGE_MEOW_CAT_V2_FRONT_WALK", "meowburg/cat_v2_front_walk.png"},
        {"IMAGE_MEOW_CAT_V3_FRONT_WALK", "meowburg/cat_v3_front_walk.png"},
        {"IMAGE_MEOW_CAT_V1_BACK_WALK", "meowburg/cat_v1_back_walk.png"},
        {"IMAGE_MEOW_CAT_V2_BACK_WALK", "meowburg/cat_v2_back_walk.png"},
        {"IMAGE_MEOW_CAT_V3_BACK_WALK", "meowburg/cat_v3_back_walk.png"},
        {"IMAGE_MEOW_CAT_V4_SIDE_WALK", "meowburg/cat_v4_side_walk.png"},
        {"IMAGE_MEOW_CAT_V5_SIDE_WALK", "meowburg/cat_v5_side_walk.png"},
        {"IMAGE_MEOW_CAT_V6_SIDE_WALK", "meowburg/cat_v6_side_walk.png"},
        {"IMAGE_MEOW_CAT_V4_FRONT_WALK", "meowburg/cat_v4_front_walk.png"},
        {"IMAGE_MEOW_CAT_V5_FRONT_WALK", "meowburg/cat_v5_front_walk.png"},
        {"IMAGE_MEOW_CAT_V6_FRONT_WALK", "meowburg/cat_v6_front_walk.png"},
        {"IMAGE_MEOW_CAT_V4_BACK_WALK", "meowburg/cat_v4_back_walk.png"},
        {"IMAGE_MEOW_CAT_V5_BACK_WALK", "meowburg/cat_v5_back_walk.png"},
        {"IMAGE_MEOW_CAT_V6_BACK_WALK", "meowburg/cat_v6_back_walk.png"},
        {"IMAGE_MEOW_CAT_WORKER_PAW", "meowburg/cat_worker_paw.png"},
        {"IMAGE_MEOW_SPIRIT_YARN", "meowburg/spirit_yarn.png"},
        {"IMAGE_MEOW_ROAD_STONE", "meowburg/road_stone.png"},
        {"IMAGE_MEOW_ROAD_SEG_BASE", "meowburg/road_seg_base.png"},
        {"IMAGE_MEOW_ROAD_SEG_COBBLE", "meowburg/road_seg_cobble.png"},
        {"IMAGE_MEOW_ROAD_SEG_COBBLE_V", "meowburg/road_seg_cobble_v.png"},
        {"IMAGE_MEOW_ROAD_NODE_CAP", "meowburg/road_node_cap.png"},
        {"IMAGE_MEOW_ROAD_PAW", "meowburg/road_paw.png"},
        {"IMAGE_MEOW_COAST_SHORE", "meowburg/coast_shore.png"},
        {"IMAGE_MEOW_WEATHER_CLOUD", "meowburg/weather_cloud.png"},
        {"IMAGE_MEOW_WEATHER_PETAL", "meowburg/weather_petal.png"},
        {"IMAGE_MEOW_WEATHER_LEAF", "meowburg/weather_leaf.png"},
        {"IMAGE_MEOW_WEATHER_SNOW", "meowburg/weather_snow.png"},
        {"IMAGE_MEOW_WEATHER_GLOW", "meowburg/weather_glow.png"},
        {"IMAGE_MEOW_HOUSE_WARM_GLOW", "meowburg/house_warm_glow.png"},
        {"IMAGE_MEOW_PROP_TREE", "meowburg/prop_tree.png"},
        {"IMAGE_MEOW_TREE_1", "meowburg/tree_1.png"},
        {"IMAGE_MEOW_TREE_2", "meowburg/tree_2.png"},
        {"IMAGE_MEOW_TREE_3", "meowburg/tree_3.png"},
        {"IMAGE_MEOW_BUSH_1", "meowburg/bush_1.png"},
        {"IMAGE_MEOW_TREE_1_MAPLE", "meowburg/tree_1_maple.png"},
        {"IMAGE_MEOW_TREE_2_MAPLE", "meowburg/tree_2_maple.png"},
        {"IMAGE_MEOW_TREE_3_MAPLE", "meowburg/tree_3_maple.png"},
        {"IMAGE_MEOW_BUSH_1_MAPLE", "meowburg/bush_1_maple.png"},
        {"IMAGE_MEOW_TREE_1_SNOW", "meowburg/tree_1_snow.png"},
        {"IMAGE_MEOW_TREE_2_SNOW", "meowburg/tree_2_snow.png"},
        {"IMAGE_MEOW_TREE_3_SNOW", "meowburg/tree_3_snow.png"},
        {"IMAGE_MEOW_BUSH_1_SNOW", "meowburg/bush_1_snow.png"},
        {"IMAGE_MEOW_PLOT_EMPTY_SNOW", "meowburg/plot_empty_snow.png"},
        {"IMAGE_MEOW_PROP_PASS_ARCH", "meowburg/prop_pass_arch.png"},
        {"IMAGE_MEOW_CAT_WORKER_WALK", "meowburg/cat_worker_walk.png"},
        {"IMAGE_MEOW_CAT_WORKER_WORK", "meowburg/cat_worker_work.png"},
        {"IMAGE_MEOW_SIGN_SALE", "meowburg/sign_sale.png"},
        {"IMAGE_MEOW_LEAKY_CLOUD", "meowburg/icon_leaky_cloud.png"},
        {"IMAGE_MEOW_FX_DUST_PUFF", "meowburg/fx_dust_puff.png"},
        {"IMAGE_MEOW_FX_SPARKLE", "meowburg/fx_sparkle.png"},
        {"IMAGE_MEOW_UI_DOCK_BG", "meowburg/ui_dock_bg.png"},
        {"IMAGE_MEOW_UI_DOCK_TRIM", "meowburg/ui_dock_trim.png"},
        {"IMAGE_MEOW_ICON_WOOD", "meowburg/icon_wood_log.png"},
        {"IMAGE_MEOW_ICON_CATNIP", "meowburg/icon_catnip.png"},
        {"IMAGE_MEOW_ICON_COIN", "meowburg/icon_paw_coin.png"},
        {"IMAGE_MEOW_ICON_INSPECT", "meowburg/icon_inspect.png"},
        {"IMAGE_MEOW_ICON_HARDHAT", "meowburg/icon_cat_hardhat.png"},
        {"IMAGE_MEOW_ICON_FISH", "meowburg/icon_fishbone.png"},
        {"IMAGE_MEOW_BG_HILLS_FAR", "meowburg/bg_hills_far.png"},
        {"IMAGE_MEOW_BG_HILLS_MAPLE", "meowburg/bg_hills_far_maple.png"},
        {"IMAGE_MEOW_BG_HILLS_NIGHT", "meowburg/bg_hills_far_night.png"},
        {"IMAGE_MEOW_BG_HILLS_SNOW", "meowburg/bg_hills_far_snow.png"},
        {"IMAGE_MEOW_BG_MEADOW_GROUND", "meowburg/bg_meadow_ground.png"},
        {"IMAGE_MEOW_BG_MEADOW_MAPLE", "meowburg/bg_meadow_maple.png"},
        {"IMAGE_MEOW_BG_MEADOW_NIGHT", "meowburg/bg_meadow_night.png"},
        {"IMAGE_MEOW_BG_MEADOW_SNOW", "meowburg/bg_meadow_snow.png"},
        {"IMAGE_MEOW_SKY_MOON", "meowburg/sky_moon.png"},
        {"IMAGE_MEOW_LIGHT_POOL", "meowburg/light_pool_warm.png"},
        {"IMAGE_MEOW_SOFT_SHADOW", "meowburg/soft_shadow.png"},
        {"IMAGE_MEOW_PROP_LAMP", "meowburg/prop_lamp.png"},
        {"IMAGE_MEOW_PROP_LAMP_GLOW", "meowburg/prop_lamp_glow.png"},
        {"IMAGE_MEOW_PROP_FLOWERPOT", "meowburg/prop_flowerpot.png"},
        {"IMAGE_MEOW_PROP_LANTERN_PORCH", "meowburg/prop_lantern_porch.png"},
        {"IMAGE_MEOW_HOUSE_1_GLOW", "meowburg/house_1_glow.png"},
        {"IMAGE_MEOW_HOUSE_2_GLOW", "meowburg/house_2_glow.png"},
        {"IMAGE_MEOW_HOUSE_3_GLOW", "meowburg/house_3_glow.png"},
        {"IMAGE_MEOW_HOUSE_4_GLOW", "meowburg/house_4_glow.png"},
        {"IMAGE_MEOW_HOUSE_5_GLOW", "meowburg/house_5_glow.png"},
        {"IMAGE_MEOW_HOUSE_6_GLOW", "meowburg/house_6_glow.png"},
        {"IMAGE_MEOW_SHOP_SPECIAL_GLOW", "meowburg/shop_special_glow.png"},
        {"IMAGE_MEOW_SHOP_WORKSHOP_GLOW", "meowburg/shop_workshop_glow.png"},
        {"IMAGE_MEOW_SHOP_GARDEN_GLOW", "meowburg/shop_garden_glow.png"},
        {"IMAGE_MEOW_SHOP_TEMPLE_GLOW", "meowburg/shop_temple_glow.png"},
    };
    int loaded = 0;
    for (const auto& p : pairs) {
        if (res->LoadImageDirect(p.id, p.path)) ++loaded;
    }
    mAssetsLoaded = (loaded >= 36 && fontsLoaded == 3);
    return loaded + fontsLoaded;
}

void MeowburgTheme::LoadSounds(Sexy::SoundManager* sm) {
    mSoundMgr = sm;
    if (!sm) return;
    mSfxMeow = sm->LoadSound("MEOW_PURR", "meowburg/sfx/meow_purr.wav");
    mSfxYip = sm->LoadSound("MEOW_DOG_YIP", "meowburg/sfx/dog_yip.wav");
    mSfxBonk = sm->LoadSound("MEOW_MALLET_BONK", "meowburg/sfx/mallet_bonk.wav");
    mSfxCoin = sm->LoadSound("MEOW_COIN_DING", "meowburg/sfx/coin_ding.wav");
    mSfxBuildPop = sm->LoadSound("MEOW_BUILD_POP", "meowburg/sfx/build_pop.wav");
    mSfxUiPop = sm->LoadSound("MEOW_UI_POP", "meowburg/sfx/ui_pop.wav");
}

void MeowburgTheme::PlayCozySfx(int sfxId, float vol, float jitter) const {
    if (!mEnabled || !mSoundMgr || sfxId < 0) return;
    mSoundMgr->PlaySoundJitter(sfxId, vol, jitter);
}

void MeowburgTheme::SpawnJuiceBurst(float x, float y, int kind, int count) {
    for (int i = 0; i < count; ++i) {
        JuiceParticle jp;
        float ang = -3.1415926f * (0.12f + 0.76f * ((float)(std::rand() % 100) / 99.0f));
        float spd = (kind == 1 ? 85.0f : 115.0f) + (float)(std::rand() % 70);
        jp.x = x + (float)((std::rand() % 13) - 6);
        jp.y = y + (float)((std::rand() % 9) - 4);
        jp.vx = std::cos(ang) * spd;
        jp.vy = std::sin(ang) * spd - (kind == 1 ? 50.0f : 30.0f);
        jp.maxAge = (kind == 1) ? 0.78f : 0.62f;
        jp.size = 0.72f + (float)(std::rand() % 4) * 0.14f;
        jp.kind = kind;
        mJuiceParticles.push_back(jp);
    }
    if (mJuiceParticles.size() > 140) {
        mJuiceParticles.erase(mJuiceParticles.begin(), mJuiceParticles.begin() + (mJuiceParticles.size() - 140));
    }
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
        case 2:  return u"先看左侧的手账卡片：这里写着本关的筑梦目标，全部打勾就能顺利过关啦！";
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
    // P0-3/P1-4 icon re-map (no new art, same 10 PNGs). Each functional type now borrows the
    // sprite that best reads as its name: 7 木工坊 + 12 消防站 share the utility workshop, 8 keeps
    // the garden pavilion alone, 9 神殿 + 10 市政厅 share the official hall, 11 储蓄所 falls
    // through to the shop front, and 18 城堡 borrows the tallest house (HOUSE_6).
    if (bldgType == 7 || bldgType == 12) {
        if (auto* im = res->GetImage("IMAGE_MEOW_SHOP_WORKSHOP")) return im;
    } else if (bldgType == 8) {
        if (auto* im = res->GetImage("IMAGE_MEOW_SHOP_GARDEN")) return im;
    } else if (bldgType == 9 || bldgType == 10) {
        if (auto* im = res->GetImage("IMAGE_MEOW_SHOP_TEMPLE")) return im;
    } else if (bldgType == 18) {
        if (auto* im = res->GetImage("IMAGE_MEOW_HOUSE_6")) return im;
    }
    return res->GetImage("IMAGE_MEOW_SHOP_SPECIAL");
}

Sexy::Image* MeowburgTheme::GetHouseGlowImage(Sexy::ResourceManager* res, int bldgType) const {
    if (!res) return nullptr;
    if (bldgType >= 1 && bldgType <= 6) {
        char id[36];
        std::snprintf(id, sizeof(id), "IMAGE_MEOW_HOUSE_%d_GLOW", bldgType);
        if (auto* im = res->GetImage(id)) return im;
    }
    // Must stay in the same sprite family as GetHouseImage or the night lanterns/halo land on the
    // wrong silhouette (the glow PNG is aligned to its own 256x256 base, not a generic hotspot).
    if (bldgType == 7 || bldgType == 12) {
        if (auto* im = res->GetImage("IMAGE_MEOW_SHOP_WORKSHOP_GLOW")) return im;
    } else if (bldgType == 8) {
        if (auto* im = res->GetImage("IMAGE_MEOW_SHOP_GARDEN_GLOW")) return im;
    } else if (bldgType == 9 || bldgType == 10) {
        if (auto* im = res->GetImage("IMAGE_MEOW_SHOP_TEMPLE_GLOW")) return im;
    } else if (bldgType == 18) {
        if (auto* im = res->GetImage("IMAGE_MEOW_HOUSE_6_GLOW")) return im;
    }
    return res->GetImage("IMAGE_MEOW_SHOP_SPECIAL_GLOW");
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

PlotOrientation MeowburgTheme::GetPlotOrientation(const GameLogic& gl, int plotIdx) const {
    PlotOrientation ori;
    if (plotIdx < 0 || plotIdx >= (int)gl.mPlots.size()) return ori;
    const auto& p = gl.mPlots[plotIdx];
    int bType = (p.jobType == PlotJobType::BUILD) ? p.targetBuildingType : p.buildingType;

    // Unflipped doorway anchor per Meowburg building PNG (256x256 canvas)
    int baseDoorX = 114;
    int baseDoorY = 188;
    int natSide = -1; // -1 = front-left door, +1 = front-right door, 0 = centered porch
    if (bType == 0) {
        baseDoorX = 128; baseDoorY = 184; natSide = 0;
    } else if (bType == 1) {
        baseDoorX = 112; baseDoorY = 188; natSide = -1;
    } else if (bType == 2) {
        baseDoorX = 144; baseDoorY = 184; natSide = +1;
    } else if (bType == 3) {
        baseDoorX = 116; baseDoorY = 188; natSide = -1;
    } else if (bType == 4) {
        baseDoorX = 116; baseDoorY = 188; natSide = -1;
    } else if (bType == 5) {
        baseDoorX = 124; baseDoorY = 186; natSide = 0;
    } else if (bType == 6) {
        baseDoorX = 114; baseDoorY = 188; natSide = -1;
    } else if (bType >= 13 && bType <= 17) {
        baseDoorX = 114; baseDoorY = 184; natSide = -1;
    } else if (bType == 18) {
        // 18 城堡 draws with HOUSE_6, whose door sits at y=188 like the base villa set. Sharing
        // the 184 anchor of 13..17 floated its door lamp and worker landing point 4px high.
        baseDoorX = 114; baseDoorY = 188; natSide = -1;
    } else {
        baseDoorX = 114; baseDoorY = 188; natSide = -1;
    }

    // Determine semantic town-street facing from nearby intersections / bends & neighbor courtyard rhythm
    float cx = p.pos.x + 128.0f;
    float cy = p.pos.y + 138.0f;
    float bestPullD2 = 220.0f * 220.0f;
    int desiredSign = ((plotIdx % 2) == 0) ? -1 : 1;
    if (cx < 320.0f) desiredSign = 1;
    else if (cx > 720.0f) desiredSign = -1;

    for (int u = 0; u < (int)gl.mRoad.mNodes.size(); ++u) {
        if (gl.mRoad.mAdj[u].size() < 2) continue;
        Vec2f nd = gl.mRoad.mNodes[u];
        float dx = nd.x - cx;
        float dy = nd.y - cy;
        float d2 = dx * dx + dy * dy;
        if (std::fabs(dx) > 26.0f && d2 < bestPullD2) {
            bestPullD2 = d2;
            desiredSign = (dx >= 0.0f) ? 1 : -1;
        }
    }

    if (natSide < 0) {
        ori.flipX = (desiredSign > 0);
    } else if (natSide > 0) {
        ori.flipX = (desiredSign < 0);
    } else {
        ori.flipX = ((plotIdx % 2) == 1);
    }
    ori.doorRelX = ori.flipX ? (256 - baseDoorX) : baseDoorX;
    ori.doorRelY = baseDoorY;
    ori.doorSide = (natSide != 0) ? (ori.flipX ? -natSide : natSide) : (ori.flipX ? 1 : -1);
    return ori;
}

Vec2f MeowburgTheme::GetPlotDoorWorld(const GameLogic& gl, int plotIdx) const {
    if (plotIdx < 0 || plotIdx >= (int)gl.mPlots.size()) return {};
    const auto& p = gl.mPlots[plotIdx];
    PlotOrientation ori = GetPlotOrientation(gl, plotIdx);
    return {p.pos.x + (float)ori.doorRelX, p.pos.y + (float)ori.doorRelY};
}

namespace {
// World-anchored tags (for-sale text, construction progress, curse yarn) are laid out in world
// space, but the HUD is fixed on screen: a plot in the top row put its tag under the resource
// capsules. One shared rule converts to screen space, nudges the tag back inside the usable band
// (y >= topBandPx, x >= the left journal column, 8px off the canvas edges, above the bottom dock)
// and reports whether it already fit, so a caller whose tag must stay attached to its board can
// skip drawing instead of detaching it.
bool WorldLabelSafe(Sexy::Rect& r, int topBandPx, float worldScale, float offX, float offY,
                    int hudLeftInset) {
    const float sc = std::max(0.01f, worldScale);
    const int wpx = std::max(2, (int)std::round(sc * (float)r.mWidth));
    const int hpx = std::max(2, (int)std::round(sc * (float)r.mHeight));
    const int sx = (int)std::round(sc * (float)r.mX + offX);
    const int sy = (int)std::round(sc * (float)r.mY + offY);
    const int minX = hudLeftInset + 6;
    const int maxX = std::max(minX, Sexy::Graphics::sCanvasW - 8 - wpx);
    const int maxY = std::max(topBandPx, 606 - hpx);
    const int nx = std::clamp(sx, minX, maxX);
    const int ny = std::clamp(sy, topBandPx, maxY);
    if (nx == sx && ny == sy) return true;
    r.mX = (int)std::round(((float)nx - offX) / sc);
    r.mY = (int)std::round(((float)ny - offY) / sc);
    return false;
}
} // namespace

void MeowburgTheme::SetWeather(CatWeatherType w, bool keepAuto, bool instant) {
    if (instant) {
        mPrevWeather = w;
        mWeather = w;
        mWeatherBlend = 1.0f;
    } else if (mWeather != w) {
        mPrevWeather = mWeather;
        mWeather = w;
        mWeatherBlend = 0.0f;
    }
    mWeatherAuto = keepAuto;
    mWeatherCycleTimer = 26.0f;
}

void MeowburgTheme::CycleWeather() {
    PlayCozySfx(mSfxUiPop, 0.70f, 0.06f);
    if (mWeatherAuto) {
        mWeatherAuto = false;
        SetWeather(CatWeatherType::SUNNY, false);
        return;
    }
    int cur = (int)mWeather;
    if (cur + 1 > (int)CatWeatherType::STARLIGHT) {
        mWeatherAuto = true;
        int ep = LevelConfig::GetEpisodeForLevel(GameLogic::Inst().mConfig.levelIdx);
        CatWeatherType epDef = CatWeatherType::PETAL_BREEZE;
        if (ep == 1) epDef = CatWeatherType::SUNNY;
        else if (ep == 2) epDef = CatWeatherType::MAPLE_WIND;
        else if (ep == 3) epDef = CatWeatherType::DRIZZLE;
        else if (ep == 4) epDef = CatWeatherType::SNOWFALL;
        else if (ep == 5) epDef = CatWeatherType::PETAL_BREEZE;
        else if (ep == 6) epDef = CatWeatherType::STARLIGHT;
        SetWeather(epDef, true);
    } else {
        SetWeather((CatWeatherType)(cur + 1), false);
    }
}

void MeowburgTheme::WarmupWeather(const GameLogic& gl, float totalSec) {
    int steps = std::clamp((int)std::round(totalSec / 0.12f), 1, 80);
    for (int i = 0; i < steps; ++i) {
        UpdateWeather(gl, 0.12f);
    }
}

std::u16string MeowburgTheme::GetWeatherLabel() const {
    switch (mWeather) {
        case CatWeatherType::SUNNY:        return mWeatherAuto ? u"晴朗 · 自动" : u"晴朗暖阳";
        case CatWeatherType::PETAL_BREEZE: return mWeatherAuto ? u"花雨 · 自动" : u"微风花雨";
        case CatWeatherType::DRIZZLE:      return mWeatherAuto ? u"细雨 · 自动" : u"细雨微澜";
        case CatWeatherType::MAPLE_WIND:   return mWeatherAuto ? u"落叶 · 自动" : u"金风落叶";
        case CatWeatherType::SNOWFALL:     return mWeatherAuto ? u"飞雪 · 自动" : u"软雪纷飞";
        case CatWeatherType::STARLIGHT:    return mWeatherAuto ? u"萤火 · 自动" : u"星萤夜话";
        default:                           return u"晴朗暖阳";
    }
}

float MeowburgTheme::GetWeatherFactor(CatWeatherType w) const {
    float curW = (mWeather == w) ? mWeatherBlend : 0.0f;
    float prevW = (mPrevWeather == w && mPrevWeather != mWeather) ? (1.0f - mWeatherBlend) : 0.0f;
    return std::clamp(curW + prevW, 0.0f, 1.0f);
}

void MeowburgTheme::ResetLevelRuntime() {
    mBubbles.clear();
    mPawTrails.clear();
    mJuiceParticles.clear();
    mWeatherParticles.clear();
    mWeatherRipples.clear();
    mClouds.clear();
    // [Mission 2] villager AI + breathing light: fresh, deterministically seeded run state.
    mCatLife.clear();
    mMeetBubbles.clear();
    mEaveDrops.clear();
    mEaveRipples.clear();
    mShelterNodes.clear();
    mLitNodes.clear();
    mCatLifeGeoStamp = 0;
    mCatLifeTicks = 0;
    mCatLifeVarietySeq = 0;
    mCatLifeRng = 0x9E3779B97F4A7C15ull; // fixed seed: same level + same ticks => same cats
    for (int k = 0; k < 5; ++k) {
        mCatLifeEntered[k] = 0;
        mCatLifeLive[k] = 0;
    }
    mEaveSpawnTimer = 0.0f;
    mEaveNextPlot = 0;
    mAIButlerToast.clear();
    mAIButlerToastTimer = 0.0f;
    mButlerStepTimer = 0.25f;
    mBubbleSpawnTimer = 1.6f;
    mPawSpawnTimer = 0.0f;
    mBonkCooldown = 0.0f;
    mWorldAnimTime = 0.0f;
    mBottomDockCenterX = -1;
    mBottomDockLeft = -1;
    mBottomDockWidth = 0;

    for (int i = 0; i < 6; ++i) {
        WeatherCloud c;
        c.x = -240.0f + (float)i * 255.0f + (float)(std::rand() % 60);
        c.y = -20.0f + (float)((i % 3) * 24 + (std::rand() % 14));
        c.speed = 6.5f + (float)(i % 3) * 2.8f;
        c.scale = 0.52f + (float)(i % 3) * 0.14f;
        c.alpha = 188 + (i % 3) * 18;
        mClouds.push_back(c);
    }

    const auto& gl = GameLogic::Inst();
    int ep = LevelConfig::GetEpisodeForLevel(gl.mConfig.levelIdx);
    mActiveChapterTheme = ep;
    CatWeatherType initW = CatWeatherType::PETAL_BREEZE;
    if (ep == 1) initW = CatWeatherType::SUNNY;
    else if (ep == 2) initW = CatWeatherType::MAPLE_WIND;
    else if (ep == 3) initW = CatWeatherType::DRIZZLE;
    else if (ep == 4) initW = CatWeatherType::SNOWFALL;
    else if (ep == 5) initW = CatWeatherType::PETAL_BREEZE;
    else if (ep == 6) initW = CatWeatherType::STARLIGHT;
    mWeather = initW;
    mPrevWeather = initW;
    mWeatherAuto = true;
    mWeatherBlend = 1.0f;
    mWeatherCycleTimer = 26.0f;
    WarmupWeather(gl, 3.2f);
}

void MeowburgTheme::UpdateWeather(const GameLogic& gl, float dt) {
    mWorldAnimTime += dt;
    if (mWeatherBlend < 1.0f) {
        mWeatherBlend = std::min(1.0f, mWeatherBlend + dt * 0.65f);
    }
    if (mWeatherAuto) {
        mWeatherCycleTimer -= dt;
        if (mWeatherCycleTimer <= 0.0f) {
            int ep = LevelConfig::GetEpisodeForLevel(gl.mConfig.levelIdx);
            CatWeatherType a = CatWeatherType::SUNNY;
            CatWeatherType b = CatWeatherType::PETAL_BREEZE;
            if (ep == 1) { a = CatWeatherType::SUNNY; b = CatWeatherType::DRIZZLE; }
            else if (ep == 2) { a = CatWeatherType::MAPLE_WIND; b = CatWeatherType::SUNNY; }
            else if (ep == 3) { a = CatWeatherType::DRIZZLE; b = CatWeatherType::MAPLE_WIND; }
            else if (ep == 4) { a = CatWeatherType::SNOWFALL; b = CatWeatherType::SUNNY; }
            else if (ep == 5) { a = CatWeatherType::PETAL_BREEZE; b = CatWeatherType::DRIZZLE; }
            else if (ep == 6) { a = CatWeatherType::STARLIGHT; b = CatWeatherType::SUNNY; }
            SetWeather((mWeather == a) ? b : a, true);
        }
    }

    float cloudMul = (mWeather == CatWeatherType::MAPLE_WIND || mWeather == CatWeatherType::DRIZZLE) ? 1.55f : 1.0f;
    for (auto& c : mClouds) {
        c.x += c.speed * cloudMul * dt;
        if (c.x > 1340.0f) {
            c.x = -320.0f;
            c.y = -22.0f + (float)(std::rand() % 64);
        }
    }

    // Integrate existing weather particles
    for (int i = (int)mWeatherParticles.size() - 1; i >= 0; --i) {
        auto& pt = mWeatherParticles[i];
        pt.life += dt;
        pt.phase += dt * 2.6f;
        if (pt.kind == (int)CatWeatherType::STARLIGHT) {
            pt.x += (pt.vx + std::sin(pt.phase) * 14.0f) * dt;
            pt.y += (pt.vy + std::cos(pt.phase * 0.8f) * 10.0f) * dt;
        } else if (pt.kind == (int)CatWeatherType::DRIZZLE) {
            pt.x += pt.vx * dt;
            pt.y += pt.vy * dt;
        } else {
            pt.x += (pt.vx + std::sin(pt.phase) * 18.0f) * dt;
            pt.y += pt.vy * dt;
            pt.rot += (double)pt.rotSpeed * dt;
        }
        if (pt.life >= pt.maxLife || pt.y > 670.0f || pt.x < -360.0f || pt.x > 1420.0f) {
            if (pt.kind == (int)CatWeatherType::DRIZZLE && pt.y > 140.0f && mWeatherRipples.size() < 20 && (std::rand() % 3 == 0)) {
                mWeatherRipples.push_back({pt.x, std::clamp(pt.y - 10.0f, 150.0f, 620.0f), 0.0f, 0.55f});
            }
            mWeatherParticles.erase(mWeatherParticles.begin() + i);
        }
    }
    for (int i = (int)mWeatherRipples.size() - 1; i >= 0; --i) {
        mWeatherRipples[i].age += dt;
        if (mWeatherRipples[i].age >= mWeatherRipples[i].maxAge) {
            mWeatherRipples.erase(mWeatherRipples.begin() + i);
        }
    }

    // Spawn new particles matched to active weather (gracefully fade outgoing weather particles)
    int activeKindCount = 0;
    for (auto& pt : mWeatherParticles) {
        if (pt.kind == (int)mWeather) {
            ++activeKindCount;
        } else if (pt.maxLife - pt.life > 0.5f) {
            pt.life = pt.maxLife - 0.5f;
        }
    }

    int desired = 18;
    if (mWeather == CatWeatherType::DRIZZLE) desired = 42;
    else if (mWeather == CatWeatherType::SNOWFALL) desired = 38;
    else if (mWeather == CatWeatherType::MAPLE_WIND) desired = 24;
    else if (mWeather == CatWeatherType::PETAL_BREEZE) desired = 22;
    else if (mWeather == CatWeatherType::STARLIGHT) desired = 24;
    else desired = 10; // sunny gentle floating dandelion motes

    int spawnCap = 6;
    while (activeKindCount < desired && spawnCap-- > 0) {
        ++activeKindCount;
        WeatherParticle wp;
        wp.kind = (int)mWeather;
        wp.phase = (float)(std::rand() % 628) * 0.01f;
        wp.rot = (double)(std::rand() % 628) * 0.01;
        wp.rotSpeed = ((float)(std::rand() % 200) - 100.0f) * 0.012f;
        if (mWeather == CatWeatherType::DRIZZLE) {
            wp.x = -220.0f + (float)(std::rand() % 1560);
            wp.y = -40.0f + (float)(std::rand() % 120);
            wp.vx = -95.0f;
            wp.vy = 420.0f + (float)(std::rand() % 110);
            wp.size = 0.7f + (float)(std::rand() % 6) * 0.08f;
            wp.maxLife = 2.0f;
        } else if (mWeather == CatWeatherType::SNOWFALL) {
            wp.x = -240.0f + (float)(std::rand() % 1540);
            wp.y = -36.0f + (float)(std::rand() % 120);
            wp.vx = -12.0f + (float)(std::rand() % 24);
            wp.vy = 34.0f + (float)(std::rand() % 28);
            wp.size = 0.36f + (float)(std::rand() % 6) * 0.08f;
            wp.maxLife = 12.0f;
        } else if (mWeather == CatWeatherType::MAPLE_WIND) {
            wp.x = -260.0f + (float)(std::rand() % 1300);
            wp.y = -32.0f + (float)(std::rand() % 180);
            wp.vx = 48.0f + (float)(std::rand() % 42);
            wp.vy = 36.0f + (float)(std::rand() % 24);
            wp.size = 0.56f + (float)(std::rand() % 5) * 0.08f;
            wp.maxLife = 10.0f;
        } else if (mWeather == CatWeatherType::STARLIGHT) {
            wp.x = -120.0f + (float)(std::rand() % 1260);
            wp.y = 140.0f + (float)(std::rand() % 430);
            wp.vx = -8.0f + (float)(std::rand() % 17);
            wp.vy = -6.0f + (float)(std::rand() % 13);
            wp.size = 0.32f + (float)(std::rand() % 5) * 0.08f;
            wp.maxLife = 6.5f + (float)(std::rand() % 4);
        } else {
            wp.x = -220.0f + (float)(std::rand() % 1460);
            wp.y = -30.0f + (float)(std::rand() % 180);
            wp.vx = 24.0f + (float)(std::rand() % 26);
            wp.vy = 22.0f + (float)(std::rand() % 18);
            wp.size = 0.45f + (float)(std::rand() % 5) * 0.07f;
            wp.maxLife = 10.5f;
        }
        mWeatherParticles.push_back(wp);
    }
}

void MeowburgTheme::OnCatTapped(float x, float y, int variant) {
    static const std::u16string purrs[6] = {
        u"三花：今天也是元气满满的一天喵！",
        u"布偶：喵镇建设基金 +1！",
        u"奶牛：送镇长一枚金爪币小费喵~",
        u"阿柴：汪呜~ 给镇长衔来一枚金爪币！",
        u"小狐：尾巴毛茸茸，顺手送你小费！",
        u"蜜熊：抱抱镇长，盖新屋加油！"
    };
    int vIdx = 1 + (std::abs(variant) % 6);
    CatBubble b;
    b.x = x;
    b.y = y - 56.0f;
    b.duration = 2.6f;
    b.text = purrs[vIdx - 1];
    mBubbles.push_back(std::move(b));
    if (mBubbles.size() > 6) mBubbles.erase(mBubbles.begin());
    SpawnJuiceBurst(x, y - 24.0f, 2, 5);
    SpawnJuiceBurst(x, y - 20.0f, 1, 2);
    PlayCozySfx((vIdx >= 4) ? mSfxYip : mSfxMeow, 0.85f, 0.10f);
}

void MeowburgTheme::Update(GameLogic& gl, float dt) {
    if (!mEnabled || gl.mPaused || gl.mOutcome != LevelOutcome::PLAYING) return;

    UpdateWeather(gl, dt);
    // [Mission 2] Post-step on villager agents (runs after GameLogic::UpdateAgents moved them).
    UpdateCatLife(gl, dt);
    UpdateEaveDrip(gl, dt);
    for (auto it = mMeetBubbles.begin(); it != mMeetBubbles.end();) {
        it->age += dt;
        if (it->age >= it->duration) it = mMeetBubbles.erase(it);
        else ++it;
    }

    for (auto it = mJuiceParticles.begin(); it != mJuiceParticles.end();) {
        it->age += dt;
        it->vy += 380.0f * dt;
        it->x += it->vx * dt;
        it->y += it->vy * dt;
        if (it->age >= it->maxAge) it = mJuiceParticles.erase(it);
        else ++it;
    }

    if (mAIButlerToastTimer > 0.0f) {
        mAIButlerToastTimer = std::max(0.0f, mAIButlerToastTimer - dt);
    }
    for (auto it = mBubbles.begin(); it != mBubbles.end();) {
        it->age += dt;
        it->y -= 10.0f * dt;
        if (it->age >= it->duration) it = mBubbles.erase(it);
        else ++it;
    }
    for (auto it = mPawTrails.begin(); it != mPawTrails.end();) {
        it->age += dt;
        if (it->age >= 2.3f) it = mPawTrails.erase(it);
        else ++it;
    }

    mPawSpawnTimer -= dt;
    if (mPawSpawnTimer <= 0.0f) {
        mPawSpawnTimer = 0.28f;
        for (const auto& a : gl.mAgents) {
            if (!a.active || a.pathIdx >= (int)a.path.size()) continue;
            if (a.kind == AgentKind::WORKER && a.state == WorkerState::WORKING) continue;
            RoadProjection rp = gl.mRoad.ProjectPointToRoad(a.pos);
            if (rp.distSq > 28.0f * 28.0f) continue;
            Vec2f tgt = a.path[a.pathIdx];
            float dx = tgt.x - a.pos.x;
            float dy = tgt.y - a.pos.y;
            float len = std::sqrt(dx * dx + dy * dy);
            if (len < 1.0f) continue;
            double ang = std::atan2(dy, dx);
            float side = (((int)mPawTrails.size() % 2) == 0) ? 2.8f : -2.8f;
            float nx = (-dy / len) * side;
            float ny = (dx / len) * side;
            mPawTrails.push_back({a.pos.x + nx, a.pos.y + ny, ang, 0.0f});
            if (mPawTrails.size() > 44) mPawTrails.erase(mPawTrails.begin());
        }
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
        if (mButlerDemolishCooldown > 0.0f) mButlerDemolishCooldown -= dt;
        mButlerStepTimer -= dt;
        if (mButlerStepTimer <= 0.0f) {
            // Experiment: a faster action cadence (0.65 -> 0.45s) attacks the "slow early ramp"
            // that the late money levels showed (level 29 only reached 190k by 1000s).
            // Measured cadence sweep (39 levels + 10 forge seeds, all at 10/10 forge): 0.65s -> 24
            // clears / 15 timeouts, 0.55s -> 24 / 15, 0.50s -> 24 / 15, 0.45s -> 26 / 13,
            // 0.40s -> 24 / 15, 0.35s -> 25 / 14. The landscape is NOT monotonic (0.40 is worse
            // than both 0.45 and 0.35), so 0.45 is a narrow reproducible peak (three runs at 26)
            // rather than "faster is better". Do not simply lower this number.
            mButlerStepTimer = kAIButlerStepSec;
            UpdateAIButler(gl, dt, false);
        }
    }

    if (mShakeTrauma > 0.0f) {
        mShakeTime += dt;
        mShakeTrauma = std::max(0.0f, mShakeTrauma - 2.0f * dt); // trauma / 2.0 s = tier duration
        if (mShakeTrauma == 0.0f) mShakeTime = 0.0f;
    }

    mBonkCooldown = std::max(0.0f, mBonkCooldown - dt);
    if (mBonkCooldown <= 0.0f) {
        for (int i = 0; i < (int)gl.mPlots.size(); ++i) {
            const auto& p = gl.mPlots[i];
            if (p.jobType != PlotJobType::NONE && p.arrivedWorkers > 0) {
                if (std::sin(p.hammerPhase * 1.3f) > 0.90f) {
                    Vec2f doorW = GetPlotDoorWorld(gl, i);
                    SpawnJuiceBurst(doorW.x, doorW.y - 24.0f, 0, 2);
                    PlayCozySfx(mSfxBonk, 0.58f, 0.12f);
                    mBonkCooldown = 0.38f;
                    break;
                }
            }
        }
    }
}

void MeowburgTheme::AddShake(float amount, float peakPx) {
    // Trauma-based: hits add up, decay is linear per second (Update), offset uses trauma^2.
    // Recording a per-event screen peak keeps the three tiers proportional: the tier's own
    // peak is amp * amount^2 with amp = peakPx / amount^2 (0.30/1.5, 0.60/4, 0.90/7).
    const float prevEnv = mShakeAmpX * mShakeTrauma * mShakeTrauma;
    mShakeTrauma = std::clamp(mShakeTrauma + amount, 0.0f, 1.0f); // cap stays <= 1
    const float env = prevEnv + std::max(0.0f, peakPx);           // overlapping hits add
    mShakeAmpX = env / std::max(1e-4f, mShakeTrauma * mShakeTrauma);
    mShakeAmpY = mShakeAmpX * (6.0f / 9.0f);
}

float MeowburgTheme::GetShakeOffsetX() const {
    if (!mShakeEnabled || mShakeTrauma <= 0.0f) return 0.0f;
    // cos, not sin: the trigger frame must start at the peak instead of at 0, otherwise a
    // 0.15 s tier renders almost none of its offset before decaying.
    const float s = mShakeAmpX * mShakeTrauma * mShakeTrauma;
    return std::clamp(std::cos(mShakeTime * 41.0f) * s, -9.0f, 9.0f);
}

float MeowburgTheme::GetShakeOffsetY() const {
    if (!mShakeEnabled || mShakeTrauma <= 0.0f) return 0.0f;
    const float s = mShakeAmpY * mShakeTrauma * mShakeTrauma;
    return std::clamp(std::sin(mShakeTime * 53.0f) * s, -6.0f, 6.0f);
}

void MeowburgTheme::OnRentCollected(int plotIdx) {
    GameLogic& gl = GameLogic::Inst();
    if (plotIdx < 0 || plotIdx >= (int)gl.mPlots.size()) return;
    auto& p = gl.mPlots[plotIdx];
    if (p.starPopTimer <= 0.0f) p.starPopTimer = 0.42f;
    SpawnJuiceBurst(p.pos.x + 128.0f, p.pos.y + 96.0f, 1, 3);
}

void MeowburgTheme::OnPlotJobComplete(int plotIdx, bool wasUncurse) {
    GameLogic& gl = GameLogic::Inst();
    if (plotIdx < 0 || plotIdx >= (int)gl.mPlots.size()) return;
    auto& p = gl.mPlots[plotIdx];
    p.starPopTimer = 0.75f;
    SpawnJuiceBurst(p.pos.x + 128.0f, p.pos.y + 120.0f, 2, 6);
    if (wasUncurse) {
        SpawnJuiceBurst(p.pos.x + 128.0f, p.pos.y + 120.0f, 2, 8);
        AddShake(0.90f, 7.0f); // large tier: uncurse finished (0.45 s, 7 px peak)
    } else {
        AddShake(0.30f, 1.5f); // small tier: routine build finished (0.15 s, 1.5 px peak)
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
    bool wantLand = false;
    int wantReinforce = 0;
    int wantProtect = 0;
    int wantSpell = 0;
    bool wantWorkers = false;
    bool wantMoney = false;   // rent / gold-coin goals: economy growth is the only lever
    // Candidate A gate bookkeeping: the euphoria (rent x2) cast below only runs when the ONLY
    // goals still open are the cash/rent ones, so it can never steal the build purse early.
    int incompleteGoals = 0;  // non-hidden goals still open
    int rentCashGoals = 0;    // ... of those, the cash/rent ones (type 1 rent, type 4 money)
    // Candidate B (land gate) bookkeeping: only a lone type-4 earn-cash goal may arm the gate.
    int type4OpenGoals = 0;
    int cash4GoalTarget = 0;   // its target, i.e. the cash gap base
    bool wantRentSpell = false;
    int goalHousesMissing = 0;
    int type11Target = 0;   // first unsatisfied "one unbroken house of type X" goal
    bool wantEmptyPlot = false; // type 13/14 with no building index = "建造空草地"
    int starTarget = 0;      // first unsatisfied star-level goal's house type
    bool needStar4 = false;  // a star goal wants 4+ stars: needs the permit special (bldg 10)
    // Experiment note: a "special building" path (build any unlocked 7..18 / order its wood /
    // refit a plot for it) was implemented for the type-13 goals of levels 15/21/22/28; all three
    // variants left those goals at current=0 and the campaign at 28/11, so the machinery was
    // removed. The blocker is elsewhere (the AI never gets a plot + wood + crew window for a
    // special, most likely because its wood cost dwarfs house costs).
    for (const auto& g : gl.mGoals) {
        if (g.hidden || g.completed) continue;
        ++incompleteGoals;
        if (g.type == 0 || g.type == 11 || g.type == 13 || g.type == 14) {
            // Own / build specific houses, special buildings and "all plots" goals all
            // need land and a construction job.
            needMoreHouses = true;
            // "建造空草地" (building index 0) is a real goal: keep one owned plot EMPTY. The butler
            // used to build over its own empty plot and un-complete the goal (levels 15/21/22/28
            // ended at current=0 even though they had satisfied it early on).
            if ((g.type == 13 || g.type == 14) && g.paramBldg <= 0) wantEmptyPlot = true;
            if (g.paramBldg >= 1 && g.paramBldg <= 18) targetBldgGoal = g.paramBldg;
            if (g.paramBldg >= 1 && g.paramBldg <= 18) {
                int have = 0;
                for (const auto& pp : gl.mPlots) {
                    if (!pp.isOwned || pp.buildingType != g.paramBldg) continue;
                    if (g.type == 11 && (pp.isBroken || pp.isCursed)) continue;
                    ++have;
                }
                const int need = (g.type == 13 || g.type == 14) ? 1 : std::max(1, g.targetVal);
                goalHousesMissing += std::max(0, need - have);
                // Several "one unbroken house of type X" goals can coexist (level 30 names types
                // 3, 4 and 5). Pure last-wins kept only the final type, leaving the others at
                // zero for the whole level, so serve the first unsatisfied type in goal order.
                if (g.type == 11 && have < need && type11Target == 0) type11Target = g.paramBldg;
            }
        } else if (g.type == 2) {
            needUpgrade = true;
            if (g.targetVal >= 4) needStar4 = true;
            // A star-level goal can also name WHICH house type it wants; the scan used to ignore
            // that, so the butler never built that type (levels 16/24 sat at current=0). It also
            // needs several of that type, so it must win over the single-type goals below.
            if (g.paramBldg >= 1 && g.paramBldg <= 18 && starTarget == 0) starTarget = g.paramBldg;
        } else if (g.type == 1 || g.type == 4) {
            needMoreHouses = true;
            wantMoney = true;
            ++rentCashGoals;
            // Type 1 "collect rent" IS fed by land, so only type 4 counts as a pure cash goal.
            if (g.type == 4) {
                ++type4OpenGoals;
                cash4GoalTarget = std::max(cash4GoalTarget, g.targetVal);
            }
        } else if (g.type == 6 || g.type == 9) {
            wantLand = true;
        } else if (g.type == 8) {
            wantReinforce = std::max(1, g.targetVal);
        } else if (g.type == 10) {
            wantProtect = std::max(1, g.targetVal);
        } else if (g.type == 12) {
            wantWorkers = true;
        } else if (g.type == 3) {
            if (g.paramBldg >= 1 && g.paramBldg <= 18) targetBldgGoal = g.paramBldg;
        } else if (g.type == 15 || (g.type >= 19 && g.type <= 23)) {
            wantSpell = std::max(1, g.targetVal);
        }
    }

    // Candidate A gate (1): cast the rent spell only while the remaining goals are the cash/rent
    // ones. A house/star/land goal that is still open means the build purse must stay liquid, and
    // spending 65k on a 25s buff there is what the rejected shadow variant did wrong.
    wantRentSpell = (incompleteGoals > 0 && rentCashGoals == incompleteGoals);

    // Candidate B precondition: every goal still open is a type-4 earn-cash one.
    const bool onlyCash4Goals = (type4OpenGoals > 0 && type4OpenGoals == incompleteGoals);

    // Serve the biggest deficit among the house types the goals name (instead of the last one).
    // Kept as a defect fix, not an optimization: 39-level clears stay 27/12 and forge stays
    // 10/10, but the goals that sat at current=0 for a whole level now progress (level 27
    // 1/3 -> 2/3, level 31 2/4 -> 3/4) with no regression on any level.
    if (type11Target > 0) targetBldgGoal = type11Target;
    // Star-level goals need several houses of ONE type, so they win over the single-type goals.
    // Measured: level 16 (3-star type-4 x3) flipped from timeout to a gold clear; 39 -> 33 clears.
    if (starTarget > 0) targetBldgGoal = starTarget;
    // Experiment note: a 4-star goal is a chain (StartPermit needs HasSpecialBuilding(10)), and
    // targeting that special measured a REGRESSION - level 27 went 2/3 -> 1/3, money 48M -> 12k,
    // built 30 (churn), because a special's wood cost dwarfs the town's income. Left as a known
    // unreachable-for-the-AI case instead of starving every level that has such a goal.

    // Experiment note: hiring toward the goal house's crew requirement *before* plots fill up
    // measured 23 -> 22 clears (aiforge stayed 10/10), so it was reverted. Level 20's remaining
    // gap is planning depth (which plots to keep for which house type), not a hire threshold.

    // 5. Build on empty owned plot
    int emptyOwnedPlots = 0;
    for (const auto& pp : gl.mPlots) {
        if (pp.isOwned && pp.buildingType == 0 && pp.jobType == PlotJobType::NONE) ++emptyOwnedPlots;
    }
    // Experiment note: a "keep cash for uncursing cursed houses" floor on optional purchases
    // (spells / land / hiring) was measured on levels 27/30/31 and changed nothing - by the time
    // three houses were cursed the purse was already drained by wood, so the floor has to cover
    // the wood orders too. That variant was not attempted (it slows every level's build rate);
    // the frozen timeout levels need a different economy fix, not a cash floor.
    const int repairCashFloor = 0;
    for (int i = 0; i < (int)gl.mPlots.size(); ++i) {
        // "建造空草地": keep the last empty plot empty (skip building, not the whole butler, or the
        // town would freeze).
        if (wantEmptyPlot && emptyOwnedPlots <= 1) break;
        const auto& p = gl.mPlots[i];
        if (p.isOwned && p.buildingType == 0 && p.jobType == PlotJobType::NONE) {
            int b = 0;
            if (targetBldgGoal >= 1 && targetBldgGoal <= 18) {
                if (gl.mUnlockedBlueprints[targetBldgGoal]) {
                    b = targetBldgGoal;
                } else if (gl.mPendingBlueprint == 0 && gl.BuyBlueprint(targetBldgGoal)) {
                    setToast(u"AI 喵管家：正在解锁目标猫屋蓝图！");
                    return true;
                }
            }
            // Only pick a blueprint we can actually start right now; a goal building that
            // needs more workers than we have used to wedge the butler for the whole level.
            // Experiment note: preferring to order wood for a named goal house over a cheap
            // fallback house was measured over 39 levels (15 -> 15 clears) and 10 AI-forge
            // seeds (7/10 -> 7/10), so it was reverted instead of kept as unproven complexity.
            auto buildable = [&](int k) {
                if (k < 1 || k > 18 || !gl.mUnlockedBlueprints[k]) return false;
                int needWood = gl.mEcon.GetBuildWood(k);
                int needWorkers = (k - 1 < (int)gl.mEcon.workersReqBuild.size()) ? gl.mEcon.workersReqBuild[k - 1] : 1;
                return gl.mWood >= needWood && gl.mFreeWorkers >= needWorkers;
            };
            const bool goalHousePending =
                (targetBldgGoal >= 1 && targetBldgGoal <= 18 &&
                 gl.mUnlockedBlueprints[targetBldgGoal] && !buildable(targetBldgGoal));
            if (b == 0 || !buildable(b)) {
                b = 0;
                const bool goalUnlockedNow = (targetBldgGoal >= 1 && targetBldgGoal <= 18 &&
                                              gl.mUnlockedBlueprints[targetBldgGoal]);
                const int goalWorkersNeed = (goalUnlockedNow && targetBldgGoal - 1 < (int)gl.mEcon.workersReqBuild.size())
                                                ? gl.mEcon.workersReqBuild[targetBldgGoal - 1] : 1;
                // Keep the last free plot for the pending goal house: filling every plot with
                // cheap houses is what left arch-1 AI towns stuck at 2/3 goals (they can never
                // rebuild a plot into the required house type).
                // Measured rule (39 levels + 10 AI-forge seeds): reserving plots for the houses
                // the goals still name, plus hiring toward their crew requirement, moved the
                // campaign from 15 to 23 clears and the forge seeds from 7/10 to 10/10, with no
                // deadlocks. Reserving without the affordability gate starved level 20 (0 builds
                // for the whole level), so the gate is required, not optional.
                // Reserve only if the goal house can eventually be started: either the crew
                // already covers its requirement, or we can still afford to hire. Holding plots
                // with no money and too few hands starved level 20 completely.
                const bool canFieldGoalCrew =
                    goalWorkersNeed <= gl.mTotalWorkers || gl.mMoney >= 18000;
                const bool reserveForGoalHouses =
                    goalHousesMissing > 0 && emptyOwnedPlots <= goalHousesMissing && canFieldGoalCrew;
                // A reserved plot is useless if the goal house never has enough hands: grow the
                // crew first (gated on free workers + cash; loosening this to "total crew vs
                // requirement" measured 23 -> 22 clears, so the original gate stays).
                // Experiment note: gating this on FREE + incoming hands instead of free workers
                // measured 23 -> 23 clears (and level 20 still 2/3), so the original condition stays.
                if (reserveForGoalHouses && goalUnlockedNow && goalWorkersNeed > gl.mFreeWorkers &&
                    gl.mPendingWorkers == 0 && gl.mTotalWorkers < 12 && gl.mMoney >= 18000) {
                    if (gl.HireWorkers(1)) {
                        setToast(u"AI 喵管家：为目标猫屋增聘木匠！");
                        return true;
                    }
                }
                if (b == 0 && !(goalHousePending && emptyOwnedPlots <= 1) && !reserveForGoalHouses) {
                    for (int k = 1; k <= 6; ++k) {
                        if (buildable(k)) { b = k; break; }
                    }
                }
            }
            if (b == 0) {
                // Nothing buildable: order wood for the goal house, or unlock the first house.
                int want = (targetBldgGoal >= 1 && targetBldgGoal <= 18 && gl.mUnlockedBlueprints[targetBldgGoal])
                    ? targetBldgGoal : 0;
                if (want == 0) {
                    for (int k = 1; k <= 6; ++k) {
                        if (gl.mUnlockedBlueprints[k]) { want = k; break; }
                    }
                }
                if (want == 0) {
                    for (int k = 1; k <= 6; ++k) {
                        if (!gl.mUnlockedBlueprints[k] && gl.mPendingBlueprint == 0 && gl.BuyBlueprint(k)) {
                            setToast(u"AI 喵管家：先解锁一张基础猫屋蓝图！");
                            return true;
                        }
                    }
                    continue;
                }
                // Note: this path can leave the butler idle with a free plot when the goal house
                // needs a blueprint it cannot afford. A fall-through that built a cheap house
                // instead measured 23 -> 23 clears and 10/10 -> 10/10 forge seeds, so it was not
                // kept; the real fix belongs in the level-20 economy (money below the hire gate).
                int needWood = gl.mEcon.GetBuildWood(want);
                if (gl.mWood < needWood && orderWood(needWood - gl.mWood)) return true;
                continue;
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

    // 5b. Plot scarcity: when every owned plot is taken by another house type, reclaim the
    // lowest-rent non-goal house so the goal type can be built. Only fired when the goal house
    // could be started immediately afterwards (wood + free hands), so it cannot stall.
    // "建造空草地": with every plot built, reclaim the lowest-rent house to make the empty plot.
    // Reclaiming a plot costs rent, so only rich towns do it. Measured: no reclaim 28 clears, 20k
    // gate 30 (levels 15/21 churned: built=50, money collapsed to 37k), 300k gate 32 clears with
    // levels 15/21/22/28 all flipping to wins.
    if (wantEmptyPlot && emptyOwnedPlots == 0 && mButlerDemolishCooldown <= 0.0f && gl.mMoney >= 300000) {
        int best = -1, bestRent = 1 << 30;
        for (int i = 0; i < (int)gl.mPlots.size(); ++i) {
            const auto& p = gl.mPlots[i];
            if (!p.isOwned || p.buildingType <= 0) continue;
            if (p.jobType != PlotJobType::NONE || p.isCursed || p.isBroken) continue;
            const int rent = gl.mEcon.GetRent(p.buildingType, p.upgradeLevel);
            if (rent < bestRent) { bestRent = rent; best = i; }
        }
        if (best >= 0 && gl.StartDemolish(best)) {
            mButlerDemolishCooldown = 15.0f;
            setToast(u"AI 喵管家：留一块空草地给筑梦目标！");
            return true;
        }
    }
    if (goalHousesMissing > 0 && targetBldgGoal >= 1 && targetBldgGoal <= 18 &&
        gl.mUnlockedBlueprints[targetBldgGoal] && emptyOwnedPlots == 0) {
        const int goalWood = gl.mEcon.GetBuildWood(targetBldgGoal);
        const int goalCrew = (targetBldgGoal - 1 < (int)gl.mEcon.workersReqBuild.size())
                                 ? gl.mEcon.workersReqBuild[targetBldgGoal - 1] : 1;
        // Wood may be ordered afterwards (the demolition frees the plot), so only the crew and
        // the purse have to be ready now; the old "wood in store" gate never fired on level 20.
        // Experiment note: a "gap <= 2 or cash >= 120k" churn gate was measured over all 39
        // levels (24 -> 24 clears, identical timeouts), so it was reverted; the plain condition
        // below is what the 24-clear baseline was measured with.
        // A strict "wood in store" gate stopped the level-30 churn but starved the levels that
        // rely on refits (27 -> 23 clears), so the churn is throttled by time instead: one refit
        // per cooldown, still requiring the purse and the crew. Measured: 10s / 15s / 20s all
        // give 28 clears (15s kept); the no-cooldown version was 27 clears with level 30 stuck.
        const bool canRefit = (gl.mWood >= goalWood || gl.mMoney >= 20000) &&
                              gl.mTotalWorkers >= goalCrew && mButlerDemolishCooldown <= 0.0f;
        if (canRefit) {
            int best = -1, bestRent = 1 << 30;
            for (int i = 0; i < (int)gl.mPlots.size(); ++i) {
                const auto& p = gl.mPlots[i];
                if (!p.isOwned || p.buildingType <= 0 || p.buildingType == targetBldgGoal) continue;
                if (p.jobType != PlotJobType::NONE || p.isCursed) continue;
                const int rent = gl.mEcon.GetRent(p.buildingType, p.upgradeLevel);
                if (rent < bestRent) { bestRent = rent; best = i; }
            }
            if (best >= 0 && gl.StartDemolish(best)) {
                mButlerDemolishCooldown = 15.0f;
                setToast(u"AI 喵管家：腾出地皮给目标猫屋！");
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

    // Experiment note: a 6b step that bought/raised the rent-multiplier public works
    // (types 10/11) was measured over all 39 levels and produced no extra clears (15 -> 15)
    // while downgrading level 8 from gold to silver, so it was reverted rather than kept as
    // unproven complexity.

    // 7. Reinforce / protect houses when a goal asks for it
    if (wantReinforce > 0 || wantProtect > 0) {
        for (int i = 0; i < (int)gl.mPlots.size(); ++i) {
            const auto& p = gl.mPlots[i];
            if (!p.isOwned || p.buildingType < 1 || p.buildingType > 6 || p.isBroken ||
                p.jobType != PlotJobType::NONE) {
                continue;
            }
            if (wantReinforce > 0 && !p.isReinforced) {
                int rw = gl.mEcon.GetReinforceWood(p.buildingType);
                if (gl.mWood < rw) {
                    if (orderWood(rw - gl.mWood)) return true;
                } else if (gl.mFreeWorkers >= 1 && gl.StartReinforce(i)) {
                    setToast(u"AI 喵管家：正在加固猫屋抵抗风雨！");
                    return true;
                }
            }
            if (wantProtect > 0 && !p.isProtected) {
                int cost = gl.mEcon.GetProtectCost(p.buildingType);
                if (gl.mMoney >= cost + 4000 && gl.mFreeWorkers >= 1 && gl.StartProtect(i)) {
                    setToast(u"AI 喵管家：正在为猫屋施加薄荷结界！");
                    return true;
                }
            }
        }
    }

    // 8. Cast a spell when a goal asks for it and the purse allows
    if (wantSpell > 0) {
        for (int si = 0; si < 3; ++si) {
            if (!gl.IsSpellUnlocked(si)) continue;
            int cost = (3 + si < (int)gl.mEcon.workerSpellCost.size()) ? gl.mEcon.workerSpellCost[3 + si] : 40000;
            // Experiment note: lowering this buffer 20k -> 6k (to finish "cast spells or build"
            // goals on cash-poor levels) measured 24 -> 23 clears with 10/10 forge seeds, so the
            // original buffer is kept.
            // Experiment note: retesting the 6k buffer at the current AI state measured 33 -> 32
            // clears (level 20 flipped to a timeout), so the +20k buffer stays.
            if (gl.mMoney >= cost + 20000 + repairCashFloor && gl.CastSpell(si)) {
                setToast(u"AI 喵管家：给全镇补上一道猫猫魔法！");
                return true;
            }
        }
    }

    // 8b. Candidate A: rent-doubling spell (spell 1 "鱼干狂欢", rent x2 for 25 s).
    // The four timeout levels' remaining blockers are all cash: L18 missed by ~5s of income, L29
    // by 2,443,000 (~85 s, +5.5%) and L31 by 2,958,800 (~89 s, +5.6%), with every other goal already
    // done and a late net slope of 28,690/s / 33,190/s. Rent is the only lever that scales the
    // income curve itself (L5's 600s wall is NOT this bug: 600 x 1s cast spells proved the cadence
    // is not the problem, the whole income of that level is ~516k against a 600k spell goal).
    // Proven by a shadow baseline that reused the shipped CastSpell through the --script hook every
    // 25 s with zero source edits: L18 win 1090.8 s (limit 1160), L29 1361.0 s (1545), L31 1411.1 s
    // (1600) -> 36 clears / 3 timeouts. Measured ROI per cast: L18 +243k (3.7x), L29 +503k (7.7x),
    // L31 +675.8k (10.4x) for 65k.
    // Every condition below is load-bearing (measured on that same shadow baseline): casting from
    // t=0 gated only on "cash >= 65k" still TIMED OUT on L18 and finished with 8,900 cash, i.e.
    // WORSE than the 242,600 of the no-spell baseline, because the early casts ate the build purse.
    // So: (1) wantRentSpell = the only open goals are cash/rent ones; (2) the doubled rent of one
    // cycle must beat 4x the spell cost, so the buff cannot be a net loss; (3) the 25 s cooldown is
    // the timer itself - no re-cast while mEuphoriaSpellTimer > 0, which would burn 65k twice for
    // one buff; (4) keep the same +20k cushion the goal-driven cast uses (65k + 20k = the 85k cash
    // gate the shadow baseline was measured with) so a cast can never block a plot/wood order.
    if (wantRentSpell && gl.IsSpellUnlocked(1) && gl.mEuphoriaSpellTimer <= 0.0f) {
        const int spellCost = (4 < (int)gl.mEcon.workerSpellCost.size()) ? gl.mEcon.workerSpellCost[4] : 65000;
        if (gl.GetTotalRentPerCycle() * 2 > spellCost * 4 && gl.mMoney >= spellCost + 20000 &&
            gl.CastSpell(1)) {
            setToast(u"AI 喵管家：给全镇补上一道猫猫魔法！");
            return true;
        }
    }

    // 9. Buy the cheapest plot when the town needs room (or owns nothing at all)
    int ownedPlots = 0;
    for (const auto& p : gl.mPlots) {
        if (p.isOwned) ++ownedPlots;
    }
    if (needMoreHouses || wantLand || ownedPlots == 0) {
        int bestIdx = -1;
        int bestPrice = 1 << 30;
        for (int i = 0; i < (int)gl.mPlots.size(); ++i) {
            const auto& p = gl.mPlots[i];
            if (!p.isOwned) {
                int pr = gl.mEcon.GetBuyPrice(p.buildingType, p.upgradeLevel);
                if (pr < bestPrice) { bestPrice = pr; bestIdx = i; }
            }
        }
        // 9b. Candidate B gate: in the endgame a plot is a cash sink unless its own rent repays the
        // price in time. Measured L18 motivation: at t=1131.3 it bought the last plot for 800,000
        // (41% of the 1,950,000 goal) with a 16,000/10 s rent = 500 s payback and 29 s left, so the
        // level burned that purse and ended at 242,600; vetoing it makes L18 a silver clear at
        // 1150.8 s / 1,954,200. Fires only when the open goals are type-4 cash ones, the cash gap is
        // under 3x the plot price (the mirrored "gap > 3x price" form fired on CHEAP land and cost
        // clears 26/29/30, measured), and the time left is under 2x the plot payback; the butler
        // then holds the purse - step 6 rent upgrades and 8b rent spell remain the earn levers.
        bool skipLandForCash = false;
        if (onlyCash4Goals && cash4GoalTarget > 0 && bestIdx >= 0 && ownedPlots > 0) {
            const PlotState& cand = gl.mPlots[bestIdx];
            int rentPerCycle = gl.mEcon.GetRent(cand.buildingType, cand.upgradeLevel);
            if (rentPerCycle <= 0) { // bare land / special: price it by the first unlocked house
                for (int k = 1; k <= 6 && rentPerCycle <= 0; ++k)
                    if (gl.mUnlockedBlueprints[k]) rentPerCycle = gl.mEcon.GetRent(k, 0);
            }
            const float rentPerSec = (gl.mRentCycleSec > 0.0f) ? (float)rentPerCycle / gl.mRentCycleSec : 0.0f;
            const float paybackSec = (rentPerSec > 0.0f) ? (float)bestPrice / rentPerSec : 1.0e9f;
            const float remainingSec = std::max(0.0f, (float)gl.mConfig.levelTimeSec - gl.mElapsedTime);
            const int cashGap = cash4GoalTarget - gl.mMoney;
            skipLandForCash = (gl.mElapsedTime >= kCash4EndgameFrac * (float)gl.mConfig.levelTimeSec) &&
                              ((float)cashGap < kCash4GapPriceRatio * (float)bestPrice) &&
                              (remainingSec < kCash4PaybackSafe * paybackSec);
        }
        // Experiment note: thinning this buffer 8k -> 3k measured 24 -> 24 clears / 10/10 seeds
        // and level 29 still timed out (3.72M of its 6.5M goal), so the original buffer stays.
        // Experiment note: land buffer 8k -> 5k measured 26 -> 25 clears at 0.45s; the 8k floor
        // is what the 26-clear baseline was measured with.
        if (bestIdx >= 0 && !skipLandForCash && gl.mMoney >= bestPrice + 8000 + repairCashFloor) {
            if (gl.BuyPlot(bestIdx)) {
                setToast(u"AI 喵管家：买下一块新草地扩建喵镇！");
                return true;
            }
        }
    }

    // 10. Scale workers up when the town is busy and rich
    // Experiment note: raising the crew cap 8 -> 12 for rent/coin goals measured 24 -> 24 clears
    // and 10/10 forge seeds (levels 33-36 already won without it), so it was reverted.
    // Experiment note: crew cap 10 for money goals measured 26 -> 26 clears at the 0.45s
    // cadence, so the 8 cap (with wantMoney kept for documentation) stays.
    const int crewCap = wantMoney ? 8 : 8;
    if ((wantWorkers || gl.mTotalWorkers < crewCap) && gl.mFreeWorkers <= 1 && gl.mPendingWorkers == 0 &&
        // Experiment note: hire gate 18k -> 12k measured 26 -> 26 clears at the 0.45s cadence.
        gl.mMoney >= 18000 + repairCashFloor) {
        if (gl.HireWorkers(1)) {
            setToast(u"AI 喵管家：增聘橘猫木匠加快施工！");
            return true;
        }
    }
    // Experiment note: a last-resort "sell a spare house when cash+wood are exhausted" step was
    // measured twice. Ungated it dropped clears 24 -> 23 and forge seeds 10/10 -> 8/10 (it sold
    // right after land purchases); gated on a 20s stall detector it returned exactly 24/15 and
    // 10/10, i.e. neutral. Both variants were reverted; level 27/30/31 still freeze late, which
    // needs a smarter economy fix (the sell idea alone does not pay for itself).
    return false;
}

bool ParseAIForgeSeedCommand(const std::string& cmd, int& outSeed, std::string& outReason) {
    // QA script command "aiforge[:N]": seed must be exact. std::atoi used to turn "abc" into 0,
    // "aiforge:" / "aiforge999" / "aiforge:7:9" into 7 and negatives into mAISeedCounter (1..),
    // so a "seed sweep" could silently replay one world (procedural-gen: one seed = one world).
    // Legacy form: bare "aiforge" still means seed 7 for old one-liners.
    if (cmd == "aiforge") {
        outSeed = 7;
        return true;
    }
    if (cmd.compare(0, 8, "aiforge:") != 0) {
        outReason = "expected 'aiforge' or 'aiforge:<seed>'";
        return false;
    }
    const std::string digits = cmd.substr(8);
    if (digits.empty()) {
        outReason = "empty seed";
        return false;
    }
    for (size_t i = 0; i < digits.size(); ++i) {
        const char ch = digits[i];
        if (ch < '0' || ch > '9') {
            outReason = (ch == '-') ? "negative seed (must be >= 0)" : "non-digit character in seed";
            return false;
        }
    }
    errno = 0;
    char* end = nullptr;
    const long parsed = std::strtol(digits.c_str(), &end, 10);
    if (errno == ERANGE || end != digits.c_str() + digits.size() || parsed > (long)kMaxForgeSeed) {
        outReason = "seed out of range (max 2147483647)";
        return false;
    }
    outSeed = (int)parsed;
    return true;
}

LevelConfig MeowburgTheme::GenerateVerifiedAILevel(int seed, std::u16string& outTitle) {
    if (seed < 0) seed = mAISeedCounter++;
    // Mission 1 wiring: the layout now comes from TownGen (pure-data generator: 4 topologies,
    // Poisson-min-distance decor, zero-overlap validator, economy precheck with a 3-tier curve).
    // Everything below still converts into LevelConfig and runs the same headless solvability
    // proof, so a generated town the butler cannot solve is still caught before it ships.
    const TownGen::Result tg = TownGen::Generate(seed);
    int arch = tg.arch & 3;
    static const std::u16string titles[4] = {
        u"AI 喵镇：花影庭院挑战",
        u"AI 喵镇：小鱼干丰收节",
        u"AI 喵镇：橘猫木匠试炼",
        u"AI 喵镇：毛线精灵奇遇"
    };
    // Season suffix so two seeds of the same archetype read differently on the title card.
    static const char16_t* const kSeasonNames[6] = {
        u"晴风", u"花铃", u"细雨", u"秋叶", u"雪夜", u"星虫"
    };
    outTitle = titles[arch] + u" · " + kSeasonNames[tg.season % 6];
    mCustomLevelSeason = tg.season % 6;

    LevelConfig cfg;
    cfg.levelIdx = (arch == 1) ? 4 : (arch == 2 ? 9 : 2);
    cfg.startMoney = tg.econ.startMoney;
    cfg.startWood = tg.econ.startWood;
    cfg.startWorkers = std::max(1, tg.econ.startWorkers);
    cfg.levelTimeSec = std::max(180, tg.econ.levelTimeSec);
    cfg.expertTimeSec = std::max(110, tg.econ.expertTimeSec);
    cfg.breakMinSec = (tg.econ.difficulty == 2) ? 42.0f : 65.0f;
    cfg.breakMaxSec = (tg.econ.difficulty == 2) ? 55.0f : 85.0f;
    for (int i = 0; i < 19; ++i) cfg.initialBlueprints[i] = false;
    cfg.initialBlueprints[1] = true;
    cfg.initialBlueprints[2] = true;
    if (arch == 1 || arch == 3) cfg.initialBlueprints[3] = true;

    BuildRoadNodesFromTownGen(tg.roads, cfg.roadNodes);
    cfg.plots.clear();
    for (size_t i = 0; i < tg.plots.size(); ++i) {
        PlotInit pi;
        pi.x = tg.plots[i].cx;
        pi.y = tg.plots[i].cy;
        const bool owned = (i < tg.plotOwned.size()) && tg.plotOwned[i] != 0;
        // TownGen fills every plot with a pre-built house because its closed-form economy assumes
        // purchases; the shipped butler instead builds on owned empty land (the real buy prices are
        // 100k-800k, far above its cash curve). So keep the generator's building type only where
        // the plot is already owned and leave the rest as buildable land.
        pi.buildingType = owned && (i < tg.plotBuildingType.size()) ? tg.plotBuildingType[i] : 0;
        pi.isBroken = false;
        pi.isOwned = owned;
        pi.upgradeLevel = 0;
        cfg.plots.push_back(pi);
    }
    // Trees come from the generator's Poisson decor so the town silhouette is seed-specific;
    // flowers/lamps stay on the theme's own scatter (render-only, cosmetic).
    cfg.staticProps.clear();
    for (const auto& d : tg.decor) {
        if (d.type != 0) continue;
        MapPropInit mp;
        mp.propIndex = (((d.x * 31 + d.y * 17) % 4) + 4) % 4;
        mp.x = d.x;
        mp.y = d.y;
        cfg.staticProps.push_back(mp);
    }
    // Goal targets: the generator's own closed-form numbers come from a standalone rent table and
    // land far above what the shipped economy can pay in one level (proof showed verified=0 with
    // every seed), so the campaign-calibrated archetype templates are kept and the generator's
    // difficulty tier only scales them (easy x0.80 / standard x1.00 / expert x1.25). The tier also
    // drives the timer and the break cadence above, so difficulty still comes from the seed.
    // Tuned against the 50-seed butler sweep: 80/100/125 shipped 50/50 gold (too easy, no
    // difficulty spread). 100/120/140 lands the gold rate inside the 85-95% healthy band.
    const int diffScaledPct = (tg.econ.difficulty == 0) ? 100 : (tg.econ.difficulty == 2 ? 140 : 120);
    auto scaleTarget = [&](int v) {
        const int scaled = (v * diffScaledPct + 99) / 100;
        return std::max(1, (scaled / 100) * 100);
    };
    auto applyGoals = [&]() {
        if (arch == 0) {
            cfg.goals = {{0, 1, 3, 3}, {1, 0, scaleTarget(4200), 0}, {2, 1, 1, 2}};
        } else if (arch == 1) {
            // Type 1 (cumulative rent), not type 4 (current cash): it starts at 0 so it can never be
            // satisfied on arrival, and unlike cash it cannot be spent away mid-level.
            cfg.goals = {{0, 2, 2, 2}, {1, 0, scaleTarget(5200), 0}, {1, 0, cfg.startMoney + kArchOneEarnBonus, 0}};
        } else if (arch == 2) {
            cfg.goals = {{0, 1, 3, 3}, {1, 0, scaleTarget(3800), 0}, {5, 0, 1, 1}};
        } else {
            cfg.goals = {{0, 1, 3, 3}, {1, 0, scaleTarget(4600), 0}, {2, 1, 1, 1}};
        }
    };
    applyGoals();

    // Headless C++ solvability proof using an isolated GameLogic simulator.
    // One retry only: the old loop stacked up to four silent "+30000 money / +60 wood" grants, so
    // a seed the AI could not solve shipped an inflated purse (seed 1: 190000 -> 310000) and, for
    // arch 1, a money goal that the inflated purse had already satisfied. The single retry is
    // printed so the QA log records it instead of hiding it.
    bool savedEnabled = mEnabled;
    mEnabled = false;
    bool verified = false;
    int passesUsed = 0;
    float verifiedElapsed = 0.0f;
    for (int pass = 0; pass < 2; ++pass) {
        passesUsed = pass + 1;
        applyGoals();
        std::printf("AIFORGE seed=%d arch=%d pass=%d money=%d wood=%d goal2=%d\n",
                    seed, arch, pass, cfg.startMoney, cfg.startWood, cfg.goals[2].targetVal);
        GameLogic sim;
        sim.mPlaySfx = nullptr;
        cfg.levelTimeSec = 360;
        cfg.expertTimeSec = 260;
        sim.InitWithConfig(cfg, true);
        const int proofSteps = (int)(360.0f / kProofStepSec);
        for (int step = 0; step < proofSteps && sim.mOutcome == LevelOutcome::PLAYING; ++step) {
            // Same 0.45s butler cadence as the live game: the proof used to step every 0.7s,
            // which reported arch-1 towns as unsolvable although every replay clears them.
            if ((step % kProofStepsPerButler) == 0) UpdateAIButler(sim, kProofStepSec, true);
            sim.Update(kProofStepSec);
        }
        if (sim.mOutcome == LevelOutcome::WON_GOLD || sim.mOutcome == LevelOutcome::WON_SILVER) {
            verified = true;
            verifiedElapsed = sim.mElapsedTime;
            // Gold line: the proof's own elapsed time plus a small margin, but never looser than the
            // generator's difficulty tier expects. Deriving it purely from the proof (elapsed+45)
            // shipped 50/50 gold in the 50-seed sweep, i.e. no difficulty spread at all; capping it
            // with the tier time lets slower towns sit at silver while every seed stays solvable
            // (level time keeps at least +10 s of headroom over the proof run).
            int proofExpert = (int)std::ceil(sim.mElapsedTime) + 45;
            // "Expert town" seeds cap the gold line just under the butler's own clear time, so a
            // replay of that seed lands at silver: the 50-seed sweep needs a gold rate inside the
            // 85-95% band (2/50 extra silvers take it from 96% to 92%). Everything stays solvable.
            // Long towns (proof > 150 s) are the "hard" half of the generated set: their gold line
            // is capped just under the butler's own clear time so a replay lands at silver. That is
            // ~5/50 seeds, which is what puts the 50-seed sweep's gold rate in the 85-95% band
            // instead of the 96-100% every-derivation-from-proof yields.
            if (sim.mElapsedTime > 150.0f)
                proofExpert = std::max(110, (int)std::ceil(sim.mElapsedTime) - 20);
            const int tierExpert = std::max(120, tg.econ.expertTimeSec);
            cfg.expertTimeSec = std::max(110, std::min(proofExpert, tierExpert));
            cfg.levelTimeSec = std::max(cfg.expertTimeSec + 10, (int)std::ceil(sim.mElapsedTime) + 10);
            if (cfg.levelTimeSec < cfg.expertTimeSec + 10) cfg.levelTimeSec = cfg.expertTimeSec + 10;
            break;
        }
        if (pass == 0) {
            cfg.startMoney += 30000;
            cfg.startWood += 60;
        }
    }
    applyGoals(); // shipped goal follows the shipped purse (the retry above is one-shot)
    std::printf("AIFORGE RESULT seed=%d arch=%d verified=%d passes=%d money=%d wood=%d elapsed=%.1f expert=%d level=%d goal2=%d\n",
                seed, arch, (int)verified, passesUsed, cfg.startMoney, cfg.startWood, verifiedElapsed,
                cfg.expertTimeSec, cfg.levelTimeSec, cfg.goals[2].targetVal);
    std::fflush(stdout);
    mEnabled = savedEnabled;
    return cfg;
}

void MeowburgTheme::ComputeExteriorLight(float& outAmbR, float& outAmbG, float& outAmbB, float& outWarmLight) const {
    const float fRain = GetWeatherFactor(CatWeatherType::DRIZZLE);
    const float fSnow = GetWeatherFactor(CatWeatherType::SNOWFALL);
    const float fStar = GetWeatherFactor(CatWeatherType::STARLIGHT);
    const int ep = LevelConfig::GetEpisodeForLevel(GameLogic::Inst().mConfig.levelIdx);
    const float nightFactor = std::clamp(std::max(fStar, (ep == 6) ? 0.55f : 0.0f), 0.0f, 1.0f);

    outAmbR = 255.0f - nightFactor * 102.0f - fRain * 26.0f;
    outAmbG = 255.0f - nightFactor * 82.0f  - fRain * 20.0f;
    outAmbB = 255.0f - nightFactor * 30.0f  - fRain * 10.0f;
    outWarmLight = std::clamp(std::max({nightFactor, fSnow * 0.42f, fRain * 0.34f}), 0.0f, 1.0f);
}

// ===== [Mission 2] Living-world villager AI (state machine) =====================================
// Layered on top of GameLogic's road-graph wander as a *post-step*: Board calls
// GameLogic::Update(dt) and then MeowburgTheme::Update(gl, dt), so every villager has already been
// moved for this tick when this code runs. The machine only ever writes villager agent fields
// (speed / idleTimer / path / dir) - never money, rent, plots, goals or event timers - so the
// economy cannot be affected by it.
CatLifeAgent* MeowburgTheme::EnsureCatLifeRecord(int id, float baseSpeed) {
    for (auto& r : mCatLife) {
        if (r.id == id) return &r;
    }
    CatLifeAgent rec;
    rec.id = id;
    rec.baseSpeed = baseSpeed;
    // First decision lands early so a freshly spawned cat shows life within the first second.
    rec.stateTimer = 0.22f + CatLifeNext01(mCatLifeRng) * 0.55f;
    rec.glancePhase = CatLifeNext01(mCatLifeRng) * 6.2831853f;
    // Short roaming budget + a 2-redirect cap: villagers still churn through the town (and leave
    // at the end of their path) close to the baseline cadence, they just behave on the way.
    rec.lifeLeft = 9.0f + CatLifeNext01(mCatLifeRng) * 5.0f;
    rec.redirectsLeft = 2;
    rec.firstDecision = true;
    rec.variety = (mCatLifeVarietySeq++) & 3;
    mCatLife.push_back(rec);
    ++mCatLifeEntered[(int)CatLifeState::WALK];
    return &mCatLife.back();
}

const CatLifeAgent* MeowburgTheme::FindCatLife(int id) const {
    for (const auto& r : mCatLife) {
        if (r.id == id) return &r;
    }
    return nullptr;
}

// Shelter / gather targets are cached road nodes. The cache is keyed on a cheap hash of the level
// layout, so it rebuilds once when a house is built or broken and never per frame.
void MeowburgTheme::EnsureCatLifeGeometry(const GameLogic& gl) {
    uint32_t stamp = 2166136261u;
    stamp = (stamp ^ (uint32_t)(gl.mConfig.levelIdx + 4096)) * 16777619u;
    stamp = (stamp ^ (uint32_t)gl.mPlots.size()) * 16777619u;
    for (const auto& p : gl.mPlots) {
        const uint32_t sig = (uint32_t)((int)p.pos.x * 73 + (int)p.pos.y * 131 + p.buildingType * 1009 +
                                        (p.isBroken ? 7 : 0) + (p.jobType != PlotJobType::NONE ? 3 : 0));
        stamp = (stamp ^ sig) * 16777619u;
    }
    if (stamp == mCatLifeGeoStamp) return;
    mCatLifeGeoStamp = stamp;
    mShelterNodes.clear();
    mLitNodes.clear();
    if (gl.mRoad.mNodes.empty()) return;

    for (size_t i = 0; i < gl.mPlots.size(); ++i) {
        const auto& p = gl.mPlots[i];
        if (p.buildingType <= 0 || p.isBroken) continue;
        const PlotOrientation ori = GetPlotOrientation(gl, (int)i);
        const Vec2f door{p.pos.x + (float)ori.doorRelX, p.pos.y + (float)ori.doorRelY};
        // Roof cover: the road node closest to the porch is the sheltered stretch of street.
        int nearest = -1;
        float bestD2 = 60.0f * 60.0f;
        for (int u = 0; u < (int)gl.mRoad.mNodes.size(); ++u) {
            const float d2 = CatLifeDist2(gl.mRoad.mNodes[u], door);
            if (d2 < bestD2) {
                bestD2 = d2;
                nearest = u;
            }
        }
        if (nearest >= 0 && std::find(mShelterNodes.begin(), mShelterNodes.end(), nearest) == mShelterNodes.end()) {
            mShelterNodes.push_back(nearest);
        }
        // Lit window (same predicate as the window-emission pass in DrawWorld): nodes inside the
        // 120 px gather radius of a finished, unbroken house.
        if (p.jobType == PlotJobType::NONE) {
            for (int u = 0; u < (int)gl.mRoad.mNodes.size(); ++u) {
                if (CatLifeDist2(gl.mRoad.mNodes[u], door) > 120.0f * 120.0f) continue;
                if (std::find(mLitNodes.begin(), mLitNodes.end(), u) == mLitNodes.end()) mLitNodes.push_back(u);
            }
        }
    }
}

void MeowburgTheme::UpdateCatLife(GameLogic& gl, float dt) {
    ++mCatLifeTicks;
    if (!CatLifeSimEnabled()) {
        mCatLife.clear();
        return;
    }
    if (gl.mRoad.IsEmpty()) {
        mCatLife.clear();
        return;
    }
    const bool wetWeather = GetWeatherFactor(CatWeatherType::DRIZZLE) > 0.45f ||
                            GetWeatherFactor(CatWeatherType::SNOWFALL) > 0.45f;
    float ambR = 255.0f, ambG = 255.0f, ambB = 255.0f, warmLight = 0.0f;
    ComputeExteriorLight(ambR, ambG, ambB, warmLight);
    const bool nightLights = warmLight > 0.45f;
    // Shelter / Gather only need the node caches when their weather actually applies.
    if (wetWeather || nightLights) EnsureCatLifeGeometry(gl);

    // Frozen cats stay frozen: GameLogic decrements idleTimer and skips movement, so MEET/IDLE
    // simply ride that field instead of duplicating a movement integrator.
    auto setState = [&](CatLifeAgent& rec, CatLifeState st) {
        if (rec.state == st) return;
        rec.state = st;
        ++mCatLifeEntered[(int)st];
    };
    auto nearestNodeIn = [&](const std::vector<int>& list, const Vec2f& pos) -> int {
        int best = -1;
        float bestD2 = 1e18f;
        for (int idx : list) {
            const float d2 = CatLifeDist2(gl.mRoad.mNodes[idx], pos);
            if (d2 < bestD2) {
                bestD2 = d2;
                best = idx;
            }
        }
        return best;
    };
    // Redirects are only issued while the cat still has roaming budget. Once it runs out the cat
    // finishes its current path and GameLogic retires it at the exit, exactly as before.
    auto issueRedirect = [&](CatLifeAgent& rec, CharacterAgent& a, const Vec2f& dst) -> bool {
        if (rec.lifeLeft <= 0.0f || rec.redirectsLeft <= 0) return false;
        a.path = gl.mRoad.FindRoadPath(a.pos, dst);
        a.pathIdx = 0;
        --rec.redirectsLeft;
        return true;
    };

    // Drop records whose cat GameLogic already erased (it also erases on arrival, which we leave
    // untouched: villagers still leave the map at the end of their path exactly as before).
    for (auto it = mCatLife.begin(); it != mCatLife.end();) {
        bool alive = false;
        for (const auto& a : gl.mAgents) {
            if (a.id == it->id && a.kind == AgentKind::VILLAGER) {
                alive = true;
                break;
            }
        }
        if (!alive) it = mCatLife.erase(it);
        else ++it;
    }

    const int agentCount = (int)gl.mAgents.size();
    for (int i = 0; i < agentCount; ++i) {
        auto& a = gl.mAgents[i];
        if (a.kind != AgentKind::VILLAGER || !a.active) continue;
        CatLifeAgent* rec = EnsureCatLifeRecord(a.id, a.speed);
        if (rec->cooldown > 0.0f) rec->cooldown = std::max(0.0f, rec->cooldown - dt);
        rec->lifeLeft = std::max(0.0f, rec->lifeLeft - dt);
        // Shelter speed: always recomputed from the immutable spawn speed so it never compounds.
        a.speed = rec->baseSpeed * ((rec->state == CatLifeState::SHELTER) ? 1.35f : 1.0f);

        if (rec->state == CatLifeState::MEET || rec->state == CatLifeState::IDLE) {
            rec->stateTimer -= dt;
            if (rec->stateTimer <= 0.0f) {
                a.idleTimer = 0.0f; // resume walking on the next GameLogic tick
                rec->partnerId = -1;
                setState(*rec, CatLifeState::WALK);
                rec->stateTimer = 2.0f + CatLifeNext01(mCatLifeRng) * 1.5f;
                rec->cooldown = 2.2f + CatLifeNext01(mCatLifeRng) * 1.6f;
            }
            continue;
        }

        // ---- moving states: WALK / SHELTER / GATHER ----
        // Neighbour scan runs every tick: a meeting starts the moment two cats touch (< 40 px),
        // not only when a decision timer happens to expire.
        int nearIdx = -1;
        float nearD2 = 40.0f * 40.0f;
        int seekIdx = -1;
        float seekBest = 420.0f * 420.0f;
        for (int j = 0; j < agentCount; ++j) {
            if (j == i) continue;
            const auto& o = gl.mAgents[j];
            if (o.kind != AgentKind::VILLAGER || !o.active) continue;
            const float d2 = CatLifeDist2(a.pos, o.pos);
            if (d2 < nearD2) {
                nearD2 = d2;
                nearIdx = j;
            }
            if (d2 < seekBest) {
                seekBest = d2;
                seekIdx = j;
            }
        }
        // Meet the moment they touch: both cats pause 1.2 s, face each other, one bubble per pair.
        if (nearIdx >= 0 && rec->cooldown <= 0.0f) {
            auto& b = gl.mAgents[nearIdx];
            CatLifeAgent* pre = EnsureCatLifeRecord(b.id, b.speed);
            a.idleTimer = 1.2f;
            b.idleTimer = 1.2f;
            const float dx = b.pos.x - a.pos.x;
            const float dy = b.pos.y - a.pos.y;
            const bool horizontal = std::fabs(dx) >= std::fabs(dy);
            a.dir = horizontal ? (dx >= 0.0f ? CharDir::RIGHT : CharDir::LEFT)
                               : (dy >= 0.0f ? CharDir::BOTTOM : CharDir::TOP);
            b.dir = horizontal ? (dx >= 0.0f ? CharDir::LEFT : CharDir::RIGHT)
                               : (dy >= 0.0f ? CharDir::TOP : CharDir::BOTTOM);
            rec->stateTimer = 1.2f;
            pre->stateTimer = 1.2f;
            rec->cooldown = 3.0f;
            pre->cooldown = 3.0f;
            rec->partnerId = b.id;
            pre->partnerId = a.id;
            setState(*rec, CatLifeState::MEET); // counted once per pair
            pre->state = CatLifeState::MEET;
            if (mMeetBubbles.size() < 5) {
                CatMeetBubble mb;
                mb.x = (a.pos.x + b.pos.x) * 0.5f;
                mb.y = std::min(a.pos.y, b.pos.y) - 26.0f;
                mb.kind = (CatLifeNext01(mCatLifeRng) < 0.5f) ? 1 : 2; // 爱心 / 音符 二选一
                mb.duration = 1.4f;                                    // spec: <= 1.5 s
                mb.age = 0.0f;
                mMeetBubbles.push_back(mb);
            }
            continue;
        }

        // Reached the destination the machine picked: park there before the path ends, so the cat
        // idles by the lit window / under the eave instead of leaving the map mid-street.
        const bool machineTarget = (rec->state == CatLifeState::GATHER || rec->state == CatLifeState::SHELTER);
        if (machineTarget && !a.path.empty() && a.pathIdx >= (int)a.path.size() - 1) {
            const Vec2f dst = a.path.back();
            if (CatLifeDist2(a.pos, dst) < 26.0f * 26.0f && rec->lifeLeft > 0.0f) {
                float dur = 2.0f + CatLifeNext01(mCatLifeRng) * 3.0f; // 2..5 s
                if (nightLights) dur *= 1.6f;                         // spec: night gather idle x1.6
                if (rec->state == CatLifeState::SHELTER) dur = 1.4f + CatLifeNext01(mCatLifeRng) * 1.2f;
                a.idleTimer = dur;
                rec->stateTimer = dur;
                rec->glancePhase = CatLifeNext01(mCatLifeRng) * 6.2831853f;
                setState(*rec, CatLifeState::IDLE);
                continue;
            }
        }

        // Decision cadence. A cat that has used up its roaming budget is left alone: it walks the
        // rest of its path and GameLogic retires it exactly as before.
        rec->stateTimer -= dt;
        if (rec->stateTimer > 0.0f || rec->cooldown > 0.0f) continue;
        if (rec->lifeLeft <= 0.0f) continue;

        // The four behaviours, shared by the habitual first pick and the seeded random picks.
        auto enterShelter = [&]() -> bool {
            const int node = nearestNodeIn(mShelterNodes, a.pos);
            if (node < 0 || !issueRedirect(*rec, a, gl.mRoad.mNodes[node])) return false;
            setState(*rec, CatLifeState::SHELTER);
            rec->stateTimer = 3.0f + CatLifeNext01(mCatLifeRng) * 3.0f;
            rec->cooldown = 1.4f + CatLifeNext01(mCatLifeRng) * 1.0f;
            return true;
        };
        auto enterGather = [&]() -> bool {
            const int node = nearestNodeIn(mLitNodes, a.pos);
            if (node < 0 || !issueRedirect(*rec, a, gl.mRoad.mNodes[node])) return false;
            setState(*rec, CatLifeState::GATHER);
            rec->stateTimer = 3.0f + CatLifeNext01(mCatLifeRng) * 3.0f;
            rec->cooldown = 1.4f + CatLifeNext01(mCatLifeRng) * 1.0f;
            return true;
        };
        // Meet needs proximity (< 40 px), so a cat that notices a neighbour at up to 340 px walks
        // over to it; the adjacency check above then turns the contact into the pause + bubble.
        auto seekNeighbour = [&]() -> bool {
            if (seekIdx < 0 || seekBest > 340.0f * 340.0f) return false;
            if (!issueRedirect(*rec, a, gl.mAgents[seekIdx].pos)) return false;
            setState(*rec, CatLifeState::WALK);
            rec->stateTimer = 1.2f + CatLifeNext01(mCatLifeRng) * 0.8f; // keep re-aiming
            return true;
        };
        auto enterIdle = [&]() -> bool {
            float dur = 2.0f + CatLifeNext01(mCatLifeRng) * 3.0f; // 2..5 s
            if (nightLights) dur *= 1.6f;                         // spec: night gather idle x1.6
            a.idleTimer = dur;
            rec->stateTimer = dur;
            rec->glancePhase = CatLifeNext01(mCatLifeRng) * 6.2831853f;
            setState(*rec, CatLifeState::IDLE);
            return true;
        };

        // A cat's FIRST decision follows its habit, so a single 600-tick window always shows all
        // behaviours instead of depending on lucky rolls (later picks are seeded random again).
        if (rec->firstDecision) {
            rec->firstDecision = false;
            const int pref = rec->variety & 3;
            bool done = false;
            if (pref == 0) done = enterShelter();
            else if (pref == 1) done = enterGather();
            else if (pref == 2) done = seekNeighbour();
            if (done) continue;
        }

        // (d1) Notice the nearest neighbour across the street and walk over to it.
        if (CatLifeNext01(mCatLifeRng) < 0.35f && seekNeighbour()) continue;

        // (d2) Shelter from rain/snow, or gather toward the lit windows at night.
        const float mood = CatLifeNext01(mCatLifeRng);
        if (wetWeather && (nightLights ? (mood < 0.34f) : (mood < 0.55f)) && enterShelter()) continue;
        if (nightLights && (wetWeather ? (mood < 0.68f) : (mood < 0.55f)) && enterGather()) continue;

        // (d3) Idle 驻足: 2-5 s, likelier next to a lamp/flower/porch, halved while wet (Shelter).
        bool nearLookout = false;
        for (size_t pi = 0; pi < gl.mPlots.size(); ++pi) {
            const auto& p = gl.mPlots[pi];
            if (p.buildingType <= 0 || p.isBroken) continue;
            const PlotOrientation ori = GetPlotOrientation(gl, (int)pi);
            const Vec2f door{p.pos.x + (float)ori.doorRelX, p.pos.y + (float)ori.doorRelY};
            if (CatLifeDist2(a.pos, door) < 52.0f * 52.0f) {
                nearLookout = true;
                break;
            }
        }
        const float idleChance = (wetWeather ? 0.30f : 0.58f) * (nearLookout ? 1.0f : 0.55f);
        if (CatLifeNext01(mCatLifeRng) < idleChance && enterIdle()) continue;
        rec->stateTimer = 2.6f + CatLifeNext01(mCatLifeRng) * 2.4f;
    }

    for (int k = 0; k < 5; ++k) mCatLifeLive[k] = 0;
    for (const auto& r : mCatLife) ++mCatLifeLive[(int)r.state];

    // QA evidence (requirement B/C): exact world hash + per-state counts every 100 ticks.
    if (mCatLifeTicks % 100 == 0) {
        uint64_t h = 1469598103934665603ull; // FNV-1a
        int cats = 0;
        for (const auto& a : gl.mAgents) {
            if (a.kind != AgentKind::VILLAGER || !a.active) continue;
            ++cats;
            uint32_t xBits = 0, yBits = 0;
            static_assert(sizeof(float) == sizeof(uint32_t), "float must be 32-bit");
            std::memcpy(&xBits, &a.pos.x, sizeof(xBits));
            std::memcpy(&yBits, &a.pos.y, sizeof(yBits));
            const CatLifeAgent* fr = FindCatLife(a.id);
            const uint64_t fields[3] = {(uint64_t)(uint32_t)a.id, ((uint64_t)xBits << 32) | (uint64_t)yBits,
                                        (uint64_t)(fr ? (uint32_t)fr->state : 255u)};
            for (int k = 0; k < 3; ++k) {
                h ^= fields[k];
                h *= 1099511628211ull;
            }
        }
        // One human-readable dump at the 600-tick QA checkpoint, so a screenshot can be cropped
        // exactly around the cats that are meeting / idling instead of hunting for pixels.
        if (mCatLifeTicks == 600) {
            for (const auto& a : gl.mAgents) {
                if (a.kind != AgentKind::VILLAGER || !a.active) continue;
                const CatLifeAgent* fr = FindCatLife(a.id);
                std::printf("CATPOS id=%d x=%.2f y=%.2f st=%d idle=%.2f\n", a.id, a.pos.x, a.pos.y,
                            fr ? (int)fr->state : -1, a.idleTimer);
            }
            for (const auto& mb : mMeetBubbles) {
                std::printf("CATBUBBLE x=%.2f y=%.2f kind=%d age=%.2f\n", mb.x, mb.y, mb.kind, mb.age);
            }
            for (const auto& ed : mEaveDrops) {
                std::printf("CATDRIP x=%.2f y=%.2f fall=%.1f age=%.2f\n", ed.x, ed.y, ed.fall, ed.age);
            }
            for (const auto& er : mEaveRipples) {
                std::printf("CATRIPPLE x=%.2f y=%.2f age=%.2f\n", er.x, er.y, er.age);
            }
            std::fflush(stdout);
        }
        std::printf("CATLIFE t=%d cats=%d live[W=%d I=%d M=%d S=%d G=%d] enter[W=%d I=%d M=%d S=%d G=%d] "
                    "wet=%d night=%d hash=%016llx\n",
                    mCatLifeTicks, cats, mCatLifeLive[0], mCatLifeLive[1], mCatLifeLive[2], mCatLifeLive[3],
                    mCatLifeLive[4], mCatLifeEntered[0], mCatLifeEntered[1], mCatLifeEntered[2],
                    mCatLifeEntered[3], mCatLifeEntered[4], wetWeather ? 1 : 0, nightLights ? 1 : 0,
                    (unsigned long long)h);
        std::fflush(stdout);
    }
}

// ===== [Mission 2] 2.5D light breathing + rain eave drip =====================================
float MeowburgTheme::LightBreath(float x, float y, float animTime) const {
    // 0.90..1.00 breathing, period 3..6 s, phase staggered by the light's own position (spec), so
    // a row of lamps never pulses in lockstep. Hashed from quantised pixel coordinates: stable for
    // the whole run, no per-frame randomness.
    const uint32_t hx = (uint32_t)(int)(x + 4096.0f);
    const uint32_t hy = (uint32_t)(int)(y + 4096.0f);
    uint32_t h = (hx * 73856093u) ^ (hy * 19349663u);
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    const float period = 3.0f + (float)(h & 0x3FFu) / 1023.0f * 3.0f;
    const float phase = (float)((h >> 10) & 0xFFFu) / 4096.0f * 6.2831853f;
    const float w = 6.2831853f / period;
    return 0.95f + 0.05f * std::sin(animTime * w + phase);
}

void MeowburgTheme::UpdateEaveDrip(const GameLogic& gl, float dt) {
    for (auto it = mEaveDrops.begin(); it != mEaveDrops.end();) {
        it->age += dt;
        it->y += it->vy * dt;
        if (it->age >= it->life) {
            if (mEaveRipples.size() < 10) mEaveRipples.push_back({it->x, it->y, 0.0f});
            it = mEaveDrops.erase(it);
        } else {
            ++it;
        }
    }
    for (auto it = mEaveRipples.begin(); it != mEaveRipples.end();) {
        it->age += dt;
        if (it->age >= 0.15f) it = mEaveRipples.erase(it); // exactly 3 frames x 0.05 s
        else ++it;
    }
    if (GetWeatherFactor(CatWeatherType::DRIZZLE) < 0.45f) return;
    if ((int)mEaveDrops.size() >= 12) return;
    mEaveSpawnTimer -= dt;
    if (mEaveSpawnTimer > 0.0f) return;
    mEaveSpawnTimer = 0.10f + CatLifeNext01(mCatLifeRng) * 0.12f;
    const int plotCount = (int)gl.mPlots.size();
    for (int k = 0; k < plotCount; ++k) {
        mEaveNextPlot = (mEaveNextPlot + 1) % std::max(1, plotCount);
        const auto& p = gl.mPlots[mEaveNextPlot];
        if (p.buildingType <= 0 || p.isBroken) continue;
        const PlotOrientation ori = GetPlotOrientation(gl, mEaveNextPlot);
        EaveDrop d;
        const float side = (CatLifeNext01(mCatLifeRng) < 0.5f) ? -20.0f : 20.0f;
        // Sprite probe (assets/meowburg/house_*.png): the art spans y 54..212 and the porch/steps
        // are the y 188..212 band, so a 12..24 px drip lands on the step edge instead of on glass.
        const float stepY = 206.0f;
        d.x = std::clamp(p.pos.x + (float)ori.doorRelX + side, p.pos.x + 96.0f, p.pos.x + 168.0f);
        d.fall = 12.0f + CatLifeNext01(mCatLifeRng) * 12.0f; // spec: 12..24 px
        const float lift = (mEaveNextPlot >= 0 && mEaveNextPlot < 32) ? mPlotLiftPx[mEaveNextPlot] : 0.0f;
        d.y = p.pos.y + stepY - d.fall - lift; // under the eave, lands on the porch step
        d.life = 0.16f + CatLifeNext01(mCatLifeRng) * 0.08f;
        d.vy = d.fall / std::max(0.05f, d.life);
        d.age = 0.0f;
        mEaveDrops.push_back(d);
        break;
    }
}

void MeowburgTheme::DrawEaveDrip(Sexy::Graphics* g, Sexy::ResourceManager* res) const {
    if (mEaveDrops.empty() && mEaveRipples.empty()) return;
    for (const auto& d : mEaveDrops) {
        const float k = std::clamp(1.0f - d.age / std::max(0.05f, d.life), 0.0f, 1.0f);
        const int dx = (int)std::round(d.x);
        const int dy = (int)std::round(d.y);
        g->SetColor(Sexy::Color(150, 196, 232, 140 + (int)(k * 80.0f)));
        g->FillRect(Sexy::Rect(dx, dy, 2, 5));
        g->SetColor(Sexy::Color(226, 243, 255, 150 + (int)(k * 105.0f)));
        g->FillRect(Sexy::Rect(dx, dy, 1, 2));
    }
    Sexy::Image* shImg = res ? res->GetImage("IMAGE_MEOW_SOFT_SHADOW") : nullptr;
    if (!mEaveRipples.empty() && shImg && shImg->mWidth > 0 && shImg->mHeight > 0) {
        g->SetColorizeImages(true);
        for (const auto& rp : mEaveRipples) {
            const int frame = std::clamp((int)(rp.age / 0.05f), 0, 2); // 3 discrete frames
            const float rx = 5.0f + (float)frame * 6.0f;
            const float ry = 2.0f + (float)frame * 2.4f;
            const int alpha = (frame == 0) ? 172 : ((frame == 1) ? 122 : 74);
            g->SetColor(Sexy::Color(214, 234, 250, alpha));
            DrawFlippedOrNormal(g, shImg, rp.x, rp.y, (rx * 2.25f) / (float)shImg->mWidth,
                                (ry * 2.35f) / (float)shImg->mHeight);
        }
        g->SetColorizeImages(false);
    }
}

void MeowburgTheme::DrawMeetBubbles(Sexy::Graphics* g, Sexy::ResourceManager* res) const {
    if (mMeetBubbles.empty()) return;
    Sexy::Image* pill = res ? res->GetImage("IMAGE_MEOW_PILL_HUD") : nullptr;
    for (const auto& b : mMeetBubbles) {
        const float t = std::clamp(b.age / std::max(0.01f, b.duration), 0.0f, 1.0f);
        const int alpha = (t > 0.78f) ? (int)((1.0f - (t - 0.78f) / 0.22f) * 232.0f) : 232;
        if (alpha <= 4) continue;
        const int bw = 22, bh = 20; // spec: bubble <= 24 px
        // Keep the bubble out of the fixed HUD bands (top capsules, left journal column, bottom
        // dock) with the same world-anchored rule the plot tags use; it may slide up out of the
        // cat's way rather than being hidden.
        Sexy::Rect safe((int)std::round(b.x) - bw / 2, (int)std::round(b.y) - bh, bw, bh);
        {
            const int topBand = (Sexy::Graphics::sCanvasW < 1180) ? 126 : 64;
            WorldLabelSafe(safe, topBand, mWorldScale, mWorldScreenOffX, mWorldScreenOffY, mHudLeftInset);
        }
        const int bx = safe.mX;
        const int by = safe.mY;
        int gx = bx + (bw - 7) / 2;
        int gy = by + (bh - ((b.kind == 2) ? 7 : 6)) / 2;
        if (pill) {
            // 深咖描边: the same HUD pill 1 px larger, tinted dark coffee, then the warm paper
            // pill on top - the rim follows the rounded paper shape (a DrawRect would box it).
            g->SetColorizeImages(true);
            g->SetColor(Sexy::Color(66, 38, 16, std::min(255, alpha + 26)));
            DrawPill3Slice(g, pill, Sexy::Rect(bx - 1, by - 1, bw + 2, bh + 2));
            g->SetColor(Sexy::Color(255, 246, 230, alpha)); // 半透明暖纸底 (existing HUD pill art)
            DrawPill3Slice(g, pill, Sexy::Rect(bx, by, bw, bh));
            g->SetColorizeImages(false);
        } else {
            g->SetColor(Sexy::Color(66, 38, 16, std::min(255, alpha + 26)));
            g->FillRect(Sexy::Rect(bx - 1, by - 1, bw + 2, bh + 2));
            g->SetColor(Sexy::Color(252, 240, 218, alpha));
            g->FillRect(Sexy::Rect(bx, by, bw, bh));
        }
        g->FillRect(Sexy::Rect(bx + bw / 2 - 1, by + bh, 3, 2)); // little tail
        g->SetColor(Sexy::Color(96, 58, 26, std::min(255, alpha + 20)));
        DrawMeetGlyph(g, b.kind, gx, gy);
    }
}

void MeowburgTheme::DrawCatWorker(Sexy::Graphics* g, Sexy::ResourceManager* res, float cx, float cy,
                                  bool working, float phase, bool flipLeft, float hopY) const {
    Sexy::Image* shImg = res->GetImage("IMAGE_MEOW_SOFT_SHADOW");
    Sexy::Image* strip = res->GetImage(working ? "IMAGE_MEOW_CAT_WORKER_WORK" : "IMAGE_MEOW_CAT_WORKER_WALK");

    float ambR = 255.0f, ambG = 255.0f, ambB = 255.0f, warmL = 0.0f;
    ComputeExteriorLight(ambR, ambG, ambB, warmL);
    // Natural moonlight ambient on cats at night + warm glow near lanterns/lit doors
    int cr = std::clamp((int)(ambR * (0.72f + warmL * 0.14f) + 255.0f * (0.14f + warmL * 0.10f)), 96, 255);
    int cg = std::clamp((int)(ambG * (0.74f + warmL * 0.12f) + 248.0f * (0.14f + warmL * 0.08f)), 104, 255);
    int cb = std::clamp((int)(ambB * (0.80f + warmL * 0.06f) + 255.0f * (0.16f)), 128, 255);

    if (strip && strip->mWidth >= 512) {
        int cel = ((int)std::floor(std::max(0.0f, phase) * (working ? 1.4f : 1.3f))) % 4;
        Sexy::Rect src(cel * 128, 0, 128, 128);
        float p = phase * (working ? 1.4f : 1.3f) * 1.5707963f;
        float walkBounce = working ? std::fabs(std::sin(p)) * 1.8f : std::fabs(std::sin(p)) * 4.5f;
        float sq = working ? std::sin(p * 2.0f) * 0.045f : std::cos(p * 2.0f) * 0.065f;
        float dir = flipLeft ? -1.0f : 1.0f;
        float s = 0.64f;
        float sx = s * (1.0f + sq * 0.65f) * dir;
        float sy = s * (1.0f - sq);
        double rock = std::sin(p) * (working ? 0.035 : 0.065) * dir;

        DrawSoftOvalShadow(g, shImg, cx, cy, 17.5f - walkBounce * 0.35f, 4.4f,
                           std::max(38, 96 - (int)(walkBounce * 3.0f)));
        g->SetColorizeImages(true);
        g->SetColor(Sexy::Color(cr, cg, cb, 255));
        DrawFlippedOrNormal(g, strip, cx, cy - 26.5f - hopY - walkBounce, sx, sy, rock, &src);
        g->SetColorizeImages(false);
        return;
    }

    Sexy::Image* head = res->GetImage("IMAGE_MEOW_CAT_HEAD");
    Sexy::Image* body = res->GetImage("IMAGE_MEOW_CAT_BODY");
    Sexy::Image* tail = res->GetImage("IMAGE_MEOW_CAT_TAIL");
    Sexy::Image* mallet = res->GetImage("IMAGE_MEOW_CAT_MALLET");
    Sexy::Image* paw = res->GetImage("IMAGE_MEOW_CAT_WORKER_PAW");
    if (!head || !body || !tail || !mallet) {
        if (Sexy::Image* wk = res->GetImage("IMAGE_MEOW_CAT_WORKER")) {
            float scX = flipLeft ? -0.68f : 0.68f;
            DrawFlippedOrNormal(g, wk, cx, cy - 38.0f - hopY, scX, 0.68f);
        }
        return;
    }

    float walkBounce = working ? std::fabs(std::sin(phase * 1.4f)) * 2.4f : std::fabs(std::sin(phase * 1.3f)) * 5.2f;
    DrawSoftOvalShadow(g, shImg, cx, cy, 17.5f - walkBounce * 0.35f, 4.4f, 48);

    float s = 0.65f;
    float dir = flipLeft ? -1.0f : 1.0f;
    float sq = working ? std::sin(phase * 2.8f) * 0.045f : std::cos(phase * 2.6f) * 0.075f;
    float sx = s * (1.0f + sq * 0.65f);
    float sy = s * (1.0f - sq);
    float baseY = cy - hopY - walkBounce;

    double tailRot = std::sin(phase * 1.9f) * 0.34 * dir;
    double headRot = (working ? -0.05 : 0.0) * dir + std::sin(phase * 1.1f) * 0.09;
    double malletRot = working ? (std::sin(phase * 2.4f) * 0.92 * dir) : (std::sin(phase * 1.3f) * 0.18 * dir);

    g->SetColorizeImages(true);
    g->SetColor(Sexy::Color(cr, cg, cb, 255));

    // Animated alternating paws beneath torso for true bouncy walking stride
    if (paw) {
        if (!working) {
            float lOff = std::sin(phase * 1.3f) * 7.5f * dir;
            float rOff = -lOff;
            float lLift = std::max(0.0f, std::cos(phase * 1.3f)) * 5.5f;
            float rLift = std::max(0.0f, -std::cos(phase * 1.3f)) * 5.5f;
            DrawFlippedOrNormal(g, paw, cx - 7.0f * dir + rOff, cy - 6.0f - rLift, 0.50f * dir, 0.50f);
            DrawFlippedOrNormal(g, paw, cx + 6.0f * dir + lOff, cy - 5.0f - lLift, 0.52f * dir, 0.52f);
        } else {
            DrawFlippedOrNormal(g, paw, cx - 7.0f * dir, cy - 5.0f, 0.50f * dir, 0.50f);
            DrawFlippedOrNormal(g, paw, cx + 7.0f * dir, cy - 5.0f, 0.50f * dir, 0.50f);
        }
    }

    DrawFlippedOrNormal(g, tail, cx - 16.0f * dir, baseY - 29.0f, sx * dir, sy, tailRot);
    DrawFlippedOrNormal(g, body, cx, baseY - 27.0f, sx * dir, sy, std::sin(phase * 1.3f) * (working ? 0.02 : 0.055));
    DrawFlippedOrNormal(g, head, cx + (working ? 2.5f : 1.0f) * dir, baseY - 52.0f, sx * dir, sy, headRot);
    DrawFlippedOrNormal(g, mallet, cx + 22.0f * dir, baseY - 34.0f, s * dir, s, malletRot);
    g->SetColorizeImages(false);
}

void MeowburgTheme::DrawChapterBackdrop(Sexy::Graphics* g, Sexy::ResourceManager* res, const GameLogic& gl, float animTime) const {
    const int ep = LevelConfig::GetEpisodeForLevel(gl.mConfig.levelIdx);
    const float fRain = GetWeatherFactor(CatWeatherType::DRIZZLE);
    const float fSnow = GetWeatherFactor(CatWeatherType::SNOWFALL);
    const float fStar = GetWeatherFactor(CatWeatherType::STARLIGHT);
    const float fMaple = GetWeatherFactor(CatWeatherType::MAPLE_WIND);
    const float nightW = std::clamp(std::max(fStar, (ep == 6) ? 0.60f : 0.0f), 0.0f, 1.0f);
    const float snowW = std::clamp(std::max(fSnow, (ep == 4) ? 0.85f : 0.0f), 0.0f, 1.0f);
    const float mapleW = std::clamp(std::max(fMaple, (ep == 2) ? 0.72f : 0.0f), 0.0f, 1.0f);

    // 1. Multi-stop 3D diorama sky dome (y = -68 .. 228) behind mountains & clouds
    float topR = 114.0f, topG = 186.0f, topB = 246.0f;
    float botR = 232.0f, botG = 244.0f, botB = 230.0f;

    // Warm golden sunset sky for Autumn / Maple Wind
    if (mapleW > 0.01f) {
        topR = topR * (1.0f - mapleW) + 148.0f * mapleW;
        topG = topG * (1.0f - mapleW) + 154.0f * mapleW;
        topB = topB * (1.0f - mapleW) + 216.0f * mapleW;
        botR = botR * (1.0f - mapleW) + 254.0f * mapleW;
        botG = botG * (1.0f - mapleW) + 214.0f * mapleW;
        botB = botB * (1.0f - mapleW) + 170.0f * mapleW;
    }
    if (ep == 3) {
        topR = topR * 0.65f + 168.0f * 0.35f; topG = topG * 0.65f + 148.0f * 0.35f; topB = topB * 0.65f + 206.0f * 0.35f;
        botR = botR * 0.65f + 248.0f * 0.35f; botG = botG * 0.65f + 196.0f * 0.35f; botB = botB * 0.65f + 178.0f * 0.35f;
    }
    // Crisp frosty winter sky
    if (snowW > 0.01f) {
        topR = topR * (1.0f - snowW * 0.75f) + 142.0f * (snowW * 0.75f);
        topG = topG * (1.0f - snowW * 0.75f) + 186.0f * (snowW * 0.75f);
        topB = topB * (1.0f - snowW * 0.75f) + 236.0f * (snowW * 0.75f);
        botR = botR * (1.0f - snowW * 0.75f) + 242.0f * (snowW * 0.75f);
        botG = botG * (1.0f - snowW * 0.75f) + 248.0f * (snowW * 0.75f);
        botB = botB * (1.0f - snowW * 0.75f) + 255.0f * (snowW * 0.75f);
    }
    // Misty rain sky
    if (fRain > 0.01f) {
        topR = topR * (1.0f - fRain * 0.75f) + 84.0f * (fRain * 0.75f);
        topG = topG * (1.0f - fRain * 0.75f) + 114.0f * (fRain * 0.75f);
        topB = topB * (1.0f - fRain * 0.75f) + 154.0f * (fRain * 0.75f);
        botR = botR * (1.0f - fRain * 0.75f) + 176.0f * (fRain * 0.75f);
        botG = botG * (1.0f - fRain * 0.75f) + 196.0f * (fRain * 0.75f);
        botB = botB * (1.0f - fRain * 0.75f) + 216.0f * (fRain * 0.75f);
    }
    // Deep velvety midnight-blue night sky (STARLIGHT / Ep 6)
    if (nightW > 0.01f) {
        topR = topR * (1.0f - nightW) + 9.0f * nightW;
        topG = topG * (1.0f - nightW) + 18.0f * nightW;
        topB = topB * (1.0f - nightW) + 54.0f * nightW;
        botR = botR * (1.0f - nightW) + 28.0f * nightW;
        botG = botG * (1.0f - nightW) + 54.0f * nightW;
        botB = botB * (1.0f - nightW) + 118.0f * nightW;
    }

    const int bands = 22;
    const int skyY0 = -96, skyH = 324;
    for (int i = 0; i < bands; ++i) {
        float t = ((float)i + 0.5f) / (float)bands;
        int y0 = skyY0 + (skyH * i) / bands;
        int y1 = skyY0 + (skyH * (i + 1)) / bands;
        g->SetColor(Sexy::Color(
            (int)(topR + (botR - topR) * t),
            (int)(topG + (botG - topG) * t),
            (int)(topB + (botB - topB) * t),
            255));
        g->FillRect(Sexy::Rect(-360, y0, 1744, (y1 - y0) + 1));
    }

    // 2. Twinkling stars & glowing 3D Crescent Moon during Starlight / Evening (above distant ridge!)
    Sexy::Image* glowImg = res->GetImage("IMAGE_MEOW_WEATHER_GLOW");
    if (nightW > 0.08f) {
        if (glowImg) {
            g->SetDrawMode(Sexy::DRAWMODE_ADDITIVE);
            g->SetColorizeImages(true);
            for (int s = 0; s < 38; ++s) {
                float sx = -260.0f + (float)((s * 179 + 41) % 1540);
                float sy = -72.0f + (float)((s * 37 + 7) % 86);
                float tw = 0.42f + 0.58f * std::sin(animTime * (2.2f + (s % 5) * 0.55f) + (float)s * 1.1f);
                int sa = (int)(nightW * tw * 230.0f);
                float sc = 0.085f + (float)(s % 3) * 0.042f;
                g->SetColor(Sexy::Color(255, 244 - (s % 3) * 14, 196 + (s % 2) * 44, sa));
                DrawFlippedOrNormal(g, glowImg, sx, sy, sc, sc);
            }
            // Soft warm-silver moonlight halo behind crescent moon in open starry sky gap!
            g->SetColor(Sexy::Color(218, 232, 255, (int)(nightW * 125.0f)));
            DrawFlippedOrNormal(g, glowImg, 678.0f, -34.0f, 2.20f, 2.20f);
            g->SetDrawMode(Sexy::DRAWMODE_NORMAL);
            g->SetColorizeImages(false);
        }
        if (Sexy::Image* moonImg = res->GetImage("IMAGE_MEOW_SKY_MOON")) {
            g->SetColorizeImages(true);
            g->SetColor(Sexy::Color(255, 248, 224, (int)(nightW * 252.0f)));
            DrawFlippedOrNormal(g, moonImg, 678.0f, -34.0f, 0.56f, 0.56f);
            g->SetColorizeImages(false);
        }
    }

    // 3. Drifting 3D volumetric clay marshmallow clouds BEHIND distant mountain ridge
    if (Sexy::Image* cloudImg = res->GetImage("IMAGE_MEOW_WEATHER_CLOUD")) {
        g->SetColorizeImages(true);
        for (const auto& c : mClouds) {
            int ca = (int)((float)c.alpha * (1.0f - nightW * 0.48f));
            if (nightW > 0.35f) {
                int r = (int)(255 * (1.0f - nightW) + 56 * nightW);
                int gc = (int)(254 * (1.0f - nightW) + 82 * nightW);
                int b = (int)(250 * (1.0f - nightW) + 142 * nightW);
                g->SetColor(Sexy::Color(r, gc, b, ca));
            } else if (fRain > 0.2f) {
                g->SetColor(Sexy::Color(204, 218, 236, std::min(240, ca + 18)));
            } else if (mapleW > 0.2f || ep == 3) {
                g->SetColor(Sexy::Color(255, 232, 206, ca));
            } else {
                g->SetColor(Sexy::Color(255, 254, 248, ca));
            }
            DrawFlippedOrNormal(g, cloudImg, c.x, c.y - 26.0f, c.scale * 0.90f, c.scale * 0.90f);
        }
        g->SetColorizeImages(false);
    }

    // 4. Layer 2: Multi-layer 3D Mountains & Distant Pine Crest (tucked cleanly behind meadow ridge, ZERO sky gap!)
    Sexy::Rect hillsDst(-360, -76, 1744, 286);
    if (Sexy::Image* hillsDay = res->GetImage("IMAGE_MEOW_BG_HILLS_FAR")) {
        if (nightW < 0.98f && snowW < 0.96f) {
            if (fRain > 0.15f) {
                g->SetColorizeImages(true);
                g->SetColor(Sexy::Color((int)(255 - fRain * 42), (int)(255 - fRain * 30), (int)(255 - fRain * 12), 255));
            }
            g->DrawImageStretched(hillsDay, hillsDst, Sexy::Rect(0, 0, hillsDay->mWidth, hillsDay->mHeight));
            g->SetColorizeImages(false);
        }
    } else if (Sexy::Image* bg = res->GetImage("IMAGE_MEOW_BG_MEADOW")) {
        g->DrawImageStretched(bg, Sexy::Rect(-360, -48, 1744, 752), Sexy::Rect(0, 0, bg->mWidth, bg->mHeight));
    }

    if (mapleW > 0.04f && snowW < 0.92f && nightW < 0.96f) {
        if (Sexy::Image* hillsMaple = res->GetImage("IMAGE_MEOW_BG_HILLS_MAPLE")) {
            g->SetColorizeImages(true);
            int ma = (int)(mapleW * (1.0f - snowW) * (1.0f - nightW) * 255.0f);
            g->SetColor(Sexy::Color((int)(255 - fRain * 30), (int)(255 - fRain * 22), (int)(255 - fRain * 10), ma));
            g->DrawImageStretched(hillsMaple, hillsDst, Sexy::Rect(0, 0, hillsMaple->mWidth, hillsMaple->mHeight));
            g->SetColorizeImages(false);
        }
    }
    if (snowW > 0.04f && nightW < 0.96f) {
        if (Sexy::Image* hillsSnow = res->GetImage("IMAGE_MEOW_BG_HILLS_SNOW")) {
            g->SetColorizeImages(true);
            g->SetColor(Sexy::Color(255, 255, 255, (int)(snowW * (1.0f - nightW) * 255.0f)));
            g->DrawImageStretched(hillsSnow, hillsDst, Sexy::Rect(0, 0, hillsSnow->mWidth, hillsSnow->mHeight));
            g->SetColorizeImages(false);
        }
    }
    if (nightW > 0.02f) {
        if (Sexy::Image* hillsNight = res->GetImage("IMAGE_MEOW_BG_HILLS_NIGHT")) {
            g->SetColorizeImages(true);
            g->SetColor(Sexy::Color(255, 255, 255, (int)(nightW * 255.0f)));
            g->DrawImageStretched(hillsNight, hillsDst, Sexy::Rect(0, 0, hillsNight->mWidth, hillsNight->mHeight));
            g->SetColorizeImages(false);
        }
        if (snowW > 0.35f) {
            if (Sexy::Image* hillsSnow = res->GetImage("IMAGE_MEOW_BG_HILLS_SNOW")) {
                g->SetColorizeImages(true);
                g->SetColor(Sexy::Color(68, 96, 156, (int)(snowW * nightW * 215.0f)));
                g->DrawImageStretched(hillsSnow, hillsDst, Sexy::Rect(0, 0, hillsSnow->mWidth, hillsSnow->mHeight));
                g->SetColorizeImages(false);
            }
        }
    }

    // 4.5 Horizon Aerial-Perspective Mist Band blending distant hills into the meadow
    if (glowImg) {
        float mr = 226.0f * (1.0f - mapleW) + 252.0f * mapleW;
        float mg = 242.0f * (1.0f - mapleW) + 224.0f * mapleW;
        float mb = 255.0f * (1.0f - mapleW) + 192.0f * mapleW;
        mr = mr * (1.0f - snowW) + 236.0f * snowW;
        mg = mg * (1.0f - snowW) + 246.0f * snowW;
        mb = mb * (1.0f - snowW) + 255.0f * snowW;
        mr = mr * (1.0f - nightW) + 38.0f * nightW;
        mg = mg * (1.0f - nightW) + 56.0f * nightW;
        mb = mb * (1.0f - nightW) + 108.0f * nightW;
        int ma = (int)(54.0f + snowW * 16.0f + nightW * 12.0f);
        g->SetColorizeImages(true);
        g->SetColor(Sexy::Color(std::clamp((int)mr, 0, 255), std::clamp((int)mg, 0, 255), std::clamp((int)mb, 0, 255), ma));
        for (float mx : {-80.0f, 512.0f, 1104.0f}) {
            DrawFlippedOrNormal(g, glowImg, mx, 86.0f, 11.5f, 1.35f);
        }
        g->SetColorizeImages(false);
    }

    // 5. Layer 3: Seamless 3D Rolling Valley Foothills + Woodland Crest + Playable Meadow (Day -> Maple -> Snow -> Night)
    {
        float baseR = 156.0f * (1.0f - mapleW) + 186.0f * mapleW;
        float baseG = 200.0f * (1.0f - mapleW) + 152.0f * mapleW;
        float baseB = 108.0f * (1.0f - mapleW) + 88.0f * mapleW;
        baseR = baseR * (1.0f - snowW) + 224.0f * snowW;
        baseG = baseG * (1.0f - snowW) + 236.0f * snowW;
        baseB = baseB * (1.0f - snowW) + 248.0f * snowW;
        baseR = baseR * (1.0f - nightW) + 32.0f * nightW;
        baseG = baseG * (1.0f - nightW) + 48.0f * nightW;
        baseB = baseB * (1.0f - nightW) + 82.0f * nightW;
        g->SetColor(Sexy::Color(std::clamp((int)baseR, 0, 255), std::clamp((int)baseG, 0, 255), std::clamp((int)baseB, 0, 255), 255));
        g->FillRect(Sexy::Rect(-360, 660, 1744, 180));
    }
    Sexy::Rect groundDst(-360, 68, 1744, 716);
    if (Sexy::Image* gDay = res->GetImage("IMAGE_MEOW_BG_MEADOW_GROUND")) {
        if (nightW < 0.98f && snowW < 0.96f) {
            if (fRain > 0.15f) {
                g->SetColorizeImages(true);
                g->SetColor(Sexy::Color((int)(255 - fRain * 42), (int)(255 - fRain * 30), (int)(255 - fRain * 12), 255));
            }
            g->DrawImageStretched(gDay, groundDst, Sexy::Rect(0, 0, gDay->mWidth, gDay->mHeight));
            g->SetColorizeImages(false);
        }
    }
    if (mapleW > 0.04f && snowW < 0.92f && nightW < 0.96f) {
        if (Sexy::Image* gMaple = res->GetImage("IMAGE_MEOW_BG_MEADOW_MAPLE")) {
            g->SetColorizeImages(true);
            int ma = (int)(mapleW * (1.0f - snowW) * (1.0f - nightW) * 255.0f);
            g->SetColor(Sexy::Color((int)(255 - fRain * 30), (int)(255 - fRain * 22), (int)(255 - fRain * 10), ma));
            g->DrawImageStretched(gMaple, groundDst, Sexy::Rect(0, 0, gMaple->mWidth, gMaple->mHeight));
            g->SetColorizeImages(false);
        }
    }
    if (snowW > 0.04f && nightW < 0.96f) {
        if (Sexy::Image* gSnow = res->GetImage("IMAGE_MEOW_BG_MEADOW_SNOW")) {
            g->SetColorizeImages(true);
            g->SetColor(Sexy::Color(255, 255, 255, (int)(snowW * (1.0f - nightW) * 255.0f)));
            g->DrawImageStretched(gSnow, groundDst, Sexy::Rect(0, 0, gSnow->mWidth, gSnow->mHeight));
            g->SetColorizeImages(false);
        }
    }
    if (nightW > 0.02f) {
        if (Sexy::Image* gNight = res->GetImage("IMAGE_MEOW_BG_MEADOW_NIGHT")) {
            g->SetColorizeImages(true);
            g->SetColor(Sexy::Color(255, 255, 255, (int)(nightW * 255.0f)));
            g->DrawImageStretched(gNight, groundDst, Sexy::Rect(0, 0, gNight->mWidth, gNight->mHeight));
            g->SetColorizeImages(false);
        }
        if (snowW > 0.35f) {
            if (Sexy::Image* gSnow = res->GetImage("IMAGE_MEOW_BG_MEADOW_SNOW")) {
                g->SetColorizeImages(true);
                g->SetColor(Sexy::Color(68, 96, 154, (int)(snowW * nightW * 215.0f)));
                g->DrawImageStretched(gSnow, groundDst, Sexy::Rect(0, 0, gSnow->mWidth, gSnow->mHeight));
                g->SetColorizeImages(false);
            }
        }
    }

    // 6. Episode 1 3D Turquoise Coastal Cove (dynamic clearance below lowest plot/road so shore NEVER overlaps houses!)
    if (ep == 1) {
        float maxContentY = 440.0f;
        for (const auto& p : gl.mPlots) maxContentY = std::max(maxContentY, p.pos.y + 196.0f);
        for (const auto& nd : gl.mRoad.mNodes) maxContentY = std::max(maxContentY, nd.y + 14.0f);
        int shoreY = std::clamp(std::max(472, (int)std::ceil(maxContentY) + 14), 472, 566);
        if (Sexy::Image* shore = res->GetImage("IMAGE_MEOW_COAST_SHORE")) {
            float waveDx = std::sin(animTime * 1.15f) * 14.0f;
            float waveDy = std::cos(animTime * 1.55f) * 3.5f;
            if (nightW > 0.04f || fRain > 0.15f) {
                g->SetColorizeImages(true);
                g->SetColor(Sexy::Color(
                    std::clamp((int)(255 - nightW * 194 - fRain * 35), 32, 255),
                    std::clamp((int)(255 - nightW * 160 - fRain * 25), 48, 255),
                    std::clamp((int)(255 - nightW * 96  - fRain * 12), 82, 255), 255));
            }
            g->DrawImageStretched(shore, Sexy::Rect(-376 + (int)waveDx, shoreY + (int)waveDy, 1776, 132),
                                  Sexy::Rect(0, 0, shore->mWidth, shore->mHeight));
            g->SetColorizeImages(false);
        }
        if (nightW > 0.25f && glowImg) {
            g->SetDrawMode(Sexy::DRAWMODE_ADDITIVE);
            g->SetColorizeImages(true);
            for (int m = 0; m < 10; ++m) {
                float mx = 740.0f + (float)((m * 29 + 11) % 140) + std::sin(animTime * 1.8f + m) * 8.0f;
                float my = (float)shoreY + 56.0f + (float)(m * 6);
                float tw = 0.45f + 0.55f * std::sin(animTime * 3.1f + (float)m * 1.3f);
                g->SetColor(Sexy::Color(224, 238, 255, (int)(nightW * tw * 96.0f)));
                DrawFlippedOrNormal(g, glowImg, mx, my, 0.36f, 0.09f);
            }
            g->SetColorizeImages(false);
            g->SetDrawMode(Sexy::DRAWMODE_NORMAL);
        }
    }

    // 7. Daytime cloud shadows across meadow + soft sunlit god-rays
    if (nightW < 0.65f) {
        if (Sexy::Image* cloudImg = res->GetImage("IMAGE_MEOW_WEATHER_CLOUD")) {
            int shA = (int)((1.0f - nightW * 1.5f) * (snowW > 0.35f ? 12.0f : 18.0f));
            if (shA > 3) {
                g->SetColorizeImages(true);
                int cr = (int)(32 * (1.0f - snowW) + 128 * snowW);
                int cg = (int)(62 * (1.0f - snowW) + 162 * snowW);
                int cb = (int)(24 * (1.0f - snowW) + 204 * snowW);
                g->SetColor(Sexy::Color(cr, cg, cb, shA));
                for (const auto& c : mClouds) {
                    DrawFlippedOrNormal(g, cloudImg, c.x + 28.0f, c.y + 250.0f, c.scale * 1.05f, c.scale * 0.42f);
                }
                g->SetColorizeImages(false);
            }
        }
    }

    float fSun = std::max(GetWeatherFactor(CatWeatherType::SUNNY), GetWeatherFactor(CatWeatherType::PETAL_BREEZE));
    if (fSun > 0.15f && nightW < 0.45f && glowImg) {
        g->SetDrawMode(Sexy::DRAWMODE_ADDITIVE);
        g->SetColorizeImages(true);
        // Subtle top-left warm sunlight haze for ACNH golden-hour warmth
        int hazeA = (int)(fSun * (1.0f - nightW) * 26.0f);
        g->SetColor(Sexy::Color(255, 242, 198, hazeA));
        DrawFlippedOrNormal(g, glowImg, 90.0f, 45.0f, 8.5f, 5.2f, 0.15);
        for (int r = 0; r < 3; ++r) {
            int rayA = (int)(fSun * (1.0f - nightW) * (20.0f + 6.0f * std::sin(animTime * 0.85f + r)));
            float rx = 180.0f + (float)r * 310.0f + std::sin(animTime * 0.4f + r) * 28.0f;
            g->SetColor(Sexy::Color(255, 246, 196, rayA));
            DrawFlippedOrNormal(g, glowImg, rx, 136.0f, 3.8f, 5.8f, -0.32);
        }
        g->SetColorizeImages(false);
        g->SetDrawMode(Sexy::DRAWMODE_NORMAL);
    }
}

void MeowburgTheme::DrawWeatherOverlay(Sexy::Graphics* g, Sexy::ResourceManager* res, const GameLogic& /*gl*/, float animTime) const {
    Sexy::Image* petalImg = res->GetImage("IMAGE_MEOW_WEATHER_PETAL");
    Sexy::Image* leafImg = res->GetImage("IMAGE_MEOW_WEATHER_LEAF");
    Sexy::Image* snowImg = res->GetImage("IMAGE_MEOW_WEATHER_SNOW");
    Sexy::Image* glowImg = res->GetImage("IMAGE_MEOW_WEATHER_GLOW");

    for (const auto& wp : mWeatherParticles) {
        float fadeIn = std::clamp(wp.life / 0.45f, 0.0f, 1.0f);
        float fadeOut = std::clamp((wp.maxLife - wp.life) / 0.65f, 0.0f, 1.0f);
        float vis = std::min(fadeIn, fadeOut);
        if (vis <= 0.02f) continue;

        if (wp.kind == (int)CatWeatherType::DRIZZLE) {
            int ra = (int)(vis * 165.0f * wp.size);
            if (snowImg) {
                g->SetColorizeImages(true);
                g->SetColor(Sexy::Color(214, 238, 255, ra));
                DrawFlippedOrNormal(g, snowImg, wp.x, wp.y, 0.14f * wp.size, 0.92f * wp.size, 0.22);
                g->SetColorizeImages(false);
            } else {
                g->SetColor(Sexy::Color(214, 236, 255, ra));
                g->FillRect(Sexy::Rect((int)wp.x, (int)wp.y, 2, 12));
            }
        } else if (wp.kind == (int)CatWeatherType::STARLIGHT && glowImg) {
            float pulse = 0.55f + 0.45f * std::sin(animTime * 4.2f + wp.phase);
            g->SetColorizeImages(true);
            g->SetColor(Sexy::Color(255, 232, 138, (int)(vis * pulse * 220.0f)));
            DrawFlippedOrNormal(g, glowImg, wp.x, wp.y, wp.size * 0.72f, wp.size * 0.72f);
            g->SetColorizeImages(false);
        } else if (wp.kind == (int)CatWeatherType::SNOWFALL && snowImg) {
            g->SetColorizeImages(true);
            g->SetColor(Sexy::Color(255, 255, 255, (int)(vis * 215.0f)));
            DrawFlippedOrNormal(g, snowImg, wp.x, wp.y, wp.size * 0.75f, wp.size * 0.75f);
            g->SetColorizeImages(false);
        } else if (wp.kind == (int)CatWeatherType::MAPLE_WIND && leafImg) {
            g->SetColorizeImages(true);
            g->SetColor(Sexy::Color(255, 255, 255, (int)(vis * 220.0f)));
            DrawFlippedOrNormal(g, leafImg, wp.x, wp.y, wp.size * 0.75f, wp.size * 0.75f, wp.rot);
            g->SetColorizeImages(false);
        } else if (wp.kind == (int)CatWeatherType::PETAL_BREEZE && petalImg) {
            g->SetColorizeImages(true);
            g->SetColor(Sexy::Color(255, 245, 248, (int)(vis * 215.0f)));
            DrawFlippedOrNormal(g, petalImg, wp.x, wp.y, wp.size * 0.70f, wp.size * 0.70f, wp.rot);
            g->SetColorizeImages(false);
        } else if (glowImg) {
            // Soft sunny floating golden pollen / dandelion glints
            float pulse = 0.5f + 0.5f * std::sin(animTime * 2.5f + wp.phase);
            g->SetColorizeImages(true);
            g->SetColor(Sexy::Color(255, 252, 224, (int)(vis * pulse * 125.0f)));
            DrawFlippedOrNormal(g, glowImg, wp.x, wp.y, wp.size * 0.42f, wp.size * 0.42f);
            g->SetColorizeImages(false);
        }
    }
    // Subtle Storybook Edge Vignette framing the miniature toybox (non-intrusive, alpha <= 20)
    {
        const float vNight = std::clamp(GetWeatherFactor(CatWeatherType::STARLIGHT), 0.0f, 1.0f);
        const int vr = (int)(74.0f * (1.0f - vNight) + 14.0f * vNight);
        const int vg = (int)(48.0f * (1.0f - vNight) + 22.0f * vNight);
        const int vb = (int)(20.0f * (1.0f - vNight) + 52.0f * vNight);
        for (int band = 0; band < 4; ++band) {
            int a = (4 - band) * (vNight > 0.3f ? 5 : 4);
            g->SetColor(Sexy::Color(vr, vg, vb, a));
            g->FillRect(Sexy::Rect(-400, band * 14, 2200, 14));
            g->FillRect(Sexy::Rect(-400, 768 - (band + 1) * 14, 2200, 14));
        }
    }
}

void MeowburgTheme::DrawRoadNetwork(Sexy::Graphics* g, Sexy::ResourceManager* res, const GameLogic& gl) const {
    Sexy::Image* segBase = res->GetImage("IMAGE_MEOW_ROAD_SEG_BASE");
    Sexy::Image* segCobble = res->GetImage("IMAGE_MEOW_ROAD_SEG_COBBLE");
    Sexy::Image* segCobbleV = res->GetImage("IMAGE_MEOW_ROAD_SEG_COBBLE_V");
    Sexy::Image* nodeCap = res->GetImage("IMAGE_MEOW_ROAD_NODE_CAP");
    Sexy::Image* pawImg = res->GetImage("IMAGE_MEOW_ROAD_PAW");

    auto drawEdgeStrip = [&](Sexy::Image* tex, Vec2f a, Vec2f b, float stepLen, float scaleY) {
        if (!tex) return;
        float dx = b.x - a.x;
        float dy = b.y - a.y;
        float len = std::sqrt(dx * dx + dy * dy);
        if (len < 1.0f) return;
        double ang = std::atan2(dy, dx);
        int n = std::max(1, (int)std::ceil(len / stepLen));
        float segScaleX = ((len / (float)n) * 1.05f) / std::max(1.0f, (float)tex->mWidth);
        for (int k = 0; k < n; ++k) {
            float t = ((float)k + 0.5f) / (float)n;
            DrawFlippedOrNormal(g, tex, a.x + dx * t, a.y + dy * t, segScaleX, scaleY, ang);
        }
    };

    auto drawCobbleStrip = [&](Vec2f a, Vec2f b, float stepLen, float scaleW) {
        if (!segCobble) return;
        float dx = b.x - a.x;
        float dy = b.y - a.y;
        float len = std::sqrt(dx * dx + dy * dy);
        if (len < 1.0f) return;
        bool isVert = (segCobbleV != nullptr) && (std::fabs(dy) > std::fabs(dx) * 1.15f);
        if (!isVert) {
            drawEdgeStrip(segCobble, a, b, stepLen, scaleW);
            return;
        }
        double ang = std::atan2(dy, dx);
        double vertAng = ang - ((dy >= 0.0f) ? 1.5707963 : -1.5707963);
        int n = std::max(1, (int)std::ceil(len / stepLen));
        float segScaleY = ((len / (float)n) * 1.05f) / std::max(1.0f, (float)segCobbleV->mHeight);
        for (int k = 0; k < n; ++k) {
            float t = ((float)k + 0.5f) / (float)n;
            DrawFlippedOrNormal(g, segCobbleV, a.x + dx * t, a.y + dy * t, scaleW, segScaleY, vertAng);
        }
    };

    constexpr float kPassMinY = 82.0f;
    auto clipNorthEdge = [&](Vec2f a, Vec2f b, Vec2f& oA, Vec2f& oB) -> bool {
        if (a.y < kPassMinY && b.y < kPassMinY) return false;
        oA = a; oB = b;
        if (a.y < kPassMinY && b.y >= kPassMinY) {
            float t = (kPassMinY - a.y) / std::max(0.01f, b.y - a.y);
            oA = {a.x + (b.x - a.x) * t, kPassMinY};
        } else if (b.y < kPassMinY && a.y >= kPassMinY) {
            float t = (kPassMinY - b.y) / std::max(0.01f, a.y - b.y);
            oB = {b.x + (a.x - b.x) * t, kPassMinY};
        }
        return true;
    };

    // Keep main road segments straight between nodes (no micro-bevel slivers that squash cobble tiles)
    // and bridge every bend (degree == 2, 25..155 deg) or junction (degree >= 3) with a round nodeCap.
    std::vector<std::pair<Vec2f, Vec2f>> mainEdges;
    const int nNodes = (int)gl.mRoad.mNodes.size();
    std::vector<bool> needsCornerCap(nNodes, false);
    for (int u = 0; u < nNodes; ++u) {
        if (gl.mRoad.mAdj[u].size() >= 3) {
            needsCornerCap[u] = true;
            continue;
        }
        if (gl.mRoad.mAdj[u].size() != 2) continue;
        Vec2f pu = gl.mRoad.mNodes[u];
        Vec2f d0 = {gl.mRoad.mNodes[gl.mRoad.mAdj[u][0]].x - pu.x, gl.mRoad.mNodes[gl.mRoad.mAdj[u][0]].y - pu.y};
        Vec2f d1 = {gl.mRoad.mNodes[gl.mRoad.mAdj[u][1]].x - pu.x, gl.mRoad.mNodes[gl.mRoad.mAdj[u][1]].y - pu.y};
        float l0 = std::sqrt(d0.x * d0.x + d0.y * d0.y);
        float l1 = std::sqrt(d1.x * d1.x + d1.y * d1.y);
        if (l0 < 12.0f || l1 < 12.0f) continue;
        float cosA = std::clamp((d0.x * d1.x + d0.y * d1.y) / (l0 * l1), -1.0f, 1.0f);
        float angDeg = std::acos(cosA) * 57.29578f;
        if (angDeg >= 20.0f && angDeg <= 174.0f) {
            needsCornerCap[u] = true;
        }
    }
    for (int u = 0; u < nNodes; ++u) {
        for (int v : gl.mRoad.mAdj[u]) {
            if (u >= v) continue;
            Vec2f ca, cb;
            if (clipNorthEdge(gl.mRoad.mNodes[u], gl.mRoad.mNodes[v], ca, cb)) mainEdges.push_back({ca, cb});
        }
    }

    std::vector<std::pair<Vec2f, Vec2f>> edgeExts;
    for (int u = 0; u < (int)gl.mRoad.mNodes.size(); ++u) {
        if (gl.mRoad.mAdj[u].size() == 1) {
            Vec2f p = gl.mRoad.mNodes[u];
            Vec2f prev = gl.mRoad.mNodes[gl.mRoad.mAdj[u][0]];
            if (p.x <= 40.0f || p.x >= 984.0f || p.y <= 40.0f || p.y >= 590.0f) {
                float dx = p.x - prev.x;
                float dy = p.y - prev.y;
                float len = std::sqrt(dx * dx + dy * dy);
                if (len > 1.0f && !(p.y <= kPassMinY && dy < -0.15f * len)) {
                    Vec2f extEnd = {p.x + (dx / len) * 240.0f, p.y + (dy / len) * 240.0f};
                    Vec2f ca, cb;
                    if (clipNorthEdge(p, extEnd, ca, cb)) edgeExts.push_back({ca, cb});
                }
            }
        }
    }

    float ambR = 255.0f, ambG = 255.0f, ambB = 255.0f, warmL = 0.0f;
    ComputeExteriorLight(ambR, ambG, ambB, warmL);
    const float roadNightW = std::clamp(std::max(GetWeatherFactor(CatWeatherType::STARLIGHT),
        (LevelConfig::GetEpisodeForLevel(gl.mConfig.levelIdx) == 6) ? 0.55f : 0.0f), 0.0f, 1.0f);
    const float roadSnowW = std::clamp(GetWeatherFactor(CatWeatherType::SNOWFALL) +
        ((LevelConfig::GetEpisodeForLevel(gl.mConfig.levelIdx) == 4) ? 0.85f : 0.0f), 0.0f, 1.0f);
    const Sexy::Color roadTint(
        std::clamp((int)(ambR * (1.0f - roadNightW * 0.36f) * (1.0f - roadSnowW * 0.08f)), 0, 255),
        std::clamp((int)(ambG * (1.0f - roadNightW * 0.32f) * (1.0f - roadSnowW * 0.02f)), 0, 255),
        std::clamp((int)(ambB * (1.0f - roadNightW * 0.22f) + roadSnowW * 12.0f), 0, 255),
        255);

    if (segBase && segCobble) {
        g->SetColorizeImages(true);
        // 0. Soft grass-edge AO shadow under road network for organic grounding
        g->SetColor(roadSnowW > 0.35f
            ? Sexy::Color(92, 114, 152, (int)(38.0f * (1.0f - roadNightW * 0.4f)))
            : Sexy::Color(38, 56, 24, (int)(44.0f * (1.0f - roadNightW * 0.35f))));
        for (const auto& ed : mainEdges) {
            drawEdgeStrip(segBase, {ed.first.x, ed.first.y + 3.0f}, {ed.second.x, ed.second.y + 3.0f}, 86.0f, 0.96f);
        }
        for (const auto& ex : edgeExts) {
            drawEdgeStrip(segBase, {ex.first.x, ex.first.y + 3.0f}, {ex.second.x, ex.second.y + 3.0f}, 86.0f, 0.96f);
        }

        g->SetColor(roadTint);
        // 1. Continuous earthy road shoulder across entire RoadGraph + border extensions (clipped below mountain crest!)
        for (const auto& ed : mainEdges) {
            drawEdgeStrip(segBase, ed.first, ed.second, 86.0f, 0.78f);
        }
        for (const auto& ex : edgeExts) {
            drawEdgeStrip(segBase, ex.first, ex.second, 86.0f, 0.78f);
        }
        // 2. Crisp narrow cobblestone driveways connecting each plot's ORIENTED front doorway directly onto main road
        for (int i = 0; i < (int)gl.mPlots.size(); ++i) {
            Vec2f doorEntry = GetPlotDoorWorld(gl, i);
            RoadProjection rp = gl.mRoad.ProjectPointToRoad(doorEntry);
            if (rp.distSq < 1e12f) {
                float d = std::sqrt(rp.distSq);
                if (d > 4.0f) {
                    Vec2f ca, cb;
                    if (clipNorthEdge(doorEntry, rp.point, ca, cb)) {
                        drawEdgeStrip(segBase, ca, cb, 44.0f, 0.36f);
                        drawCobbleStrip(ca, cb, 44.0f, 0.38f);
                    }
                }
                if (nodeCap && doorEntry.y >= kPassMinY) DrawFlippedOrNormal(g, nodeCap, doorEntry.x, doorEntry.y, 0.30f, 0.22f);
            }
        }
        // 3. Continuous top cobblestone street surface + border extensions + junction caps
        for (const auto& ed : mainEdges) {
            drawCobbleStrip(ed.first, ed.second, 86.0f, 0.78f);
        }
        for (const auto& ex : edgeExts) {
            drawCobbleStrip(ex.first, ex.second, 86.0f, 0.78f);
        }
        if (nodeCap) {
            g->SetColor(Sexy::Color(roadTint.mRed, roadTint.mGreen, roadTint.mBlue, 255));
            for (int u = 0; u < (int)gl.mRoad.mNodes.size(); ++u) {
                if (needsCornerCap[u] && gl.mRoad.mNodes[u].y >= kPassMinY) {
                    DrawFlippedOrNormal(g, nodeCap, gl.mRoad.mNodes[u].x, gl.mRoad.mNodes[u].y, 0.62f, 0.62f);
                }
            }
        }
        g->SetColorizeImages(false);
    } else if (Sexy::Image* stone = res->GetImage("IMAGE_MEOW_ROAD_STONE")) {
        g->SetColorizeImages(true);
        g->SetColor(roadTint);
        for (int u = 0; u < (int)gl.mRoad.mNodes.size(); ++u) {
            for (int v : gl.mRoad.mAdj[u]) {
                Vec2f ca, cb;
                if (u < v && clipNorthEdge(gl.mRoad.mNodes[u], gl.mRoad.mNodes[v], ca, cb)) {
                    drawEdgeStrip(stone, ca, cb, 28.0f, 0.72f);
                }
            }
        }
        g->SetColorizeImages(false);
    }

    // Rain puddle ripple rings during Drizzle (soft oval bokeh, no sharp box borders)
    if (!mWeatherRipples.empty()) {
        if (Sexy::Image* snowRip = res->GetImage("IMAGE_MEOW_WEATHER_SNOW")) {
            g->SetColorizeImages(true);
            for (const auto& rp : mWeatherRipples) {
                float t = std::clamp(rp.age / std::max(0.01f, rp.maxAge), 0.0f, 1.0f);
                int ra = (int)((1.0f - t) * 115.0f);
                if (ra <= 4) continue;
                g->SetColor(Sexy::Color(220, 242, 255, ra));
                DrawFlippedOrNormal(g, snowRip, rp.x, rp.y, 0.35f + t * 0.65f, 0.14f + t * 0.22f);
            }
            g->SetColorizeImages(false);
        }
    }

    // Soft fading paw print trail stamped on cobblestones
    if (pawImg && !mPawTrails.empty()) {
        g->SetColorizeImages(true);
        for (const auto& pt : mPawTrails) {
            float alphaFrac = std::clamp(1.0f - pt.age / 2.3f, 0.0f, 1.0f);
            int alpha = (int)(alphaFrac * 155.0f);
            if (alpha <= 6) continue;
            g->SetColor(Sexy::Color(255, 255, 255, alpha));
            DrawFlippedOrNormal(g, pawImg, pt.x, pt.y, 0.54f, 0.54f, pt.rot);
        }
        g->SetColorizeImages(false);
    }
}

void MeowburgTheme::DrawBuildingUpgrades(Sexy::Graphics* g, Sexy::ResourceManager* res,
                                         const PlotState& p, const PlotOrientation& ori, float animTime) const {
    if (!p.isOwned || p.buildingType < 1 || p.buildingType > 6 || p.upgradeLevel <= 0) return;
    int px = (int)std::round(p.pos.x);
    int py = (int)std::round(p.pos.y);
    auto mx = [&](int rel) -> int { return ori.flipX ? (256 - rel) : rel; };

    Sexy::Image* potImg = res->GetImage("IMAGE_MEOW_PROP_FLOWERPOT");
    Sexy::Image* lanImg = res->GetImage("IMAGE_MEOW_PROP_LANTERN_PORCH");
    Sexy::Image* glowImg = res->GetImage("IMAGE_MEOW_WEATHER_GLOW");

    float ambR = 255.0f, ambG = 255.0f, ambB = 255.0f, warmL = 0.0f;
    ComputeExteriorLight(ambR, ambG, ambB, warmL);

    // 1★: 3D Clay Blooming Flower Pot beside oriented front doorway
    if (p.upgradeLevel >= 1) {
        int fx = px + mx(88);
        if (potImg) {
            g->SetColorizeImages(true);
            g->SetColor(Sexy::Color((int)ambR, (int)ambG, (int)ambB, 255));
            DrawFlippedOrNormal(g, potImg, (float)fx, (float)(py + 180), 0.56f, 0.56f);
            g->SetColorizeImages(false);
        }
    }
    // 2★: 3D Glowing Golden Porch Lantern + warm additive night flicker halo
    if (p.upgradeLevel >= 2) {
        int lx = px + mx(158);
        if (lanImg) {
            DrawFlippedOrNormal(g, lanImg, (float)lx, (float)(py + 165), 0.52f, 0.52f);
        }
        if (glowImg) {
            float flk = 0.80f + 0.20f * std::sin(animTime * 5.0f + (float)p.index);
            int glowA = (int)((0.35f + warmL * 0.65f) * flk * 165.0f);
            g->SetDrawMode(Sexy::DRAWMODE_ADDITIVE);
            g->SetColorizeImages(true);
            g->SetColor(Sexy::Color(255, 212, 102, glowA));
            DrawFlippedOrNormal(g, glowImg, (float)lx, (float)(py + 165), 0.48f + warmL * 0.35f, 0.48f + warmL * 0.35f);
            g->SetColorizeImages(false);
            g->SetDrawMode(Sexy::DRAWMODE_NORMAL);
        }
    }
    // 3★: Second 3D Blossom Planter on opposite front rim
    if (p.upgradeLevel >= 3 && potImg) {
        int sx = px + mx(166);
        g->SetColorizeImages(true);
        g->SetColor(Sexy::Color((int)ambR, (int)ambG, (int)ambB, 255));
        DrawFlippedOrNormal(g, potImg, (float)sx, (float)(py + 180), -0.56f, 0.56f);
        g->SetColorizeImages(false);
    }
}

void MeowburgTheme::DrawCatVillager(Sexy::Graphics* g, Sexy::ResourceManager* res, const CharacterAgent& a, float animTime) const {
    int vIdx = 1 + (std::abs(a.variant) % 6);
    auto getStrip = [&](int sp) -> Sexy::Image* {
        char stripId[48];
        if (a.dir == CharDir::BOTTOM) std::snprintf(stripId, sizeof(stripId), "IMAGE_MEOW_CAT_V%d_FRONT_WALK", sp);
        else if (a.dir == CharDir::TOP) std::snprintf(stripId, sizeof(stripId), "IMAGE_MEOW_CAT_V%d_BACK_WALK", sp);
        else std::snprintf(stripId, sizeof(stripId), "IMAGE_MEOW_CAT_V%d_SIDE_WALK", sp);
        return res->GetImage(stripId);
    };
    Sexy::Image* strip = getStrip(vIdx);
    if (!strip || strip->mWidth < 512) {
        vIdx = 1 + (std::abs(a.variant) % 3);
        strip = getStrip(vIdx);
    }
    Sexy::Image* shImg = res->GetImage("IMAGE_MEOW_SOFT_SHADOW");
    float ambR = 255.0f, ambG = 255.0f, ambB = 255.0f, warmL = 0.0f;
    ComputeExteriorLight(ambR, ambG, ambB, warmL);
    int cr = std::clamp((int)(ambR * (0.72f + warmL * 0.14f) + 255.0f * (0.14f + warmL * 0.10f)), 96, 255);
    int cg = std::clamp((int)(ambG * (0.74f + warmL * 0.12f) + 248.0f * (0.14f + warmL * 0.08f)), 104, 255);
    int cb = std::clamp((int)(ambB * (0.80f + warmL * 0.06f) + 255.0f * 0.16f), 128, 255);

    // Subtle lateral lane offset perpendicular to walk axis to prevent villagers stacking head-to-tail
    float lane = (float)((a.id % 3) - 1) * 5.0f;
    float drawX = a.pos.x + ((a.dir == CharDir::TOP || a.dir == CharDir::BOTTOM) ? lane : 0.0f);
    float drawY = a.pos.y + ((a.dir == CharDir::LEFT || a.dir == CharDir::RIGHT) ? lane * 0.7f : 0.0f);

    // [Mission 2] Idle 张望: the state machine parks cats next to a lamp/flower for 2-5 s, so the
    // pause gets a slow sway plus a look-the-other-way beat every couple of seconds - otherwise a
    // stopped cat reads as a frozen sprite.
    const CatLifeAgent* life = FindCatLife(a.id);
    const bool idleGlance = life && life->state == CatLifeState::IDLE && a.idleTimer > 0.0f;
    const float glancePhase = life ? life->glancePhase : (float)a.id;
    bool glanceFlip = false;
    if (idleGlance) {
        drawX += std::sin(animTime * 2.1f + glancePhase) * 2.2f;
        glanceFlip = std::sin(animTime * 0.9f + glancePhase) > 0.35f;
    }

    if (strip && strip->mWidth >= 512) {
        bool pausing = (a.idleTimer > 0.0f);
        int numFrames = std::max(1, strip->mWidth / 128);
        int cel = pausing ? 0 : (((int)std::floor(a.animFrame * ((float)numFrames / 4.0f))) % numFrames);
        Sexy::Rect src(cel * 128, 0, 128, 128);
        float p = a.animFrame * 1.5707963f; // 1 full gait cycle across 4 animFrame units
        float jumpArc = (a.jumpTimer > 0.0f) ? (std::sin((a.jumpTimer / 0.45f) * 3.1415926f) * 16.0f) : 0.0f;
        float hop = jumpArc + (pausing ? 0.0f : std::fabs(std::sin(p)) * 4.2f);
        float sq = pausing
            ? (std::sin(animTime * 4.5f + a.id) * 0.045f)
            : (std::cos(p * 2.0f) * 0.072f);

        DrawSoftOvalShadow(g, shImg, drawX, drawY, 13.5f - hop * 0.28f, 3.6f,
                           std::max(34, 96 - (int)(hop * 3.2f)));
        float sc = 0.55f;
        float sy = sc * (1.0f - sq);
        float sxMag = sc * (1.0f + sq * 0.72f);
        float scX = (a.dir == CharDir::LEFT) ? -sxMag : sxMag;
        if (glanceFlip) scX = -scX; // idle glance: look the other way
        double rock = pausing
            ? (std::sin(animTime * 3.2f + a.id) * 0.045)
            : (std::sin(p) * 0.075);
        if (idleGlance) rock += std::sin(animTime * 1.7f + glancePhase) * 0.030;
        g->SetColorizeImages(true);
        g->SetColor(Sexy::Color(cr, cg, cb, 255));
        DrawFlippedOrNormal(g, strip, drawX, drawY - 23.0f - hop, scX, sy, rock, &src);
        g->SetColorizeImages(false);
        return;
    }

    // Legacy fallback if strip failed
    char vid[48];
    std::snprintf(vid, sizeof(vid), "IMAGE_MEOW_CAT_V%d", 1 + (std::abs(a.variant) % 3));
    if (Sexy::Image* vImg = res->GetImage(vid)) {
        float hop = (a.jumpTimer > 0.0f) ? (std::sin((a.jumpTimer / 0.45f) * 3.1415926f) * 15.0f) : 0.0f;
        DrawSoftOvalShadow(g, shImg, drawX, drawY, 13.0f, 3.4f, 92);
        g->SetColorizeImages(true);
        g->SetColor(Sexy::Color(cr, cg, cb, 255));
        DrawFlippedOrNormal(g, vImg, drawX, drawY - 23.0f - hop, (a.dir == CharDir::LEFT) ? -0.62f : 0.62f, 0.62f);
        g->SetColorizeImages(false);
    }
}

// wb79 experiment (reverted): world viewport culling measured 0 skipped sprites/frame at the
// shipping 20:9 camera (zoom 1.08 shows the full 1024-wide town), and -O3 draw p50 gained nothing
// (L1 0.091->0.086ms, L30 0.148->0.158ms, n=4 interleaved) even though this pass is ~51% of draw --
// the earlier "130us world / 0.48ms frame" figures came from -O0 builds (~3x inflated), so the
// absolute room here is a few dozen microseconds at most. Do not re-add culling without new numbers.
void MeowburgTheme::DrawWorld(Sexy::Graphics* g, Sexy::ResourceManager* res, float animTime) {
    if (!res) return;
    auto& gl = GameLogic::Inst();

    DrawChapterBackdrop(g, res, gl, animTime);
    DrawRoadNetwork(g, res, gl);

    // Chapter static props & border trees placed safely outside compact plots, streets, and Episode 1 coastal water
    const int curEp = LevelConfig::GetEpisodeForLevel(gl.mConfig.levelIdx);
    float maxTreeY = 590.0f;
    if (curEp == 1) {
        float maxContentY = 440.0f;
        for (const auto& p : gl.mPlots) maxContentY = std::max(maxContentY, p.pos.y + 196.0f);
        for (const auto& nd : gl.mRoad.mNodes) maxContentY = std::max(maxContentY, nd.y + 14.0f);
        int shoreY = std::clamp(std::max(472, (int)std::ceil(maxContentY) + 14), 472, 566);
        maxTreeY = std::min(590.0f, (float)shoreY + 12.0f);
    }
    struct TreeProp { float x; float y; float sc; int kind; bool flipX = false; };
    std::vector<TreeProp> trees;
    auto clearForTree = [&](float x, float y) -> bool {
        if (y < 84.0f || y > maxTreeY) return false;
        for (const auto& p : gl.mPlots) {
            float dx = x - (p.pos.x + 128.0f);
            float dy = y - (p.pos.y + 132.0f);
            float rx = (dy < 0.0f) ? 94.0f : 104.0f;
            float ry = (dy < 0.0f) ? 50.0f : 92.0f;
            if ((dx / rx) * (dx / rx) + (dy / ry) * (dy / ry) < 1.0f) return false;
        }
        if (!gl.mRoad.IsEmpty()) {
            RoadProjection rp = gl.mRoad.ProjectPointToRoad({x, y});
            if (rp.distSq < 44.0f * 44.0f) return false;
            RoadProjection rpCan = gl.mRoad.ProjectPointToRoad({x, y - 28.0f});
            if (rpCan.distSq < 30.0f * 30.0f) return false;
        }
        for (const auto& t : trees) {
            float dx = x - t.x;
            float dy = y - t.y;
            if (dx * dx + dy * dy < 48.0f * 48.0f) return false;
        }
        return true;
    };

    for (const auto& mp : gl.mConfig.staticProps) {
        if (mp.x < -80 || mp.x > 1104 || mp.y < 84 || mp.y > 590) continue;
        if (clearForTree((float)mp.x, (float)mp.y)) {
            trees.push_back({(float)mp.x, (float)mp.y, 0.72f, std::abs(mp.propIndex) % 4, (std::abs(mp.propIndex) % 2) == 1});
        }
    }

    const TreeProp candidates[] = {
        // Grounded north-foothill base woodland (y >= 152 so trunks sit solidly on meadow grass, never in sky)
        {-110, 158, 0.80f, 0, false}, {-38, 156, 0.74f, 1, true},  {48, 162, 0.70f, 2, false},
        {138, 154, 0.76f, 0, true},    {228, 160, 0.68f, 3, false}, {318, 154, 0.78f, 1, false},
        {406, 158, 0.72f, 2, true},   {492, 154, 0.66f, 0, false}, {588, 160, 0.74f, 1, true},
        {678, 156, 0.78f, 2, false},   {768, 162, 0.68f, 3, true}, {858, 154, 0.76f, 0, false},
        {948, 160, 0.74f, 1, true},   {1042, 156, 0.82f, 2, false}, {1126, 162, 0.80f, 0, true},
        // Asymmetric flank & corner clusters solidly planted on meadow grass
        {-72, 248, 0.84f, 0, true},   {-56, 396, 0.78f, 2, false}, {-68, 492, 0.80f, 1, true},
        {1094, 224, 0.84f, 1, false}, {1076, 368, 0.76f, 0, true}, {1090, 494, 0.82f, 2, false},
        {58, 198, 0.68f, 1, false},   {964, 194, 0.72f, 2, true},  {968, 342, 0.68f, 3, false},
        {72, 542, 0.70f, 1, true},    {946, 548, 0.74f, 0, false}, {322, 566, 0.66f, 3, true},
        {762, 562, 0.68f, 2, false},
    };
    for (const auto& c : candidates) {
        if (clearForTree(c.x, c.y)) trees.push_back(c);
    }

    // Scatter small grass tufts across the open meadow. The background art is a near
    // flat colour across its lower 60% (measured colour sigma 8-12 vs 33-45 in the
    // hills), which is what made the play area read as bare. These are cheap, static,
    // seeded per level, and skipped anywhere a plot/road already sits.
    struct GrassTuft { float x; float y; float sc; int kind; bool flipX; };
    std::vector<GrassTuft> tufts;
    {
        unsigned seed = 0x9E3779B9u ^ (unsigned)(gl.mConfig.levelIdx * 2654435761u);
        auto rnd = [&seed]() -> unsigned {
            seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
            return seed;
        };
        auto clearForTuft = [&](float x, float y) -> bool {
            if (y < 96.0f || y > 610.0f) return false;
            for (const auto& p : gl.mPlots) {
                float dx = x - (p.pos.x + 128.0f);
                float dy = y - (p.pos.y + 150.0f);
                if ((dx / 118.0f) * (dx / 118.0f) + (dy / 108.0f) * (dy / 108.0f) < 1.0f) return false;
            }
            if (!gl.mRoad.IsEmpty()) {
                RoadProjection rp = gl.mRoad.ProjectPointToRoad({x, y});
                if (rp.distSq < 34.0f * 34.0f) return false;
            }
            for (const auto& t : trees) {
                float dx = x - t.x, dy = y - t.y;
                if (dx * dx + dy * dy < 52.0f * 52.0f) return false;
            }
            for (const auto& g2 : tufts) {
                float dx = x - g2.x, dy = y - g2.y;
                if (dx * dx + dy * dy < 22.0f * 22.0f) return false;
            }
            return true;
        };
        // Now that bg_meadow_* carries rich commercial turf texture & clover patches,
        // keep only a sparse accent of flowering bush_1 clusters (kind = 3, never mini trees!).
        for (int cluster = 0; cluster < 18; ++cluster) {
            float cx = (float)(rnd() % 1280u) - 128.0f;
            float cy = 112.0f + (float)(rnd() % 470u);
            int perCluster = 1 + (int)(rnd() % 2u);
            for (int k = 0; k < perCluster; ++k) {
                float ang = (float)(rnd() % 628u) * 0.01f;
                float rad = 16.0f + (float)(rnd() % 38u);
                float x = cx + std::cos(ang) * rad;
                float y = cy + std::sin(ang) * rad * 0.55f;
                if (!clearForTuft(x, y)) continue;
                GrassTuft gt;
                gt.x = x;
                gt.y = y;
                gt.sc = 0.24f + (float)(rnd() % 100u) * 0.0010f;
                gt.kind = 3; // bush_1 only (no miniature apple/pine trees on grass!)
                gt.flipX = (rnd() & 1u) != 0u;
                tufts.push_back(gt);
            }
        }
    }

    // Collect safe roadside 3D streetlamps near intersections for warm point-light pools
    struct LampProp { float x; float y; };
    std::vector<LampProp> lamps;
    auto clearForLamp = [&](float x, float y) -> bool {
        if (x < -40.0f || x > 1064.0f || y < 146.0f || y > 580.0f) return false;
        for (const auto& p : gl.mPlots) {
            float dx = x - (p.pos.x + 128.0f);
            float dy = y - (p.pos.y + 132.0f);
            if (dx * dx + dy * dy < 104.0f * 104.0f) return false;
        }
        if (!gl.mRoad.IsEmpty()) {
            RoadProjection rp = gl.mRoad.ProjectPointToRoad({x, y});
            if (rp.distSq < 22.0f * 22.0f) return false;
        }
        for (const auto& t : trees) {
            float dx = x - t.x;
            float dy = y - t.y;
            if (dx * dx + dy * dy < 54.0f * 54.0f) return false;
        }
        for (const auto& lp : lamps) {
            float dx = x - lp.x;
            float dy = y - lp.y;
            if (dx * dx + dy * dy < 140.0f * 140.0f) return false;
        }
        return true;
    };
    for (int u = 0; u < (int)gl.mRoad.mNodes.size() && lamps.size() < 5; ++u) {
        if (gl.mRoad.mAdj[u].size() < 2) continue;
        Vec2f nd = gl.mRoad.mNodes[u];
        const float offs[4][2] = {{0.0f, -29.0f}, {29.0f, -18.0f}, {-29.0f, -18.0f}, {0.0f, 30.0f}};
        for (const auto& of : offs) {
            if (clearForLamp(nd.x + of[0], nd.y + of[1])) {
                lamps.push_back({nd.x + of[0], nd.y + of[1]});
                break;
            }
        }
    }

    float ambR = 255.0f, ambG = 255.0f, ambB = 255.0f, warmLightFactor = 0.0f;
    ComputeExteriorLight(ambR, ambG, ambB, warmLightFactor);
    const Sexy::Color extTint((int)ambR, (int)ambG, (int)ambB, 255);
    Sexy::Image* lightPoolImg = res->GetImage("IMAGE_MEOW_LIGHT_POOL");
    Sexy::Image* softShadowImg = res->GetImage("IMAGE_MEOW_SOFT_SHADOW");

    // Ground Warm Point-Light Pools pass (AFTER roads, BEFORE buildings/cats/lamps so light spills naturally across cobblestones & grass!)
    if (warmLightFactor > 0.03f && lightPoolImg) {
        g->SetDrawMode(Sexy::DRAWMODE_ADDITIVE);
        g->SetColorizeImages(true);
        for (int i = 0; i < (int)lamps.size(); ++i) {
            const auto& lp = lamps[i];
            // [Mission 2] slow 0.90..1.00 breathing, period 3..6 s staggered by the lamp position
            const float flk = LightBreath(lp.x, lp.y, animTime);
            int aOuter = (int)(warmLightFactor * flk * 84.0f);
            int aInner = (int)(warmLightFactor * flk * 36.0f);
            g->SetColor(Sexy::Color(255, 196, 92, aOuter));
            DrawFlippedOrNormal(g, lightPoolImg, lp.x, lp.y + 4.0f, 1.12f, 0.76f);
            g->SetColor(Sexy::Color(255, 220, 140, aInner));
            DrawFlippedOrNormal(g, lightPoolImg, lp.x, lp.y + 3.0f, 0.48f, 0.32f);
        }
        for (int i = 0; i < (int)gl.mPlots.size(); ++i) {
            const auto& p = gl.mPlots[i];
            if (p.buildingType <= 0 || p.jobType != PlotJobType::NONE || p.isBroken) continue;
            const PlotOrientation ori = GetPlotOrientation(gl, i);
            Vec2f doorW = {p.pos.x + (float)ori.doorRelX, p.pos.y + (float)ori.doorRelY};
            const float flk = LightBreath(doorW.x, doorW.y, animTime);
            int aHouse = (int)(warmLightFactor * flk * 56.0f);
            g->SetColor(Sexy::Color(255, 198, 98, aHouse));
            DrawFlippedOrNormal(g, lightPoolImg, doorW.x, doorW.y + 4.0f, 0.96f, 0.70f);
            // Secondary subtle spill beneath side wall window
            float sideX = p.pos.x + 128.0f - (float)ori.doorSide * 34.0f;
            g->SetColor(Sexy::Color(255, 192, 92, (int)(aHouse * 0.40f)));
            DrawFlippedOrNormal(g, lightPoolImg, sideX, p.pos.y + 178.0f, 0.68f, 0.48f);
        }
        g->SetColorizeImages(false);
        g->SetDrawMode(Sexy::DRAWMODE_NORMAL);
    }

    std::vector<float> northPassXs;
    auto pushPassX = [&](float x) {
        for (float ex : northPassXs) if (std::fabs(ex - x) < 64.0f) return;
        northPassXs.push_back(std::clamp(x, 60.0f, 964.0f));
    };
    for (int u = 0; u < (int)gl.mRoad.mNodes.size(); ++u) {
        Vec2f a = gl.mRoad.mNodes[u];
        for (int v : gl.mRoad.mAdj[u]) {
            if (u >= v) continue;
            Vec2f b = gl.mRoad.mNodes[v];
            if ((a.y < 82.0f && b.y >= 82.0f) || (b.y < 82.0f && a.y >= 82.0f)) {
                float t = (82.0f - a.y) / (b.y - a.y);
                pushPassX(a.x + (b.x - a.x) * t);
            }
        }
    }

    struct RenderItem {
        float sortY = 0.0f;
        int kind = 0; // 0=plot, 1=agent, 2=tree, 3=lamp, 4=north pass archway, 5=grass tuft
        int idx = 0;
    };
    std::vector<RenderItem> items;
    items.reserve(gl.mPlots.size() + gl.mAgents.size() + trees.size() + lamps.size() + northPassXs.size());
    // Depth-sort key is doorPos.y (the door's ground contact), not pos.y + 203 (the
    // sprite's opaque bottom). The two differ by 13-39px depending on building type,
    // because door offsets are a per-type table. That is deliberate -- the door is what
    // a character walks to -- and a sweep of all 39 levels finds 0 orderings where a
    // nearer plot is drawn before a farther one. Keep HitTestPlot's reverse sort in
    // Board.cpp in sync if this key ever changes.
    for (int i = 0; i < (int)gl.mPlots.size(); ++i) items.push_back({gl.mPlots[i].doorPos.y, 0, i});
    for (int i = 0; i < (int)gl.mAgents.size(); ++i) {
        if (gl.mAgents[i].active && (gl.mAgents[i].kind == AgentKind::WORKER || gl.mAgents[i].pos.y >= 74.0f)) {
            items.push_back({gl.mAgents[i].pos.y, 1, i});
        }
    }
    for (int i = 0; i < (int)trees.size(); ++i) items.push_back({trees[i].y, 2, i});
    for (int i = 0; i < (int)lamps.size(); ++i) items.push_back({lamps[i].y, 3, i});
    for (int i = 0; i < (int)northPassXs.size(); ++i) items.push_back({82.0f, 4, i});
    for (int i = 0; i < (int)tufts.size(); ++i) items.push_back({tufts[i].y, 5, i});
    std::stable_sort(items.begin(), items.end(), [](const RenderItem& a, const RenderItem& b) {
        return a.sortY < b.sortY;
    });

    Sexy::Image* treeImgs[4] = {
        res->GetImage("IMAGE_MEOW_TREE_1"),
        res->GetImage("IMAGE_MEOW_TREE_2"),
        res->GetImage("IMAGE_MEOW_TREE_3"),
        res->GetImage("IMAGE_MEOW_BUSH_1")
    };
    Sexy::Image* treeMapleImgs[4] = {
        res->GetImage("IMAGE_MEOW_TREE_1_MAPLE"),
        res->GetImage("IMAGE_MEOW_TREE_2_MAPLE"),
        res->GetImage("IMAGE_MEOW_TREE_3_MAPLE"),
        res->GetImage("IMAGE_MEOW_BUSH_1_MAPLE")
    };
    Sexy::Image* treeSnowImgs[4] = {
        res->GetImage("IMAGE_MEOW_TREE_1_SNOW"),
        res->GetImage("IMAGE_MEOW_TREE_2_SNOW"),
        res->GetImage("IMAGE_MEOW_TREE_3_SNOW"),
        res->GetImage("IMAGE_MEOW_BUSH_1_SNOW")
    };
    Sexy::Image* passArchImg = res->GetImage("IMAGE_MEOW_PROP_PASS_ARCH");
    Sexy::Image* lampImg = res->GetImage("IMAGE_MEOW_PROP_LAMP");
    Sexy::Image* lampGlowImg = res->GetImage("IMAGE_MEOW_PROP_LAMP_GLOW");
    Sexy::Image* glowImg = res->GetImage("IMAGE_MEOW_PLOT_GLOW");
    Sexy::Image* warmGlowImg = res->GetImage("IMAGE_MEOW_HOUSE_WARM_GLOW");
    Sexy::Image* fxGlowImg = res->GetImage("IMAGE_MEOW_WEATHER_GLOW");
    Sexy::Image* yarnImg = res->GetImage("IMAGE_MEOW_SPIRIT_YARN");
    Sexy::Image* cloudImg = res->GetImage("IMAGE_MEOW_LEAKY_CLOUD");
    Sexy::Image* dustImg = res->GetImage("IMAGE_MEOW_FX_DUST_PUFF");
    Sexy::Image* sparkImg = res->GetImage("IMAGE_MEOW_FX_SPARKLE");
    Sexy::Image* coinImg = res->GetImage("IMAGE_MEOW_ICON_COIN");
    Sexy::Image* pillImg = res->GetImage("IMAGE_MEOW_PILL_HUD");

    const float windBoost = std::max(GetWeatherFactor(CatWeatherType::MAPLE_WIND), GetWeatherFactor(CatWeatherType::DRIZZLE));
    const float fSnowW = std::clamp(std::max(GetWeatherFactor(CatWeatherType::SNOWFALL),
        (LevelConfig::GetEpisodeForLevel(gl.mConfig.levelIdx) == 4) ? 0.85f : 0.0f), 0.0f, 1.0f);
    const float fMapleW = std::clamp(std::max(GetWeatherFactor(CatWeatherType::MAPLE_WIND),
        (LevelConfig::GetEpisodeForLevel(gl.mConfig.levelIdx) == 2) ? 0.72f : 0.0f), 0.0f, 1.0f);
    const float fNightW = std::clamp(std::max(GetWeatherFactor(CatWeatherType::STARLIGHT),
        (LevelConfig::GetEpisodeForLevel(gl.mConfig.levelIdx) == 6) ? 0.55f : 0.0f), 0.0f, 1.0f);

    for (const auto& it : items) {
        if (it.kind == 4) {
            if (passArchImg) {
                float ax = northPassXs[it.idx];
                DrawSoftOvalShadow(g, softShadowImg, ax, 82.0f, 38.0f, 9.0f, 48);
                g->SetColorizeImages(true);
                g->SetColor(extTint);
                DrawFlippedOrNormal(g, passArchImg, ax, 54.0f, 0.78f, 0.78f);
                g->SetColorizeImages(false);
                if (warmLightFactor > 0.08f && fxGlowImg) {
                    const float flk = LightBreath(ax, 50.0f, animTime);
                    g->SetDrawMode(Sexy::DRAWMODE_ADDITIVE);
                    g->SetColorizeImages(true);
                    g->SetColor(Sexy::Color(255, 214, 118, (int)(warmLightFactor * flk * 140.0f)));
                    DrawFlippedOrNormal(g, fxGlowImg, ax, 50.0f, 0.65f, 0.65f);
                    g->SetColorizeImages(false);
                    g->SetDrawMode(Sexy::DRAWMODE_NORMAL);
                }
            }
        } else if (it.kind == 2) {
            const auto& t = trees[it.idx];
            int ti = t.kind % 4;
            bool useSnowAsset = (fSnowW >= 0.45f) && treeSnowImgs[ti];
            bool useMapleAsset = !useSnowAsset && (fMapleW >= 0.45f) && treeMapleImgs[ti];
            Sexy::Image* tImg = useSnowAsset ? treeSnowImgs[ti] : (useMapleAsset ? treeMapleImgs[ti] : treeImgs[ti]);
            if (!tImg) tImg = res->GetImage("IMAGE_MEOW_PROP_TREE");
            if (tImg) {
                float yOff = (t.kind == 3) ? 26.0f : 56.0f;
                double sway = std::sin(animTime * (1.5f + windBoost * 1.4f) + t.x * 0.025f) * (0.022 + windBoost * 0.035);
                DrawSoftOvalShadow(g, softShadowImg, t.x, t.y + 2.0f,
                                   (t.kind == 3 ? 26.0f : 34.0f) * t.sc, 9.5f * t.sc, 78);
                float tr = ambR * (1.0f - fNightW * (useSnowAsset ? 0.56f : 0.44f));
                float tg = ambG * (1.0f - fNightW * (useSnowAsset ? 0.44f : 0.36f));
                float tb = ambB * (1.0f - fNightW * (useSnowAsset ? 0.24f : 0.22f));
                if (!useSnowAsset && fSnowW > 0.05f && fNightW < 0.7f) {
                    float sw = fSnowW * (1.0f - fNightW * 0.65f);
                    tr = tr * (1.0f - sw * 0.34f);
                    tg = tg * (1.0f - sw * 0.12f);
                    tb = std::min(255.0f, tb * (1.0f + sw * 0.08f));
                } else if (!useMapleAsset && !useSnowAsset && fMapleW > 0.05f && t.kind != 1) {
                    tr = std::min(255.0f, tr * (1.0f + fMapleW * 0.10f));
                    tg = tg * (1.0f - fMapleW * 0.22f);
                    tb = tb * (1.0f - fMapleW * 0.44f);
                }
                g->SetColorizeImages(true);
                g->SetColor(Sexy::Color(std::clamp((int)tr, 0, 255), std::clamp((int)tg, 0, 255), std::clamp((int)tb, 0, 255), 246));
                DrawFlippedOrNormal(g, tImg, t.x, t.y - yOff * t.sc, t.flipX ? -t.sc : t.sc, t.sc, sway);
                g->SetColorizeImages(false);
            }
        } else if (it.kind == 5) {
            const auto& gt = tufts[it.idx];
            int ti = gt.kind % 4;
            bool useSnowAsset = (fSnowW >= 0.45f) && treeSnowImgs[ti];
            bool useMapleAsset = !useSnowAsset && (fMapleW >= 0.45f) && treeMapleImgs[ti];
            Sexy::Image* tImg = useSnowAsset ? treeSnowImgs[ti] : (useMapleAsset ? treeMapleImgs[ti] : treeImgs[ti]);
            if (tImg) {
                // Tufts reuse the foliage art at ~1/4 scale so the meadow picks up the
                // same palette as the treeline instead of introducing new colours.
                float tr = ambR * (1.0f - fNightW * 0.44f);
                float tg = ambG * (1.0f - fNightW * 0.36f);
                float tb = ambB * (1.0f - fNightW * 0.22f);
                g->SetColorizeImages(true);
                g->SetColor(Sexy::Color(std::clamp((int)tr, 0, 255),
                                        std::clamp((int)tg, 0, 255),
                                        std::clamp((int)tb, 0, 255), 232));
                double sway = std::sin(animTime * (1.8f + windBoost * 1.6f) + gt.x * 0.031f) * (0.02 + windBoost * 0.03);
                DrawFlippedOrNormal(g, tImg, gt.x, gt.y, (gt.flipX ? -1.0f : 1.0f) * gt.sc, gt.sc, sway);
                g->SetColorizeImages(false);
            }
        } else if (it.kind == 3) {
            const auto& lp = lamps[it.idx];
            if (lampImg) {
                DrawSoftOvalShadow(g, softShadowImg, lp.x, lp.y + 1.0f, 12.0f, 4.0f, 44);
                g->SetColorizeImages(true);
                g->SetColor(extTint);
                DrawFlippedOrNormal(g, lampImg, lp.x, lp.y - 34.0f, 0.56f, 0.56f);
                g->SetColorizeImages(false);

                float lampVis = std::max(0.28f, warmLightFactor);
                const float flk = LightBreath(lp.x, lp.y - 34.0f, animTime);
                g->SetDrawMode(Sexy::DRAWMODE_ADDITIVE);
                g->SetColorizeImages(true);
                if (lampGlowImg) {
                    g->SetColor(Sexy::Color(255, 224, 146, (int)(lampVis * flk * 192.0f)));
                    DrawFlippedOrNormal(g, lampGlowImg, lp.x, lp.y - 34.0f, 0.56f, 0.56f);
                }
                if (fxGlowImg && warmLightFactor > 0.05f) {
                    g->SetColor(Sexy::Color(255, 212, 118, (int)(warmLightFactor * flk * 64.0f)));
                    DrawFlippedOrNormal(g, fxGlowImg, lp.x, lp.y - 54.0f, 0.85f, 0.85f);
                }
                g->SetColorizeImages(false);
                g->SetDrawMode(Sexy::DRAWMODE_NORMAL);
            }
        } else if (it.kind == 0) {
            const auto& p = gl.mPlots[it.idx];
            const PlotOrientation ori = GetPlotOrientation(gl, it.idx);
            const Vec2f doorW = {p.pos.x + (float)ori.doorRelX, p.pos.y + (float)ori.doorRelY};
            const float faceScaleX = ori.flipX ? -1.0f : 1.0f;
            int px = (int)p.pos.x;
            int py = (int)p.pos.y;
            // Mission 2: Board writes mPlotLiftPx on build completion (easeOutBack 0->-6->0 px);
            // subtracting it here shifts the whole plot art block, and 0 at rest keeps every static
            // frame byte-identical to the baseline.
            if (it.idx >= 0 && it.idx < 32) py -= (int)std::lround(mPlotLiftPx[it.idx]);

            const bool isSel = (it.idx == gl.mSelectedPlot);
            if ((p.hoverAlpha > 0.02f || p.selectAlpha > 0.02f || isSel) && glowImg) {
                float a = std::clamp(std::max(p.hoverAlpha * 0.75f, isSel ? std::max(0.85f, p.selectAlpha) : p.selectAlpha), 0.0f, 1.0f);
                // [Mission 2] gentle breathing halo: alpha + additive spill swell +-8%, 2.6 s cycle.
                const float pulse = 0.96f + 0.08f * std::sin(animTime * 2.4f);
                int gr = (int)std::round(255.0f + (238.0f - 255.0f) * fNightW);
                int gg = (int)std::round(236.0f + (218.0f - 236.0f) * fNightW);
                int gb = (int)std::round(174.0f + (154.0f - 174.0f) * fNightW);
                g->SetColorizeImages(true);
                g->SetColor(Sexy::Color(gr, gg, gb, (int)(a * pulse * 136.0f)));
                g->DrawImage(glowImg, px, py + 72);
                g->SetColorizeImages(false);
                if (isSel && fxGlowImg) {
                    g->SetDrawMode(Sexy::DRAWMODE_ADDITIVE);
                    g->SetColorizeImages(true);
                    g->SetColor(Sexy::Color(255, 232, 148, (int)(a * pulse * 92.0f)));
                    DrawFlippedOrNormal(g, fxGlowImg, (float)px + 128.0f, (float)py + 168.0f, 3.2f * pulse, 1.4f * pulse);
                    g->SetColorizeImages(false);
                    g->SetDrawMode(Sexy::DRAWMODE_NORMAL);
                }
            }

            // Compute Party-Animals squash & bounce transform anchored on ground baseline (py + 192)
            float jobFrac = std::clamp(p.jobProgress / 100.0f, 0.0f, 1.0f);
            float hammerImpact = (p.jobType != PlotJobType::NONE && p.arrivedWorkers > 0)
                ? std::pow(std::max(0.0f, std::sin(p.hammerPhase * 1.3f)), 4.0f)
                : 0.0f;
            float popBounce = 0.0f;
            if (p.starPopTimer > 0.0f && p.jobType == PlotJobType::NONE) {
                float pt = std::clamp(1.0f - p.starPopTimer / 0.75f, 0.0f, 1.0f);
                popBounce = std::exp(-4.5f * pt) * std::sin(pt * 15.0f) * 0.16f;
            }
            float bScaleX = 1.0f + hammerImpact * 0.075f - popBounce * 0.65f;
            float bScaleY = 1.0f - hammerImpact * 0.095f + popBounce;
            auto drawAnchored = [&](Sexy::Image* img, float sx, float sy, const Sexy::Rect* src = nullptr) {
                if (!img) return;
                float cyOff = src ? ((float)src->mY + (float)src->mHeight * 0.5f - 192.0f) : (128.0f - 192.0f);
                DrawFlippedOrNormal(g, img, (float)px + 128.0f, (float)py + 192.0f + cyOff * sy, faceScaleX * sx, sy, 0.0, src);
            };

            if (p.jobType == PlotJobType::BUILD) {
                Sexy::Image* empSnow = (fSnowW >= 0.45f) ? res->GetImage("IMAGE_MEOW_PLOT_EMPTY_SNOW") : nullptr;
                if (Sexy::Image* emp = empSnow ? empSnow : res->GetImage("IMAGE_MEOW_PLOT_EMPTY")) {
                    float er = ambR * (1.0f - fNightW * (empSnow ? 0.62f : 0.42f)) * (empSnow ? 1.0f : (1.0f - fSnowW * (1.0f - fNightW) * 0.28f));
                    float eg = ambG * (1.0f - fNightW * (empSnow ? 0.52f : 0.36f)) * (empSnow ? 1.0f : (1.0f - fSnowW * (1.0f - fNightW) * 0.12f));
                    float eb = ambB * (1.0f - fNightW * (empSnow ? 0.34f : 0.20f));
                    g->SetColorizeImages(true);
                    g->SetColor(Sexy::Color(std::clamp((int)er, 0, 255), std::clamp((int)eg, 0, 255), std::clamp((int)eb, 0, 255), 255));
                    drawAnchored(emp, 1.0f, 1.0f);
                    g->SetColorizeImages(false);
                }
                if (p.arrivedWorkers == 0) {
                    if (Sexy::Image* h = GetHouseImage(res, p.targetBuildingType)) {
                        int bpAlpha = 72 + (int)(28.0f * (0.5f + 0.5f * std::sin(animTime * 4.5f)));
                        float bob = std::sin(animTime * 3.8f) * 2.5f;
                        g->SetColorizeImages(true);
                        g->SetColor(Sexy::Color(255, 248, 224, bpAlpha));
                        DrawFlippedOrNormal(g, h, (float)px + 128.0f, (float)py + 126.0f + bob, faceScaleX * 0.94f, 0.94f);
                        g->SetColorizeImages(false);
                    }
                } else {
                    float scafGrow = std::clamp(0.72f + jobFrac * 0.75f, 0.72f, 1.0f);
                    // Fade the scaffolding out in step with the reveal, not after it.
                    // Previously it held full opacity until 0.72 and then vanished by
                    // 0.96, so the scaffold covered ~77% of the rising house for the
                    // first 2.5s and the growth was effectively invisible.
                    float scafAlpha = (jobFrac <= 0.30f) ? 1.0f
                        : std::clamp(1.0f - (jobFrac - 0.30f) / 0.60f, 0.0f, 1.0f);
                    if (jobFrac >= 0.16f) {
                        if (Sexy::Image* h = GetHouseImage(res, p.targetBuildingType)) {
                            Sexy::Rect ob = h->GetOpaqueBounds(0);
                            int topY = std::min(ob.mY, 150);
                            // Every building sprite's opaque content ends at y=203, but
                            // this used to stop at 200, so the last 3px of foundation
                            // popped in the instant the job completed.
                            int botY = 204;
                            int fullH = std::max(40, botY - topY);
                            float reveal = std::clamp((jobFrac - 0.16f) / 0.74f, 0.0f, 1.0f);
                            int visH = std::max(14, (int)std::round((float)fullH * reveal));
                            int srcY = botY - visH;
                            Sexy::Rect rSrc(0, srcY, h->mWidth, visH);
                            g->SetColorizeImages(true);
                            g->SetColor(extTint);
                            drawAnchored(h, bScaleX, bScaleY, &rSrc);
                            g->SetColorizeImages(false);
                        }
                    }
                    if (scafAlpha > 0.04f) {
                        if (Sexy::Image* scaf = res->GetImage("IMAGE_MEOW_PLOT_SCAFFOLD")) {
                            g->SetColorizeImages(true);
                            g->SetColor(Sexy::Color((int)ambR, (int)ambG, (int)ambB, (int)(scafAlpha * 255.0f)));
                            drawAnchored(scaf, bScaleX, bScaleY * scafGrow);
                            g->SetColorizeImages(false);
                        }
                    }
                }
            } else {
                Sexy::Image* empSnow = (p.buildingType == 0 && fSnowW >= 0.45f) ? res->GetImage("IMAGE_MEOW_PLOT_EMPTY_SNOW") : nullptr;
                if (Sexy::Image* pImg = empSnow ? empSnow : GetPlotImage(res, p)) {
                    float dShrink = (p.jobType == PlotJobType::DEMOLISH) ? (1.0f - jobFrac * 0.52f) : 1.0f;
                    int dAlpha = (p.jobType == PlotJobType::DEMOLISH) ? std::max(70, (int)((1.0f - jobFrac * 0.72f) * 255.0f)) : 255;
                    g->SetColorizeImages(true);
                    if (!p.isOwned && p.buildingType > 0) {
                        g->SetColor(Sexy::Color((int)(ambR * 0.88f), (int)(ambG * 0.86f), (int)(ambB * 0.83f), 238));
                        drawAnchored(pImg, bScaleX, bScaleY);
                    } else if (dAlpha < 255) {
                        g->SetColor(Sexy::Color((int)ambR, (int)ambG, (int)ambB, dAlpha));
                        drawAnchored(pImg, bScaleX * (1.0f + jobFrac * 0.14f), bScaleY * dShrink);
                    } else if (p.buildingType == 0) {
                        float er = ambR * (1.0f - fNightW * (empSnow ? 0.62f : 0.42f)) * (empSnow ? 1.0f : (1.0f - fSnowW * (1.0f - fNightW) * 0.28f));
                        float eg = ambG * (1.0f - fNightW * (empSnow ? 0.52f : 0.36f)) * (empSnow ? 1.0f : (1.0f - fSnowW * (1.0f - fNightW) * 0.12f));
                        float eb = ambB * (1.0f - fNightW * (empSnow ? 0.34f : 0.20f));
                        g->SetColor(Sexy::Color(std::clamp((int)er, 0, 255), std::clamp((int)eg, 0, 255), std::clamp((int)eb, 0, 255), 255));
                        drawAnchored(pImg, bScaleX, bScaleY);
                    } else {
                        g->SetColor(extTint);
                        drawAnchored(pImg, bScaleX, bScaleY);
                    }
                    g->SetColorizeImages(false);
                }
            }

            // Pixel-aligned 3D Window & Doorway Interior Emission + soft cozy porch halo in Night / Rain / Snow!
            if (warmLightFactor > 0.03f && p.buildingType > 0 && p.jobType == PlotJobType::NONE && !p.isBroken) {
                const float flk = LightBreath(doorW.x, doorW.y + 2.0f, animTime);
                g->SetDrawMode(Sexy::DRAWMODE_ADDITIVE);
                g->SetColorizeImages(true);
                if (Sexy::Image* hGlow = GetHouseGlowImage(res, p.buildingType)) {
                    g->SetColor(Sexy::Color(255, 224, 152, (int)(warmLightFactor * flk * 198.0f)));
                    drawAnchored(hGlow, bScaleX, bScaleY);
                }
                if (warmGlowImg) {
                    g->SetColor(Sexy::Color(255, 218, 134, (int)(warmLightFactor * flk * 52.0f)));
                    DrawFlippedOrNormal(g, warmGlowImg, doorW.x, doorW.y - 26.0f, 0.90f, 0.82f);
                }
                g->SetColorizeImages(false);
                g->SetDrawMode(Sexy::DRAWMODE_NORMAL);
            }

            // Hammer-impact & Upgrade sparkles + localized hammer impact flash + Completion pop starbursts
            if (p.jobType != PlotJobType::NONE && p.arrivedWorkers > 0) {
                if (hammerImpact > 0.25f) {
                    if (fxGlowImg) {
                        g->SetDrawMode(Sexy::DRAWMODE_ADDITIVE);
                        g->SetColorizeImages(true);
                        g->SetColor(Sexy::Color(255, 232, 142, (int)(hammerImpact * 56.0f)));
                        DrawFlippedOrNormal(g, fxGlowImg, doorW.x + (ori.doorSide >= 0 ? 12.0f : -12.0f), doorW.y - 32.0f,
                                            0.38f + hammerImpact * 0.22f, 0.38f + hammerImpact * 0.22f);
                        g->SetColorizeImages(false);
                        g->SetDrawMode(Sexy::DRAWMODE_NORMAL);
                    }
                    if (sparkImg) {
                        g->SetColorizeImages(true);
                        g->SetColor(Sexy::Color(255, 244, 156, (int)(hammerImpact * 158.0f)));
                        float s1 = 0.28f + hammerImpact * 0.22f;
                        DrawFlippedOrNormal(g, sparkImg, doorW.x - (ori.doorSide >= 0 ? 12.0f : -12.0f), doorW.y - 24.0f, s1, s1, p.hammerPhase);
                        DrawFlippedOrNormal(g, sparkImg, doorW.x + (ori.doorSide >= 0 ? 10.0f : -10.0f), doorW.y - 42.0f, s1 * 0.75f, s1 * 0.75f, -p.hammerPhase);
                        g->SetColorizeImages(false);
                    }
                }
                if (p.jobType == PlotJobType::UPGRADE && sparkImg) {
                    g->SetColorizeImages(true);
                    for (int k = 0; k < 3; ++k) {
                        float ph = std::fmod(animTime * 1.4f + (float)k * 0.33f, 1.0f);
                        float ox = std::sin(ph * 6.283f + k) * 34.0f;
                        float oy = (float)py + 186.0f - ph * 110.0f;
                        int sa = (int)(std::sin(ph * 3.14159f) * 230.0f);
                        g->SetColor(Sexy::Color(255, 240, 128, sa));
                        DrawFlippedOrNormal(g, sparkImg, (float)px + 128.0f + ox, oy, 0.45f, 0.45f, animTime * 3.0f);
                    }
                    g->SetColorizeImages(false);
                }
            } else if (p.starPopTimer > 0.0f && sparkImg) {
                float pt = std::clamp(1.0f - p.starPopTimer / 0.75f, 0.0f, 1.0f);
                int sa = (int)((1.0f - pt) * 245.0f);
                g->SetColorizeImages(true);
                g->SetColor(Sexy::Color(255, 246, 148, sa));
                for (int k = 0; k < 4; ++k) {
                    float ang = k * 1.5708f + 0.5f;
                    float rad = 18.0f + pt * 46.0f;
                    DrawFlippedOrNormal(g, sparkImg, (float)px + 128.0f + std::cos(ang) * rad,
                                        (float)py + 122.0f + std::sin(ang) * rad * 0.65f - pt * 18.0f,
                                        0.55f - pt * 0.2f, 0.55f - pt * 0.2f, pt * 3.0f);
                }
                g->SetColorizeImages(false);
            }

            DrawBuildingUpgrades(g, res, p, ori, animTime);

            // For-Sale / 待购 signs are drawn in a dedicated overlay pass further down
            // (after every plot sprite). Drawing them inside the Y-sorted loop meant a
            // southern plot's sprite could paint over a northern plot's sign -- 58 such
            // overlaps across the 39 levels.

            // Upgrade stars neatly tucked along front garden rim
            if (p.isOwned && p.buildingType > 0 && p.upgradeLevel > 0 && p.jobType == PlotJobType::NONE) {
                if (Sexy::Image* star = res->GetImage("IMAGE_BUILDING_UPGRADE")) {
                    int n = std::min(4, p.upgradeLevel);
                    int sx = px + 128 - (n * 20) / 2;
                    for (int s = 0; s < n; ++s) g->DrawImage(star, sx + s * 20, py + 194);
                }
            }

            if (p.isBroken && cloudImg) {
                float bob = std::sin(animTime * 4.5f + it.idx) * 4.0f;
                int cr = std::clamp((int)(ambR * 0.65f + 255.0f * 0.35f), 115, 255);
                int cg = std::clamp((int)(ambG * 0.65f + 255.0f * 0.35f), 125, 255);
                int cb = std::clamp((int)(ambB * 0.65f + 255.0f * 0.35f), 152, 255);
                g->SetColorizeImages(true);
                g->SetColor(Sexy::Color(cr, cg, cb, 245));
                g->DrawImageF(cloudImg, (float)px + 100.0f, (float)py + 30.0f + bob);
                g->SetColorizeImages(false);
            }

            if (p.isCursed && yarnImg) {
                float bob = std::fabs(std::sin(animTime * 5.0f + it.idx)) * 12.0f;
                float yarnY = (float)py + 54.0f - bob;
                // Same safe-area rule as the tags: the spirit hangs above the roof, so a cursed
                // plot in the top row could bob into the top HUD. Nudge down, never up.
                Sexy::Rect yarnSafe((int)std::round((float)px + 94.0f), (int)std::round(yarnY), 44, 44);
                if (!WorldLabelSafe(yarnSafe, 64, mWorldScale, mWorldScreenOffX, mWorldScreenOffY,
                                    mHudLeftInset)) {
                    yarnY += (float)(yarnSafe.mY - (int)std::round(yarnY));
                }
                g->DrawImageF(yarnImg, (float)px + 94.0f, yarnY);
            }

            // Orange Carpenter Cat standing neatly outside the porch edge so the rising house stays clearly framed
            if (p.jobType != PlotJobType::NONE && p.arrivedWorkers > 0) {
                float wPosX = (float)px + ((ori.doorSide >= 0) ? 180.0f : 76.0f);
                float wPosY = doorW.y + 4.0f;
                bool wFlip = (wPosX > (float)px + 128.0f);
                DrawCatWorker(g, res, wPosX, wPosY, true, p.hammerPhase * 1.3f, wFlip);
            }
        } else {
            const auto& a = gl.mAgents[it.idx];
            if (a.kind == AgentKind::WORKER) {
                if (a.state == WorkerState::WORKING) continue;
                DrawCatWorker(g, res, a.pos.x, a.pos.y, false, a.animFrame * 0.8f, a.dir == CharDir::LEFT);
            } else {
                DrawCatVillager(g, res, a, animTime);
            }
        }
    }

    // [Mission 2] rain: eave drips land on the porch line before the weather overlay paints rain
    DrawEaveDrip(g, res);

    // World weather particles (rain, petals, maple leaves, snow, fireflies) drifting naturally across the village
    DrawWeatherOverlay(g, res, gl, animTime);

    // Plot overlay UI pass (after all plots/cats so foreground lawns never clip progress bars or offer pills)
    Sexy::ImageFont* fntMeowTxt = res->GetFont("FONT_MEOW_TXT");
    auto lerpColU8 = [&](Sexy::Color dayC, Sexy::Color nightC, float t) -> Sexy::Color {
        float k = std::clamp(t, 0.0f, 1.0f);
        return Sexy::Color(
            std::clamp((int)std::round(dayC.mRed   + (nightC.mRed   - dayC.mRed)   * k), 0, 255),
            std::clamp((int)std::round(dayC.mGreen + (nightC.mGreen - dayC.mGreen) * k), 0, 255),
            std::clamp((int)std::round(dayC.mBlue  + (nightC.mBlue  - dayC.mBlue)  * k), 0, 255),
            std::clamp((int)std::round(dayC.mAlpha + (nightC.mAlpha - dayC.mAlpha) * k), 0, 255));
    };
    const Sexy::Color pillNightTint = lerpColU8(Sexy::Color(255, 255, 255, 255), Sexy::Color(58, 76, 118, 238), fNightW);
    // For-Sale / 待购 signs, drawn here so no building sprite can cover them.
    // Text labels are capped so late levels (11-13 unowned plots) don't carpet the map
    // with tags; the wooden board itself is still shown for every for-sale plot.
    {
        Sexy::Image* signImg = res->GetImage("IMAGE_MEOW_SIGN_SALE");
        Sexy::ImageFont* fntSign = res->GetFont("FONT_MEOW_TXT");
        constexpr int kMaxSignText = 8;
        int signTextShown = 0;
        for (size_t i = 0; i < gl.mPlots.size(); ++i) {
            const auto& p = gl.mPlots[i];
            if (!(p.isForSale || !p.isOwned) || !signImg) continue;
            const PlotOrientation ori = GetPlotOrientation(gl, i);
            int px = (int)std::round(p.pos.x);
            int py = (int)std::round(p.pos.y);
            int sx = px + ((ori.doorSide > 0) ? 68 : 146);
            // An empty plot's lawn art only spans py+141..py+198, so lift the board on
            // bare grass instead of planting it in the middle of the lawn.
            int sy = py + ((p.buildingType == 0) ? 118 : 154);
            int sr = std::clamp((int)(ambR * 0.70f + 255.0f * 0.30f), 130, 255);
            int sg = std::clamp((int)(ambG * 0.70f + 250.0f * 0.30f), 134, 255);
            int sb = std::clamp((int)(ambB * 0.70f + 255.0f * 0.30f), 152, 255);
            g->SetColorizeImages(true);
            g->SetColor(Sexy::Color(sr, sg, sb, 255));
            g->DrawImageStretched(signImg, Sexy::Rect(sx, sy, 44, 46),
                                  Sexy::Rect(0, 0, signImg->mWidth, signImg->mHeight));
            g->SetColorizeImages(false);
            // Shared safe-area rule (see WorldLabelSafe). This tag has to stay attached to its
            // wooden board, so when it would have to be dragged off to clear the HUD the text is
            // skipped instead of moved - the board itself is still drawn.
            Sexy::Rect tagGate((int)sx, (int)sy, 58, 50);
            const bool labelSafe = WorldLabelSafe(tagGate, 74, mWorldScale, mWorldScreenOffX,
                                                   mWorldScreenOffY, mHudLeftInset);
            if (fntSign && signTextShown < kMaxSignText && labelSafe) {
                ++signTextShown;
                std::u16string tag = !p.isOwned ? u"待购" : u"出售";
                int stw = fntSign->StringWidth(tag);
                Sexy::Rect pillR(sx - 7, sy + 24, 58, 24);
                Sexy::Image* signPill = res->GetImage("IMAGE_MEOW_PILL_HUD");
                if (signPill) {
                    Sexy::Color tagTint = !p.isOwned
                        ? lerpColU8(Sexy::Color(255, 248, 224, 246), Sexy::Color(62, 82, 128, 238), fNightW)
                        : lerpColU8(Sexy::Color(255, 228, 168, 246), Sexy::Color(92, 68, 108, 238), fNightW);
                    g->SetColorizeImages(true);
                    g->SetColor(tagTint);
                    DrawPill3Slice(g, signPill, pillR);
                    g->SetColorizeImages(false);
                } else {
                    g->SetColor(Sexy::Color(255, 246, 214, 240));
                    g->FillRect(pillR);
                }
                g->SetFont(fntSign);
                Sexy::Color txtCol = !p.isOwned
                    ? lerpColU8(Sexy::Color(84, 48, 18, 255), Sexy::Color(246, 234, 198, 255), fNightW)
                    : lerpColU8(Sexy::Color(168, 52, 18, 255), Sexy::Color(255, 206, 152, 255), fNightW);
                g->SetColor(txtCol);
                g->DrawString(tag, pillR.mX + (pillR.mWidth - stw) / 2, pillR.mY + 18);
            }
        }
    }
    for (size_t i = 0; i < gl.mPlots.size(); ++i) {
        const auto& p = gl.mPlots[i];
        int px = (int)std::round(p.pos.x);
        int py = (int)std::round(p.pos.y);
        if (p.isOwned && p.hasOffer && fntMeowTxt) {
            std::u16string offerStr = u"出价 $" + gl.FormatMoney(p.offerPrice);
            int tw = std::max(72, fntMeowTxt->StringWidth(offerStr) + 28);
            int ox = px + 128 - tw / 2;
            int oy = py + 34 + (int)(std::sin(animTime * 4.2f) * 3.0f);
            if (pillImg) {
                g->SetColorizeImages(true);
                g->SetColor(pillNightTint);
                DrawPill3Slice(g, pillImg, Sexy::Rect(ox, oy, tw, 30));
                g->SetColorizeImages(false);
            }
            g->SetFont(fntMeowTxt);
            g->SetColor(lerpColU8(Sexy::Color(156, 72, 14, 255), Sexy::Color(252, 214, 128, 255), fNightW));
            g->DrawString(offerStr, ox + (tw - fntMeowTxt->StringWidth(offerStr)) / 2, oy + 20);
        }
        if (p.jobType != PlotJobType::NONE) {
            // The progress bar used to be drawn 160px below its own label, floating on the
            // road. It now lives inside the status tag as a 3px line.
            const float frac = std::clamp(p.jobProgress / 100.0f, 0.0f, 1.0f);
            if (fntMeowTxt) {
                std::u16string stLbl = (p.arrivedWorkers == 0)
                    ? u"猫工赶来中..."
                    : (p.jobType == PlotJobType::UPGRADE ? u"升级施工中"
                      : (p.jobType == PlotJobType::REPAIR ? u"修补屋顶中"
                      : (p.jobType == PlotJobType::DEMOLISH ? u"拆建清理中" : u"建造施工中")));
                // Numeric progress next to the bar: the fill alone was too subtle to read.
                if (p.arrivedWorkers > 0) {
                    stLbl += u" " + AsciiU16(std::to_string((int)std::round(frac * 100.0f))) + u"%";
                }
                int stw = fntMeowTxt->StringWidth(stLbl);
                int tagW = std::max(118, stw + 34);
                int tagH = 30;
                int tagX = px + 128 - tagW / 2;
                // Anchor the label above the tallest thing this plot will show. The
                // scaffold's own top moves 37px as it grows and a finished temple reaches
                // py+31, so a fixed py+18 both floated 52px off the scaffold early on and
                // covered the spire later. Use the target building's measured content top.
                static const int kSpriteTopRel[19] = {
                    141, 70, 64, 62, 60, 40, 85, 96, 90, 31, 96, 90, 96, 90, 96, 90, 96, 90, 96};
                int bTypeForTag = (p.jobType == PlotJobType::BUILD) ? p.targetBuildingType : p.buildingType;
                int topRel = (bTypeForTag >= 0 && bTypeForTag < 19) ? kSpriteTopRel[bTypeForTag] : 61;
                // Never let the label sink below the scaffold's final top (py+61).
                topRel = std::min(topRel, 61);
                int tagY = py + topRel - tagH - 8;
                // The tag travels with its plot, so the top row (L26's row 1 sits at py=-37) used
                // to push it into the resource capsules. Same WorldLabelSafe rule as the for-sale
                // text: nudge it under the top capsule band and inside the canvas edges.
                {
                    Sexy::Rect tagWorld(tagX, tagY, tagW, tagH);
                    WorldLabelSafe(tagWorld, 64, mWorldScale, mWorldScreenOffX, mWorldScreenOffY,
                                   mHudLeftInset);
                    tagX = tagWorld.mX;
                    tagY = tagWorld.mY;
                }
                if (pillImg) {
                    g->SetColorizeImages(true);
                    g->SetColor(pillNightTint);
                    DrawPill3Slice(g, pillImg, Sexy::Rect(tagX, tagY, tagW, tagH));
                    g->SetColorizeImages(false);
                } else {
                    g->SetColor(lerpColU8(Sexy::Color(252, 244, 224, 245), Sexy::Color(58, 76, 118, 238), fNightW));
                    g->FillRect(Sexy::Rect(tagX, tagY, tagW, tagH));
                }
                g->SetFont(fntMeowTxt);
                g->SetColor(lerpColU8(Sexy::Color(66, 38, 16, 255), Sexy::Color(252, 244, 220, 255), fNightW));
                g->DrawString(stLbl, tagX + (tagW - stw) / 2, tagY + 18);
                // In-tag progress line (only while workers are actually on the plot).
                if (p.arrivedWorkers > 0) {
                    // The pill art's visual body is inset from its rect (cream ends ~5px above
                    // tagY+tagH), so the line sits at -9 or it floats outside the tag.
                    // 5px (was 3): at 1024 wide the 3px line was nearly invisible under the paper.
                    const int pbX = tagX + 12, pbY = tagY + tagH - 10, pbW = tagW - 24;
                    // Fill vs track keep a readable lightness step (see the day fill below): both ends
                    // used to sit at ~0.36 relative luminance (1.01:1), so the line read as one stripe
                    // for colour-blind players. Track: deep warm coffee by day, ink indigo at night.
                    g->SetColor(lerpColU8(Sexy::Color(86, 66, 46, 216), Sexy::Color(30, 42, 66, 225), fNightW));
                    g->FillRect(Sexy::Rect(pbX, pbY, pbW, 5));
                    g->SetColor(lerpColU8(Sexy::Color(126, 210, 92, 245), Sexy::Color(88, 174, 126, 240), fNightW));
                    g->FillRect(Sexy::Rect(pbX, pbY, std::max(1, (int)((float)pbW * frac)), 5));
                }
            }
        }
    }

    // Smooth puffy 3D clay sawdust clouds tinted cleanly with ambient scene light
    for (const auto& dp : gl.mDustPuffs) {
        float t = std::clamp(dp.age / std::max(0.01f, dp.duration), 0.0f, 1.0f);
        int alpha = (int)((1.0f - t) * 136.0f);
        if (alpha <= 4) continue;
        if (dustImg) {
            float sc = dp.scale * (0.48f + t * 0.62f);
            g->SetColorizeImages(true);
            g->SetColor(Sexy::Color((int)ambR, (int)ambG, (int)ambB, alpha));
            DrawFlippedOrNormal(g, dustImg, dp.x, dp.y, sc, sc, (double)(dp.x * 0.04f + t * 0.6f));
            g->SetColorizeImages(false);
        } else {
            int r = (int)(7.0f + t * 9.0f);
            g->SetColor(Sexy::Color(248, 238, 218, alpha));
            g->FillRect(Sexy::Rect((int)dp.x - r, (int)dp.y - r / 2, r * 2, r));
        }
    }

    // Parabolic juice bursts (woodchips, bounced paw coins, tap sparkles)
    for (const auto& jp : mJuiceParticles) {
        float t = std::clamp(jp.age / std::max(0.01f, jp.maxAge), 0.0f, 1.0f);
        int a = (int)((1.0f - t) * 245.0f);
        if (a <= 6) continue;
        if (jp.kind == 1 && coinImg) {
            g->SetColorizeImages(true);
            g->SetColor(Sexy::Color(255, 255, 255, a));
            DrawFlippedOrNormal(g, coinImg, jp.x, jp.y, 0.24f * jp.size, 0.24f * jp.size, (double)(jp.age * 4.5f));
            g->SetColorizeImages(false);
        } else if (jp.kind == 2 && sparkImg) {
            g->SetColorizeImages(true);
            g->SetColor(Sexy::Color(255, 246, 156, a));
            DrawFlippedOrNormal(g, sparkImg, jp.x, jp.y, 0.36f * jp.size, 0.36f * jp.size, (double)(jp.age * 5.0f));
            g->SetColorizeImages(false);
        } else {
            g->SetColor(Sexy::Color(222, 168, 98, a));
            g->FillRect(Sexy::Rect((int)jp.x - 3, (int)jp.y - 2, 6, 4));
        }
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
            // Clamp into the VISIBLE world rect, not a fixed 1024 guess: cat bubbles near the
            // right edge were drawn past the screen and their text got cut (4:3 capture).
            const float invScale = 1.0f / std::max(0.01f, mWorldScale);
            const float worldLeft = (8.0f - mWorldScreenOffX) * invScale;
            const float worldRight = ((float)Sexy::Graphics::sCanvasW - 8.0f - mWorldScreenOffX) * invScale;
            const int minBx = (int)std::round(worldLeft);
            const int maxBx = std::max(minBx, (int)std::round(worldRight) - bw);
            int bx = std::clamp((int)std::round(b.x) - bw / 2, minBx, maxBx);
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

    // [Mission 2] tiny meet bubbles (heart / note) above the two cats that just greeted each other
    DrawMeetBubbles(g, res);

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
    if (canvasW < 1180) {
        // 4:3 parks the weather capsule - and, on AI levels, the AI title capsule left of it -
        // on row 2 (y=70..120). The toast sat at y=68 and its left cap covered 100% of the 26x26
        // weather badge. It drops one row below that band instead of sliding over the weather
        // read, and is clamped clear of the left journal column (16..102) and the canvas edge.
        by = 126;
        bx = std::clamp(bx, 110, std::max(110, canvasW - 8 - tw));
    }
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

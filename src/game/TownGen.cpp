#include "game/TownGen.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cerrno>
#include <cstdarg>
#include <vector>

namespace Game {
namespace TownGen {

// ===========================================================================
// SplitMix64 —— 序列自持，勘误只在 NextU64 上（见 SelfTest 里钉死的 3 个输出）
// ===========================================================================
uint64_t SplitMix64::NextU64() {
    mState += 0x9E3779B97F4A7C15ull;
    uint64_t z = mState;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

uint64_t SplitMix64::Below(uint64_t n) {
    if (n == 0) return 0;
    // 拒绝采样：丢掉 2^64 % n 这段偏置尾，剩下的取模才无偏。
    const uint64_t rem = (uint64_t)(0ull - n) % n; // = 2^64 mod n
    uint64_t x = NextU64();
    while (x < rem) x = NextU64();
    return x % n;
}

double SplitMix64::NextDouble() {
    return (double)(NextU64() >> 11) * (1.0 / 9007199254740992.0);
}

const uint64_t kSaltLayout  = 0x4C41594F5554ull; // "LAYOUT"
const uint64_t kSaltDecor   = 0x4445434F5221ull; // "DECOR!"
const uint64_t kSaltSeason  = 0x534541534F4Eull; // "SEASON"
const uint64_t kSaltEconomy = 0x45436F6E6F4Dull; // "EconM"

uint64_t MixSeed(int seed, uint64_t salt) {
    // splitmix 的 finalizer 作用在 (seed, salt) 上：只由这两个数决定，
    // 不看其它系统抽了几次，因此派生流与调用顺序无关。
    uint64_t z = (uint64_t)(uint32_t)seed ^ (salt * 0x9E3779B97F4A7C15ull);
    z ^= z >> 33;
    z *= 0xFF51AFD7ED558CCDull;
    z ^= z >> 33;
    z *= 0xC4CEB9FE1A85EC53ull;
    z ^= z >> 33;
    return z;
}

SplitMix64 Stream(int seed, uint64_t salt) { return SplitMix64(MixSeed(seed, salt)); }

// ===========================================================================
// 内部工具
// ===========================================================================
namespace {

struct Box {
    int l = 0, t = 0, r = 0, b = 0;
};

inline bool BoxesOverlap(const Box& a, const Box& b) {
    return a.r > b.l && b.r > a.l && a.b > b.t && b.b > a.t;
}

// 分离距离：>=0 表示两盒不相交（取最好的一个轴），<0 表示相交。
inline int BoxClearance(const Box& a, const Box& b) {
    const int gx = std::max(a.l - b.r, b.l - a.r);
    const int gy = std::max(a.t - b.b, b.t - a.b);
    return std::max(gx, gy);
}

inline Box PlotBox(const PlotSpec& p) {
    return Box{p.cx - kPlotHalf, p.cy - kPlotHalf, p.cx + kPlotHalf, p.cy + kPlotHalf};
}

inline int DecorRadius(int type) {
    switch (type) {
        case (int)DecorKind::TREE: return kTreeR;
        case (int)DecorKind::FLOWER: return kFlowerR;
        default: return kLampR;
    }
}

inline int DecorSpacing(int type) {
    switch (type) {
        case (int)DecorKind::TREE: return kTreeSpacing;
        case (int)DecorKind::FLOWER: return kFlowerSpacing;
        default: return kLampSpacing;
    }
}

inline Box DecorBox(const DecorSpec& d) {
    const int r = DecorRadius(d.type);
    return Box{d.x - r, d.y - r, d.x + r, d.y + r};
}

inline Box SignBox(int x, int y) {
    return Box{x - kSignHalfW, y - kSignHalfH, x + kSignHalfW, y + kSignHalfH};
}

inline Box RoadBox(const RoadSpec& s) {
    return Box{std::min(s.x1, s.x2) - kRoadHalf, std::min(s.y1, s.y2) - kRoadHalf,
               std::max(s.x1, s.x2) + kRoadHalf, std::max(s.y1, s.y2) + kRoadHalf};
}

// 点到线段距离的平方。用 double 是刻意的：整数版在 ~1700px 的长路段上
// (wx*len2)^2 会越过 int64，误差会直接变成「假净距」。double 在同一个二进制里
// 逐位可复现，不影响 seed 的字节级决定性。
inline double PointSegDistSq(int px, int py, const RoadSpec& s) {
    const double vx = (double)(s.x2 - s.x1), vy = (double)(s.y2 - s.y1);
    const double wx = (double)(px - s.x1), wy = (double)(py - s.y1);
    const double len2 = vx * vx + vy * vy;
    if (len2 <= 0.0) return wx * wx + wy * wy;
    double t = (wx * vx + wy * vy) / len2;
    if (t < 0.0) t = 0.0;
    if (t > 1.0) t = 1.0;
    const double dx = wx - t * vx;
    const double dy = wy - t * vy;
    return dx * dx + dy * dy;
}

inline bool InsideWorld(int x, int y, int r) {
    return x - r >= kWorldL && x + r <= kWorldR && y - r >= kWorldT && y + r <= kWorldB;
}

inline int AlignTo(int v, int step) {
    if (step <= 1) return v;
    return (int)(((long long)v + step / 2) / step) * step;
}

// --- 三类装饰的最小间距按「两者取大」判定：这样树-花、树-灯也都满足各自的间距要求 ---
inline int PairSpacing(int a, int b) { return std::max(DecorSpacing(a), DecorSpacing(b)); }

// ===========================================================================
// 布局原型（世界坐标写死，全靠 clamp + 校验器兜底）
// ===========================================================================
struct Slot {
    int cx, cy, rot;
};

// 0 林荫环路镇：环形主路 + 环路内 3 栋居中 + 左右两列沿切线（rot 90/270）排布
const Slot kArch0Slots[9] = {
    {216, 344, 270}, {512, 344, 0}, {808, 344, 90},
    {-202, 344, 90}, {1226, 344, 270},
    {-202, 62, 90}, {1226, 62, 270},
    {-202, 622, 90}, {1226, 622, 270},
};

// 1 海湾双街镇：两条横街 + 中间水岸带，地块沿街两侧
const Slot kArch1Slots[8] = {
    {68, 48, 0},   {68, 656, 180},
    {364, 48, 0},  {364, 656, 180},
    {660, 48, 0},  {660, 656, 180},
    {956, 48, 0},  {956, 656, 180},
};

// 2 山地梯田镇：3 层台阶（前沿 y 递增 56，落在验收要求的 44..56 区间上界），
// 每层横向错位一整列（列宽 536 = 2x256 + 24 间隙），台间用短斜路接起来。
// 台阶 y 取 56 而不是 44，是为了让三层路带的 AABB 在 y 上互不相交（2*kRoadHalf = 52）。
const Slot kArch2Slots[6] = {
    {-232, 60, 0}, {48, 60, 0},
    {372, 116, 0}, {652, 116, 0},
    {948, 172, 0}, {1228, 172, 0},
};

// 3 十字广场镇：中央十字路口 + 广场，四象限各 2 栋
const Slot kArch3Slots[8] = {
    {-64, 180, 0},  {208, 180, 0},
    {816, 180, 0},  {1088, 180, 0},
    {-64, 508, 180}, {208, 508, 180},
    {816, 508, 180}, {1088, 508, 180},
};

int DrawPlotCount(int arch, SplitMix64& layout) {
    switch (arch) {
        case 0: return 6 + (int)layout.Below(4); // 6..9（环路镇最大）
        case 1: return 6 + (int)layout.Below(3); // 6..8
        case 2: return 6;                        // 3 层 x 2 栋，坐标已满
        default: return 8;                       // 四象限各 2 栋
    }
}

void AddRoad(std::vector<RoadSpec>& roads, int x1, int y1, int x2, int y2) {
    RoadSpec s;
    s.x1 = x1;
    s.y1 = y1;
    s.x2 = x2;
    s.y2 = y2;
    roads.push_back(s);
}

// 抖动：每种原型/每个槽位都有自己的安全区间，保证抖动版也过零重叠校验。
// （把区间写死而不是「随机后再修」，抖动为什么是安全的可以逐条对着常量表核。）
void JitterSlot(int arch, int idx, int plotCount, SplitMix64& layout, bool jitter, int& dx, int& dy) {
    dx = 0;
    dy = 0;
    if (!jitter) return;
    switch (arch) {
        case 0: {
            dx = (int)layout.Below(17) - 8;
            dy = (int)layout.Below(17) - 8;
            break;
        }
        case 1: {
            dx = (int)layout.Below(17) - 8;
            const bool topRow = (idx % 2) == 0;
            dy = topRow ? ((int)layout.Below(11) - 8)   // 上排：+2 上限（贴街不越线）
                        : ((int)layout.Below(11) - 2);  // 下排：-2 下限
            break;
        }
        case 2: {
            const bool firstColumn = (idx < 2);
            dx = firstColumn ? (int)layout.Below(9) : ((int)layout.Below(17) - 8);
            dy = (int)layout.Below(11) - 8; // -8..+2
            break;
        }
        default: {
            dx = (int)layout.Below(13) - 6;
            dy = (int)layout.Below(13) - 6;
            break;
        }
    }
    (void)plotCount;
}

void BuildLayout(Result& r, SplitMix64& layout, int plotCount, bool jitter) {
    r.plots.clear();
    r.roads.clear();
    r.zones.clear();

    const Slot* slots = nullptr;
    int slotCount = 0;
    switch (r.arch) {
        case 0: slots = kArch0Slots; slotCount = 9; break;
        case 1: slots = kArch1Slots; slotCount = 8; break;
        case 2: slots = kArch2Slots; slotCount = 6; break;
        default: slots = kArch3Slots; slotCount = 8; break;
    }
    const int n = std::min(plotCount, slotCount);
    for (int i = 0; i < n; ++i) {
        int dx = 0, dy = 0;
        JitterSlot(r.arch, i, n, layout, jitter, dx, dy);
        PlotSpec p;
        p.cx = slots[i].cx + dx;
        p.cy = slots[i].cy + dy;
        p.rot = slots[i].rot;
        r.plots.push_back(p);
    }

    if (r.arch == 0) {
        // 环形主路：8 段闭合回路（上下各 2 段、左右各 1 段）
        AddRoad(r.roads, 32, 30, 512, 30);
        AddRoad(r.roads, 512, 30, 992, 30);
        AddRoad(r.roads, 992, 30, 992, 344);
        AddRoad(r.roads, 992, 344, 992, 658);
        AddRoad(r.roads, 992, 658, 512, 658);
        AddRoad(r.roads, 512, 658, 32, 658);
        AddRoad(r.roads, 32, 658, 32, 344);
        AddRoad(r.roads, 32, 344, 32, 30);
    } else if (r.arch == 1) {
        // 两条平行横街（各 4 段）+ 4 条通向水岸的短栈道
        const int yA = 208, yB = 480;
        const int xs[5] = {-320, 88, 512, 936, 1344};
        for (int i = 0; i + 1 < 5; ++i) AddRoad(r.roads, xs[i], yA, xs[i + 1], yA);
        for (int i = 0; i + 1 < 5; ++i) AddRoad(r.roads, xs[i], yB, xs[i + 1], yB);
        AddRoad(r.roads, 88, yA, 88, 268);
        AddRoad(r.roads, 936, yA, 936, 268);
        AddRoad(r.roads, 88, yB, 88, 416);
        AddRoad(r.roads, 936, yB, 936, 416);
        ZoneSpec water;
        water.l = -320;
        water.t = 302;
        water.r = 1344;
        water.b = 388;
        water.kind = 0;
        r.zones.push_back(water);
    } else if (r.arch == 2) {
        // 3 层台阶前沿各 2 段 + 2 条短斜路（斜路被夹在列间空隙里，AABB 不越列）
        // 台阶前沿 y = 220 / 276 / 332：相邻差 56 > 52，所以三层路带 AABB 在 y 上互不相交，
        // 斜路两端又分别与相邻台阶共用端点（结点 = 路口，校验器按接缝豁免）。
        AddRoad(r.roads, -334, 220, -70, 220);
        AddRoad(r.roads, -70, 220, 200, 220);
        AddRoad(r.roads, 208, 276, 500, 276);
        AddRoad(r.roads, 500, 276, 778, 276);
        AddRoad(r.roads, 784, 332, 1090, 332);
        AddRoad(r.roads, 1090, 332, 1358, 332);
        AddRoad(r.roads, 200, 220, 208, 276);  // 斜路 1
        AddRoad(r.roads, 778, 276, 784, 332);  // 斜路 2
    } else {
        // 十字：每臂 2 段，共 8 段；广场不落建筑
        AddRoad(r.roads, 512, -70, 512, 120);
        AddRoad(r.roads, 512, 120, 512, 344);
        AddRoad(r.roads, 512, 344, 512, 566);
        AddRoad(r.roads, 512, 566, 512, 758);
        AddRoad(r.roads, -334, 344, 100, 344);
        AddRoad(r.roads, 100, 344, 512, 344);
        AddRoad(r.roads, 512, 344, 936, 344);
        AddRoad(r.roads, 936, 344, 1358, 344);
        ZoneSpec plaza;
        plaza.l = 512 - 150;
        plaza.t = 344 - 150;
        plaza.r = 512 + 150;
        plaza.b = 344 + 150;
        plaza.kind = 1;
        r.zones.push_back(plaza);
    }
}

// ===========================================================================
// 待售牌：不是 spec 实体，只作为装饰的障碍物与校验实体。
// 在门前 / 前侧 / 左右 / 后侧 8 个候选位里找第一个不与地块/道路/其它牌/水域相交的位置。
// ===========================================================================
bool SignSpotFree(const Result& r, int x, int y) {
    const Box sb = SignBox(x, y);
    if (sb.l < kWorldL || sb.r > kWorldR || sb.t < kWorldT || sb.b > kWorldB) return false;
    // 牌与地块/其它牌/区域之间留 2px 余量：0px 虽然「不相交」，但会让 minClear 掉到 0，
    // 牌贴在邻居地块边上也不好看。
    const int margin = 2;
    const Box sbe{sb.l - margin, sb.t - margin, sb.r + margin, sb.b + margin};
    for (const auto& p : r.plots) {
        if (BoxesOverlap(sbe, PlotBox(p))) return false;
    }
    const int e = std::max(kSignHalfW, kSignHalfH) + 2;
    for (const auto& s : r.roads) {
        const Box rb = RoadBox(s);
        if (sb.r + e > rb.l && rb.r > sb.l - e && sb.b + e > rb.t && rb.b > sb.t - e) return false;
    }
    for (const auto& s : r.signs) {
        if (BoxesOverlap(sbe, SignBox(s.x, s.y))) return false;
    }
    for (const auto& z : r.zones) {
        if (BoxesOverlap(sbe, Box{z.l, z.t, z.r, z.b})) return false;
    }
    return true;
}

void PlaceSigns(Result& r) {
    r.signs.clear();
    r.plotForSale.assign(r.plots.size(), 0);
    const int dirs[8][2] = {{0, 1}, {1, 1}, {-1, 1}, {1, 0}, {-1, 0}, {1, -1}, {-1, -1}, {0, -1}};
    for (size_t i = 0; i < r.plots.size(); ++i) {
        if (r.plotOwned.size() == r.plots.size() && r.plotOwned[i]) continue; // 已售地块不立牌
        r.plotForSale[i] = 1;
        const PlotSpec& p = r.plots[i];
        const int q = (p.rot / 90) & 3;
        for (int d = 0; d < 8; ++d) {
            int ox = dirs[d][0], oy = dirs[d][1];
            for (int k = 0; k < q; ++k) { // 顺时针 90°: (x,y) -> (y,-x)
                const int nx = oy, ny = -ox;
                ox = nx;
                oy = ny;
            }
            const bool diagonal = (dirs[d][0] != 0 && dirs[d][1] != 0);
            const int mag = diagonal ? 148 : 152;
            const int sx = p.cx + ox * mag;
            const int sy = p.cy + oy * mag;
            if (!SignSpotFree(r, sx, sy)) continue;
            SignSpec s;
            s.x = sx;
            s.y = sy;
            r.signs.push_back(s);
            break;
        }
    }
}

// ===========================================================================
// Poisson 最小间距装饰（Bridson + 障碍拒采）
// ===========================================================================
constexpr int kPoissonAttempts = 20;
constexpr int kPoissonHardCap = 1200;

struct ObstacleSet {
    std::vector<Box> boxes;    // 地块 / 待售牌 / 水域
    std::vector<RoadSpec> roads;
};

void CollectObstacles(const Result& r, ObstacleSet& ob) {
    ob.boxes.clear();
    ob.roads = r.roads;
    for (const auto& p : r.plots) ob.boxes.push_back(PlotBox(p));
    for (const auto& s : r.signs) ob.boxes.push_back(SignBox(s.x, s.y));
    for (const auto& z : r.zones) {
        if (z.kind == 0) ob.boxes.push_back(Box{z.l, z.t, z.r, z.b});
    }
}

// 候选点（半径 r）是否与所有障碍保持 >= kClearPad 净距。
// 道路用 AABB（= 校验器同一个盒模型）而不是「点到线段（圆端帽）」：
// 圆端帽在路口方角处比 AABB 宽松，会放过 1~2px 的假净距，校验器随即报重叠。
// 摆放与校验必须是同一套几何，否则「校验不过就重建」会变成常态。
bool ClearOfObstacles(const ObstacleSet& ob, int x, int y, int r) {
    const int e = r + kClearPad;
    for (const auto& b : ob.boxes) {
        if (x + e > b.l && b.r > x - e && y + e > b.t && b.b > y - e) return false;
    }
    for (const auto& s : ob.roads) {
        const Box rb = RoadBox(s);
        if (x + e > rb.l && rb.r > x - e && y + e > rb.t && rb.b > y - e) return false;
    }
    return true;
}

struct PoissonGrid {
    int cell = 0;
    int gw = 0, gh = 0;
    std::vector<int> cells; // -1 或点的下标
    std::vector<int> xs, ys;
    std::vector<int> active;
};

void PoissonInit(PoissonGrid& g, int spacing) {
    g.cell = std::max(4, (int)((double)spacing / 1.4142135623730951));
    g.gw = (kWorldR - kWorldL) / g.cell + 3;
    g.gh = (kWorldB - kWorldT) / g.cell + 3;
    g.cells.assign((size_t)g.gw * (size_t)g.gh, -1);
    g.xs.clear();
    g.ys.clear();
    g.active.clear();
}

void PoissonInsert(PoissonGrid& g, int x, int y) {
    const int idx = (int)g.xs.size();
    g.xs.push_back(x);
    g.ys.push_back(y);
    const int gx = (x - kWorldL) / g.cell;
    const int gy = (y - kWorldT) / g.cell;
    if (gx < 0 || gy < 0 || gx >= g.gw || gy >= g.gh) return;
    g.cells[(size_t)gy * (size_t)g.gw + (size_t)gx] = idx;
    g.active.push_back(idx);
}

bool PoissonFarEnough(const PoissonGrid& g, int x, int y, int spacing) {
    const int gx = (x - kWorldL) / g.cell;
    const int gy = (y - kWorldT) / g.cell;
    const int x0 = std::max(0, gx - 2), x1 = std::min(g.gw - 1, gx + 2);
    const int y0 = std::max(0, gy - 2), y1 = std::min(g.gh - 1, gy + 2);
    const long long s2 = (long long)spacing * spacing;
    for (int j = y0; j <= y1; ++j) {
        for (int i = x0; i <= x1; ++i) {
            const int idx = g.cells[(size_t)j * (size_t)g.gw + (size_t)i];
            if (idx < 0) continue;
            const long long dx = (long long)g.xs[(size_t)idx] - x;
            const long long dy = (long long)g.ys[(size_t)idx] - y;
            if (dx * dx + dy * dy < s2) return false;
        }
    }
    return true;
}

// 林荫环路镇：环路内侧成列的行道树（先落点，再让 Bridson 从这些点继续扩散）
void ForcedTreeRows(const Result& r, SplitMix64& rng, std::vector<int>& outX, std::vector<int>& outY) {
    if (r.arch != 0) return;
    const int phase = (int)rng.Below(8);
    const int rows[2] = {30 + kRoadHalf + kClearPad + kTreeR, 658 - kRoadHalf - kClearPad - kTreeR}; // 79 / 609
    for (int k = 0; k < 2; ++k) {
        for (int x = 32 + 40 + phase; x <= 992 - 40; x += kTreeSpacing) {
            if (!InsideWorld(x, rows[k], kTreeR + kClearPad)) continue;
            outX.push_back(x);
            outY.push_back(rows[k]);
        }
    }
}

double DistToNearestRoad(const std::vector<RoadSpec>& roads, int x, int y) {
    double best = -1.0;
    for (const auto& s : roads) {
        const double d2 = PointSegDistSq(x, y, s);
        if (best < 0.0 || d2 < best) best = d2;
    }
    if (best < 0.0) return 1.0e9;
    return std::sqrt(best);
}

int FlowerPercentForSeason(int season) {
    switch (season) {
        case (int)Season::BLOSSOM: return 52;
        case (int)Season::RAIN: return 44;
        case (int)Season::AUTUMN: return 28;
        case (int)Season::SNOW: return 22;
        case (int)Season::STARLIGHT: return 34;
        default: return 34;
    }
}

void ScatterDecor(const Result& r, SplitMix64& rng, std::vector<DecorSpec>& out) {
    out.clear();
    ObstacleSet ob;
    CollectObstacles(r, ob);

    PoissonGrid grid;
    PoissonInit(grid, kTreeSpacing);

    // 1) 行道树成列（只在环路镇），作为 Poisson 的初始点
    std::vector<int> fx, fy;
    ForcedTreeRows(r, rng, fx, fy);
    for (size_t i = 0; i < fx.size(); ++i) {
        if (!ClearOfObstacles(ob, fx[i], fy[i], kTreeR)) continue;
        if (!PoissonFarEnough(grid, fx[i], fy[i], kTreeSpacing)) continue;
        PoissonInsert(grid, fx[i], fy[i]);
        DecorSpec d;
        d.type = (int)DecorKind::TREE;
        d.x = fx[i];
        d.y = fy[i];
        d.scale = std::round((0.90 + 0.20 * rng.NextDouble()) * 100.0) / 100.0;
        out.push_back(d);
    }
    // 2) 随机撒初始种子点：海湾/梯田/十字三种原型没有预设行道树，
    //    只有「先有种子 list」Bridson 才能扩散（否则 active 为空、整张图零装饰）。
    {
        const uint64_t spanX = (uint64_t)(kWorldR - kWorldL - 2 * (kTreeR + kClearPad));
        const uint64_t spanY = (uint64_t)(kWorldB - kWorldT - 2 * (kTreeR + kClearPad));
        for (int attempt = 0; attempt < 400; ++attempt) {
            const int x = kWorldL + kTreeR + kClearPad + (int)rng.Below(spanX);
            const int y = kWorldT + kTreeR + kClearPad + (int)rng.Below(spanY);
            if (!ClearOfObstacles(ob, x, y, kTreeR)) continue;
            if (!PoissonFarEnough(grid, x, y, kTreeSpacing)) continue;
            PoissonInsert(grid, x, y);
        }
    }
    const size_t forcedCount = out.size();

    // 3) Bridson 扩散（r = 树的最小间距，是最严的一档）
    while (!grid.active.empty() && (int)grid.xs.size() < kPoissonHardCap) {
        const size_t ai = (size_t)rng.Below(grid.active.size());
        const int pidx = grid.active[ai];
        bool placed = false;
        for (int k = 0; k < kPoissonAttempts; ++k) {
            const double ang = rng.NextDouble() * 6.283185307179586;
            const double dist = (double)kTreeSpacing * (1.0 + rng.NextDouble());
            const int nx = grid.xs[(size_t)pidx] + (int)std::lround(std::cos(ang) * dist);
            const int ny = grid.ys[(size_t)pidx] + (int)std::lround(std::sin(ang) * dist);
            if (!InsideWorld(nx, ny, kTreeR + kClearPad)) continue;
            if (!ClearOfObstacles(ob, nx, ny, kTreeR)) continue;
            if (!PoissonFarEnough(grid, nx, ny, kTreeSpacing)) continue;
            PoissonInsert(grid, nx, ny);
            placed = true;
            break;
        }
        if (!placed) {
            grid.active[ai] = grid.active.back();
            grid.active.pop_back();
        }
    }

    // 4) 路灯：贴路（离路缘 0..30px 的候选吃概率），并且必须和已有装饰拉开 120
    const double lampMin = (double)(kRoadHalf + kLampR + kClearPad);
    const double lampMax = lampMin + 30.0;
    const size_t total = grid.xs.size();
    std::vector<char> assigned(total, 0);
    for (size_t i = forcedCount; i < total; ++i) {
        const int x = grid.xs[i], y = grid.ys[i];
        const double d = DistToNearestRoad(r.roads, x, y);
        if (d < lampMin || d > lampMax) continue;
        if (rng.Below(100) >= 55) continue;
        bool ok = true;
        for (const auto& d2 : out) {
            const long long dx = (long long)d2.x - x, dy = (long long)d2.y - y;
            const int need = PairSpacing((int)DecorKind::LAMP, d2.type);
            if (dx * dx + dy * dy < (long long)need * need) { ok = false; break; }
        }
        if (!ok) continue;
        DecorSpec spec;
        spec.type = (int)DecorKind::LAMP;
        spec.x = x;
        spec.y = y;
        spec.scale = 1.0;
        out.push_back(spec);
        assigned[i] = 1;
    }

    // 5) 其余候选按季节权重落成树/花丛 —— Bridson 已保证两两 >= 56，
    //    而 max(树间距, 花间距) = 56，所以这一步不需要再做距离判定。
    const int flowerPct = FlowerPercentForSeason(r.season);
    for (size_t i = forcedCount; i < total; ++i) {
        if (assigned[i]) continue;
        const int x = grid.xs[i], y = grid.ys[i];
        DecorSpec spec;
        const bool flower = rng.Below(100) < (uint64_t)flowerPct;
        spec.type = flower ? (int)DecorKind::FLOWER : (int)DecorKind::TREE;
        spec.x = x;
        spec.y = y;
        if (flower) {
            spec.scale = std::round((0.70 + 0.40 * rng.NextDouble()) * 100.0) / 100.0;
        } else {
            spec.scale = std::round((0.85 + 0.30 * rng.NextDouble()) * 100.0) / 100.0;
        }
        out.push_back(spec);
    }
}

// ===========================================================================
// 经济：租金基础表 / 三档难度曲线 / 闭式估算
// ===========================================================================
const int kRentBase[7] = {0, 1000, 1250, 1500, 1800, 2200, 2600}; // [1..6] 与 GetRent 同量级
constexpr int kCashPerPlot = 20000;       // 闭式估算里「攒够一次扩建的现金流门槛」
constexpr int kRepairDowntimeSec = 12;    // 一次破损到修好的平均停机

struct TierDef {
    int levelTime = 0;
    int expertTime = 0;
    int startMoney = 0;
    int startWood = 0;
    int workers = 0;
    int pctMin = 0; // 目标 = 估算的百分比区间（轻松 55-65 / 标准 75-85 / 专家 95-105）
    int pctMax = 0;
    int breakMinSec = 0;
    int breakMaxSec = 0;
};

const TierDef kTiers[3] = {
    {480, 360, 240000, 180, 3, 55, 65, 90, 100},
    {360, 260, 165000, 120, 2, 75, 85, 65, 85},
    {300, 210, 140000, 90, 2, 95, 105, 42, 55},
};

void AssignOwnership(Result& r, SplitMix64& econ) {
    const int p = (int)r.plots.size();
    r.plotBuildingType.assign((size_t)p, 0);
    r.plotOwned.assign((size_t)p, 0);
    int owned = 2 + (int)econ.Below(2);
    if (owned > p) owned = p;
    if (owned < 1) owned = 1;

    // 部分洗牌：从 [0,p) 里无重复取 owned 个下标（Fisher-Yates 只走到 owned）
    std::vector<int> idx((size_t)p);
    for (int i = 0; i < p; ++i) idx[(size_t)i] = i;
    for (int i = 0; i < owned; ++i) {
        const int j = i + (int)econ.Below((uint64_t)(p - i));
        std::swap(idx[(size_t)i], idx[(size_t)j]);
    }
    for (int i = 0; i < owned; ++i) r.plotOwned[(size_t)idx[(size_t)i]] = 1;

    for (int i = 0; i < p; ++i) {
        r.plotBuildingType[(size_t)i] = 1 + (int)econ.Below(6); // 1..6 住宅（只有它们产生租金）
    }
}

void ComputeEconomy(Result& r, SplitMix64& econ) {
    EconomySpec& e = r.econ;
    e.difficulty = std::min(std::max(r.difficulty, 0), 2);
    const TierDef& t = kTiers[e.difficulty];
    e.levelTimeSec = t.levelTime;
    e.expertTimeSec = t.expertTime;
    e.startWorkers = t.workers;
    e.rentCycleSec = 10;

    const int moneyJit = (int)econ.Below(9) - 4; // -4%..+4%
    e.startMoney = AlignTo(t.startMoney * (100 + moneyJit) / 100, 500);
    const int woodJit = (int)econ.Below(21) - 10; // -10%..+10%
    e.startWood = AlignTo(t.startWood * (100 + woodJit) / 100, 10);
    if (e.startWood < 40) e.startWood = 40;

    const int p = (int)r.plots.size();
    int owned = 0, rent0 = 0, rentNew = 0;
    for (int i = 0; i < p; ++i) {
        const int bt = std::min(std::max(r.plotBuildingType[(size_t)i], 0), 6);
        const int rent = kRentBase[bt];
        if (r.plotOwned[(size_t)i]) {
            ++owned;
            rent0 += rent;
        } else {
            rentNew += rent;
        }
    }
    e.ownedStart = owned;
    const int buildable = p - owned;
    e.buildTarget = std::min(buildable, 2 + (int)econ.Below(2));

    // 乐观闭式估算：租金按「建成节奏」线性爬坡
    //   revenue = 初始租金 * 成功轮次 + 建设增益 * ramp 面积
    const int cycles = e.levelTimeSec / e.rentCycleSec;
    int ramp = 1;
    if (buildable > 0) {
        const long long cashNeed = (long long)kCashPerPlot * buildable;
        ramp = (int)((cashNeed + rent0 - 1) / std::max(1, rent0));
    }
    if (ramp < 1) ramp = 1;
    if (ramp > cycles) ramp = cycles;
    double rampArea = 0.0;
    for (int c = 0; c < cycles; ++c) {
        rampArea += (double)std::min(c, ramp) / (double)ramp;
    }
    e.estimateOpt = (double)rent0 * (double)cycles + (double)rentNew * rampArea;
    const double loss = std::min(0.30, (double)kRepairDowntimeSec / (double)std::max(1, t.breakMaxSec));
    e.estimateCons = e.estimateOpt * (1.0 - loss);

    // 档位目标 = 乐观估算的 pct%
    const int pct = t.pctMin + (int)econ.Below((uint64_t)(t.pctMax - t.pctMin + 1));
    e.targetPct = pct;
    e.rentTarget = (int)std::lround(e.estimateOpt * (double)pct / 100.0);
    e.moneyTarget = (int)std::lround((double)(e.startMoney + (int)e.estimateOpt) * (double)pct / 100.0);

    // 预检 1：悲观估算低于目标的 90% -> 降目标（只改一次，记录 adjusted）
    if ((double)e.rentTarget * 0.9 > e.estimateCons) {
        e.rentTarget = (int)std::floor(e.estimateCons * 0.85);
        e.moneyTarget = (int)std::floor(((double)e.startMoney + e.estimateCons) * 0.85);
        e.adjusted = true;
    }
    // 预检 2：起始资金连目标的三分之一都垫不起 -> 补起始资金（同一次修正）
    if ((double)e.startMoney < (double)e.moneyTarget * 0.35) {
        e.startMoney = (int)std::ceil((double)e.moneyTarget * 0.35);
        e.adjusted = true;
    }
    if (e.rentTarget < 1) e.rentTarget = 1;
    if (e.moneyTarget < 1) e.moneyTarget = 1;
    e.goldTarget = (int)std::lround((double)e.moneyTarget * 1.15);
    e.reachable = (e.estimateCons >= (double)e.rentTarget * 0.9) &&
                  ((double)(e.startMoney) + e.estimateCons >= (double)e.moneyTarget * 0.9);

    r.goals.clear();
    GoalSpec g0;
    g0.type = 0; // 拥有建筑
    g0.param = 0;
    g0.targetVal = e.buildTarget > 0 ? e.buildTarget : 1;
    r.goals.push_back(g0);
    GoalSpec g1;
    g1.type = 1; // 累计租金
    g1.param = 0;
    g1.targetVal = e.rentTarget;
    r.goals.push_back(g1);
    GoalSpec g2;
    g2.type = 4; // 累计收入
    g2.param = 0;
    g2.targetVal = e.moneyTarget;
    r.goals.push_back(g2);
}

} // namespace

// ===========================================================================
// 校验器
// ===========================================================================
namespace {

struct Entity {
    EntityKind kind;
    int idx;
    Box box;
};

bool SamePoint(int x1, int y1, int x2, int y2) { return x1 == x2 && y1 == y2; }

// 两类合法豁免（都不计入 overlap，只算 junction）：
//  1) 共享端点的道路接缝 —— 道路图的结点就是路口，路面本来就相连；
//  2) 广场区（kind=1，只是「不放建筑」的标记）vs 道路 / 装饰 —— 十字路口必然穿过广场，
//     广场也本来就是留给人/树/花/路灯的。广场区对地块与待售牌照常检查。
bool PairExempt(const Result& r, const Entity& a, const Entity& b) {
    if (a.kind == EntityKind::ROAD && b.kind == EntityKind::ROAD) {
        const RoadSpec& ra = r.roads[(size_t)a.idx];
        const RoadSpec& rb = r.roads[(size_t)b.idx];
        return SamePoint(ra.x1, ra.y1, rb.x1, rb.y1) || SamePoint(ra.x1, ra.y1, rb.x2, rb.y2) ||
               SamePoint(ra.x2, ra.y2, rb.x1, rb.y1) || SamePoint(ra.x2, ra.y2, rb.x2, rb.y2);
    }
    if (a.kind == EntityKind::ZONE) {
        const bool plaza = r.zones[(size_t)a.idx].kind == 1;
        if (plaza && (b.kind == EntityKind::DECOR || b.kind == EntityKind::ROAD)) return true;
    }
    if (b.kind == EntityKind::ZONE) {
        const bool plaza = r.zones[(size_t)b.idx].kind == 1;
        if (plaza && (a.kind == EntityKind::DECOR || a.kind == EntityKind::ROAD)) return true;
    }
    return false;
}

} // namespace

ValidationReport Validate(const Result& r) {
    ValidationReport rep;
    std::vector<Entity> ents;
    ents.reserve(r.plots.size() + r.roads.size() + r.signs.size() + r.decor.size() + r.zones.size());
    for (size_t i = 0; i < r.plots.size(); ++i) ents.push_back(Entity{EntityKind::PLOT, (int)i, PlotBox(r.plots[i])});
    for (size_t i = 0; i < r.roads.size(); ++i) ents.push_back(Entity{EntityKind::ROAD, (int)i, RoadBox(r.roads[i])});
    for (size_t i = 0; i < r.signs.size(); ++i) {
        ents.push_back(Entity{EntityKind::SIGN, (int)i, SignBox(r.signs[i].x, r.signs[i].y)});
    }
    for (size_t i = 0; i < r.decor.size(); ++i) ents.push_back(Entity{EntityKind::DECOR, (int)i, DecorBox(r.decor[i])});
    for (size_t i = 0; i < r.zones.size(); ++i) {
        ents.push_back(Entity{EntityKind::ZONE, (int)i, Box{r.zones[i].l, r.zones[i].t, r.zones[i].r, r.zones[i].b}});
    }

    bool haveClear = false;
    int minClear = 0;
    const size_t n = ents.size();
    for (size_t i = 0; i < n; ++i) {
        for (size_t j = i + 1; j < n; ++j) {
            const Entity& a = ents[i];
            const Entity& b = ents[j];
            const bool exempt = PairExempt(r, a, b);
            const int clear = BoxClearance(a.box, b.box);
            if (!exempt) {
                if (!haveClear || clear < minClear) {
                    minClear = clear;
                    haveClear = true;
                }
            }
            if (!BoxesOverlap(a.box, b.box)) continue;
            if (exempt) {
                ++rep.junctionPairs;
            } else {
                ++rep.overlapPairs;
                if (rep.pairs.size() < 32) {
                    OverlapPair pr;
                    pr.kindA = (int)a.kind;
                    pr.idxA = a.idx;
                    pr.kindB = (int)b.kind;
                    pr.idxB = b.idx;
                    rep.pairs.push_back(pr);
                }
            }
        }
    }
    rep.minClearance = haveClear ? (double)minClear : 0.0;
    return rep;
}

// ===========================================================================
// Generate
// ===========================================================================
Result Generate(int seed) {
    Result r;
    r.seed = seed;
    r.arch = (int)((uint32_t)seed % 4u);

    SplitMix64 layout = Stream(seed, kSaltLayout);
    SplitMix64 decor = Stream(seed, kSaltDecor);
    SplitMix64 seasonStream = Stream(seed, kSaltSeason);
    SplitMix64 econ = Stream(seed, kSaltEconomy);

    // 季节：hash(seed) % 6 为基；再叠加一次「原型相关性」抽取（海湾镇更容易出雨）
    r.season = (int)(MixSeed(seed, kSaltSeason) % 6ull);
    switch (r.arch) {
        case 1: if (seasonStream.Below(100) < 45) r.season = (int)Season::RAIN; break;
        case 2: if (seasonStream.Below(100) < 30) r.season = (int)Season::SNOW; break;
        case 0: if (seasonStream.Below(100) < 20) r.season = (int)Season::BLOSSOM; break;
        default: if (seasonStream.Below(100) < 25) r.season = (int)Season::STARLIGHT; break;
    }

    r.difficulty = (int)econ.Below(3);

    const int plotCount = DrawPlotCount(r.arch, layout);
    BuildLayout(r, layout, plotCount, true);
    AssignOwnership(r, econ);
    PlaceSigns(r);
    ScatterDecor(r, decor, r.decor);
    ComputeEconomy(r, econ);
    r.validation = Validate(r);

    if (r.validation.overlapPairs > 0) {
        // 决定论兜底：抖动版没过校验 -> 用「关抖动」的同一套原型重建，绝不放行坏布局。
        r.fallbackNoJitter = true;
        BuildLayout(r, layout, plotCount, false);
        AssignOwnership(r, econ);
        PlaceSigns(r);
        ScatterDecor(r, decor, r.decor);
        ComputeEconomy(r, econ);
        r.validation = Validate(r);
    }
    return r;
}

// ===========================================================================
// 固定格式输出 / 指纹 / 解析
// ===========================================================================
namespace {

std::string FormatV(const char* fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    return std::string(buf);
}

} // namespace

std::string FormatSpec(const Result& r) {
    std::string s;
    s += FormatV("TOWN seed=%d arch=%d season=%d difficulty=%d money=%d wood=%d\n", r.seed, r.arch,
                 r.season, r.difficulty, r.econ.startMoney, r.econ.startWood);
    for (size_t i = 0; i < r.plots.size(); ++i) {
        s += FormatV("PLOT %d %d %d %d\n", (int)i, r.plots[i].cx, r.plots[i].cy, r.plots[i].rot);
    }
    for (size_t k = 0; k < r.roads.size(); ++k) {
        s += FormatV("ROAD %d %d %d %d %d\n", (int)k, r.roads[k].x1, r.roads[k].y1, r.roads[k].x2,
                     r.roads[k].y2);
    }
    for (const auto& d : r.decor) {
        s += FormatV("DECOR %d %d %d %.2f\n", d.type, d.x, d.y, d.scale);
    }
    for (size_t g = 0; g < r.goals.size(); ++g) {
        s += FormatV("GOAL %d %d %d %d\n", (int)g, r.goals[g].type, r.goals[g].param,
                     r.goals[g].targetVal);
    }
    return s;
}

std::string FormatCheck(const Result& r) {
    return FormatV("CHECK plots=%d roads=%d overlap=%d minClear=%.2f reachable=%d adjusted=%d\n",
                   (int)r.plots.size(), (int)r.roads.size(), r.validation.overlapPairs,
                   r.validation.minClearance, r.econ.reachable ? 1 : 0, r.econ.adjusted ? 1 : 0);
}

void PrintSpec(const Result& r) {
    const std::string s = FormatSpec(r);
    std::fwrite(s.data(), 1, s.size(), stdout);
}

void PrintCheck(const Result& r) {
    const std::string s = FormatCheck(r);
    std::fwrite(s.data(), 1, s.size(), stdout);
}

uint64_t Digest(const Result& r) {
    const std::string text = FormatSpec(r) + FormatCheck(r);
    uint64_t h = 0xCBF29CE484222325ull; // FNV-1a 64
    for (unsigned char c : text) {
        h ^= (uint64_t)c;
        h *= 0x100000001B3ull;
    }
    return h;
}

bool ParseSeedCommand(const std::string& cmd, int& outSeed, std::string& outWhy) {
    if (cmd.compare(0, 8, "towngen:") != 0) {
        outWhy = "expected 'towngen:<seed>'";
        return false;
    }
    const std::string digits = cmd.substr(8);
    if (digits.empty()) {
        outWhy = "empty seed";
        return false;
    }
    for (size_t i = 0; i < digits.size(); ++i) {
        const char ch = digits[i];
        if (ch < '0' || ch > '9') {
            outWhy = "non-digit character in seed";
            return false;
        }
    }
    errno = 0;
    char* end = nullptr;
    const long parsed = std::strtol(digits.c_str(), &end, 10);
    if (errno == ERANGE || end != digits.c_str() + digits.size() || parsed > 2147483647L) {
        outWhy = "seed out of range (max 2147483647)";
        return false;
    }
    outSeed = (int)parsed;
    return true;
}

// ===========================================================================
// 自检 / 种子扫描
// ===========================================================================
bool SelfTest(std::string* report) {
    std::string s;
    bool ok = true;

    // 1) 钉死 PRNG 的前三个输出（procedural-gen Pattern 2：序列不会被重构悄悄换掉）
    {
        SplitMix64 rng(0);
        const uint64_t got[3] = {rng.NextU64(), rng.NextU64(), rng.NextU64()};
        const uint64_t want[3] = {0xE220A8397B1DCDAFull, 0x6E789E6AA1B965F4ull, 0x06C45D188009454Full};
        const bool pinOk = got[0] == want[0] && got[1] == want[1] && got[2] == want[2];
        if (!pinOk) ok = false;
        s += FormatV("TOWNGEN PRNG pin=%s splitmix64_seed0=%016llx,%016llx,%016llx\n",
                     pinOk ? "ok" : "FAIL", (unsigned long long)got[0], (unsigned long long)got[1],
                     (unsigned long long)got[2]);
    }

    // 2) 同 seed 两算一致（进程内），并把指纹钉出来
    {
        bool same = true;
        for (int seed = 0; seed < 12; ++seed) {
            const Result a = Generate(seed);
            const Result b = Generate(seed);
            if (Digest(a) != Digest(b)) {
                same = false;
                ok = false;
                s += FormatV("TOWNGEN repeat FAIL seed=%d\n", seed);
                break;
            }
        }
        s += FormatV("TOWNGEN repeat=%s\n", same ? "ok" : "FAIL");
    }

    // 3) seed 1..10：overlap=0 + reachable=1 + 指纹互不相同
    {
        int badOverlap = 0, badReach = 0;
        std::vector<uint64_t> seen;
        for (int seed = 1; seed <= 10; ++seed) {
            const Result r = Generate(seed);
            if (r.validation.overlapPairs != 0) ++badOverlap;
            if (!r.econ.reachable) ++badReach;
            seen.push_back(Digest(r));
        }
        int distinct = 0;
        for (size_t i = 0; i < seen.size(); ++i) {
            bool dup = false;
            for (size_t j = 0; j < i; ++j) {
                if (seen[i] == seen[j]) dup = true;
            }
            if (!dup) ++distinct;
        }
        const bool pass = (badOverlap == 0 && badReach == 0 && distinct == (int)seen.size());
        if (!pass) ok = false;
        s += FormatV("TOWNGEN seeds1_10 overlap_bad=%d unreachable=%d distinct=%d/%d pass=%s\n",
                     badOverlap, badReach, distinct, (int)seen.size(), pass ? "ok" : "FAIL");
    }

    // 4) 200 个种子扫描里没有坏布局
    {
        int failures = 0;
        for (int seed = 0; seed < 200; ++seed) {
            const Result r = Generate(seed);
            if (r.validation.overlapPairs != 0 || !r.econ.reachable) ++failures;
        }
        if (failures != 0) ok = false;
        s += FormatV("TOWNGEN sweep200 failures=%d pass=%s\n", failures, failures == 0 ? "ok" : "FAIL");
    }

    if (report) *report = s;
    return ok;
}

int Sweep(int count) {
    if (count < 1) count = 1;
    if (count > 500) count = 500;
    int failures = 0;
    int overlapSum = 0;
    double minClearWorst = 1.0e9;
    std::vector<uint64_t> digests;
    for (int seed = 0; seed < count; ++seed) {
        const Result r = Generate(seed);
        const Result again = Generate(seed);
        const uint64_t dig = Digest(r);
        const bool det = (dig == Digest(again));
        const bool bad = !det || r.validation.overlapPairs != 0 || !r.econ.reachable;
        if (bad) ++failures;
        overlapSum += r.validation.overlapPairs;
        minClearWorst = std::min(minClearWorst, r.validation.minClearance);
        digests.push_back(dig);
        std::printf(
            "TOWNCHK seed=%d arch=%d season=%d diff=%d plots=%d roads=%d decor=%d overlap=%d "
            "minClear=%.2f reachable=%d adjusted=%d money=%d wood=%d pct=%d rentT=%d moneyT=%d "
            "gold=%d estOpt=%.0f estCons=%.0f det=%d fallback=%d digest=%016llx\n",
            r.seed, r.arch, r.season, r.difficulty, (int)r.plots.size(), (int)r.roads.size(),
            (int)r.decor.size(), r.validation.overlapPairs, r.validation.minClearance,
            r.econ.reachable ? 1 : 0, r.econ.adjusted ? 1 : 0, r.econ.startMoney, r.econ.startWood,
            r.econ.targetPct, r.econ.rentTarget, r.econ.moneyTarget, r.econ.goldTarget, r.econ.estimateOpt,
            r.econ.estimateCons, det ? 1 : 0, r.fallbackNoJitter ? 1 : 0,
            (unsigned long long)dig);
    }
    std::vector<uint64_t> uniq = digests;
    std::sort(uniq.begin(), uniq.end());
    uniq.erase(std::unique(uniq.begin(), uniq.end()), uniq.end());
    if (minClearWorst > 1.0e8) minClearWorst = 0.0;
    std::printf("TOWNSWEEP seeds=%d failures=%d distinct=%d/%d overlapSum=%d minClearWorst=%.2f\n",
                count, failures, (int)uniq.size(), (int)digests.size(), overlapSum, minClearWorst);
    std::fflush(stdout);
    return failures;
}

} // namespace TownGen
} // namespace Game

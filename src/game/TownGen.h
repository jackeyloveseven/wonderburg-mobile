#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace Game {
namespace TownGen {

// ===========================================================================
// 程序化小镇生成器 v2 —— 纯数据模块
// ---------------------------------------------------------------------------
// 按 .agents/skills/procedural-gen 的方法论落地：
//   1. Own the randomness —— 模块内自持 SplitMix64，每个系统一条派生流
//      （layout / decor / season / economy），全模块不出现 std::rand / std::random。
//      派生流的初值只由 (seed, salt) 决定，与调用顺序、进程状态、其它系统的抽取次数无关，
//      因此同一 seed 在任何进程、任何调用顺序下逐字节相同。
//   2. 生成纯数据（PlotSpec / RoadSpec / DecorSpec / GoalSpec），与渲染完全解耦，
//      可以在没有 SDL、没有 Board、没有 MetaDB 的情况下测试。
//   3. 生成后一律过零重叠校验器（Validate）与经济可达性预检（Economy），
//      校验不过就用关闭抖动的方式重建（deterministic fallback），绝不放行坏布局。
//
// 坐标 = meow 主题世界画布（Board.cpp kArtL/T/R/B = -360/-96/1384/784）。
// 地块 = 256x256 建筑贴图（pos = cx-128, cy-128），半宽/半高恒为 128；旋转 90° 的整数倍
// 不改变 AABB（贴图是正方形），所以校验器对所有 rot 用同一个方盒，结论对渲染同样成立。
// ===========================================================================

// --- 世界画布（meow 主题）：x ∈ [-360, 1384]，y ∈ [-96, 784] ---
constexpr int kWorldL = -360;
constexpr int kWorldT = -96;
constexpr int kWorldR = 1384;
constexpr int kWorldB = 784;

// --- 实体尺寸常量（世界像素）。改这些常量必须同步跑 towngensweep，overlap 必须保持 0。---
constexpr int kPlotHalf = 128;      // 256x256 建筑贴图
constexpr int kRoadHalf = 26;       // 道路中线到路缘
constexpr int kClearPad = 6;        // 装饰与障碍物的最小净距

constexpr int kTreeR = 17;
constexpr int kFlowerR = 10;
constexpr int kLampR = 9;

// Poisson 最小间距（中心距）：树 >= 56，花丛 >= 32，路灯 >= 120
constexpr int kTreeSpacing = 56;
constexpr int kFlowerSpacing = 32;
constexpr int kLampSpacing = 120;

// 待售牌（前庭牌）AABB 半宽/半高。不是 spec 实体：由 PlotSpec 的 forSale 状态推出，
// 只参与「装饰不许压牌」与校验器，不打印。
constexpr int kSignHalfW = 16;
constexpr int kSignHalfH = 20;

// 拓扑原型
enum class Arch : int {
    RING = 0,       // 林荫环路镇
    BAY = 1,        // 海湾双街镇
    TERRACE = 2,    // 山地梯田镇
    CROSS = 3,      // 十字广场镇
};

// 季节/天气：0 晴 / 1 花 / 2 雨 / 3 秋 / 4 雪 / 5 星（对齐 MeowburgTheme 的 6 档天气）
enum class Season : int {
    CLEAR = 0,
    BLOSSOM = 1,
    RAIN = 2,
    AUTUMN = 3,
    SNOW = 4,
    STARLIGHT = 5,
};

// 难度三档：轻松 / 标准 / 专家
enum class Difficulty : int {
    EASY = 0,
    STANDARD = 1,
    EXPERT = 2,
};

enum class DecorKind : int {
    TREE = 0,
    FLOWER = 1,
    LAMP = 2,
};

// ===========================================================================
// PRNG：SplitMix64（自持序列；同一 seed 在任意版本/平台上同一串数）
// ===========================================================================
class SplitMix64 {
public:
    explicit SplitMix64(uint64_t state = 0) : mState(state) {}

    uint64_t NextU64();
    // [0, n) 的无偏整数（拒绝采样，去掉 2^64 % n 的尾段）
    uint64_t Below(uint64_t n);
    // [0, 1) 的 double（取高 53 位）
    double NextDouble();

    uint64_t State() const { return mState; }

private:
    uint64_t mState;
};

// (seed, salt) -> 一条派生流。salt 每个系统一个常量，互不复用。
uint64_t MixSeed(int seed, uint64_t salt);
SplitMix64 Stream(int seed, uint64_t salt);

extern const uint64_t kSaltLayout;
extern const uint64_t kSaltDecor;
extern const uint64_t kSaltSeason;
extern const uint64_t kSaltEconomy;

// ===========================================================================
// 纯数据 spec（打印格式的唯一来源）
// ===========================================================================
struct PlotSpec {
    int cx = 0;   // 地块中心（贴图左上 = cx-128, cy-128）
    int cy = 0;
    int rot = 0;  // 朝向：0 门朝 +y(下) / 90 朝 +x(右) / 180 朝 -y(上) / 270 朝 -x(左)
};

struct RoadSpec {
    int x1 = 0, y1 = 0, x2 = 0, y2 = 0; // 道路中线（路宽 2*kRoadHalf = 52）
};

struct DecorSpec {
    int type = 0;    // DecorKind
    int x = 0, y = 0;
    double scale = 1.0;
};

struct GoalSpec {
    int type = 0;      // 对齐 LevelData::GoalInit.type（0 拥有建筑 / 1 累计租金 / 2 升级 / 4 累计收入）
    int param = 0;     // 建筑类型过滤（0 = 不限）
    int targetVal = 0; // 目标数量/金额
};

// 待售牌：内部实体，不打印（渲染端按 plot.forSale 自行画牌，位置由这里给出）
struct SignSpec {
    int x = 0, y = 0;
};

// 区域：水岸带（挡地块/道路/装饰）/ 广场（只挡地块）
struct ZoneSpec {
    int l = 0, t = 0, r = 0, b = 0;
    int kind = 0; // 0 = water, 1 = plaza
};

// ===========================================================================
// 经济预检（闭式估算 + 3 档难度曲线 + 一次修正）
// ===========================================================================
struct EconomySpec {
    int difficulty = 0;
    int startMoney = 0;
    int startWood = 0;
    int startWorkers = 0;
    int levelTimeSec = 0;
    int expertTimeSec = 0;
    int ownedStart = 0;   // 开局已拥有的地块数
    int buildTarget = 0;  // 目标里要求新建的房屋数
    int rentCycleSec = 10;

    double estimateOpt = 0.0;  // 乐观闭式估算（无破损停机）
    double estimateCons = 0.0; // 悲观闭式估算（扣除破损停机损失）

    int targetPct = 0;    // 档位区间里抽到的目标百分比（轻松 55-65 / 标准 75-85 / 专家 95-105）
    int rentTarget = 0;   // 目标 1 累计租金（已过预检修正）
    int moneyTarget = 0;  // 目标 4 累计收入（已过预检修正）
    int goldTarget = 0;   // 金爪线 = moneyTarget * 1.15
    bool reachable = true;
    bool adjusted = false; // 预检做过一次修正（降目标或补起始资金）
};

// ===========================================================================
// 校验器
// ===========================================================================
enum class EntityKind : int {
    PLOT = 0,
    ROAD = 1,
    SIGN = 2,
    DECOR = 3,
    ZONE = 4,
};

struct OverlapPair {
    int kindA = 0, idxA = 0;
    int kindB = 0, idxB = 0;
};

struct ValidationReport {
    int overlapPairs = 0;                 // 非法重叠对数（必须为 0）
    int junctionPairs = 0;                // 合法共享端点的道路接缝（不计入 overlap）
    double minClearance = 0.0;            // 所有受检实体的最小净距（世界像素）
    std::vector<OverlapPair> pairs;       // 前若干个非法对，便于定位
};

// ===========================================================================
// 生成结果
// ===========================================================================
struct Result {
    int seed = 0;
    int arch = 0;
    int season = 0;
    int difficulty = 0;

    // 给渲染端的世界盒（meow 画布；不同原型不改变画布）
    int worldL = kWorldL, worldT = kWorldT, worldR = kWorldR, worldB = kWorldB;

    std::vector<PlotSpec> plots;
    std::vector<RoadSpec> roads;
    std::vector<DecorSpec> decor;
    std::vector<GoalSpec> goals;

    // 内部实体（不打印）：待售牌、区域、地块经济属性
    std::vector<SignSpec> signs;
    std::vector<ZoneSpec> zones;
    std::vector<int> plotBuildingType; // 与 plots 对齐，0 = 空地
    std::vector<char> plotOwned;       // 与 plots 对齐
    std::vector<char> plotForSale;     // 与 plots 对齐

    EconomySpec econ;
    ValidationReport validation;

    // 生成期兜底：抖动版布局没通过校验 -> 用关闭抖动的版本重建（决定论不变）
    bool fallbackNoJitter = false;
};

// ===========================================================================
// API
// ===========================================================================

// 唯一入口：seed -> 完整结果（含校验报告与经济预检）。纯函数，无全局状态。
Result Generate(int seed);

// 零重叠校验器：对 plots / roads / signs / decor / zones 全量两两 AABB 检测。
// 合法豁免只有两类，且都计入 junctionPairs 而不是 overlap：
//   1) 共享端点的道路接缝（道路图的结点就是路口）；
//   2) 广场区域与装饰（广场本来就是给树/花/路灯用的）。
ValidationReport Validate(const Result& r);

// 固定格式输出（供 QA 的 python 解析，逐字一致，勿改字段顺序/分隔符）
//   TOWN seed=<int> arch=<0..3> season=<0..5> difficulty=<0..2> money=<int> wood=<int>
//   PLOT <i> <cx> <cy> <rot>
//   ROAD <k> <x1> <y1> <x2> <y2>
//   DECOR <t> <x> <y> <scale>
//   GOAL <g> <type> <param> <targetVal>
//   CHECK plots=<n> roads=<n> overlap=<int> minClear=<float> reachable=<0|1> adjusted=<0|1>
void PrintSpec(const Result& r);
void PrintCheck(const Result& r);

// 同样的内容序列化成字符串（Digest / 单测用）
std::string FormatSpec(const Result& r);
std::string FormatCheck(const Result& r);

// 布局指纹：FNV-1a 64，覆盖 spec + check 的规范文本。同 seed 必同指纹。
uint64_t Digest(const Result& r);

// 'towngen:<seed>' 的种子解析（严格：只接受十进制数字，负数/空/溢出都拒绝）
bool ParseSeedCommand(const std::string& cmd, int& outSeed, std::string& outWhy);

// 模块自检：钉死 SplitMix64 前三个输出 + 同 seed 可重复 + seed 1..10 的 overlap/reachable。
// 返回 true = 全部通过；report 给出可打印的明细（调用方负责 printf）。
bool SelfTest(std::string* report);

// 种子扫描（procedural-gen Pattern 4）：seeds 0..count-1，逐条打印 TOWNCHK 行 + 汇总行。
// 返回失败种子数（overlap!=0 或 reachable!=1 或同 seed 两算不一致）。
int Sweep(int count);

} // namespace TownGen
} // namespace Game

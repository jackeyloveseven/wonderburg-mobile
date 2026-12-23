# Wonderburg Mobile 系统架构文档

本文档提供 `src/sexy/`、`src/game/` 与 `android/` 的精确代码地图，覆盖引擎抽象、双主题渲染、程序化生成、存档容错、进程内 QA 与 Android JNI/OTA 链路。

---

## 1. 总体架构概览

```text
  src/main.cpp
       │
       ▼
  Game::WonderburgApp (继承 Sexy::SexyAppBase)
   ├── 引擎层 (src/sexy/)
   │     ├── SexyAppBase       SDL2 窗口/渲染循环、CLI 解析、宽屏画布自适应、脚本调度
   │     ├── ResourceManager   Properties/resources.xml 分组加载、纹理与字体缓存
   │     ├── SoundManager      44.1kHz 软件混音、双槽位音乐交叉淡入、SFX 预算与峰值限制器
   │     └── WidgetManager     控件树、触控/鼠标/键盘事件路由
   │
   └── 游戏层 (src/game/)
         ├── Screens           MainScreen / MapScreen / ComicsScreen / Board
         ├── GameLogic         核心模拟（地块、工人、村民、法术、诅咒、租金、目标、教程）
         ├── TownGen           纯数据程序化小镇生成器 v2（SplitMix64 + 零重叠校验 + 经济预检）
         ├── MeowburgTheme     2.5D 治愈系视觉与生态层（天气、CatLifeState、震屏、AI 管家）
         ├── BoardRenderer     Renderer::DrawBoard*（经典与 Meowburg 世界/HUD 绘制 + ResTable）
         ├── ProfileMgr        v4 原子存档、每日挑战（YYYYMMDD 种子）、增量统计合并
         └── QaSuite           进程内 4 合 1 QA（存档 fuzz / UI 几何 / FSM 压测 / 纹理审计）
```

---

## 2. 引擎层：`src/sexy/`

### 2.1 `SexyAppBase`（[SexyAppBase.h](file:///D:/Game/wonderburg-mobile/src/sexy/SexyAppBase.h), [SexyAppBase.cpp](file:///D:/Game/wonderburg-mobile/src/sexy/SexyAppBase.cpp)）

- **画布与宽屏自适应**：
  - 逻辑高度固定 `LOGICAL_H = 768`，基准宽度 `LOGICAL_W = 1024`。
  - `GetDesiredBoardWidth()` 根据 `--aspect W:H` 或窗口实际输出尺寸，将 `mLogicalW` 夹紧在 `[1024, 1760]`，通过 `SetLogicalWidth()` 重建 `mBackBuffer`（`SDL_TEXTUREACCESS_TARGET`）。
- **CLI 与自动化管线**：
  - `ParseArgs()` 解析运行模式：`--self-test`、`--qa-suite`、`--headless`、`--hidden-window`、`--perf-bench`、`--perf-bench-present`、`--timeload`、`--faststart`、`--eagerstart`、`--aspect`、`--screen`、`--level`、`--skip-tutorial`、`--unlock`、`--ticks`、`--frames`、`--hover`、`--click`、`--screenshot`、`--script`、`--meowburg`、`--classic`。
  - `SimulateWindowResize(w, h)` 在 `--headless` 下通过 `HandleWindowEvent()` 驱动真实的 `OnWindowResized()` 路径，拒绝非法尺寸（`mResizeRejects` 计数）。
- **后台静音**：`HandleWindowEvent()` 在失焦/最小化时将音乐音量保存至 `mFocusedMusicVol` 并平滑淡出至 `0`，恢复聚焦时恢复。

### 2.2 `SoundManager`（[SoundManager.h](file:///D:/Game/wonderburg-mobile/src/sexy/SoundManager.h), [SoundManager.cpp](file:///D:/Game/wonderburg-mobile/src/sexy/SoundManager.cpp)）

- **44.1kHz 立体声混音与音乐交叉淡入**：
  - 维护双 `MusicSlot` 槽位池，切换背景音乐时新旧轨道同时保留解码 PCM，按 `kMusicFadeSec = 0.25f` 做每采样线性交叉淡入/淡出，避免波形截断爆音。
- **SFX 并发预算与防削波**：
  - `kSfxVoiceCap = 8`：超过上限时按入队顺序淘汰最老的 SFX 语音（FIFO），保证玩家刚触发的反馈不被吞掉。
  - 复音补偿与闪避：所有在播非音乐语音共享基于 `kSfxDuckExponent = 0.65f` 的增益压缩，并配合 `kSfxDuckReleaseSec = 0.05f` 恢复。
- **结算侧链压低（Settlement Ducking）**：
  - 播放关底结算提示音（`isSettle`）时，音乐总线与非结算 SFX（如奖励金币叮咚声）统一乘以 `kSettleDuckGain = 0.5623f`（`-5.0 dB`），攻击时间 `kSettleDuckAttackSec = 0.010f`、释放时间 `kSettleDuckReleaseSec = 0.500f`。
- **安全网峰值限制器**：软拐点 `kPeakKnee = 23200.0f`（-3 dBFS），硬上限 `kPeakCeiling = 29200.0f`（-1 dBFS）。

### 2.3 `ResourceManager` & `Widget`（[ResourceManager.h](file:///D:/Game/wonderburg-mobile/src/sexy/ResourceManager.h), [Widget.h](file:///D:/Game/wonderburg-mobile/src/sexy/Widget.h)）

- `ResourceManager` 解析 `Properties/resources.xml`，按组加载 `Init`、`Logo`、`SplashScreen`、`TitleScreen`、`Game`，并支持 `LoadImageDirect` / `LoadFontDirect`。
- `Widget` / `ButtonWidget` 提供分层控件树、碰撞盒 `Contains()`（要求 `mVisible && mMouseVisible && !mDisabled`）以及触控按压弹簧反馈（`mPressPhase` / `mPressVel`）。

---

## 3. 游戏层：`src/game/`

### 3.1 `WonderburgApp`（[WonderburgApp.h](file:///D:/Game/wonderburg-mobile/src/game/WonderburgApp.h), [WonderburgApp.cpp](file:///D:/Game/wonderburg-mobile/src/game/WonderburgApp.cpp)）

- **启动与延迟加载**：`OnInitDone()` 加载 `MetaDB`（`Project_en.met`）、`ProfileMgr`、`resources.xml` 基础组与 `MeowburgTheme`。在 Meowburg 主题主界面下，将耗时约 1.15s 的 `Game` 资源组与 `EffectsMgr`/`Renderer` 初始化封装进 `mClassicLoadTask`，并在首次切换界面时渲染一帧 `ClassicLoadHintWidget`（“喵镇加载中...”）。
- **宽屏书桌扩展**：`ComicsDeskWings` 在 `ComicsScreen` 下方铺设连续木纹桌垫与渐隐暗角，消除 `20:9` 宽屏下的左右黑边割裂感。
- **脚本与自检**：`RunScriptCommand()` 处理所有 QA 指令（`status`、`uiaudit`、`towngen:*`、`qa-suite`、`aiforge:*`、`curseev:*`、`dump`、`win`、`lose` 等）；`RunSelfTest()` 验证资源零缺失与中文字体字形完整性。

### 3.2 `GameLogic`（[GameLogic.h](file:///D:/Game/wonderburg-mobile/src/game/GameLogic.h), [Entities.h](file:///D:/Game/wonderburg-mobile/src/game/Entities.h), [RoadGraph.h](file:///D:/Game/wonderburg-mobile/src/game/RoadGraph.h)）

- 管理关卡经济配置 `EconomyConfig`、地块状态数组 `mPlots`（`PlotState`：建造/升级/维修/拆除/加固/防护/解诅咒任务进度）、寻路路网 `RoadGraph`（`ProjectPointToRoad` / `FindRoadPath`）、工人与村民实体 `CharacterAgent`、法术计时器、章节诅咒事件与多目标进度 `GoalRuntime`。

### 3.3 `TownGen`（[TownGen.h](file:///D:/Game/wonderburg-mobile/src/game/TownGen.h), [TownGen.cpp](file:///D:/Game/wonderburg-mobile/src/game/TownGen.cpp)）

- **确定性纯数据生成**：无 SDL / Board 依赖。自持 `SplitMix64`，通过 `(seed, salt)` 为 `layout` / `decor` / `season` / `economy` 派生独立随机流，保证同 seed 在任意平台与调用顺序下输出逐字节一致（`Digest()` FNV-1a 64 指纹）。
- **4 种拓扑原型（`Arch`）**：
  - `0: RING`（林荫环路镇）
  - `1: BAY`（海湾双街镇）
  - `2: TERRACE`（山地梯田镇）
  - `3: CROSS`（十字广场镇）
- **零重叠与经济闭式校验**：
  - `Validate()` 对 `plots`（256x256，`kPlotHalf = 128`）、`roads`（`kRoadHalf = 26`）、`signs`、`decor`（树/花/路灯 Poisson 间距）与 `zones`（水岸/广场）执行全量两两 AABB 净距检测；抖动版未通过时自动退回无抖动重建（`fallbackNoJitter`）。
  - `EconomySpec` 基于乐观/悲观闭式估算校验 `EASY` / `STANDARD` / `EXPERT` 三档目标可达性，必要时做一次修正（`adjusted`）。

### 3.4 `MeowburgTheme`（[MeowburgTheme.h](file:///D:/Game/wonderburg-mobile/src/game/MeowburgTheme.h), [MeowburgTheme.cpp](file:///D:/Game/wonderburg-mobile/src/game/MeowburgTheme.cpp)）

- **纯视觉生态状态机（`CatLifeState`）**：在 `GameLogic` 更新后运行 `UpdateCatLife()`，驱动村民在 `WALK` / `IDLE` / `MEET`（相遇气泡）/ `SHELTER`（雨雪避雨）/ `GATHER`（夜间聚灯）间切换，使用独立 `mCatLifeRng`（SplitMix64）。
- **天气与光影**：6 档天气（`SUNNY` / `PETAL_BREEZE` / `DRIZZLE` / `MAPLE_WIND` / `SNOWFALL` / `STARLIGHT`）、屋檐滴水涟漪（`EaveDrop` / `EaveRipple`）、按位置错开相位的窗户呼吸灯（`LightBreath`）。
- **分层创伤震屏（`AddShake`）**：基于 `trauma^2` 的三档反馈（常规完工 `0.30/1.5px`、诅咒 `0.60/4.0px`、解诅咒 `0.90/7.0px`）。
- **AI 管家与造镇桥接**：`UpdateAIButler()` 自动辅助建设/维修；`GenerateVerifiedAILevel()` 调用 `TownGen::Generate()` 并转换为可玩的 `LevelConfig`。

### 3.5 `Board` & `BoardRenderer`（[Board.h](file:///D:/Game/wonderburg-mobile/src/game/Board.h), [Renderer.h](file:///D:/Game/wonderburg-mobile/src/game/Renderer.h), [BoardRenderer.cpp](file:///D:/Game/wonderburg-mobile/src/game/BoardRenderer.cpp)）

- **移动端相机交互（`Board`）**：
  - 防误触迟滞：`kDragDeadZonePx = 11.0f`（250ms 内小位移视为点选地块，慢按超过 `kSlowDragPx = 6.0f` 进入拖拽）。
  - 惯性滑行与边界回弹：松手按 `exp(-kGlideDecayK * dt)`（`k = 6.0f`）衰减，撞边界阻尼 `0.4` 并指数回弹。
  - 双指锚点缩放：`ApplyPinchZoomAt()` 保持两指中点世界坐标稳定，受 `MinZoomNoGap()` 约束确保 `20:9` 下不露黑边。
- **渲染与查找加速（`BoardRenderer.cpp`）**：
  - 实现 `Renderer::DrawBoardWorld()`、`DrawBoardHUD()`、`DrawBoardTopUI()`、`DrawBoardGoals()`、`DrawBoardTutorial()`、`DrawBoardModal()`。
  - 内置 512 槽位开放寻址 `ResTable`，将每帧数十次字符串哈希资源查找优化为局部指针缓存。

### 3.6 `ProfileMgr` & `QaSuite`（[ProfileMgr.h](file:///D:/Game/wonderburg-mobile/src/game/ProfileMgr.h), [QaSuite.h](file:///D:/Game/wonderburg-mobile/src/game/QaSuite.h)）

- **原子存档（`ProfileMgr` v4）**：
  - 存档位于 `SDL_GetPrefPath("Wonderburg", "WonderburgMobile")`。
  - `Save()` 采用 `<path>.tmp` + `_commit`/`fsync` + `MoveFileExA`/`rename` 原子替换；`Load()` 对关卡状态（`0..2`）与累计统计（`[0, INT_MAX]`）做严格域钳制。
  - 每日挑战以本地日期 `YYYYMMDD` 作为 `TownGen` 种子（headless QA 可通过 `WBQA_DAYKEY` 固定日期）；`HarvestLevelStats()` 采用差量累计防止中途存档重复统计。
- **进程内 QA（`QaSuite::Run`）**：通过 `--headless --qa-suite` 触发，依次执行 Save-file fuzz（15 组）、UI 几何审计（20:9/16:9/4:3）、1000 步 FSM 压测与纹理泄漏审计，并恢复所有全局状态后返回 `PASS/FAIL`。

---

## 4. Android JNI 与 OTA 流程

- **构建耦合（[CMakeLists.txt](file:///D:/Game/wonderburg-mobile/CMakeLists.txt), [android/app/build.gradle](file:///D:/Game/wonderburg-mobile/android/app/build.gradle)）**：
  - `ANDROID` 分支编译共享库 `libmain.so`，链接 `SDL2`、`SDL2main`、`log`、`android`、`GLESv2`，并通过 `SDLActivity.getLibraries()` 加载 `{"SDL2", "main"}`。
- **JNI 手动检查更新**：
  - 游戏主界面（`MainScreen.cpp`）通过 `SDL_AndroidGetJNIEnv()` / `SDL_AndroidGetActivity()` 反射调用 `WonderburgActivity.requestManualOtaCheck()V`。
- **OTA 下载与安装（[WonderburgActivity.java](file:///D:/Game/wonderburg-mobile/android/app/src/main/java/com/wonderburg/mobile/WonderburgActivity.java), [AndroidManifest.xml](file:///D:/Game/wonderburg-mobile/android/app/src/main/AndroidManifest.xml)）**：
  1. `onCreate()` 延迟 `1800ms` 静默检查；请求 GitHub API `releases/latest` 获取 `tag_name` 与 `.apk` 下载地址，失败时用 `HEAD` 请求 `/releases/latest` 读取 `Location` 重定向头绕过 API 限流。
  2. `parseSemver()` 对比远端 tag 与本地 `versionName`；确认更新后流式下载至 `wonderburg-update.apk.tmp`（跟随最多 6 次重定向，校验体积 `>= 1,000,000` 字节）后重命名为 `wonderburg-update.apk`。
  3. Android O+ 若缺少 `REQUEST_INSTALL_PACKAGES` 权限则记录 `pendingInstallFile` 并引导开启权限，`onResume()` 返回后自动续装；最终通过 `OtaFileProvider`（`content://${applicationId}.ota/...`）发起安装 Intent。

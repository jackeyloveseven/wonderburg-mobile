# Meowburg 演进路线图与强模型接管剧本（Iteration Roadmap）

> **当前基线**：`v1.9.2`（最新提交 `3d37dd6`: TownGen v2、活态生态、6 天气环境音床、`QaSuite` 与 `ComicsScreen` 打磨；Android `versionCode 192`）。  
> 本文档为后续更强大的 AI 模型提供高杠杆（High-Leverage）演进方向、量化验收门禁与冷启动接管剧本。

---

## 1. 高杠杆演进路线（5 大核心轨道）

### 轨道 A：替换遗留村民猫咪剪影 `cat_v1..6`

- **现状痛点**：在 [src/game/MeowburgTheme.cpp](file:///D:/Game/wonderburg-mobile/src/game/MeowburgTheme.cpp#L253-L280) 中，`cat_villager_1..3.png` 以及 `cat_v1..6_{front,back,side}_walk.png` 仍属于早期版本遗留的低多边形/拼合剪影资产，仅通过 `process_ai_sprites.py --plush-cats` 做了柔化与脚底阴影补救，与 `house_1..6` 的高精细 2.5D 微缩黏土质感存在代差。
- **目标方案**：待下一代多视角一致性图像生成（Multi-view Character Sheet）或 3D 自动绑定管线可用时，重绘 6 只性格鲜明的村民猫咪（含 `idle / front_walk / back_walk / side_walk` 统一 128px 帧格序列），保持左上 45° 暖光照与绒毛黏土质感。
- **验收标准**：
  - `assets/meowburg/cat_v*.png` 全部通过 `128x128` 分格对齐校验，无脚底漂浮或白边残留；
  - `.\build\win\wonderburg.exe --self-test --meowburg` 输出 `required_missing=0`；
  - `--headless --meowburg --aspect 20:9 --screen main` 与 `--screen board` 截图中角色与建筑比例协调、接触阴影自然。

### 轨道 B：在 `QaSuite` 门禁保护下安全模块化超大单体文件

- **现状痛点**：当前核心代码集中在 3 个高密度单体文件中（实测文件体积）：
  - [src/game/MeowburgTheme.cpp](file:///D:/Game/wonderburg-mobile/src/game/MeowburgTheme.cpp)：`217,992` 字节（~213 KB）
  - [src/game/Board.cpp](file:///D:/Game/wonderburg-mobile/src/game/Board.cpp)：`164,062` 字节（~160 KB）
  - [src/game/BoardRenderer.cpp](file:///D:/Game/wonderburg-mobile/src/game/BoardRenderer.cpp)：`130,712` 字节（~128 KB）
- **拆分原则（严禁一次性大爆炸重构）**：
  1. **MeowburgTheme 拆分**：按职责拆为 `MeowburgAtlas.cpp`（资源注册表）、`MeowburgWeather.cpp`（6 档天气粒子与音频联动）、`MeowburgEcosystem.cpp`（水岸/村民/动物生态）。
  2. **Board / BoardRenderer 拆分**：将 `Board.cpp` 中的输入热区与底部托盘交互、经济/AI 管家决策、关卡状态机逐一剥离；将 `BoardRenderer.cpp` 的地形/道路、建筑/施工特效、HUD 覆盖层拆分。
  3. **增量迁移**：每次只拆 1 个内聚模块，保持 `MeowburgTheme.h` / `Board.h` 对外契约不变，且绝不破坏 `--classic` 模式。
- **验收标准**：
  - 每次拆分后必须全绿通过：MinGW 编译 + `--self-test --meowburg`（`required_missing=0`）+ `--self-test --classic` + `--qa-suite --meowburg`（`QA-SUITE result=PASS`，覆盖 15 组存档 Fuzz、`20:9/16:9/4:3` UI 几何、1000 步状态机压测与纹理泄漏审计）；
  - 单文件体积逐步收敛至 `≤ 60 KB`。

### 轨道 C：GPU / Shader 光照、水面倒影与动态阴影

- **现状痛点**：当前渲染基于 SDL2 2D 纹理合成，夜晚窗光依赖预烘焙的 `*_glow.png`，地面阴影为静态烘焙贴图，水岸带（[src/game/TownGen.h](file:///D:/Game/wonderburg-mobile/src/game/TownGen.h#L141-L145) `ZoneSpec kind=0`）缺少动态波纹与反射。
- **目标方案**：在不破坏软渲染回退（`--headless` 截图）的前提下，为桌面/Android GLES 后端引入轻量级片元着色器：
  - 基于 6 档天气与昼夜进度的统一色温 LUT / Tint；
  - 水岸带 UV 扰动波纹 + 建筑/树木倒影合成；
  - 随天气/时间微调的动态投射阴影偏移。
- **验收标准**：
  - 开启着色器后中端 Android 设备（`arm64-v8a`）稳定 60 FPS；
  - `--perf-bench` 帧耗时无明显退化，且 `--headless` 离线软件渲染路径保持完整可用。

### 轨道 D：更深度的城镇经济与叙事事件

- **现状基线**：[src/game/TownGen.h](file:///D:/Game/wonderburg-mobile/src/game/TownGen.h) 已实现确定性 `SplitMix64` 四流生成器（`RING` / `BAY` / `TERRACE` / `CROSS` 4 种拓扑原型 + 零重叠 `Validate` + `EconomySpec` 闭式预检）。
- **演进方向**：
  - 邻里协同加成（如咖啡馆/面包房相邻住宅提升租金周期效率）；
  - 季节/天气触发的随机叙事事件（花季市集、雨天室内修缮折扣、星夜萤火虫庆典）；
  - 居民猫咪个性化档案与长期跨关卡城镇记忆。
- **验收标准**：
  - 所有新经济规则必须纳入 `TownGen::Economy` 闭式可达性预检与 `towngensweep` 零重叠校验，确保任意随机种子均可通关；
  - AI 管家（`AI Butler`）通关率保持基准线之上。

### 轨道 E：CI 自动化与 APK 体积预算

- **现状基线**：[android/app/build.gradle](file:///D:/Game/wonderburg-mobile/android/app/build.gradle#L47-L49) 已通过 `aaptOptions.ignoreAssetsPattern` 排除 Classic 冗余大目录，使 `build/wonderburg-v1.9.0-slim.apk` 体积控制在 `42,075,162` 字节（**~40.1 MiB**，相较早期未瘦身版本 `v1.6.0` 的 `86,506,746` 字节下降超 50%）。
- **演进方向**：
  - 建立自动化回归流水线：MinGW 构建 → `py_compile tools/` → `--self-test`（双模式）→ `--qa-suite` → `20:9/16:9/4:3` 关键帧截图；
  - 设定 **APK 体积红线**：Release Slim APK（含 `arm64-v8a` + `armeabi-v7a`）硬上限 **≤ 45 MiB**，新增资产优先走 PNG 量化压缩与 Ogg Vorbis（`-26 dBFS` 环境音床）。
- **验收标准**：CI 单次全量跑通时间 `< 3 分钟`，APK 超预算自动阻断发布。

---

## 2. 强模型接管剧本（Stronger Model Takeover Playbook）

当你作为新的 AI 模型接管本仓库时，按以下 4 步可在 **5 分钟内**安全进入开发状态：

### 第一步：建立上下文（只读，不改代码）
1. 通读根目录 [AGENTS.md](file:///D:/Game/wonderburg-mobile/AGENTS.md) 与 [docs/ARCHITECTURE.md](file:///D:/Game/wonderburg-mobile/docs/ARCHITECTURE.md)，明确双模式（`--meowburg` vs `--classic`）硬约束与 14 个项目级 `.agents/skills/`。
2. 查看 `git log -n 10 --oneline` 了解近期演进节奏。

### 第二步：验证基线全绿
在修改任何一行代码前，先运行以下基线门禁（Windows MinGW）：
```powershell
$env:PATH = "D:\software\cpp-tools\mingw64\bin;" + $env:PATH
D:\software\cpp-tools\mingw64\bin\cmake.exe --build D:\Game\wonderburg-mobile\build\win -j 8
.\build\win\wonderburg.exe --self-test --meowburg
.\build\win\wonderburg.exe --qa-suite --meowburg
```
确认看到 `required_missing=0` 与 `QA-SUITE result=PASS`。

### 第三步：按任务路由技能与工具
- 改 UI/HUD/触控布局 → 先读 `.agents/skills/mobile-game-design/SKILL.md` 与 `docs/DESIGN_BIBLE.md`；
- 改或生成美术/音效资产 → 查阅 `docs/TOOLS_AND_ASSETS.md`，严禁手写临时脚本污染仓库；
- 改关卡生成/经济数值 → 必须同步跑通 `TownGen` 零重叠与可达性校验。

### 第四步：交付前必跑闭环
1. 若增删 `assets/` 下任何文件，务必先运行 `python tools/gen_asset_index.py` 更新 `assets/asset_index.txt`。
2. 重新执行第二步的编译、`--self-test --meowburg`、`--qa-suite --meowburg`（以及涉及 UI 改动时的 `--headless --meowburg --aspect 20:9` 截图并用 `read_file` 目检）。
3. 严禁删除 `backups/`、`scratch/`、`shots/` 或 `build/win/`、`build/*.apk`。

---

## 3. AI-Native 长期产品愿景（从换皮到原生 AI 手游）

在完成双主题架构与基础体验打磨后，Meowburg 的长期目标是依托现行 C++20 底座，从“视觉换皮”演进为真正为移动端触控与快节奏打造的 **AI-Native 原生猫猫城镇建造手游**：

- **零依赖 C++ 模拟内核解耦**：`GameLogic`、`LevelData`、`RoadGraph` 与 `ProfileMgr` 已实现与 SDL2/UI 零耦合（仅通过 `mPlaySfx` 回调触发音效），可 100% 复用并编译为独立核心库 `libwonderburg_core`，作为上层双皮肤渲染、Jetpack Compose 叠加 HUD 与端侧 AI（Android AICore / Gemini Nano）调用的确定性底座。
- **模块化资产压缩与程序化动效（`580` → `~134` 部件）**：摒弃易产生闪烁、画风漂移与白边的 AI 逐帧序列图，将原版 PC 的 `580` 张旧图（含大量序列帧与 `75` 张静态漫画）压缩为约 **`~134` 个模块化部件**（建筑 4 阶段、猫猫骨骼 Cutout 拆件：头/躯干/尾/道具、季节底图与 9-Slice 手帐卡纸）；通过程序化挤压弹跳（squash/bounce）、正弦摆臂摇尾与 `Image::GetOpaqueBounds` 脚底接地校准驱动角色与建筑动效。
- **四大 AI-Native 核心玩法支柱**：
  1. **有性格的“活猫租客”（Living Cat Tenants）**：街猫与居民携带极简性格标签（如“贪睡橘猫 / 喜欢毛线屋 / 讨厌噪音”），路过匹配建筑或突发状态时触发上下文气泡微互动与额外小费/修缮提示。
  2. **自然语言 / 拍照关卡工坊（AI Level Forge + `--headless` 确定性验算）**：玩家输入一句话需求或拍摄桌面照片提取色板与布局，AI 输出结构化 `LevelConfig`，**必须经由 C++ `--headless` 自动试玩机器人验算经济曲线与金牌可达性**后方可下发，确保 100% 可玩不卡死。
  3. **单手意图 / 语音副驾（One-Hand Intent/Voice Co-Pilot）**：面向通勤单手握持场景，将自然语言意图解析为标准原子指令序列（`SelectPlot -> StartBuild -> CastSpell`），由 `GameLogic` 校验资金、木材与工匠数量后原子执行。
  4. **通关后“猫猫手帐日记明信片”（Illustrated Cat Diary Postcards）**：彻底取代 `75` 张静态旧漫画，每关结束后依据本局真实统计（修缮次数、抚摸街猫次数、压哨通关等）生成带情绪的手绘风四格/图文日记明信片，强化治愈感与分享欲。

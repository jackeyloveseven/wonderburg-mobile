# AGENTS.md — Wonderburg Mobile AI 协作契约

> 面向后续 AI 模型的 2 分钟快速上手指南。修改任何代码或资产前，请先遵守本契约中的不变量、门禁与技能路由规则。

---

## 1. 双主题不变量（Dual-Theme Invariants）

1. **双主题入口隔离**：
   - `--meowburg`（`MeowburgTheme::Inst().mEnabled = true`，Android 端强制开启）与 `--classic`（`mEnabled = false`）必须同时保持可编译、可运行、UI 布局完整。
   - 严禁假设只有 Meowburg 主题存在：在 `WonderburgApp`、`MainScreen`、`MapScreen`、`Board`、`BoardRenderer`（`src/game/Renderer.cpp` / `BoardRenderer.cpp`）中修改共享逻辑时，必须同时检查两个主题分支。
2. **延迟加载约束**：
   - Meowburg 标题界面默认开启 `--faststart` 风格延迟加载（仅加载 `Init` / `Logo` / `SplashScreen` / `TitleScreen` 与 Meowburg 资产，将 `Game` 组推迟到首次进入地图/漫画/关卡或切换经典主题时加载）。
   - Classic 模式（`--classic` 或存档为 Classic）**必须**在启动时 eager 加载 `Game` 组，因为经典主界面依赖 `MainBG` 与菜单按钮贴图。
3. **模拟与视觉严格解耦**：
   - `GameLogic` 与 `TownGen` 是唯一的游戏模拟与关卡数据真值源。
   - `MeowburgTheme` 中的天气（`CatWeatherType`）、村民生态状态机（`CatLifeState`）、屋檐滴水（`EaveDrop`）、建筑弹跳高度（`mPlotLiftPx`）与创伤震屏（`AddShake`）**只允许读写视觉表现字段**，绝不允许修改金币、木头、租金、地块归属、目标进度或关卡计时器。

---

## 2. 严格构建与 QA 门禁

每次代码或资产改动后，按改动范围执行以下对应门禁（全部以退出码 `0` 为准）：

### A. 编译门禁（必跑）

```powershell
cmake -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DSDL2_SOURCE_DIR="D:/software/cpp-tools/SDL2"
cmake --build build -j
```

### B. 资产与字体自检（改动资产 / `resources.xml` / `MeowburgTheme` / 字体时必跑）

```powershell
.\build\wonderburg.exe --self-test
```

- **通过标准**：退出码 `0`，日志包含 `required_missing=0`，`Meowburg assets >= 25`，`FONT_MEOW_HDR` / `FONT_MEOW_BTN` / `FONT_MEOW_TXT` 字形数 `>= 3500`。

### C. 进程内四合一 QA 套件（改动 UI / 存档 / 关卡 / 主题 / 渲染时必跑）

```powershell
.\build\wonderburg.exe --headless --qa-suite
```

- **通过标准**：退出码 `0`，末尾输出 `QA-SUITE result=PASS tests=4 failures=0`。
- 四项检查内容：
  1. **Save-file fuzz**：向 `ProfileMgr` 注入 15 组异常/截断/越界存档载荷并校验域钳制。
  2. **UI geometry**：在 `20:9`、`16:9`、`4:3` 下校验所有可见 `ButtonWidget` 尺寸、间距与重叠。
  3. **Screen FSM stress**：1000 步确定性随机界面/关卡/主题/缩放切换压测。
  4. **Texture audit**：5 次关卡往返 + 3 次主题切换，确认无纹理单调泄漏。

### D. 专项门禁（按需触发）

- **改动 `TownGen`**：
  ```powershell
  .\build\wonderburg.exe --headless --script "towngen-selftest,towngensweep:100"
  ```
  必须 `TOWNGEN SELFTEST pass=ok` 且 `overlap=0`、`reachable=1`。
- **改动渲染热路径 / 性能敏感代码**：
  ```powershell
  .\build\wonderburg.exe --perf-bench 120
  ```
- **改动主题 UI / 经典界面**：分别使用 `--meowburg` 与 `--classic` 在 `--aspect 20:9` 和 `16:9` 下截图抽检或跑 `uiaudit`。

---

## 3. 项目级 `.agents/skills/` 路由表（共 14 个）

> **强制规则**：遇到对应领域任务时，优先读取项目内 `.agents/skills/<name>/SKILL.md`。**除非用户明确要求，否则不要使用全局 skills 替代项目内 skills。**

| Skill 目录名 | 触发场景与职责 |
| :--- | :--- |
| `audio-design` | 混音总线布局、dB 音量控制、侧链压低（ducking）、自适应音乐与 SFX 防削波/防重复 |
| `bencium-impact-designer` | 高质感前端/展示页设计规范（避免模板化审美，用于 Web 工具或展示页） |
| `camera-systems` | 2D/2.5D 相机跟随、死区、边界防露黑边、惯性与缩放调优 |
| `create-game-assets` | 游戏美术资产规划、AI 生图、去背/透明通道修复与风格一致性 QA |
| `game-feel` | 打击感与反馈调优：基于 trauma 的震屏、顿帧、缓动补间、挤压拉伸 |
| `game-ui-ux` | 跨比例（20:9/16:9/4:3）HUD 锚点、安全区、事件驱动刷新与可访问性 |
| `layer-game-assets` | 角色/NPC/道具多图造型一致性、统一画布尺寸与地面基准线 |
| `mobile-game-design` | 移动端触控人体工学（Fitts 定律、拇指热区）、多比例布局与截图门禁打磨 |
| `performance-optimization` | 基于实测的帧率瓶颈定位（CPU vs GPU、Draw Call、对象池、卡顿消除） |
| `procedural-gen` | 确定性种子 RNG（SplitMix64）、程序化布局生成、零重叠校验与种子扫描 |
| `shader-programming` | GLSL/HLSL 着色器算法（溶解、描边、菲涅尔边缘光、后处理） |
| `threejs-gltf-loading` | Three.js r187 glTF/GLB 加载、DRACO/Meshopt/KTX2 解码与动画混合 |
| `threejs-materials-lighting` | Three.js 材质、光照、阴影与色调映射调试 |
| `threejs-scene-setup` | Three.js 场景初始化、Resize、OrbitControls 与渲染循环搭建 |

---

## 4. 常见坑点（Pitfalls）

1. **绝不破坏 Classic 模式**：不要假定 `MeowburgTheme::Inst().mEnabled` 永远为 `true`；不要让 Classic 标题界面走 `Game` 组延迟加载（会导致经典主界面缺图）。
2. **绝不留 `0x0` 幽灵控件**：隐藏或未激活的 `Sexy::ButtonWidget` 必须设置 `mVisible = false` 或从 `WidgetManager` 移除，不能仅靠 `Resize(0, 0, 0, 0)` 隐藏——`QaSuite` 与 `uiaudit` 会直接把可见的 `0x0` 控件判为 UI 几何失败。
3. **资产增删必须重建索引**：`FileIO` / `AssetIndex` 依赖 `assets/asset_index.txt`；修改 `assets/` 下文件后，必须运行 `python tools/gen_asset_index.py` 更新索引，必要时同步 `assets/Properties/resources.xml`。
4. **Android 资源过滤陷阱**：`android/app/build.gradle` 中的 `aaptOptions.ignoreAssetsPattern` 会排除桌面经典大图目录（如 `Buildings`、`Interface`、`Comics` 等）。移动端新增资源请放入 `assets/meowburg/` 等未被排除的目录。
5. **无头模式禁止污染真实存档**：测试或 QA 代码调用 `ProfileMgr::Load(true)` / `Save(true)` 时会跳过真实磁盘写入；切勿在 `--headless` / `--self-test` / `--qa-suite` 路径中绕过 `mHeadless` 保护。
6. **严禁使用全局 `std::rand`**：`TownGen` 与 `MeowburgTheme`（`mCatLifeRng`）均自持确定性 `SplitMix64`，新增随机行为必须沿用或派生独立流，保证同 seed 跨平台逐字节一致。

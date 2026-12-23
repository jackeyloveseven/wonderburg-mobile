# Wonderburg Mobile / 喵喵筑梦镇

基于轻量级自研 C++17 / SDL2 Sexy 引擎移植的跨平台城镇建设游戏，同时包含 **Wonderburg Classic（经典奇幻版）** 与 **Meowburg（喵喵筑梦镇 2.5D 治愈版）** 双主题模式，支持 Windows 桌面端与 Android 移动端（4:3 ~ 20:9 横屏自适应）。

---

## 核心特性

- **双主题架构**：
  - `--meowburg`（默认，Android 端强制开启）：2.5D 治愈系猫咪小镇，支持动态天气（晴/花瓣雨/细雨/枫风/雪夜/星光）、村民生态状态机（散步/驻足/相遇/避雨/聚光）、AI 管家与程序化 AI 造镇（`TownGen`）。
  - `--classic`：完整保留原版 Wonderburg 奇幻美术、UI 布局与经典资源加载管线。
- **宽屏与触控优化**：逻辑画布高度固定为 `768`，宽度按屏幕比例自适应夹紧至 `[1024, 1760]`；支持单指防误触拖拽、惯性滑行、双指锚点缩放与安全区边缘留白。
- **进程内自动化 QA**：内置 `--self-test`、`--qa-suite`、`--perf-bench` 与 `--script` 无头回放引擎，无需外部测试框架即可完成全链路回归。

---

## 快速开始（Windows MinGW）

### 环境依赖

- CMake `>= 3.16`
- MinGW-w64（`g++` 支持 C++17）或 Ninja
- SDL2 源码目录（默认路径 `D:/software/cpp-tools/SDL2`，可通过 `-DSDL2_SOURCE_DIR=...` 覆盖）

### 配置与编译

```powershell
# 1. 配置（MinGW Makefiles 或 Ninja）
cmake -B build -G "MinGW Makefiles" `
  -DCMAKE_BUILD_TYPE=Release `
  -DSDL2_SOURCE_DIR="D:/software/cpp-tools/SDL2"

# 2. 编译可执行文件（输出 build/wonderburg.exe）
cmake --build build -j
```

### 运行与验证命令

```powershell
# 资源与字体自检（必须输出 required_missing=0 且退出码为 0）
.\build\wonderburg.exe --self-test

# 进程内四合一 QA 套件（强制 headless：存档 fuzz / UI 几何 / 1000 步 FSM / 纹理审计）
.\build\wonderburg.exe --headless --qa-suite

# 性能基准测试（隐藏窗口 + 关闭 vsync，统计 N 帧分阶段耗时；--perf-bench-present N 保留 vsync 对照）
.\build\wonderburg.exe --perf-bench 120

# 无头脚本化截图与宽屏预览（支持 --meowburg / --classic）
.\build\wonderburg.exe --headless --meowburg --aspect 20:9 --screen board --level 0 --skip-tutorial --ticks 120 --screenshot shots\board_20x9.png
.\build\wonderburg.exe --headless --classic --aspect 16:9 --screen main --ticks 10 --screenshot shots\classic_main.png

# 程序化小镇生成器自检与种子扫描
.\build\wonderburg.exe --headless --script "towngen-selftest,towngensweep:50"
```

#### 常用 CLI 参数速查

| 参数 | 说明 |
| :--- | :--- |
| `--meowburg` / `--classic` | 强制指定主题（桌面端可用，Android 固定为 Meowburg） |
| `--headless` | 无头模式：不显示窗口、使用软件渲染、禁用音频设备、`ProfileMgr` 禁止写盘 |
| `--self-test` | 自动启用 `--headless`，校验 `MetaDB`、资源组、Meowburg 资产与中文字体字形 |
| `--qa-suite` | 自动启用 `--headless`，运行 4 项集成 QA 并通过退出码 `0/1` 返回结果 |
| `--perf-bench <N>` | 隐藏窗口无 vsync 运行 `N` 帧并打印 `PERF p50=...` 分阶段耗时 |
| `--aspect <W:H>` | 覆盖窗口宽高比（如 `20:9`、`16:9`、`4:3`） |
| `--screen <name>` | 指定初始界面：`main` / `map` / `board` / `comics` |
| `--level <idx>` | 指定关卡索引（`0..38`）或漫画页索引 |
| `--skip-tutorial` | 跳过第 1 关新手引导 |
| `--script "<cmd1,cmd2,...>"` | 逗号分隔的自动化指令（如 `wait:5`、`aiforge:7`、`uiaudit`、`status`、`win`、`lose`、`resize:1600x768`） |

---

## Android Release 构建与 OTA

### 构建配置（[android/app/build.gradle](file:///D:/Game/wonderburg-mobile/android/app/build.gradle)）

- `compileSdk 34` / `targetSdk 34` / `minSdk 23`
- `ndkVersion "27.2.12479018"`，CMake `3.22.1`，`abiFilters 'arm64-v8a', 'armeabi-v7a'`
- `versionCode 192` / `versionName "1.9.2"`
- `aaptOptions.ignoreAssetsPattern` 会过滤桌面经典高清目录（`Buildings`、`Interface`、`Comics` 等）以控制 APK 体积。

### 构建 Release APK

```powershell
cd android
# 可选：通过环境变量覆盖签名配置，否则使用 build.gradle 默认测试配置
$env:WB_STORE_PASS = "wonderburg2026"
$env:WB_KEY_ALIAS  = "wonderburg"
$env:WB_KEY_PASS   = "wonderburg2026"

.\gradlew.bat assembleRelease
# 产物位于 android\app\build\outputs\apk\release\
```

### OTA 更新机制

- `WonderburgActivity.onCreate()` 延迟 `1800ms` 静默检查更新；游戏主界面也可通过 JNI 调用 `WonderburgActivity.requestManualOtaCheck()` 触发手动检查。
- 优先请求 GitHub Releases API（`/repos/jackeyloveseven/wonderburg-mobile/releases/latest`），若遇限流或失败则退回 `HEAD` 请求 `/releases/latest` 解析 `Location` 重定向中的 tag。
- 发现新版本后下载至应用外部下载目录（`wonderburg-update.apk.tmp` 校验 `>= 1MB` 后原子重命名），并通过 `OtaFileProvider`（authority: `${applicationId}.ota`）调起系统安装器。

---

## 目录地图

```text
wonderburg-mobile/
├── CMakeLists.txt              # 桌面端 (wonderburg.exe) 与 Android (libmain.so) 统一构建脚本
├── README.md                   # 项目概览与快速开始
├── AGENTS.md                   # AI 开发契约、门禁与技能路由表
├── docs/
│   └── ARCHITECTURE.md         # 引擎、游戏逻辑、程序化生成与 Android JNI/OTA 深度架构文档
├── src/
│   ├── main.cpp                # 入口：创建 WonderburgApp 并执行 ParseArgs -> Init -> Run
│   ├── sexy/                   # 轻量 Sexy 引擎层（SexyAppBase / Graphics / Widget / SoundManager / ResourceManager）
│   └── game/                   # 游戏逻辑、双主题渲染、TownGen、ProfileMgr、QaSuite
├── third_party/                # pugixml / stb_image / stb_image_write / stb_vorbis
├── assets/                     # 运行时资产（meowburg/ / Fonts/ / Music/ / Sounds/ / Properties/resources.xml / asset_index.txt）
├── android/                    # Gradle 工程与 WonderburgActivity / OtaFileProvider
├── tools/
│   ├── gen_asset_index.py      # 扫描 assets/ 生成 assets/asset_index.txt
│   ├── ui/
│   │   └── build_acnh_ui.py    # 治愈系 UI 切图/面板生成脚本
│   ├── art/
│   │   ├── gen_ai_assets.py    # AI 美术资产生成脚本
│   │   └── process_ai_sprites.py # 精灵图裁剪/去背/尺寸规整流水线
│   ├── audio/
│   │   ├── build_ambience_beds.py # 环境氛围音轨生成
│   │   └── build_cozy_foley_sfx.py # 治愈系交互音效生成
│   └── legacy_blender/         # 已归档的 Blender Cycles 3D 预渲染脚本
└── .agents/skills/             # 14 个项目级专业领域 Skill
```

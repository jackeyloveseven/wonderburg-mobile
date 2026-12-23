# 工具链与资产管线指南（Tools & Assets Guide）

> **目录重构说明**：所有构建与生成脚本已从历史路径 `tools/meow3d/` 按职责迁移至 `tools/ui/`、`tools/art/`、`tools/audio/` 与 `tools/legacy_blender/`，根目录仅保留 `tools/gen_asset_index.py`。  
> 任何新增或更新的资产，最终都必须通过 `tools/gen_asset_index.py` 写入索引，并通过 `--self-test --meowburg` 的 `required_missing=0` 校验。

---

## 1. `tools/` 目录总览

| 路径 | 职责 | 关键输出 |
|---|---|---|
| [tools/gen_asset_index.py](file:///D:/Game/wonderburg-mobile/tools/gen_asset_index.py) | 扫描 `assets/` 生成引擎资源索引 | `assets/asset_index.txt` |
| [tools/ui/build_acnh_ui.py](file:///D:/Game/wonderburg-mobile/tools/ui/build_acnh_ui.py) | Editorial Tactile Toybox UI 套件生成 | `assets/meowburg/ui_*.png`（共 13 张） |
| [tools/art/gen_ai_assets.py](file:///D:/Game/wonderburg-mobile/tools/art/gen_ai_assets.py) | 调用图像模型生成原始地形/建筑/植被底图 | `scratch/.../ai_raw/raw_*.png` |
| [tools/art/process_ai_sprites.py](file:///D:/Game/wonderburg-mobile/tools/art/process_ai_sprites.py) | 白底抠像、去污、归一化、双层阴影、夜光与季节变体 | `assets/meowburg/*.png`, `*.jpg` |
| [tools/audio/build_ambience_beds.py](file:///D:/Game/wonderburg-mobile/tools/audio/build_ambience_beds.py) | 合成 6 档天气严格无缝循环环境音床（Ogg Vorbis） | `assets/meowburg/ambience/*.ogg` |
| [tools/audio/build_cozy_foley_sfx.py](file:///D:/Game/wonderburg-mobile/tools/audio/build_cozy_foley_sfx.py) | 合成 6 个治愈系拟音短音效（16-bit WAV） | `assets/meowburg/sfx/*.wav` |
| `tools/legacy_blender/` | 归档的早期 Blender Cycles 3D 黏土渲染与后处理脚本 | 历史参考（不再作为日常主力管线） |

---

## 2. 各管线详解与重生成命令

> Windows 环境下推荐使用已配置好 `numpy` / `Pillow` / `soundfile` 的 Python 解释器：`D:\software\miniconda\python.exe`（或已激活对应环境的 `python`）。

### 2.1 UI 套件管线（`tools/ui/build_acnh_ui.py`）

- **工艺**：3x 超采样绘制 + 高斯纸纹噪声（`_add_paper_grain`）+ LANCZOS 下采样，输出到 `assets/meowburg/`（支持 `MEOW_ASSETS_DIR` 环境变量覆盖）。
- **生成物**：
  - 主 CTA 绿胶囊：`ui_btn_green.png` / `_over` / `_down`（`280x74`）
  - AI 强调色午夜青×蜜金胶囊：`ui_btn_amber.png` / `_over` / `_down`（`280x74`，带四芒星徽）
  - 暖卡纸实用按钮：`ui_btn_cream.png` / `_over` / `_down`（`280x74`）
  - HUD 胶囊与面板：`ui_pill_hud.png`（`200x56`）、`ui_panel_cream.png`（`360x220`）、`ui_card_slot.png`（`180x132`）
  - 编辑风标题贴纸：`ui_signboard.png`（`460x168`）
- **重生成命令**：
  ```powershell
  D:\software\miniconda\python.exe tools\ui\build_acnh_ui.py
  ```

### 2.2 AI 美术生成与精灵后处理（`tools/art/`）

#### Step 1：生成原始底图（`gen_ai_assets.py`）
通过环境变量注入凭证（严禁硬编码密钥）：
```powershell
$env:AI_IMAGE_API_KEY = "<your-key>"
$env:AI_IMAGE_API_BASE = "https://ainc.ccwu.cc/v1"   # 可选，默认此地址
$env:AI_IMAGE_MODEL    = "gpt-image-2.6"            # 可选，默认此模型

# 按分组或单资产生成（可用 --force 覆盖已有缓存）
D:\software\miniconda\python.exe tools\art\gen_ai_assets.py --group all
D:\software\miniconda\python.exe tools\art\gen_ai_assets.py --name raw_house_3 raw_tree_1 --force
```

#### Step 2：商业级后处理与锚点对齐（`process_ai_sprites.py`）
核心规范：
- **白底抠像与边缘去污**：`flood_remove_white_bg()` 从四边泛洪剥离纯白背景，并对半透明边缘做反混色去白边（color decontamination）。
- **`256x256` 建筑归一化与 `y=204` 底部基线锚点**：
  - `process_building()`、`process_plot_empty()`、`process_plot_scaffold()` 均将物体缩放至统一体量后，水平居中并将**底边严格对齐在 `py = 204 - nh`（即 `y=204` 基线）**。
  - 该基线与 C++ 渲染层 [src/game/BoardRenderer.cpp](file:///D:/Game/wonderburg-mobile/src/game/BoardRenderer.cpp#L414) 中的施工进度条定位（`int by = y + 204;`）严丝合缝，确保所有建筑与地块在地图上“脚踏实地”且不遮挡下方交互条。
- **双层轮廓阴影与夜光提取**：`add_ground_shadow()` 合成 Contact AO + 投射阴影；`extract_window_glow()` 生成 `*_glow.png`。
- **常用后处理命令**：
  ```powershell
  # 单栋建筑归一化 + 阴影 + 夜光提取
  D:\software\miniconda\python.exe tools\art\process_ai_sprites.py --building path\to\raw_house_3.png house_3

  # 批量重提所有建筑（house_1..6 + 4 座商店）夜光层
  D:\software\miniconda\python.exe tools\art\process_ai_sprites.py --re-glow-all

  # 远山 4 季节变体（1744x220 RGBA，含顶部天空抠像与羽化）
  D:\software\miniconda\python.exe tools\art\process_ai_sprites.py --hills-seasons path\to\raw_hills_far_day.png

  # 统一强化灯柱暖光 / 合成柔化云朵 / 柔化猫咪精灵
  D:\software\miniconda\python.exe tools\art\process_ai_sprites.py --warm-lamp-glow
  D:\software\miniconda\python.exe tools\art\process_ai_sprites.py --soft-cloud
  D:\software\miniconda\python.exe tools\art\process_ai_sprites.py --plush-cats
  ```

### 2.3 音频合成管线（`tools/audio/`）

#### 环境音床（`build_ambience_beds.py`）
- **规格**：`44100 Hz` / `16-bit PCM` / 立体声（M/S 同相，side `-20 dB`）/ Ogg Vorbis（`libsndfile` 编码，无 `soundfile` 时自动回退 16-bit WAV）。
- **声学指标与确定性**：RMS 目标 `-26.0 dBFS`（验收区间 `-28..-22`）、峰值上限 `-7.5 dBFS`（预留 `1.5 dB` 防 Vorbis 瞬态过冲）、全局固定种子 `20261211`。采用频域周期噪声 + 整数周期 LFO + 循环卷积混响，从构造上保证零接缝循环。
- **命令**：
  ```powershell
  D:\software\miniconda\python.exe tools\audio\build_ambience_beds.py           # 合成并写入 assets/meowburg/ambience/
  D:\software\miniconda\python.exe tools\audio\build_ambience_beds.py --verify  # 解码已发布 ogg 复验响度/拼接口/相关度
  ```

#### 拟音短音效（`build_cozy_foley_sfx.py`）
- **规格**：`44100 Hz` / `16-bit` 单声道 WAV，输出至 `assets/meowburg/sfx/`（`meow_purr.wav`、`dog_yip.wav`、`mallet_bonk.wav`、`coin_ding.wav`、`build_pop.wav`、`ui_pop.wav`）。
- **命令**：
  ```powershell
  D:\software\miniconda\python.exe tools\audio\build_cozy_foley_sfx.py
  ```

### 2.4 遗留 Blender 管线（`tools/legacy_blender/`）

包含早期的 Blender Cycles 程序化黏土管线（`pbr_clay_core.py`、`clay_craft_kit.py`、`build_3d_*.py`、`postprocess_*.py`）。现已归档不再作为日常资产主力，仅在需要回溯早期 3D 几何参数或材质节点时查阅。

---

## 3. 资源索引更新与 `required_missing=0` 验收

每当 `assets/` 目录有任何文件新增、重命名或删除，**必须**按以下两步完成索引同步与引擎校验：

```powershell
# 1. 重新生成 assets/asset_index.txt（支持大小写无关与去扩展名 stem 查找）
D:\software\miniconda\python.exe tools\gen_asset_index.py

# 2. 运行引擎资源自检（需先确保 build/win/wonderburg.exe 已编译）
.\build\win\wonderburg.exe --self-test --meowburg
```

**验收标准**：终端输出必须包含 `required_missing=0`（若出现 `REQ_MISSING: <key>`，说明 `MeowburgTheme.cpp` 或 `Res.cpp` 注册的资源键在 `assets/asset_index.txt` 中缺失，必须补齐后重新生成索引）。

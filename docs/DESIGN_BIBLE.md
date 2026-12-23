# Meowburg（喵喵筑梦镇）视觉与体验设计圣经（Design Bible）

> **核心定位**：`Animal Crossing: New Horizons × Party Animals`（动森式治愈微缩生态 × 猛兽派对式 Q 弹绒毛触感）+ **Editorial Tactile Toybox（编辑风触感玩具盒）**。  
> 本文档面向后续接手的强模型与美术/UI 工程师，沉淀已验证的视觉语法、反同质化红线、移动端人体工学规范与 100 分验收量表。

---

## 1. 核心美学主张（Aesthetic Thesis）

### 1.1 为什么是「Editorial Tactile Toybox」？

Meowburg 是一款面向移动端横屏的 2.5D 治愈系城镇建造游戏。我们要让玩家在打开游戏的第一秒，感受到的是**“摊在阳光木桌上的手工绘本与微缩黏土玩具盒”**，而不是冰冷的商业页游或千篇一律的 AI 生成界面：

1. **暖色哑光卡纸（Warm Matte Cardstock）取代无菌纯白**：所有面板、HUD 胶囊与卡槽均采用 `#FCF6EA` / `#FDF8EE` 纸纹底色并叠加轻微高斯纸纹噪声（`strength=2.6~3.2`），消除数字屏幕的刺眼感。
2. **深浓缩咖啡描边（Deep Espresso Keyline）取代纯黑线**：所有 UI 边框与招牌外轮廓统一使用 `#4E3420` / `#3B2818` 暖深咖色，与暖米色纸面形成温和而锐利的印刷级对比。
3. **实体厚度与按压反馈（Tactile Lip & Press Shift）**：按钮底部保留 `4px` 实体厚度唇边（按下态 `lip_px=2, press_shift=3`），配合柔和的暖色偏移投影，模拟真实桌面积木/漆器按键的物理按压感。

### 1.2 明确拒绝的反模式（Anti-Slop Rejections）

依据项目内置设计准则（[.agents/skills/bencium-impact-designer/SKILL.md](file:///D:/Game/wonderburg-mobile/.agents/skills/bencium-impact-designer/SKILL.md)），以下风格在本项目中**严格禁止**：

- **拒绝 2005 年高光凝胶胶囊（2005 Glossy Pills）**：禁止顶部白色高光条、塑料感镜面渐变、过饱和霓虹描边与九宫格拉伸导致的“高光接缝带（specular banding seams）”。
- **拒绝“紫色 AI Slop”与通用 SaaS 审美**：严禁使用 `#3B82F6` 通用 SaaS 蓝、白底紫粉渐变（purple-pink AI slop）、玻璃拟态（Glassmorphism）或生硬的 `Inter/Arial` 工业排版。
- **拒绝程序员简陋框（Programmer Slop）**：严禁在 Meowburg 主题中出现未修饰的 `1px` 直角 `DrawRect`、虚线框或裸 `FillRect` 色块；所有容器必须走 3x 超采样（`LANCZOS` 下采样）预烘焙胶囊或圆角卡纸面板。

---

## 2. 色彩系统与材质 Token（Color & Material Tokens）

以下所有色值均与 [tools/ui/build_acnh_ui.py](file:///D:/Game/wonderburg-mobile/tools/ui/build_acnh_ui.py) 及世界后处理管线严格一致：

| 语义角色 | 十六进制 / RGBA | 用途与交互状态 |
|---|---|---|
| **Warm Matte Cardstock（主卡纸底）** | `#FCF6EA` (`rgba(252, 246, 234, 238~244)`) | `ui_panel_cream.png` / `ui_pill_hud.png` 底色，叠加纸纹噪声 |
| **Cardstock Utility Pill（浅卡纸按钮）** | `#FDF8EE` → `#F4EBDA`（唇边 `#CEBEA6`） | `ui_btn_cream.png` 次要操作、信息卡槽 `ui_card_slot.png` |
| **Deep Espresso Keyline（深咖描边）** | `#4E3420` (`rgba(78, 52, 32, 185~225)`) | 所有卡纸面板与胶囊的印刷级外轮廓；Logo 外圈 `#3B2818` |
| **Warm Ivory Cushion（内象牙垫层）** | `#FFFBF0` (`rgba(255, 251, 240, 165~255)`) | 按钮内发丝高光线、Logo 双重描边内垫层、深色按钮文字 |
| **Botanical Forest-Emerald（主 CTA）** | `#24A266` → `#18804E`（唇边 `#125C38`） | `ui_btn_green.png` 核心正向操作（开始游戏 / 建造 / 下一关） |
| **Emerald Hover / Down** | Hover `#2EB272→#209058` / Down `#1C8E58→#147044` | 悬停提亮、按下深沉并下移 `3px` |
| **Midnight-Teal × Honey-Gold（AI 强调色）** | `#1A5362` → `#103945` + 描边 `#F6B73C` | `ui_btn_amber.png` AI 管家 / AI 工坊专属入口，配四芒星徽 |
| **Editorial Signboard（主标题贴纸）** | `#FFBA42` → `#EC6238` 渐变，`#3B2818`+`#FFFBF0` 双描边 | `ui_signboard.png`「喵喵筑梦镇」，`-2.5°` 编辑斜角 + 右下午夜青副标 |

> **AI 视觉识别原则**：凡涉及 AI 能力（如 AI 自动管家、AI 风格工坊），统一使用 **深午夜青 `#1A5362` × 蜜金 `#F6B73C` + 四芒指南针星徽**，既高级克制又与暖色草地形成醒目互补，彻底告别廉价紫粉渐变。

---

## 3. 2.5D 世界观、光影与资产接地规范

### 3.1 统一光影方向与材质语言

所有建筑、植被、道路、道具与角色（详见 [tools/art/gen_ai_assets.py](file:///D:/Game/wonderburg-mobile/tools/art/gen_ai_assets.py) 与 [tools/art/process_ai_sprites.py](file:///D:/Game/wonderburg-mobile/tools/art/process_ai_sprites.py)）必须服从同一套物理直觉：

- **主光源**：左上 45° 温暖日光（Top-left 45-degree sunlight），带来明快的奶油/黄绿受光面。
- **环境阴影**：柔和的蓝灰/冷青环境反射（gentle blue-grey ambient shadows），避免发闷发脏的黑灰阴影。
- **材质与轮廓**：哑光微缩黏土（soft velvety matte clay）与焦糖涂装木质（caramel wood），**世界内精灵零黑线描边（ZERO black ink outlines）**，与 UI 层的深咖印刷线形成“前景印刷卡片 × 背景微缩实景”的层次分离。
- **夜光窗户提取**：夜间建筑发光通过 `extract_window_glow()` 从建筑本体提取高饱和琥珀色窗格（`R>=238, B<=122, R-B>=118` + 形态学开运算去木梁高光杂点），生成独立 `*_glow.png` 叠加层。

### 3.2 双层轮廓匹配接地阴影（2-Layer Silhouette-Matched Contact Shadows）

为了让 2.5D 精灵“稳稳踩在草地上”而非漂浮在贴图上，`add_ground_shadow()` 对所有建筑、地块与植被合成两层真实阴影：

1. **Layer 1 — 紧凑接触 AO（Tight Contact AO）**：截取精灵底部 `22%` 的 Alpha 轮廓，向下微移 `0~2px`，以深冷色 `(20, 28, 36)` 叠加小半径高斯模糊（`radius=2.2`），消除底部接缝处的漏光漂浮感。
2. **Layer 2 — 方向性投射阴影（Directional Cast Shadow）**：截取精灵下半部 `50%` 轮廓，垂直压扁至 `0.42x` 高度并向右下偏移 `(+9, +5)`（呼应左上 45° 光源），经 `GaussianBlur(radius=6.5)` 与 `0.36` 系数衰减后合成在接触 AO 下方。

### 3.3 大气透视与六档天气生态（Aerial Haze & Weather）

- **远景薄雾与地平线衔接**：远山横幅 `bg_hills_far*.png`（`1744x220`）顶部执行 `top_sky_alpha` 连通域抠天与 `10px` 顶部羽化，配合 4 套季节变体（`day` / `maple` / `snow` / `night`），让近景鲜明草地向远景低饱和冷色调自然退晕。
- **6 档动态天气系统**：[src/game/MeowburgTheme.cpp](file:///D:/Game/wonderburg-mobile/src/game/MeowburgTheme.cpp) 驱动晴（`SUNNY`）、樱花微风（`PETAL_BREEZE`）、细雨（`RAIN`）、枫秋（`AUTUMN`）、瑞雪（`SNOW`）、星夜（`STARLIGHT`）六档平滑过渡，并联动 [tools/audio/build_ambience_beds.py](file:///D:/Game/wonderburg-mobile/tools/audio/build_ambience_beds.py) 生成的 6 条严格无缝环境音床。

> **模块化骨骼与程序化动效演进**：为避免 AI 逐帧序列图常见的闪烁与画风漂移，长期资产管线正从旧版 `580` 张静态/序列大图向约 `~134` 个模块化部件（Cutout 骨骼拆件 + 程序化挤压弹跳与正弦摆动）收口，并结合四大 AI-Native 原生玩法演进，详见 [docs/ITERATION_ROADMAP.md](file:///D:/Game/wonderburg-mobile/docs/ITERATION_ROADMAP.md#L93-L108)。

---

## 4. 移动端拇指人体工学与多纵横比规范

严格遵循 [.agents/skills/mobile-game-design/SKILL.md](file:///D:/Game/wonderburg-mobile/.agents/skills/mobile-game-design/SKILL.md)：

### 4.1 菲茨定律与横屏拇指热区（Landscape Thumb Zones）

- **最小触控尺寸**：所有可点击控件（按钮、页签、关闭图标、地块徽章）在 768p 虚拟坐标系下必须 `≥ 52px`（对应 `≥ 48dp`），核心主操作建议 `60–72px`。
- **安全间距**：相邻交互目标之间至少保留 `8–12px` 净距，防止拇指误触。
- **热区分配**：
  - **左下 / 右下拇指弧区**：高频核心操作（建造卡片、速度/AI 管家、地图翻页、确认 CTA）。
  - **底部居中**：选中地块后的上下文操作托盘（一次性展示建造/升级/维修与 `价格$`/`不足` 清晰反馈，禁止深层嵌套菜单）。
  - **顶部栏（难触达区）**：仅放只读遥测信息（倒计时、金币、木材、工人、天气、暂停/设置），保持紧凑克制。

### 4.2 多纵横比适配与零退回铁律

- **强制覆盖三端比例**：`20:9` 现代全面屏手机、`16:9` 标准宽屏、`4:3` 平板。
- **安全区边距**：所有交互控件与关键文本距屏幕边缘 `≥ 12–16px`（`20:9` 机型左右预留刘海/圆角呼吸空间）。
- **Zero Legacy Fallback（零退回原则）**：任何纵横比下都必须呈现统一的 Meowburg 风格，绝不允许在窄屏或超宽屏上静默退回 Classic 时代的旧 HUD 控件。

---

## 5. 100 分商业级视觉与体验审计量表（Audit Rubric）

每次界面或美术大改后，必须通过 `--headless --meowburg --aspect <20:9|16:9|4:3>` 抓取实机截图并用 `read_file` 逐帧审查，按以下量表评分：

| 审计维度 | 满分 | 核心检查项 |
|---|---:|---|
| **触控人体工学与拇指热区** | 25 | 目标 `≥ 52px`、间距 `≥ 8px`、核心操作位于底部拇指弧区 |
| **多纵横比与安全区** | 20 | `20:9` / `16:9` / `4:3` 均无裁切、无溢出、零 Classic 旧界面回退 |
| **UI 工艺与弹窗层级** | 20 | 3x 超采样平滑胶囊/卡纸、高对比 CTA、弹窗背景变暗（`alpha 140~175`）且焦点集中 |
| **世界与资产接地** | 20 | 左上 45° 光照统一、双层接触阴影到位、道路/地块/远山大气层次自然 |
| **可读性与反馈清晰度** | 15 | 徽章与数字清晰可读、资源不足/目标进度一目了然、零文字重叠或截断 |

**发布门禁（Ship Gate）**：总分 **≥ 90 / 100** 且 **P0/P1 缺陷数为 0**。

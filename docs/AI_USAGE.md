# AI 使用说明（随开发逐阶段更新）

> 本文件目前只记录 Phase 0 的内容，后续每个 Phase 结束时补充。

## 1. AI 参与的环节
| 阶段 | AI（Claude Code）做了什么 | 人工复核方式 |
|---|---|---|
| Phase 0 | 阅读需求与一测答卷，起草 Phase 0 执行计划 | 计划经本人确认后才开始执行 |
| Phase 0 | 编写 CMake 工程、`core/common`（Types / Vec2f / Assert / Rng）、`core/board/TrackPath`、view 基础设施、Phase 0 演示场景 | 一次通过的 clean build；ctest 全部通过；阅读代码 |
| Phase 0 | 编写资源处理脚本 `tools/process_assets.py`、`tools/subset_font.py`、`tools/extract_route.py` | 目视检查叠加图 `docs/images/route_overlay.png` 与运行截图 |
| Phase 0 | 目视识别 9 张编号水果图对应的水果种类（见第 2 节） | 本人核对 |
| 布局评审 | 按用户的布局规范实现 `assets/layout.json`、水果环布局（RingLayout）、停车场倒序构造生成器、静态布局预览；发现规范与素材比例冲突（车辆占格、容量与密度），先列出选项请用户决定 | 用户对照参考图审阅静态截图；单元测试检查间隙、离路距离、车宽比例、可解出车顺序 |
| 布局评审（第 2 轮） | 按用户意见重排：HUD 安全区、停车场铺满屏宽、平台候车位、L1/L2 配色阶梯。停车场生成器改为"回溯密铺 + 依赖图无环"（原来的拒绝采样实验 0/20 成功，空洞无法分散）；修复生成器"颜色与紧急度不同步"的 bug（由单元测试发现）；起草 `docs/RULES.md` | 用户审阅 L1、L2 静态截图；单元测试检查车与水果的间隙、候车位离路距离、空隙形状、依赖深度与急需颜色埋深 |
| Phase 1 | 编写 core 全部模块：BoardModel、RefillPlanner（plan / commit）、RouteNetwork（汇入点、分流点、场外路线）、SlotManager、RuleEngine（状态机、接触仲裁、补位触发、胜负）、Snapshot / Replay、GameController / EventBus / IGameHost / 3 个道具；编写 `farm_sim` 求解器和全部单元测试 | 35 个单元用例 + ctest 关卡可解性检查；本人审阅规则说明 `docs/RULES.md` |
| Phase 1 | 路线测试暴露出"大车拐上车道需要约 232 px 空带"这一硬约束；用数值搜索给出可行区间，列出取舍方案请用户决定（车辆统一缩到 90%） | 用户决定；测试证明所有路线不穿水果、不碰候车位和停车场的车 |
| Phase 1 | 用测试抓到并修复的问题：大车转弯擦到水果、出库转弯扫到邻车、绕屏幕边缘的路线压到腿的末端、doctest 与自定义 `toString` 冲突 | 每项问题都有对应的回归测试 |

## 2. 资源说明
### 2.1 题目提供的资源（`assets_raw/`，处理后放在 `assets/`）
- **水果**：`水果资源_1…9.png` 没有名称，按图像内容对应为：1 桃子、2 李子、3 火龙果、4 柠檬、5 蓝莓、6 橙子、7 西瓜、8 草莓、9 青苹果。重命名为 `fruits/fruit_<英文名>.png`。
- **车辆**：240 张 `Gameitems_盒子_{小|中|大}_{8 方向}_{10 色}.png`，重命名为 `cars/car_{s|m|l}_{方向}_{颜色}.png`，图片内容未做任何修改。
- **轨道**：`路线.png` 原样使用，存为 `track/route.png`。中心线由 `tools/extract_route.py` 从图中提取，保存为 `route_centerline.json`。
- **数字字体**（已停用，Phase 4 第 3 步）：资源包的 BMFont `fnt_bian`（车身数字）和 `btn_prop_num`（"2/5"）原先用于数字；现在数字也统一用站酷快乐体，这两个 BMFont 不再随游戏发布。

### 2.2 第三方资源
- **界面字体**（Phase 4 第 3 步起，唯一字体）：站酷快乐体 ZCOOL KuaiLe（SIL Open Font License 1.1，© The ZCOOL KuaiLe Project Authors）。经用户同意，从 Google Fonts 官方仓库下载：`https://github.com/google/fonts/raw/main/ofl/zcoolkuaile/ZCOOLKuaiLe-Regular.ttf`（1.5 MB）和同目录的 `OFL.txt`，放在 `assets_raw/zcool_kuaile/`（不进仓库）。`tools/subset_font.py` 用 fontTools 只保留界面用到的 291 个字符（含数字和标点），输出 `assets/fonts/ui_zh.ttf`（38 KB），字体内的版权与授权记录保留，授权全文随字体发布为 `assets/fonts/OFL_ZCOOLKuaiLe.txt`。标题、按钮、提示、数字都用它。
- **曾用字体**（已停用）：Noto Sans CJK SC Bold（SIL OFL 1.1，取自本机），Phase 0–4 第 2 步的中文字体。
  - 待办（Phase 4）：在仓库中附上 OFL 1.1 全文。
- **风格化拉丁字体**（已停用）：资源包 `font.zip` 里的 PoetsenOne、Passion One（SIL OFL 1.1）曾用于 "LEVEL 1" 和数字；第 3 步去掉中英混搭后不再发布。
  - 待办（Phase 4）：在仓库中附上 OFL 1.1 全文。
- **音效与背景音乐**（Phase 4.5 F，D44；全部 CC0 1.0，`http://creativecommons.org/publicdomain/zero/1.0/`）：
  - 获取方式：来源由 AI 查找、用户确认（D44）。Kenney 网站拒绝命令行下载，AI 在内置浏览器里下载到 casino-audio、interface-sounds 两个包后，用户要求停止，其余三个包和音乐由**用户手动下载**，放在 `assets_raw/audio/`（不进仓库）。转换前逐个检查：5 个 zip 完整性校验通过，434 个 OGG 都能解码、时长都大于 0（最短的 click_002–005 本身就是 10 ms，不是截断）；HappyClappyLoop.wav 17.44 s、44.1 kHz 立体声（之前 AI 下载中断的那个只有 1.8 s，已被用户替换）。
  - `tools/process_audio.py` 只挑用到的 15 个音效 + 1 首音乐放进 `assets/audio/`（共 712 KB）：Kenney 的 OGG 原样复制；`prop_shuffle` 截到 1.2 s 并淡出，音乐由 WAV 转 OGG（ffmpeg 内置 Vorbis 编码器）。音量写在 `assets/audio/audio.json`。

| 文件（`assets/audio/`） | 来源包 / 原文件 | 作者 | 授权 |
|---|---|---|---|
| car_tap | Kenney Interface Sounds / select_001.ogg（`https://kenney.nl/assets/interface-sounds`） | Kenney（kenney.nl） | CC0 |
| car_bump | Kenney Impact Sounds / impactSoft_medium_000.ogg（`https://kenney.nl/assets/impact-sounds`） | Kenney | CC0 |
| fruit_load | Kenney Interface Sounds / pluck_001.ogg | Kenney | CC0 |
| car_full_leave | Kenney Interface Sounds / confirmation_001.ogg | Kenney | CC0 |
| refill | Kenney Interface Sounds / drop_002.ogg | Kenney | CC0 |
| prop_ufo | Kenney Digital Audio / phaserUp1.ogg（`https://kenney.nl/assets/digital-audio`） | Kenney | CC0 |
| prop_claw | Kenney Impact Sounds / impactMetal_light_000.ogg | Kenney | CC0 |
| prop_shuffle | Kenney Casino Audio / card-shuffle.ogg（`https://kenney.nl/assets/casino-audio`），截 1.2 s | Kenney | CC0 |
| timer_tick | Kenney Interface Sounds / tick_002.ogg | Kenney | CC0 |
| fail_timeout | Kenney Music Jingles / Pizzicato jingles / jingles_PIZZI14.ogg（`https://kenney.nl/assets/music-jingles`） | Kenney | CC0 |
| fail_deadlock | Kenney Music Jingles / jingles_PIZZI01.ogg | Kenney | CC0 |
| win | Kenney Music Jingles / jingles_PIZZI02.ogg | Kenney | CC0 |
| speed_x2 / speed_x1 | Kenney Interface Sounds / switch_007.ogg / switch_006.ogg（试玩后由 toggle_001 / 002 换来：原来的太刺耳） | Kenney | CC0 |
| button | Kenney Interface Sounds / click_001.ogg | Kenney | CC0 |
| music_happy_clappy | OpenGameArt "Happy Clappy Loop" / HappyClappyLoop.wav（`https://opengameart.org/content/happy-clappy-loop`） | OwlishMedia | CC0 |

  - 选择方式（AI）：按文件名的含义挑；三段结尾音乐用音高走向区分（AI 对每段算开头和结尾的主频：PIZZI02 260 → 415 Hz 上行作胜利，PIZZI14、PIZZI01 下行作超时、死局）。**AI 没有试听**，音色是否合适以用户试玩为准。
  - UI Audio 包（备用）按用户决定没有使用。
- **代码依赖**（CMake FetchContent 在构建时拉取，不提交进仓库）：raylib 5.5（zlib）、nlohmann/json 3.11.3（MIT）、doctest 2.4.11（MIT）。

### 2.3 程序绘制 / 占位资源
- 下列元素题目素材里没有，都由代码绘制（圆角矩形、渐变、简单几何），风格向现有卡通素材靠拢：背景、停车场地面和车道虚线、候车位、"2/5 +" 牌子、顶栏、道具按钮、提示条（Toast）、胜利 / 失败面板及其按钮（Phase 2a）。
- 三个道具图标（飞碟、抓钩、刷新）在 Phase 2–3 是代码画的占位图标，Phase 4 已换成用户提供的 AI 图标（见下）。
- Phase 3 由代码绘制的还有：暂停菜单与选关面板、F1 调试面板、收集落顶闪光、满载星环（L1 新手引导手指已在 Phase 4 换成 `hand_point.png`）。
- Phase 2b 起由代码绘制的还有：飞碟的光束（碟身已换成 `ufo_side.png`）、抓钩的绳子（爪子已换成 `claw_open/closed.png`）、刷新翻转、彩带粒子、立体按钮、"+" 模拟广告弹窗、地面颗粒纹理、车道和走廊的路面、停车场边框条纹和格线、车辆和水果的投影、道路白色边线。
- **需要用 AI 生图替换的图标清单**（已发给用户；用户提供后，在这里逐个记录生成工具和提示词）：
  - 统一要求：透明背景 PNG；明亮、圆润的卡通风格，与现有车辆、水果素材一致；粗描边，柔和高光，轻微立体感；不带文字；主体居中，四周留约 8% 空白。
  - 文件放 `assets_raw/icons/`，由 `tools/process_assets.py` 缩放进 `assets/ui/`。

| 文件名 | 尺寸 | 用途和风格 |
|---|---|---|
| `icon_ufo.png` | 256×256 | 道具按钮：飞碟，3/4 俯视，银色碟身、青色玻璃罩、底部一圈彩灯，下方一小束淡青光 |
| `icon_claw.png` | 256×256 | 道具按钮：抓娃娃机的爪子，红色爪头、银色三爪微张，顶上一小段绳 |
| `icon_shuffle.png` | 256×256 | 道具按钮：刷新/打乱，两个首尾相接的弯箭头（绿、橙两色）围成一圈 |
| `ufo_side.png` | 360×200 | 游戏内飞碟本体（侧视），不带光束（光束由代码画，透明度可调） |
| `claw_open.png` / `claw_closed.png` | 200×300 | 游戏内抓钩：爪子张开 / 合拢各一张，同一视角，顶端绳子居中、可拉长对齐 |
| `icon_pause.png` | 128×128 | 暂停按钮上的图标：两条圆角竖条（深蓝），按钮底板由代码画 |
| `icon_revive.png` | 128×128 | 失败面板"复活"按钮、胜利面板"复活"统计卡：带小爱心的车位/小车 |
| `icon_ad.png` | 128×128 | "+"和复活按钮旁的看广告标记：圆角屏幕里一个播放三角 |
| `icon_clock.png` / `icon_prop_count.png` | 96×96 | 胜利面板统计卡：用时（闹钟）、使用道具（小礼盒） |
| `hand_point.png` | 200×240 | L1 新手引导手指：白色卡通手套伸出食指向左上方点，蓝色袖口，指尖在图片左上角附近 |

| `icon_heart.png` | 256 | 顶栏爱心（Phase 4 爱心制新增）：红色立体爱心，粗描边、高光。D40 删除爱心制后不再使用（文件保留在 assets/ui） |

- **用户用 AI 生图工具生成的图标**（13 张，`assets_raw/icons/`，由用户使用 AI 生图工具生成，按上表清单命名；处理后在 `assets/ui/`，全部已接入）：
  - 处理：`tools/process_icons.py`。7 张自带真实透明通道（icon_heart、icon_ad、icon_claw、icon_clock、icon_revive、icon_ufo、hand_point），按 alpha > 8 的可见范围裁边、留 4 px、在预乘 alpha 下缩放（长边 256 px，手指 320 px），避免软边出现黑边或白边。
  - 6 张的"透明棋盘格"是画进 RGB 里的（claw_open、claw_closed、ufo_side、icon_shuffle、icon_pause、icon_prop_count），先去底：从图像边缘泛洪填充浅色、无彩色的棋盘格（图标的粗深色描边会挡住填充）；被描边围住的洞（刷新箭头中间、合拢的抓钩爪子之间）只有在明暗按格子交替（7–24 px 滞后自相关 ≤ −0.5）时才算背景，所以白色高光和银色金属不会被挖掉；描边外 2–3 px 的抗锯齿边按"离棋盘格亮度有多远"反算 alpha，颜色取最近的实心前景色，不留浅色毛边。
  - 检查：`python3 tools/process_icons.py --check out.png` 把每张图放在深色、米色、品红三种底色上拼成总览（`docs/images/phase4_icons.png`），并逐张放大 3 倍检查边缘（抓钩爪间、刷新箭头中间、飞碟边缘、礼盒）：没有白边或棋盘格残留。
  - 用途：道具按钮和道具说明面板（icon_ufo / icon_claw / icon_shuffle）、游戏内飞碟和抓钩（ufo_side、claw_open / claw_closed）、暂停按钮（icon_pause）、顶栏倒计时（icon_clock，D40）、看广告标记（icon_ad）、复活按钮（icon_revive）、胜利面板统计卡（icon_clock、icon_prop_count、icon_revive）、L1 引导手指（hand_point）。
- **用户用 AI 生图工具生成的界面皮肤**（8 张，`assets_raw/ui/`：ui_panel、ui_ribbon、ui_btn_green / blue / orange / gray、ui_close、ui_badge；处理后在 `assets/ui/skin/`）：
  - 处理：`python3 tools/process_icons.py --skin`。ui_btn_green、ui_btn_blue、ui_btn_orange 的棋盘格画进了 RGB，用与图标相同的方法去底；其余为真透明，只裁边缩放。
  - 切片（`assets/ui/skin/skin.json`）：ui_panel 按整个圆角（源图约 225 px）做九宫格，四角不拉伸，另导出两个小尺寸（ui_panel_s 用于道具按钮，ui_panel_xs 用于顶栏胶囊和暂停按钮）；按钮和横幅做三段（两端圆头 / 飘带不拉伸，中间拉伸）。
  - 代码叠加：按钮下方同色系深色底座（按钮高度的 12%）和两层柔和投影，按下沉到底座、松开带回弹；面板投影、关闭按钮投影。
  - 检查：逐张统计四角 alpha、边缘 3 px 内的棋盘格色像素和孤立碎点，并看总览 `docs/images/phase4_skin.png`（三种底色）和边缘放大图 `docs/images/phase4_skin_edges.png`（4 倍）。原图四周 alpha ≤ 8 的薄雾（gray 按钮、引导手指等）在处理时清零，避免九宫格拉伸时把薄雾一起拉开。
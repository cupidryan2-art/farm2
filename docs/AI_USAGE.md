# Farm 二测 · AI 使用说明

题面要求："开发过程中可以使用 AI，但必须说明 AI 参与环节、人工复核方式。如果用到了 Skill 和 Agent 协同开发，可以提交对应的 md。" 本文按这两个标题组织，第 3 节是资源说明（题面要求说明 AI 生图和占位资源）。

> 第 2 节"人工复核方式"中关于我（开发者本人）的部分，草稿由 AI 根据我和 AI 的完整对话记录整理，经我逐条核对、改写后定稿。每条决定都标明了实际提出者；更细的取舍记录见 [DECISIONS.md](DECISIONS.md)（每条都有"提出者"）。

## 1. AI 参与环节

### 1.1 使用的 AI 与分工

| 角色 | 工具 | 做什么 |
|---|---|---|
| 我（开发者） | — | 理解题面、定规则取舍、试玩验收、决定做什么和不做什么 |
| 聊天助手 | Anthropic 的 Claude（网页对话） | 帮我拆需求、写给编码 AI 的指令、审查它的汇报；起草生图提示词 |
| 编码 AI | Claude Code（Anthropic） | 写代码、跑测试和模拟、截图、维护文档；按 [CLAUDE.md](../CLAUDE.md) 的协作规则工作 |
| 生图 | OpenAI 的 ChatGPT（由我操作） | 13 张图标（道具、飞碟和抓钩、手指等）和 8 张界面皮肤（第 3.3 节逐张列出） |

协作规则写在仓库根目录的 [CLAUDE.md](../CLAUDE.md)（题面所说的 Agent 协同 md）：core 禁止引擎依赖、题面是基线、规则不依赖动画回调、确定性、结论要有验证、布局锁定、每阶段停下汇报、决策留痕等。没有使用自定义 Skill。

### 1.2 各环节

| 环节 | AI 做了什么 | 人工复核方式 |
|---|---|---|
| 需求与计划 | 阅读题面和一测答卷，起草分阶段计划（`FARM2_PLAN.md`）；需求不足处列出备选方案 | 计划经我确认才执行；题面未定义的规则由我拍板，写进 RULES / DECISIONS |
| 布局 | 按我的布局规范实现 `assets/layout.json`、水果环、停车场生成器；发现规范与素材比例冲突（大车拐上车道需要约 232 px 空带）时给出数值搜索结果和选项 | 我决定车辆统一缩到 90%、布局锁定（D16、D17）；布局测试守护 |
| 玩法核心 | `core/` 全部模块：棋盘与补位事务、停车场与生成器、路线网络与冲突区、名额、规则引擎、存档回放、控制器与宿主接口 | 单元测试 + ctest；我试玩；关键机制在 ARCHITECTURE 第 6 节对应到测试名 |
| 表现层 | `view/` 全部：插值、补位与道具动画、HUD 与面板、开始页与过渡、音效、调试面板 | 我试玩（桌面版、手机网页版）；截图汇报；`--screenshot` / `--shot` 离线截图 |
| 难度与关卡 | `farm_sim`：多种策略、求解器、失败率统计、种子扫描、时限标定 | 我定目标区间和口径（D18、D28、D46）；扫描超时时我叫停并定取舍（D48） |
| 资源处理 | `tools/process_assets.py`、`process_icons.py`（去棋盘格底、裁边）、`process_audio.py`、`subset_font.py`、`extract_route.py`；识别 9 张无名水果图的种类 | 我核对水果识别；三种底色的总览图和放大图目视检查 |
| 调试 | 用测试和日志定位问题：大车转弯擦水果、出库扫到邻车、录制时点不动车（窗口被 macOS 压扁、AI 自己误用窗口句柄，D49）等 | 每个问题都有回归测试；我复现确认 |
| 录屏管线 | 录输入、离线渲染、混音、帧哈希一致性测试 | 我手动录制验证（D49） |
| 文档 | RULES、ARCHITECTURE、EXTENSION_EXAMPLE、SELF_REVIEW、DECISIONS、本文 | 我按文稿策略审阅；"文档只写已实现并验证过的内容"写在 CLAUDE.md |

## 2. 人工复核方式

### 2.1 流程

- **阶段汇报**：每个阶段结束，Claude Code 必须停下来汇报：做了什么、测试输出、截图（发现的问题也要写）。我亲自试玩确认后才进入下一阶段并提交。
- **亲自试玩**：每个阶段都玩，桌面版和手机网页版都玩过。发现的问题包括：车辆穿模、道具点不动、手机上画面模糊、道具栏被浏览器工具栏遮住、结算统计不对、难度偏低、×1/×2 切换音刺耳、录制时点不动车。
- **朋友试玩**：网页版发给几位朋友，他们的反馈直接推动了"爱心改限时"（D40）。
- **看证据**：每次汇报要求附 ctest 结果、截图、farm_sim 数据；只写已经实现并验证过的内容，没做完的写进 [SELF_REVIEW.md](SELF_REVIEW.md)。
- **决策留痕**：所有取舍记在 [DECISIONS.md](DECISIONS.md)，标明提出者（我 / AI / 朋友试玩反馈）。

### 2.2 我做的关键决定

| 决定 | 提出者 | 说明 |
|---|---|---|
| 补位只能沿径向，不能从附近格子补 | 我 | 试玩时看到水果横穿整个屏幕去补位，我直接改了指令（D14） |
| 候车区不用独立车位框，改成平台加淡色标线 | 我 | 题面 PDF 里没有候车位，最初那版看着很怪 |
| 道具开局为 0，点击先弹出用法说明，再选"看广告获得" | 我 | 试玩后觉得直接可用的道具不像真实产品（D31） |
| 爱心改为限时 | 朋友试玩反馈 + 我 | 朋友说"血条累赘，只有失误会扣"，我同意并拍板（D40） |
| 屏幕外补给池，水果持续补入 | 我 | 参考同类游戏"剩余乘客"的设计（D39） |
| 补给池实现时，三条既有规则一律不变 | 我 | 每色容量 = 水果数、只沿径向补、每圈 18 个 |
| 车容量改为 4 / 6 / 8 | 我 | AI 原方案是 2 / 3 / 4；我觉得看着不像，也装不下更多水果 |
| ×2 时倒计时同步加快 | 我 | AI 建议把倍率做进逻辑、让倒计时不变；我认为速度快了，限时理应同步加快（D42） |
| L1 教学关完全不限时 | 我 | AI 建议放宽到 3.0 倍时限；我认为教学关不该有时间压力（D46） |
| 砍掉停车场扩容（原 C） | 我 | 难度已经达标，"源源不断"已由补给池体现，把时间留给视频和文档（D41 取消） |
| 取消振动反馈 | 我 | iOS 网页做不到收集时振动，视频里也看不出来 |
| 不再维护网页版 | 我 | 只用于前期给朋友试玩，后续以桌面版为准（D45） |

### 2.3 我纠正或否决 AI 的地方

- **一测的教训**：一测时 AI 建议圆形模式用"驻停收集"，这偏离了题面的"经过时收集"，被扣了分。二测我把"题面是基线，不得改写"写进 CLAUDE.md 的硬性规则第 2 条。
- **素材核对**：AI 说橙色按钮皮肤"稍后补上"，实际上我早就放进文件夹了。之后我要求 AI 先查文件再下结论。
- **会话切换**：Claude Code 多次在上下文只用了约 33% 时就建议换会话。我收紧了 CLAUDE.md 里的切换规则：超过 60% 或发生自动压缩才换。
- **调参止损**：Claude Code 扫描关卡种子跑了约两小时，我叫停，规定取现有结果中最接近目标的一组，没达标的写进自评（D48）。
- **录制验证**：AI 第一次说录制管线已完成，我手动录制发现对不上、点车不动，要求它复现并查清原因（D49）。
- **工具隔离**：发现另一个 AI 工具（Codex）读到旧快照并自动生成了 AGENTS.md。我删掉了这个文件，加进 .gitignore，之后不再让它碰这个目录。

### 2.4 我采纳的 AI 建议

- 规则和表现层分离：core 不依赖引擎，逻辑固定 60 tick/s，动画只负责插值。
- 补位用 plan / commit 事务；名额只在车辆离场时释放；多车仲裁按接触时刻排序。
- 用冲突区预约解决车辆重叠（D15）。
- urgentPos 方向：AI（聊天助手）怀疑"急需颜色往后放"会让游戏变简单。我要求 Claude Code 用 farm_sim 五档对比验证，数据证实了这个怀疑（D39）。
- 难度用 farm_sim 量化；时限按"快速玩家通关中位数 × 系数"标定。
- 录屏用"录输入、离线渲染"，录制时游戏按帧时钟推进，保证录制与渲染一致（D49）。

## 3. 资源说明

### 3.1 题目提供的资源（`assets_raw/`，处理后放在 `assets/`）
- **水果**：`水果资源_1…9.png` 没有名称，按图像内容对应为：1 桃子、2 李子、3 火龙果、4 柠檬、5 蓝莓、6 橙子、7 西瓜、8 草莓、9 青苹果。重命名为 `fruits/fruit_<英文名>.png`。
- **车辆**：240 张 `Gameitems_盒子_{小|中|大}_{8 方向}_{10 色}.png`，重命名为 `cars/car_{s|m|l}_{方向}_{颜色}.png`，图片内容未做任何修改。
- **轨道**：`路线.png` 原样使用，存为 `track/route.png`。中心线由 `tools/extract_route.py` 从图中提取，保存为 `route_centerline.json`。
- **数字字体**（已停用，Phase 4 第 3 步）：资源包的 BMFont `fnt_bian`（车身数字）和 `btn_prop_num`（"2/5"）原先用于数字；现在数字也统一用站酷快乐体，这两个 BMFont 不再随游戏发布。

### 3.2 第三方资源
- **界面字体**（Phase 4 第 3 步起，唯一字体）：站酷快乐体 ZCOOL KuaiLe（SIL Open Font License 1.1，© The ZCOOL KuaiLe Project Authors）。经用户同意，从 Google Fonts 官方仓库下载：`https://github.com/google/fonts/raw/main/ofl/zcoolkuaile/ZCOOLKuaiLe-Regular.ttf`（1.5 MB）和同目录的 `OFL.txt`，放在 `assets_raw/zcool_kuaile/`（不进仓库）。`tools/subset_font.py` 用 fontTools 只保留界面用到的 291 个字符（含数字和标点），输出 `assets/fonts/ui_zh.ttf`（38 KB），字体内的版权与授权记录保留，授权全文随字体发布为 `assets/fonts/OFL_ZCOOLKuaiLe.txt`。标题、按钮、提示、数字都用它。
- **曾用字体**（已停用）：Noto Sans CJK SC Bold（SIL OFL 1.1，取自本机），Phase 0–4 第 2 步的中文字体。
- **风格化拉丁字体**（已停用）：资源包 `font.zip` 里的 PoetsenOne、Passion One（SIL OFL 1.1）曾用于 "LEVEL 1" 和数字；第 3 步去掉中英混搭后不再发布。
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

### 3.3 程序绘制 / 占位资源
- 下列元素题目素材里没有，都由代码绘制（圆角矩形、渐变、简单几何），风格向现有卡通素材靠拢：背景、停车场地面和车道虚线、候车位、"2/5 +" 牌子、顶栏、道具按钮、提示条（Toast）、胜利 / 失败面板及其按钮（Phase 2a）。
- 三个道具图标（飞碟、抓钩、刷新）在 Phase 2–3 是代码画的占位图标，Phase 4 已换成用户提供的 AI 图标（见下）。
- Phase 3 由代码绘制的还有：暂停菜单与选关面板、F1 调试面板、收集落顶闪光、满载星环（L1 新手引导手指已在 Phase 4 换成 `hand_point.png`）。
- Phase 2b 起由代码绘制的还有：飞碟的光束（碟身已换成 `ufo_side.png`）、抓钩的绳子（爪子已换成 `claw_open/closed.png`）、刷新翻转、彩带粒子、立体按钮、"+" 模拟广告弹窗、地面颗粒纹理、车道和走廊的路面、停车场边框条纹和格线、车辆和水果的投影、道路白色边线。
- **AI 生图清单与提示词**：13 张图标和 8 张界面皮肤由用户用 OpenAI 的 ChatGPT 生成。提示词按下面的"统一要求"加上表中每一行的"用途和风格"组织（由聊天 AI 起草、用户发送）；生成后由 `tools/process_icons.py` 处理（去棋盘格底、裁边、缩放），并人工检查边缘（三种底色的总览图和逐张放大图）。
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
| `icon_heart.png` | 256 | 顶栏爱心（Phase 4 爱心制新增）：红色立体爱心，粗描边、高光。D40 删除爱心制后不再使用，已从 `assets/ui` 删除（原图只留在本地 `assets_raw/`，不发布） |

- **用户用 ChatGPT 生成的图标**（13 张，`assets_raw/icons/`，由用户用 ChatGPT 生成，按上表清单命名；处理后在 `assets/ui/`；icon_heart 随爱心制删除，现发布 12 张，全部已接入）：
  - 处理：`tools/process_icons.py`。7 张自带真实透明通道（icon_heart、icon_ad、icon_claw、icon_clock、icon_revive、icon_ufo、hand_point），按 alpha > 8 的可见范围裁边、留 4 px、在预乘 alpha 下缩放（长边 256 px，手指 320 px），避免软边出现黑边或白边。
  - 6 张的"透明棋盘格"是画进 RGB 里的（claw_open、claw_closed、ufo_side、icon_shuffle、icon_pause、icon_prop_count），先去底：从图像边缘泛洪填充浅色、无彩色的棋盘格（图标的粗深色描边会挡住填充）；被描边围住的洞（刷新箭头中间、合拢的抓钩爪子之间）只有在明暗按格子交替（7–24 px 滞后自相关 ≤ −0.5）时才算背景，所以白色高光和银色金属不会被挖掉；描边外 2–3 px 的抗锯齿边按"离棋盘格亮度有多远"反算 alpha，颜色取最近的实心前景色，不留浅色毛边。
  - 检查：`python3 tools/process_icons.py --check out.png` 把每张图放在深色、米色、品红三种底色上拼成总览（`docs/images/phase4_icons.png`），并逐张放大 3 倍检查边缘（抓钩爪间、刷新箭头中间、飞碟边缘、礼盒）：没有白边或棋盘格残留。
  - 用途：道具按钮和道具说明面板（icon_ufo / icon_claw / icon_shuffle）、游戏内飞碟和抓钩（ufo_side、claw_open / claw_closed）、暂停按钮（icon_pause）、顶栏倒计时（icon_clock，D40）、看广告标记（icon_ad）、复活按钮（icon_revive）、胜利面板统计卡（icon_clock、icon_prop_count、icon_revive）、L1 引导手指（hand_point）。
- **用户用 ChatGPT 生成的界面皮肤**（8 张，`assets_raw/ui/`：ui_panel、ui_ribbon、ui_btn_green / blue / orange / gray、ui_close、ui_badge；处理后在 `assets/ui/skin/`）：
  - 处理：`python3 tools/process_icons.py --skin`。ui_btn_green、ui_btn_blue、ui_btn_orange 的棋盘格画进了 RGB，用与图标相同的方法去底；其余为真透明，只裁边缩放。
  - 切片（`assets/ui/skin/skin.json`）：ui_panel 按整个圆角（源图约 225 px）做九宫格，四角不拉伸，另导出两个小尺寸（ui_panel_s 用于道具按钮，ui_panel_xs 用于顶栏胶囊和暂停按钮）；按钮和横幅做三段（两端圆头 / 飘带不拉伸，中间拉伸）。
  - 代码叠加：按钮下方同色系深色底座（按钮高度的 12%）和两层柔和投影，按下沉到底座、松开带回弹；面板投影、关闭按钮投影。
  - 检查：逐张统计四角 alpha、边缘 3 px 内的棋盘格色像素和孤立碎点，并看总览 `docs/images/phase4_skin.png`（三种底色）和边缘放大图 `docs/images/phase4_skin_edges.png`（4 倍）。原图四周 alpha ≤ 8 的薄雾（gray 按钮、引导手指等）在处理时清零，避免九宫格拉伸时把薄雾一起拉开。
# Farm 2 · 环形轨道模式 demo

C++17 + raylib 5.5，CMake 构建。纯 C++ 玩法核心（`core/`，不依赖引擎）+ raylib 表现层（`view/`）+ 宿主模拟（`app/`）。

> **评审入口是本 README**（下面的交付索引）。根目录的 `CLAUDE.md`（AI 协作规则）和 `FARM2_PLAN.md`（分阶段开发计划）是开发过程文件，`docs/PROGRESS.md` 是过程日志。

## 交付索引

| 交付项 / 考察项 | 题面要求 | 对应文件与章节 | 视频时间点 |
|---|---|---|---|
| 源码工程 | 可编译、可运行 | 本文"桌面版（macOS）"：构建、运行、测试命令；目录：`core/`、`view/`、`app/`、`tools/`、`tests/` | 2:18–2:30（ctest 27 项通过） |
| 架构说明 | 核心模块职责、数据流、状态流、扩展点 | [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) 第 1–4 节；主流程追踪（第 5 节）；架构图 [docs/images/architecture.png](docs/images/architecture.png) | 2:47–3:02（架构图） |
| 能追踪到核心模块边界与主流程 | 从源码追踪 | [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) 第 5 节（每一步的文件和函数）、第 6 节（一测评分要点对照表） | 全片字幕标出对应模块（如 0:02 `RuleEngine::moveTrack → resolveContacts`、0:08 `RefillPlanner`）；2:47 架构图 |
| 扩展示例 | 新增一种道具要改哪些文件、类或模块 | [docs/EXTENSION_EXAMPLE.md](docs/EXTENSION_EXAMPLE.md)（彩虹炸弹） | — |
| 自评说明 | 已完成、未完成、风险、下一步 | [docs/SELF_REVIEW.md](docs/SELF_REVIEW.md) | — |
| AI 使用说明 | AI 参与环节、人工复核方式 | [docs/AI_USAGE.md](docs/AI_USAGE.md)；协作规则 [CLAUDE.md](CLAUDE.md) | — |
| 考察项 1：对项目完成度的理解 | 没有明显的视觉穿帮、动画流程和节奏合理、没有影响玩法的重大 bug | [docs/SELF_REVIEW.md](docs/SELF_REVIEW.md)"已完成"（每条附测试名或视频时间点） | 0:02–1:55 游玩全程；1:56–2:11 F1 调试面板（中心线、接触点、冲突区、实时路线）；2:18–2:47 测试与模拟 |
| 考察项 2：基于游戏理解自行补全规则 | 胜利和失败条件、水果收集和填补规则、停车场和轨道中车辆的运行规则 | [docs/RULES.md](docs/RULES.md) 第 1–3 节（题面原文 \| 我的设定及理由） | 胜负：0:27 胜利、1:05 超时 → 1:07 复活、1:29 死局 → 1:32 复活、1:50 复活次数用完；收集与填补：0:02 起（0:05 第一次补给飞入）；车辆规则：0:33 ×2、0:36 飞碟、0:42 刷新、0:49 抓钩 |
| 运行效果录制视频 | 一份运行效果视频 | 成片 `final_v5.mp4`（3:02，1080 × 1920，60 fps，**单独提交，不在仓库和源码压缩包里**）；剪辑表 [docs/video/EDIT_PLAN.md](docs/video/EDIT_PLAN.md)、字幕 [docs/video/subtitles.srt](docs/video/subtitles.srt)；录制 → 渲染 → 合成的方法见本文"录屏" | 全片 |
| 决策记录 | — | [docs/DECISIONS.md](docs/DECISIONS.md)（开头有索引，标明提出者） | — |

## 桌面版（macOS）

前置条件：在 macOS（Apple Clang）上验证过（CMake 4.5、Apple Clang 21，从零克隆、编译、跑完全部测试）；Linux 需要 `libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl1-mesa-dev`，无界面跑测试用 `xvfb-run`，未完整验证。

- **必需**：CMake ≥ 3.20、支持 C++17 的编译器（macOS 上是 Apple Clang，即 Xcode 命令行工具）。
- **第一次配置需要联网**：CMake 的 FetchContent 会下载 raylib 5.5、nlohmann/json 3.11.3、doctest 2.4.11（之后离线也能编译）。
- **可选**：ffmpeg（需带 libx264 和 aac 编码器），只有录屏渲染（`--render`）和视频合成要用，编译、运行、测试都不需要。
- **可选**：Python 3 + Pillow、fontTools、numpy、scipy、scikit-image，只用于重新生成资源的 `tools/*.py`；处理好的 `assets/` 已经提交，正常编译运行不需要。`tools/compose_video.py` 还依赖本地的原始素材（`assets_raw/`、`takes/`），不随仓库提供。

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
```
```bash
cmake --build build -j
```
```bash
ctest --test-dir build --output-on-failure
```
```bash
./build/app/farm2
```

按键：P 暂停，S / L 存档 / 读档，R 重开，F1 调试面板，F2 切换调试面板位置（底部 / 顶部 / 只显示调试线）。

> Mac 键盘的 F1、F2 默认是亮度等系统功能键，要按 **fn + F1 / fn + F2** 才会发给游戏（或在"系统设置 → 键盘"里打开"将 F1、F2 等键用作标准功能键"）。录制时同样如此。

## 录屏：录制 → 渲染（桌面版）

视频素材分两步得到：先**录输入**（正常玩，记下每一帧的指针和按键），再**离线渲染**（固定 1/60 秒步长逐帧重放，编码不会掉帧）。需要本机 ffmpeg 带 libx264 和 aac 编码器（`ffmpeg -encoders | grep -E "libx264|aac"`）。

1. 录制：正常玩，关窗口（或 Esc）结束；也可以用 `--record-seconds 20` 定时结束。加 `--level L2` 直接从 L2 开局，不加则从开始页开始。

```bash
./build/app/farm2 --level L2 --record-input my_take.json
```

2. 渲染：输出 1080×1920、60 fps、H.264（CRF 18）+ AAC，音效和背景音乐按事件时间离线混入，静音开关的状态照录制时还原。

```bash
./build/app/farm2 --render my_take.json my_take.mp4
```

- 加 `--render-log highlights.txt` 会把亮点（补给飞入、×2、道具、最后 10 秒、失败与复活、F1 / F2、存读档）连同视频时间写成清单，方便剪辑。
- 点击位置默认显示手指图标，不要就加 `--no-hand`；录制时按 F1 打开的调试面板会原样出现在视频里。
- 录完结尾多渲染 0.5 秒（`--render-tail N` 改帧数）。
- 录制时游戏按"每帧 1/60 秒"推进（与渲染同一套计算），机器卡顿时游戏会相应变慢，但录出的视频不受影响。
- 自检：录制结束时打印 `end of recording (frame N): L1 tick T, state hash H` 和按下次数，并把这个结束状态写进文件；渲染跑到第 N 帧时打印同样一行并比较，一致显示 `matches the recording`，不一致显示 `MISMATCH` 且退出码为 1。之后的 tail 帧另打一行 `after 30 tail frames: …`。
- 成片合成：`python3 tools/make_edit_plan.py`（剪辑表 + 字幕，`docs/video/`）→ 各条素材另渲染一份只有音效的 WAV（`--render-audio takes/edit/<名>.sfx.wav --no-music`）→ `python3 tools/compose_video.py`（截取拼接、字幕烧录、段间 0.2 s 淡入淡出、背景音乐跨段连续，输出 `takes/final_v5.mp4`）。
- 样例：`docs/video/sample_input.json`（脚本 `tools/make_sample_input.py` 生成，格式与录制文件相同）→ `docs/video/sample.mp4`。

## 网页版

网页版（WebAssembly）只用于前期给朋友试玩，已停止维护，交付以桌面版为准；构建和发布方法见 [docs/WEB.md](docs/WEB.md)。

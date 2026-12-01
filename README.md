# Farm 二测 · 环形轨道模式 demo

[![CI](https://github.com/cupidryan2-art/farm2/actions/workflows/ci.yml/badge.svg)](https://github.com/cupidryan2-art/farm2/actions/workflows/ci.yml)

> CI 日志见 [docs/ci/](docs/ci/)（[ubuntu.txt](docs/ci/ubuntu.txt)、[macos.txt](docs/ci/macos.txt)，提交 `f1cbf28` 的运行）。仓库为私有，GitHub 上的 CI 徽章和运行页面仅供有权限的人查看。

C++17 + raylib 5.5，CMake 构建。纯 C++ 玩法核心（`core/`，不依赖引擎）+ raylib 表现层（`view/`）+ 宿主模拟（`app/`）。

> **评审入口是本 README**（下面的交付索引）。根目录的 `CLAUDE.md`（AI 协作规则）和 `FARM2_PLAN.md`（分阶段开发计划）是开发过程文件，`docs/PROGRESS.md` 是过程日志。

## 交付索引

| 交付项 / 考察项 | 题面要求 | 对应文件与章节 | 视频时间点 |
|---|---|---|---|
| 源码工程 | 可编译、可运行 | 本文"桌面版（macOS）"：构建、运行、测试命令；目录：`core/`、`view/`、`app/`、`tools/`、`tests/` | 2:18–2:30（录屏时 ctest 27 项全部通过；现在共 28 项，见 CI） |
| 架构说明 | 核心模块职责、数据流、状态流、扩展点 | [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) 第 1–4 节；主流程追踪（第 5 节）；架构图 [docs/images/architecture.png](docs/images/architecture.png) | 2:47–3:02（架构图） |
| 能追踪到核心模块边界与主流程 | 从源码追踪 | [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) 第 5 节（每一步的文件和函数）、第 6 节（一测评分要点对照表） | 全片字幕标出对应模块（如 0:02.02 `RuleEngine::moveTrack → resolveContacts`、0:08 `RefillPlanner`）；2:47 架构图 |
| 扩展示例 | 新增一种道具要改哪些文件、类或模块 | [docs/EXTENSION_EXAMPLE.md](docs/EXTENSION_EXAMPLE.md)（彩虹炸弹） | — |
| 自评说明 | 已完成、未完成、风险、下一步 | [docs/SELF_REVIEW.md](docs/SELF_REVIEW.md) | — |
| AI 使用说明 | AI 参与环节、人工复核方式 | [docs/AI_USAGE.md](docs/AI_USAGE.md)；协作规则 [CLAUDE.md](CLAUDE.md) | — |
| 考察项 1：对项目完成度的理解 | 没有明显的视觉穿帮、动画流程和节奏合理、没有影响玩法的重大 bug | [docs/SELF_REVIEW.md](docs/SELF_REVIEW.md)"已完成"（每条附测试名或视频时间点） | 0:02.02–1:55 游玩全程；1:56–2:11 F1 调试面板（中心线、接触点、冲突区、实时路线）；2:18–2:47 测试与模拟 |
| 考察项 2：基于游戏理解自行补全规则 | 胜利和失败条件、水果收集和填补规则、停车场和轨道中车辆的运行规则 | [docs/RULES.md](docs/RULES.md) 第 1–3 节（题面原文 \| 我的设定及理由） | 胜负：0:27 胜利、1:05 超时 → 1:07 复活、1:29 死局 → 1:32 复活、1:50 复活次数用完；收集与填补：0:02.02 起（0:05 第一次补给飞入）；车辆规则：0:33 ×2、0:36 飞碟、0:42 刷新、0:49 抓钩 |
| 运行效果录制视频 | 一份运行效果视频 | 成片 `dist/邱睿劼_Farm二测_演示视频.mp4`（1080 × 1920，60 fps，**单独提交，不在仓库和源码压缩包里**）；剪辑表 [docs/video/EDIT_PLAN.md](docs/video/EDIT_PLAN.md)、字幕 [docs/video/subtitles.srt](docs/video/subtitles.srt)；录制 → 渲染 → 合成的方法见本文"录屏"。本表的时间点都按这份演示视频计，0:02.02 是片头标题卡淡出后的第一个非黑帧 | 全片 |
| 附加视频（可选） | — | `dist/邱睿劼_Farm二测_附加视频_L2完整一局.mp4`（单独提交）：L2 完整一局不剪辑（开头 2 s 标题卡，之后是录制的整局），关键事件配字幕：×2、三个道具、两次最后 10 秒 → 超时 → 复活、胜利 | 全片 |
| 决策记录 | — | [docs/DECISIONS.md](docs/DECISIONS.md)（开头有索引，标明提出者） | — |

## 桌面版（macOS）

前置条件：**macOS 和 Ubuntu 均由 CI 验证**（GitHub Actions，`.github/workflows/ci.yml`）。CI 日志见 [docs/ci/](docs/ci/)（仓库为私有，徽章和链接仅供有权限的人查看）：

- **Ubuntu 24.04（GCC 13.3）**：从零配置、Release 编译、在虚拟 X 服务器下跑**全部 28 项 ctest**（含打开游戏窗口的 24 项）。需要先装 `libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl1-mesa-dev`，无界面机器用 `xvfb-run` 跑测试：`xvfb-run -a ctest --test-dir build --output-on-failure`。CI 上没有音频设备，游戏会静音运行（`interactive_runs_and_exits` 覆盖）。
- **macOS（Apple Clang 21）**：CI 上从零配置、Release 编译全部目标，并跑不需要窗口的 4 项（规则核心的 67 个单元测试、求解器有解证明、时限内可胜、架构依赖检查）。GitHub 的 macOS 虚拟机没有 GPU，系统不提供任何 OpenGL 像素格式，所以要开窗口的 24 项（ctest 标签 `gui`）只能在真机上跑：在 Mac 上本地运行全部 28 项都通过。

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

## 离线构建（不联网）

第一次配置会下载三个依赖。没有网络时，先把源码放到本地，用 `FETCHCONTENT_SOURCE_DIR_<名字>` 指过去，CMake 就不再下载（名字是 `cmake/Dependencies.cmake` 里 `FetchContent_Declare` 的第一个参数，转成大写）：

| 依赖 | 版本 | 来源 | 变量 |
|---|---|---|---|
| raylib | 5.5 | <https://github.com/raysan5/raylib/archive/refs/tags/5.5.tar.gz> | `FETCHCONTENT_SOURCE_DIR_RAYLIB` |
| nlohmann/json | 3.11.3 | <https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz> | `FETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON` |
| doctest | 2.4.11 | <https://github.com/doctest/doctest/archive/refs/tags/v2.4.11.tar.gz> | `FETCHCONTENT_SOURCE_DIR_DOCTEST` |

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DFETCHCONTENT_SOURCE_DIR_RAYLIB=/path/to/raylib-5.5 -DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON=/path/to/json -DFETCHCONTENT_SOURCE_DIR_DOCTEST=/path/to/doctest-2.4.11
```

已经联网配置过一次的机器上，解压好的源码就在 `build/_deps/raylib-src`、`build/_deps/nlohmann_json-src`、`build/_deps/doctest-src`，可以直接指向它们（开发时用这个方法在不联网的第二个构建目录里编译、跑完全部测试）。只编核心（`-DFARM2_BUILD_VIEW=OFF`）时不需要 raylib。

## 无图形环境

没有显示器 / OpenGL 时，可以只编规则核心、离线模拟工具和单元测试（不下载 raylib，不编游戏窗口）：

```bash
cmake -S . -B build-core -DCMAKE_BUILD_TYPE=Release -DFARM2_BUILD_VIEW=OFF
```
```bash
cmake --build build-core -j
```
```bash
ctest --test-dir build-core --output-on-failure
```

预期：只生成 `farm_core`、`farm_tests`、`farm_sim` 三个目标；ctest 共 4 项全部通过（`levels_are_solvable`、`levels_winnable_in_time`、`core_has_no_engine_includes`、`farm_tests`），最后一行是 `100% tests passed out of 4`，本机约 30 秒。`./build-core/tools/farm_sim --level L2 --random 100 --policy fast` 可以直接跑难度统计。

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
- 成片合成：`python3 tools/make_edit_plan.py`（剪辑表 + 字幕，`docs/video/`）→ 各条素材另渲染一份只有音效的 WAV（`--render-audio takes/edit/<名>.sfx.wav --no-music`）→ `python3 tools/compose_video.py`（截取拼接、字幕烧录、段间 0.2 s 淡入淡出、背景音乐跨段连续，输出 `takes/final_v7.mp4`，提交时复制为 `dist/邱睿劼_Farm二测_演示视频.mp4`；`--appendix` 输出附加视频，复制为 `dist/邱睿劼_Farm二测_附加视频_L2完整一局.mp4`）。
- 样例：`docs/video/sample_input.json`（脚本 `tools/make_sample_input.py` 生成，格式与录制文件相同）→ 渲染出的 `docs/video/sample.mp4`（生成文件，不在仓库和压缩包里）。

## 网页版

网页版（WebAssembly）只用于前期给朋友试玩，已停止维护，交付以桌面版为准；构建和发布方法见 [docs/WEB.md](docs/WEB.md)。

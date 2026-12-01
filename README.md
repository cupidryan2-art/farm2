# Farm 2 · 环形轨道模式 demo

C++17 + raylib 5.5，CMake 构建。纯 C++ 玩法核心（`core/`，不依赖引擎）+ raylib 表现层（`view/`）+ 宿主模拟（`app/`）。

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
| 运行效果录制视频 | 一份运行效果视频 | 成片 `final_v4.mp4`（3:02，1080 × 1920，60 fps，**单独提交，不在仓库和源码压缩包里**）；剪辑表 [docs/video/EDIT_PLAN.md](docs/video/EDIT_PLAN.md)、字幕 [docs/video/subtitles.srt](docs/video/subtitles.srt)；录制 → 渲染 → 合成的方法见本文"录屏" | 全片 |
| 决策记录 | — | [docs/DECISIONS.md](docs/DECISIONS.md)（开头有索引，标明提出者） | — |

## 桌面版（macOS）

前置条件（已在 macOS、CMake 4.5、Apple Clang 21 上从零克隆验证；只测过 macOS）：

- **必需**：CMake ≥ 3.20、支持 C++17 的编译器（Apple Clang，即 Xcode 命令行工具）。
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
- 成片合成：`python3 tools/make_edit_plan.py`（剪辑表 + 字幕，`docs/video/`）→ 各条素材另渲染一份只有音效的 WAV（`--render-audio takes/edit/<名>.sfx.wav --no-music`）→ `python3 tools/compose_video.py`（截取拼接、字幕烧录、段间 0.2 s 淡入淡出、背景音乐跨段连续，输出 `takes/final_v4.mp4`）。
- 样例：`docs/video/sample_input.json`（脚本 `tools/make_sample_input.py` 生成，格式与录制文件相同）→ `docs/video/sample.mp4`。

## 网页版（WebAssembly，已停止维护）

> 网页版只用于前期给朋友试玩，最后验证于 `5720221`；之后的玩法改动（限时、补给池、×2、音效、录屏等）没有同步，交付以桌面版为准（DECISIONS.md D45）。

同一份代码用 Emscripten 编译成 WebAssembly（raylib PLATFORM_WEB，WebGL 2）。`core/` 与桌面版完全相同，网页相关的适配都在 `app/Platform.h`、`app/web/shell.html`：

- 画布覆盖浏览器的可见区域（visualViewport，不含手机浏览器的地址栏和工具栏），按设备像素比渲染（最高 3 倍，Retina / iPhone 上清晰），游戏的 1080×1920 竖屏画面在刘海和底部手势条之外的安全区内等比居中（横屏两侧留边）；
- 支持"添加到主屏幕"后全屏运行；页面不会滚动、缩放或下拉刷新；
- 鼠标和手机触屏都可以玩（Pointer Events，比一帧还短的轻点也不会丢）；
- 音频在第一次点击后才启动（浏览器限制）；
- 存档 / 读档存在浏览器的 localStorage 里，刷新页面后仍可读档；
- 输出在 `web/`（`index.html`、`index.js`、`index.wasm`、`index.data`），不进仓库。

### 1. 安装 Emscripten（只需一次）

装在 `~/emsdk`（项目目录外，约 1.6 GB）：

```bash
git clone https://github.com/emscripten-core/emsdk.git ~/emsdk
```
```bash
cd ~/emsdk && ./emsdk install latest && ./emsdk activate latest
```

本项目用 Emscripten 7.0.1 构建并验证。

### 2. 构建并在本地试玩

```bash
tools/build_web.sh serve
```

脚本会自动加载 `~/emsdk` 的环境，构建到 `web/`，然后启动一个不缓存的本地服务器，并打印两个地址：

- 电脑：浏览器打开 `http://localhost:8080`；
- 手机：手机和电脑连同一个 Wi-Fi，用手机浏览器打开脚本打印的 `http://<电脑的局域网地址>:8080`。第一次运行时 macOS 可能弹窗询问是否允许 Python 接受传入连接，选"允许"。

按 Ctrl+C 停止服务器。只构建不启动服务器：`tools/build_web.sh`；只启动服务器：`python3 tools/serve_web.py`。

### 3. 上传 itch.io（HTML5 项目）

1. **打包**：

   ```bash
   tools/build_web.sh zip
   ```

   生成 `farm2-web.zip`（约 8 MB；`index.html` 在压缩包根目录，itch.io 要求如此；文件不进仓库）。
2. **新建项目**：登录 itch.io → 右上角头像菜单 → Upload new project。
   - Title：水果农场（Farm 2）；
   - Kind of project：**HTML**。
3. **上传**：Uploads 里上传 `farm2-web.zip`，勾选 **This file will be played in the browser**。
4. **嵌入选项**（Embed options）：
   - Viewport dimensions：**540 × 960**（竖屏 9:16；游戏会自动适配任意尺寸，这只是电脑网页上的嵌入框大小）；
   - 勾选 **Mobile friendly**，Orientation 选 **Portrait**；
   - 勾选 **Fullscreen button**；
   - 启动方式建议选 **Click to launch**（点一下再启动：浏览器要求音频在用户点击后才能播放，手机上也会全屏打开）。
5. **可见性**（Visibility & access）：选 **Restricted**，并在下面设置**密码**（Password），只有拿到链接和密码的人能打开。
6. **Save & view page**：打开页面检查一遍（电脑和手机各一次），然后把页面链接和密码发给试玩的人。

以后更新：重新 `tools/build_web.sh zip`，在项目的 Edit game → Uploads 里删掉旧的 zip、上传新的，并重新勾选"played in the browser"。

> itch.io 的选项名称以其网站当前界面为准；上面是 2026-11 的名称。

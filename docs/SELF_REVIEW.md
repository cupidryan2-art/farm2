# Farm 二测 · 自评说明

按题面"自评说明"的要求分四节：**已完成 / 未完成 / 风险 / 下一步**。"已完成"按考察项 1"对项目完成度的理解"的三条写，每条附测试名或视频时间点（按成片 2:59 版计，剪辑表见 [video/EDIT_PLAN.md](video/EDIT_PLAN.md)）。规则补全（考察项 2）见 [RULES.md](RULES.md)，取舍过程见 [DECISIONS.md](DECISIONS.md)。

## 1. 已完成

### 1.1 没有明显的视觉穿帮

| 做了什么 | 证据 |
|---|---|
| 车在轨道上不压水果：每种车型、整圈都和最内圈水果保持可见间隙（最小 13 px） | `Track cars never touch the inner fruit ring (visible gap), all sizes, whole loop` |
| 车与车不重叠：车身矩形检查 + 冲突区预约，随机派车、重派在多个种子下都不重叠、不卡死 | `Traffic (D15): fastest random dispatch / re-send, many seeds: no overlapping cars, no lock-up` |
| 场外路线不穿水果、不碰候车位和停车场的车；每个候车位的进出路线、L1/L2 每辆车的出库路线都检查过 | `Junctions: …`、`Stall routes: …`、`Lot exit routes (L1, L2): …` |
| 7 个候车位都离路 ≥ 8 px、相邻车间隙 ≥ 8 px；×1/×2 按钮不压路、不压车 | `Waiting stalls: all 7 fit on the plaza, …`、`Speed button (D42): …` |
| 补位沿径向直线移动，不横穿道路和岛；补给池水果从屏幕外沿径向飞入，离路最近 51 px | `Refill (D14): …` 两条、`Supply fly-in (D39): …` |
| 只用颜色明确对应的 7 种车 / 水果配对（去掉与水果色差大的青、咖色车） | RULES 第 2 节"颜色" |
| 车尾容量牌不再压到相邻车角（D48 验收项） | 截图 `docs/images/phase45_c_L2.png` |
| 调试内容只在 F1 面板里出现，默认关闭；面板放在屏幕底部，不挡停车场和轨道（F2 可切换） | 截图 `docs/images/phase45_f1_panel.png` |
| 一处由录制暴露的显示问题：矮屏上 macOS 压扁窗口而 raylib 不知道，画面被纵向压扁、点击偏移约 40%；现在启动时按显示器调整窗口 | D49；ctest `render_recorded_clicks_dispatch_L1` |
| 视频 | 0:03.6–1:54.6 三关游玩全程（车不压水果、不重叠，补位沿径向；画面录制于 D52 之前，见 1.4）；1:54.4–2:10.0 F1 调试面板显示中心线、接触点、冲突区和实时路线，F2 切换位置 |

### 1.2 动画流程和节奏合理

| 做了什么 | 证据 |
|---|---|
| 规则 60 tick/s，表现层按 tick 插值；动画都是逻辑时钟的函数，暂停时一起冻结 | `interpolate: …`、ctest `pause_freezes_game` |
| 补位按依赖顺序播放（先腾空、再移入），水果在自己的移动结束前不可收集 | `Refill: … playback follows dependencies`、`readyTick: …` |
| 车速按试玩反馈提到 12 px/tick，另有 ×2；×1 与 ×2 的结果逐 tick 相同 | ctest `speed_x1_x2_identical_L1/L2/L3`、`monkey_soak_x2_2min` |
| 收集飞行、满载离场、补给飞入、道具（飞碟吊车、抓钩、刷新翻转）、失败 / 胜利面板、关卡过渡都有动画；音效 15 个 + 背景音乐，倒计时最后 10 秒有滴答 | `Sound events (D44): …` 三条、ctest `sound_check_L2_win / _L2_timeout / _L3_deadlock`；用户试玩确认（D44） |
| 节奏：L1 教学关不限时；L2、L3 时限按"快速玩家通关中位数 × 1.5 / × 1.25"标定 | RULES 4.5 |
| 视频 | 0:03.6–0:25.4 收集、补位（0:06.5 第一次补给飞入）；0:28.4 胜利面板；0:33.7 ×2；0:37.1 飞碟、0:43.3 刷新、0:49.7 抓钩；1:00.3 最后 10 秒变红滴答 → 1:05.3 超时 → 1:07.7 复活 |

### 1.3 没有影响游戏玩法的重大 bug

| 做了什么 | 证据 |
|---|---|
| 2 分钟随机点击（车、"+"、道具、复活、重试、暂停、存读档），×1 和 ×2 各一遍：不崩溃、不卡死 | ctest `monkey_soak_2min`、`monkey_soak_x2_2min` |
| 名额不超卖：派出即占，Leaving 期间保留，Gone 时只释放一次 | `Quota: …`、`SlotManager: …` |
| 死局只在静止时判定，不会把补位中、车在路上误判为失败 | `Outcome: win when the board is cleared; fail only at rest when nothing useful can move` |
| 每关都能赢：L1、L2 求解器证明；L3 用一局获胜回放证明；L2、L3 在时限内能赢 | ctest `levels_are_solvable`、`gamescene_plays_L3`、`levels_winnable_in_time` |
| 每种颜色的车容量总和 = 水果数（含补给池），不会剩下收不完的水果 | `Supply (D39): every level's cars carry exactly the board plus the pool, …` |
| 存档读档、回放确定：读档后继续 = 不存档；同一输入回放两次状态哈希相同；同一录制渲染两次逐帧相同 | `Snapshot: …`、`Replay: …`、ctest `save_state_L1`、`load_state_continues_L1`、`render_twice_identical`、`render_matches_recording_L1` |
| 通过真实点击路径回放整局（L1–L3 胜利、L2/L3 死局、L2 超时） | ctest `gamescene_plays_L1/L2/L3`、`gamescene_fails_L2/L3`、`gamescene_fails_timeout_L2` |
| 架构约束有测试守护：core 不 include 引擎头文件 | ctest `core_has_no_engine_includes` |
| 视频 | 1:28.9 死局 → 1:32.3 复活、1:39.5 超时 → 1:40.9 复活、1:48.7 复活次数用完只能重试；2:11.2 存档、2:13.9 读档；2:16.4–2:28.0 ctest 全部通过（录制时为 27 项，现在为 28 项）；2:27.8–2:44.2 farm_sim 失败率与求解器（录制于 D52 之前：L2 43%、L3 59%；现在 41%、44%） |

全部测试：ctest 28 项全部通过（Ubuntu CI 和本机 Mac 跑全部 28 项；macOS CI 没有 OpenGL，跑不需要窗口的 4 项；CI 日志见 [ci/ubuntu.txt](ci/ubuntu.txt)、[ci/macos.txt](ci/macos.txt)）；其中 `farm_tests` 跑 72 个单元测试用例（另有 1 个 slow 套件用例"烘焙的停车场 == 重新生成"，`-DFARM2_SLOW_TESTS=ON` 时运行）。编译警告：项目代码在 Apple Clang 21（本机与 macOS CI）和 GCC 13.3（Ubuntu CI）上开 `-Wall -Wextra -Wpedantic -Wshadow -Wconversion` 均为 0 条；剩下的只来自第三方依赖（raylib 自带的 stb_vorbis 等）。CI 日志（含编译器版本、编译警告统计和完整测试列表）见 [ci/](ci/)；仓库为私有，GitHub 上的运行页面仅供有权限的人查看。

### 1.4 交付项

源码工程（可编译、可运行，见 README）；架构说明 [ARCHITECTURE.md](ARCHITECTURE.md)；扩展示例 [EXTENSION_EXAMPLE.md](EXTENSION_EXAMPLE.md)；AI 使用说明 [AI_USAGE.md](AI_USAGE.md)；录屏管线（录输入、离线渲染 1080 × 1920 / 60 fps / H.264 + AAC，README"录屏"）。

**视频的录制版本（D52）。** 游戏画面录制于加入兜底补位之前的提交 `53a70b5`。在当前版本上重新渲染这些录制：t0（测试）和 t5（工程功能）与录制一致；t1_L1、t2_L2、t4_L3_deadlock 不一致（MISMATCH），原因是兜底补位改变了之后的局面。因此这三段在单独的 git worktree 里检出 `53a70b5`、编译后渲染，三段都输出 `matches the recording`。兜底补位只在"某条径向的外圈已取空、且补给池已用完"时触发。用两个版本逐帧哈希对比，第一次出现分歧的位置如下（时间按各段素材自身计；"成片"一列按演示视频计）：

| 素材 | 第一次触发（当前版本） | 两版第一个不同的帧 | 成片里是否出现 |
|---|---|---|---|
| t1_L1 | 第 1 次，素材 0:30.82（第 1849 帧，逻辑 tick 3699），6 格从相邻径向补入；之后共 7 次 | 第 1849 帧 | 7 次触发时刻都不在剪辑段落里；此后的收尾段 0:25.2–0:32.0 的盘面已与现规则不同 |
| t2_L2 | 第 1 次，素材 0:56.95（第 3417 帧，tick 6396），2 格；之后共 6 次 | 第 3417 帧 | 第 6 次（素材 1:11.20）在成片 1:00.4；0:59.2–1:18.7 的盘面已与现规则不同 |
| t4_L3_deadlock | 第 1 次，素材 1:06.55（第 3993 帧，tick 7315），1 格；之后共 7 次 | 第 4000 帧（补位动画晚 7 帧开始，此前画面相同） | 第 2、5、6、7 次在成片 1:38.9、1:43.4、1:45.1、1:48.1；1:38.1–1:54.6 的盘面已与现规则不同 |

这些时刻的画面按旧规则在内圈留着空格，按现在的规则会从相邻径向补入。终端段落用原始录屏（录制时 ctest 为 27 项，现在为 28 项）。附加视频（L2 完整一局）同样用 `53a70b5` 渲染。

## 2. 未完成

| 项 | 现状 | 原因 |
|---|---|---|
| 停车场扩容（原计划 C，D41 🔁 取消） | 方案已设计并和我确认：L1 / L2 / L3 约 25 / 50 / 75 辆车、每关一个车辆缩放值、候车区和车道上移；只提前实施了容量 4 / 6 / 8 | 时间留给视频和文档；补给池已经让一关"源源不断"，难度也已达标（D41） |
| 网页版停止维护（D45） | 最后验证于 `5720221`；之后的限时、补给池、×2、音效、录屏都没有同步，不保证能编译 | 网页版只用于前期给朋友试玩，交付以桌面版为准 |
| L3 难度未进区间（D48 / D52） | `fast` 带时限失败率：D52 之前 59%（差 1 个百分点），加入径向取尽兜底补位后降到 44%（39 死局 + 5 超时），目标 60–75%；L2 为 41%，仍在 35–50% 内 | D52 是规则修订（与题面"直到内圈填满"一致），它减少了收尾阶段的死局，L3 因此变容易。我决定不改 L3 时限：改时限会让录好的视频结局和当前版本对不上；关卡种子也没有再调 |
| L3 没有求解器证明（D39 / D48） | 加入补给池后求解器在预算内（6 万节点，60 万也不行）找不到解，改用获胜回放做构造性证明 | 状态空间变大 |
| L2 的 urgentPos 难度曲线"中间最难"原因未查明（D39） | 旧配色下测得 0.25–0.5 最难、两端容易；换成新配色后没有重测 | 优先级低于交付；猜测与补给队列的打乱方式有关，未验证 |
| 封面（E，D43） | 未做 | 排在音效、录屏之后 |

## 3. 风险

| 风险 | 影响 | 现状 / 缓解 |
|---|---|---|
| 难度由机器人策略（`fast`）测量，没有真人样本 | 真人的失败率可能与 41% / 44% 有偏差 | 时限按反应 1 秒的玩家标定；用户和朋友试玩过 L1、L2 |
| 窗口大小随显示器变化 | 矮屏上窗口比 540 × 960 小（本机 308 × 549 点），按 9:16 等比缩放 | 已修复点击偏移（D49）；只在本机验证过 |
| 帧哈希只在同一台机器上可比 | 不同 GPU / 驱动的像素可能不同，`render_twice_identical` 比较的是同一台机器上的两次渲染 | 规则层的状态哈希与平台无关（`Rng: golden values are platform independent`） |
| 依赖 raylib 5.5 内部的 GLFW | 点击锁存把 GLFW 的鼠标回调串在 raylib 的回调前面，换 raylib 版本需要复查 | `app/Platform.h` 写明原因；有 ctest 覆盖录制中的点击 |
| 音效由 AI 按文件名和频谱挑选 | 音色可能不合适 | 用户已试玩，只换了 ×1 / ×2 切换音（D44） |
| 平台覆盖有限 | macOS（Apple Clang 21）与 Ubuntu 24.04（GCC 13.3）均由 CI 验证（日志见 [ci/](ci/)），但 macOS CI 的虚拟机没有 OpenGL，游戏窗口相关的 24 项只在本机 Mac 和 Ubuntu（虚拟 X 服务器 + Mesa）上跑过；Windows 没有验证 | CI 两个平台全绿；README 写明 Linux 依赖和 `xvfb-run`；标准头文件逐个补齐；两种编译器上项目代码 0 警告 |
| 只在桌面用鼠标测试过 | 手机触屏的点击精度、性能未在当前版本验证 | 网页版旧版本曾在 iPhone 上试玩（D34） |

## 4. 下一步

1. 继续扫 L3 种子（`urgentPos` 0.5，时限 = 1.25 × 不计时中位数，每个种子 100 局），把失败率拉进 60–75%。
2. 实施停车场扩容（D41 的方案）：先在手机上测 L3 的车宽能否点准，再缩小车辆、上移候车区。
3. 查清 L2 urgentPos 曲线，并在新配色下重测。
4. 做封面（D43），再按需要同步网页版。
5. 按 [EXTENSION_EXAMPLE.md](EXTENSION_EXAMPLE.md) 加第四种道具"彩虹炸弹"。

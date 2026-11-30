# 进度记录

> 更新于 2026-11-30（第二轮意见 A、B、C 完成，D 网页版等用户本地试玩确认；之后是第 3–7 步）。另请阅读 `docs/DECISIONS.md`（决策记录，长期维护，规则见 CLAUDE.md）。接手的会话请先读本文件、`CLAUDE.md`、`FARM2_PLAN.md`（第 3.0 节和第 4 节）以及 `docs/RULES.md`。

## 1. 已完成

### Phase 0：工程与资源（已提交 `f38b3f6`）
- CMake（C++17）工程，依赖用 FetchContent 拉取：raylib 5.5、nlohmann/json 3.11.3、doctest 2.4.11。
- `farm_core` 拿不到 raylib 头文件；`tools/check_core_deps.sh` 已接入 ctest，core 里出现引擎头文件会直接失败。
- 资源处理工具：
  - `tools/process_assets.py`：中文文件名换成英文键，生成 `color_table.json` 和贴图尺寸清单；
  - `tools/subset_font.py`：从 Noto Sans CJK SC 截取用到的字；
  - `tools/extract_route.py`：从 `路线.png` 提取轨道中心线，并生成叠加图。
- view 基础设施：1080×1920 逻辑画布、资源管理、8 方向贴图选择加残余角度旋转、`--screenshot` 截图模式。

### 布局评审（已提交 `1e50c8d`，本次再按车辆比例 0.90 定稿，现已锁定）
- 所有尺寸集中在 `assets/layout.json`。
- 水果环（`RingLayout`）：沿道路实际外沿按等弧长排布，间隙 ≤ 5%，任何水果不压道路；最长的车过弯时与水果仍有可见间隙。
- 候车区在两腿下方的平台：
  - 车位间距 105 px，车头朝上偏左 8°（D17，原为 20°，整排下移 3 px）；
  - 每个车位两条淡色标线，车停在中间；
  - 名额只通过 "x/5 +" 牌子显示，牌子已绑定名额状态。
- 停车场铺满屏宽，22×8 个半格（11×4 格）。生成器先用回溯密铺排满车，再定朝向保证依赖图无环（等价于倒序构造）：
  - 空位只能是细缝；
  - 依赖深度和急需颜色的埋深都可以按关卡调节。
- L1（每圈单色）和 L2（每圈 3 段），关卡数据在 `assets/levels/`。
- 静态预览（Phase 2a 已由可玩的 GameScene 取代）。

### 汇入点、分流点与场外路线（core 的 `RouteNetwork`）
- 汇入点在左腿 x≈162（15%），分流点在右腿 x≈918（85%）。轨道在屏幕外延长了一段，满载车完全出屏后才算 Gone。
- 各条路线：
  - 车道：单向向左；
  - 左侧走廊：上行到汇入点；
  - 右侧走廊：从分流点下行到车道；
  - 屏幕外的边缘车道：给往左、往右开出停车场的车用；
  - 候车位：车头在前开进，倒车开出。
- 测试证明：所有路线不穿水果、不碰其他候车位和停车场里的车；除汇入、分流区外不压路面。

## 2. Phase 1：对照 FARM2_PLAN.md 验收清单

### 2.1 已完成
| 验收清单 | 状态 | 证据（`tests/` 中的测试名 / 命令） |
|---|---|---|
| core 全部模块（不含 view） | ✅ | `core/board`（BoardModel、RingLayout、RefillPlanner、TrackPath）、`core/parking`（ParkingLot、生成器）、`core/game`（RouteNetwork、SlotManager、RuleEngine、World、Snapshot/Replay）、`core/controller`（GameController、EventBus、IGameHost、3 个道具） |
| `farm_sim` 无界面模拟 / 求解 | ✅ | `farm_sim --all --solve` |
| 名额预占与幂等释放（只有 Gone 才释放） | ✅ | `Quota: taken at dispatch…`、`SlotManager…` |
| 同一 tick 多车按接触时刻仲裁 | ✅ | `Contacts in the same tick…` |
| 车满后不会再收集 | ✅ | `A full car never collects` |
| 补位 plan 不改状态、commit 原子落地、级联到更外圈、readyTick 生效 | ✅ | `Refill: plan is pure…`、`readyTick…` |
| 补位播放顺序满足依赖 | ✅ | `Refill: …`（篡改成提前开始的计划会被拒绝） |
| 停车场遮挡判定 | ✅ | `ParkingLot: footprint, exit ray and blockers`、`Blocked tap bumps…` |
| 死局判定；胜利判定 | ✅ | `Outcome: …`（含复活） |
| 存档后读档继续，结果哈希与不存档相同 | ✅ | `Snapshot: save mid-game…`（车辆行驶中、补位进行中存档） |
| 同一输入回放两次，哈希相同 | ✅ | `Replay: …`（L1、L2） |
| `farm_sim --solve` 用 DFS 加局面哈希剪枝，如实说明搜索是否完整 | ✅ | 输出里注明"已证明最短"或"未证明（触到节点预算）" |
| `farm_sim` 能自动通关 L1、L2 | ✅ | ctest `levels_are_solvable` |
| 输出难度指标（最短解步数、平均可选操作数、候车位最高占用） | ✅ | 实测值见 `docs/RULES.md` 第 4.3 节 |
| 场外路线不穿水果、不碰候车位 | ✅ | `Junctions…`、`Stall routes…`、`Lot exit routes…` |
| 报告测试数量和覆盖的规则 | ✅ | 35 个单元用例 + 2 个 ctest 检查；每条规则对应的测试名写在 `docs/RULES.md` |

测试结果（本次）：ctest 3/3 通过；`farm_tests` 35 个用例、82089 条断言全部通过。

难度指标实测（节点预算 60 万）：

| | L1 | L2 |
|---|---|---|
| 解的步数 | 24（22 次派车 + 2 次重派） | 23（19 次派车 + 4 次重派） |
| 平均可选操作数 | 5.33 | 5.09 |
| 候车位最高占用 | 3/5 | 5/5 |

### 2.2 未完成 / 有保留
- **最短解尚未证明**：再收紧 1 次重派时，两关都触到了节点预算，所以表里是"找到的最好解"。如需证明，需要更强的剪枝，例如按剩余水果和车辆容量估算重派次数的下界。
- **求解器只在静止局面之间行动**：这是玩家实际能做的操作的子集，找到的解一定可行，但不代表真实游戏中的最优节奏。
- **L3 还没做**：配色和停车场参数留到 Phase 3。暂定 3 圈 × 18 个、7 色，4 圈放不下。
- **道具在 core 中已实现并测试**，表现层和 L3 中的平衡要到 Phase 2、3。
- ~~测试耗时约 40 秒~~：Phase 2a 已通过缓存停车场解决（约 9 秒）。
- **场外让行规则**：前方有车就等，互相等待时编号小的先走。已有单元测试覆盖，但还没在多车密集派出的真实画面里观察过（Phase 2 验证）。

## 2.5 Phase 2a：先跑通（已完成，待用户试玩确认）

### 做了什么
- **停车场缓存**：L1、L2 的停车场烘焙成 `assets/levels/<id>.lot.json`，附带生成输入的指纹（生成参数 + 车辆请求）。
  - 加载关卡时，指纹一致就直接用缓存；不一致会打印警告并重新生成，过期的缓存不会悄悄改变关卡。
  - 重新烘焙：`farm_sim --bake-lot L1 --bake-lot L2`。
  - 测试改为校验缓存本身（密度、细缝、无环、深度、埋深、每色容量）。"重新生成 == 缓存"放进 slow 套件：`cmake -DFARM2_SLOW_TESTS=ON`，然后 `ctest -L slow`。
  - 全部测试耗时从约 40 s 降到约 9 s，其中 `farm_tests` 约 2 s。
- **GameScene 替换静态预览**（`--preview` 和 `app/LayoutPreview.*` 已删除）：
  - `view/` 下新增 `GameScene`、`BoardView`、`VehicleView`、`FxView`、`HudView`、`DrawUtil`、`Interp.h`（纯数学，有单元测试）；
  - `app/FakeGameHost.h`：2a 里 "+" 直接批准。
- **时钟与插值（没有改 core）**：GameScene 自己维护 tick 累加器。每个逻辑 tick 前，先把每辆车的当前位姿记为 prev，再调用 `GameController::stepOnce()`。
  - 绘制时按 alpha 在 prev 和当前位姿之间插值：位置线性，朝向走最短弧；一个 tick 内跳得太远（`snapDistance`）就不插值。
  - 所有动画都按 renderTick = (tick − 1) + alpha 计算，不读系统时间。
- **完整流程**：
  - 点击停车场或候车位的车（按车身朝向矩形判定，取最上层）；
  - 行驶时的位置和朝向全部来自 core 的 `RuleEngine::position/heading`；
  - 收集：水果在精确接触时刻起飞，沿直线 0.3 s 飞到车的当前位置；
  - 补位：按 RefillPlan 在 [startTick, readyTick] 内从原格线性移动并缩放到目标格；
  - 车位已满、被挡时显示文字提示；
  - 胜利 / 失败面板：重试、下一关；按 R 重开。
- **无界面确定性模式**（隐藏窗口，每帧一个 tick）：
  - `--replay FILE --shot TICK:out.png`，可以重复；TICK 写成 `N`、`end` 或 `end+K`；
  - `--via-taps`：把回放命令变成在车当前位置的点击，走点击判定和 GameController；
  - `--expect win|fail`：结果不符时返回码为 1；
  - Phase 3 的 `--record DIR` 作为同一个 tick 循环的另一种输出直接加上。
- **ctest 新增 `gamescene_plays_L1`**：GameScene 通过点击路径回放 L1 的解，必须到达胜利（tick 8846，与直接提交命令时完全一致）。

### 验证
- ctest 4/4 通过：`levels_are_solvable`、`gamescene_plays_L1`、`core_has_no_engine_includes`、`farm_tests`（37 个用例）。
- 截图：
  - `docs/images/phase2a_multi_cars.png`：连续派出 5 辆车，名额 5/5，轨道上 4 辆；
  - `docs/images/phase2a_stalls.png`：2 辆未装满的黄车停在候车位；
  - `docs/images/phase2a_win.png`：胜利面板。
- 回放文件：`tests/data/L1_solution.json`（farm_sim 求得的解）、`docs/replays/L1_rush.json`（手写的连续派车）。

### 2a 未做（归 2b / Phase 3）
- 车顶叠放水果、抛物线飞行、数字延迟减少、缓动、冲撞回弹、"+" 弹窗、空带装饰；
- 道具、暂停、存读档、复活；
- 真实鼠标点击的屏幕坐标换算没有自动化验证（离线模式直接在逻辑坐标里点击），等用户试玩确认；
- 60 fps 还没有实测，F1 面板会显示 FPS。

## 2.6 试玩反馈（用户试玩 L1、L2 后提出，详见 DECISIONS.md D14–D19）

### 已完成
- **A1 补位只沿同一径向（D14）✅**：`planRefill` 只在同一径向向外找块，`validateRefill` 拒绝跨径向。
  - 复现：旧规则下，L1、L2 的解回放里出现径向 17 → 0 的补位（884 px）。现在最长移动 97 px。
  - 测试：`Refill (D14): …` 两个用例。RULES.md 补位映射一栏已写明理由。
- **A3 自动保存回放（D19）✅**：交互运行时，每次输入后写 `replays/last.json`；新的一局开始时，上一局移到 `replays/prev.json`。
  - ctest `recorded_replay_reproduces_L1` 证明保存的回放能在同一 tick 胜利。
- **决策记录流程**已写入 CLAUDE.md（`AGENTS.md` 已在 D24 删除）。
- 解回放 `tests/data/L1_solution.json`、`L2_solution.json` 已按新补位规则重新生成。

- **A2 交叉区域预约（D15、D22）✅**：
  - 规则写在 RULES.md "轨道与场外通行"；
  - 压力测试 `Traffic (D15): …`：12 个种子 × L1/L2 × 7 个名额，0 重叠、0 卡死；一次性跑 200 个种子也是 0 / 0；
  - F1 面板显示冲突区和持有者；
  - 代价：`levels_are_solvable` 约 22 s。
- **难度指标**（D18）：已按 60 万预算重跑并写入 RULES.md 4.3。随机策略失败率实测为 L1 3.9% / 0%（均匀 / 贪心），L2 93.6% / 82.6%。和"L2 太简单"的体感相反，原因见 D18；目标值用哪种策略衡量，待用户确认。

### 道具提前接入（D23）✅
- 选择状态：可选目标高亮、其余压暗、顶部提示，点空白处取消。
- 不可用时按钮置灰，点了提示原因。
- 动画：飞碟（规则上是空中路线段）、抓钩（车被吊到岛上的暂存位）、刷新（翻转换色）。
- 失败面板：复活 +1 车位（限 1 次）、使用道具、重试。失败后成功使用道具，对局回到进行中。

### 2b 打磨
- D17 候车位倾角 ✅：8°，整排下移 3 px（用户选择）。
- 已完成：
  - 动画参数全部在 `assets/anim_config.json` 的 `view` 段；
  - 车顶单列叠放水果；抛物线飞行，落进车斗后数字才减少；
  - 补位缓动加缩放；
  - 可点的车按下时缩放；被挡的车冲向挡车再回弹；
  - "+" 弹出模拟广告弹窗（FakeGameHost，确定 / 取消）；
  - 地面：颗粒纹理和渐变，车道和走廊画成路面，停车场边框条纹和格线；
  - 车辆和水果投影，道路白色边线；
  - 立体按钮，按下下沉、松开回弹；
  - 面板缩放回弹，遮罩淡入；
  - 胜利面板：彩带、用时、使用道具次数；失败面板：剩余水果；
  - 标题和数字用 PoetsenOne / Passion One（只有拉丁字形）。
- 性能：`farm2 --bench N` 实测平均 2.0 ms/帧，p99 4.6 ms（预算 16.7 ms）。
- 截图：`docs/images/phase2b_{corner,flight,refill,bump,stalls,win,fail,select}.png`。
- 离线工具：`--tap TICK:x,y`、`--log-events`、`--bench N`；`farm_sim --random N --replay-out DIR` 会保存一局随机失败的回放（`docs/replays/L2_fail.json`）。

### 待用户确认 / 未完成
- D16 外圈压暗（亮度 0.75，补位入内圈时恢复）+ 跨度收到 216°：已完成，见 DECISIONS.md D16。
- D18 已确认：难度以"启发式 +1"失败率衡量，L1 0.0% / L2 27.0% / L3 59.0%，三关都在目标区间内。
- D24 删除 AGENTS.md。
- 道具图标：目前是代码画的，需要的 AI 图标清单见 AI_USAGE.md。
- 交互窗口里的 "+" 弹窗和按钮按压只在代码路径上验证过（离线模式自动批准），还没有截图。
- 彩带会飘过顶栏：彩带属于结果面板层，盖在顶栏上（面板遮罩本来也盖住顶栏）。

## 3. 本次关键取舍：车辆比例 0.90
- **问题**：大车（原比例长 213 px）从停车场朝上开出、拐进车道时，车身旋转至少需要约 232 px 高的空带；而候车位车尾到停车场顶部只有 117 px，车头会扫到候车位里停着的车。
- **验证**：数值搜索覆盖了车辆比例、收集区高度、候车位角度和间距、停车场行数。保持原比例时，7 个候车位、铺满屏宽的停车场和道具栏无法同时放下；缩到 0.90 才首次出现可行解。
- **决定**（用户确认）：所有车辆统一缩到 0.90。
  - 轨道上中车、大车的车宽约为路宽的 71%，原规范是 80%；
  - 停车场格子 88 px，11×4 格；
  - 收集区整体上移 26 px，仍在 HUD 安全区内。
- **布局已锁定**（CLAUDE.md 硬性规则第 11 条）：之后除非出现视觉穿帮或路线走不通，不再调整布局。

## 4. （历史）Phase 2 开工前的计划（已完成，保留备查）
1. 用 `GameScene` 替换静态预览：
   - 由 `GameController` 固定 60Hz 推进；
   - 表现层在两个 tick 之间插值；
   - `EventBus` 只用来驱动动画，规则不等待动画。
2. 车辆沿路线和轨道行驶：8 方向贴图加残余旋转，按 y 坐标排序绘制；车尾旁的剩余容量圆牌；车顶单列叠放收到的水果（需要为每个朝向标定车顶位置）。
3. 水果飞行：抛物线，0.25–0.35 秒，落点跟随车辆当前位置；水果落进车斗时，车上的数字才减少。
4. 补位动画：按 `RefillPlan` 的开始时刻和依赖顺序播放移动，外圈块移动时同步缩小到内圈尺寸。
5. 点击反馈：
   - 可以开出的车，按下时有缩放；
   - 被挡的车冲到挡车前、撞一下弹回；
   - 名额满时提示"车位已满"；
   - 点击 "+" 走 `FakeGameHost` 的模拟弹窗。
6. 弱化候车位与停车场之间的大片米色空带，只用地面装饰，不改布局。
7. 验收：L1 从头玩到胜利；按第 3 节的视觉规范逐条自查；用录屏截取 5 张关键帧（过弯、飞行、补位、回弹、候车位）。

## Phase 3（已完成）
- ✅ 录制模式 `--record DIR [--record-until T] [--record-scale S]`（ctest `record_mode_writes_frames`）。ffmpeg 9.1 已由用户安装，可直接合成视频（程序结束时会打印合成命令）。
- ✅ 暂停与恢复：P 键 / 左上角按钮，暂停菜单（继续、重试、选择关卡、存档、读档），关卡选择面板（ctest `pause_freezes_game`）。
- ✅ 存读档：S / L 键或暂停菜单；离线 `--save-state TICK:path`、`--load-state path`（ctest `save_state_L1` 等 3 项）。D25。
- ✅ F1 调试面板：中心线、接触点、汇入/分流点、各车路线、冲突区（持有者）、未就绪格子（粉色 + 剩余 tick）、时钟/名额/各车状态、最近 8 条接触与交通事件（含精确接触时刻）。截图 `docs/images/phase3_debug.png`；菜单截图 `phase3_menus.png`。
- ✅ L3「困难」：启发式 +1 失败率 59.0%（D26），三关可在选关面板切换，L2 胜利后"下一关"进入 L3。
- ✅ 粒子：水果落到车顶时的闪光、最后一颗落下（满载）时的光环和星星，截图 `docs/images/phase3_bursts.png`；胜利彩带在 2b 已有。
- ✅ L1 新手引导：手指点向一辆能开出且颜色在内圈上的车，提示"点击车辆，让它开上轨道"；第一次派车后提示"车经过时会收集同色水果"，第一次收集 2 秒后消失。截图 `docs/images/phase3_tutorial.png`。
- ✅ 连续 15 分钟无崩溃、无卡死：`farm2 --monkey 900`（随机点击车辆、道具及其目标、"+"、复活、暂停、存读档、换关，逐帧渲染）：5 局全部完成，159 次道具点击、54 次暂停、58 次存档，无崩溃、无卡死，最慢一帧 102.6 ms（发生在换关加载那一帧）；ctest `monkey_soak_2min` 跑 2 分钟版本。monkey 会大量用道具和"+"，所以 5 局都赢了；失败路径由 `gamescene_fails_L3` 覆盖。
- 未做：音效（可选项）。

### 当前状态（Phase 3 结束时）
- **难度标准已确定**：以"启发式 +1"失败率衡量（D18，用户确认）。依据是用户本人 L2 试玩回放中用过一次"+"。实测 L1 0.0% / L2 27.0% / L3 59.0%，三关都在原目标区间内（RULES.md 4.3）。
- **ffmpeg 已安装**（9.1）：`--record` 的 PNG 序列可直接合成；Phase 4 计划加管道直出 H.264。
- 测试：ctest 15 项全部通过。最新提交见 git log。
- 下一步：见第 5 节（Phase 4 第 0–1 步，计划已由用户确认）。

## 5. 下一步：Phase 4 第 0–1 步（计划已确认，2026-11-29）

用户的 Phase 4 简报分 8 步：0 爱心制、1 难度上调、2 图标接入、3 去"半成品感"、4 音效、5 录制管线、6 视频素材与文档、7 代码走读。每步完成后汇报。下面是第 0–1 步的执行计划，用户已确认：四个边界情况全部按 AI 推荐执行，第 1 步计划同意，接受 L2 随之改变。

### 第 0 步：爱心制 ✅（D27，已完成，见下方"第 0 步结果"）
- **提出者**：用户提出"点错车要付出代价、需看广告复活"；AI 建议改为爱心制。
- **core 规则**（`core/`，不引入 raylib）：
  - `GameModel` 增加 `hearts`（每关 3 颗）和 `failCause`（`Deadlock` / `Hearts`），二者都写进存档、回放和状态哈希；
  - 点击被挡住的停车场车辆：保留现有的冲撞回弹，另外扣 1 颗爱心，并发出新事件 `HeartLost`；
  - 爱心归零立即判负，不等全场静止（与死局判定不同）；已在行驶的车在面板后继续行驶；
  - 复活：因爱心失败则恢复 3 颗爱心，因死局失败则仍是 +1 名额；复活仍经 `IGameHost` / FakeGameHost 的模拟广告弹窗。
- **用户确认的边界情况**：
  1. 每局限复活 1 次，两种失败原因共用这一次；
  2. 车只被"已派出、正在离开"的车挡住时（D22：派出的车在车身离开原车位前仍占网格），只回弹、不扣爱心；
  3. 同一辆被挡的车在回弹期间（约 0.3 s）被连点，只扣 1 颗爱心；
  4. 车既被挡住、名额又满时，先检查遮挡，扣爱心（现有判定顺序即如此）。
- **停车场不提示能否开出**：只保留车头箭头。现有的提示只有 L1 引导手指和"能开出的车按下有压缩动效"；改为被挡和能开出的车按下反馈一致。
- **表现层**：
  - 顶栏显示 3 颗爱心（`icon_heart.png`）；
  - 扣爱心时播放碎裂动画，屏幕轻微震动（相机偏移只在表现层）；
  - 失败面板增加爱心版："看广告复活：恢复 3 颗爱心"；
  - L1 引导增加第三步，提示一次"被挡住的车点了会扣爱心"。
- **测试**：
  - 点被挡的车恰好扣 1 颗；挡路车正在离开、连点这两种情况不扣；
  - 爱心归零判负；复活后 3 颗爱心、回到进行中，且只能复活一次；
  - 快照和哈希包含爱心；
  - 回放能复现扣爱心；
  - 一项 ctest：回放因爱心耗尽而失败。
- **farm_sim**：增加 `--mistap P`，每步操作前以概率 P 随机点一辆被挡住的车；报告启发式 +1 在 P = 0、5%、10%、20% 时的失败率。
- **文档**：DECISIONS.md 新增一条；RULES.md 增加爱心规则及理由（迫使玩家先读懂遮挡关系再操作，同时提供商业化复活接入点）；更新 D18 的补充说明。

### 第 1 步：难度上调 ✅（D28，已完成，见下方"第 1 步结果"）
- **口径**：难度目标仍以"启发式 +1"失败率衡量，取误点率 P = 0。合法策略不会点被挡的车，所以爱心不影响这个数；误点对失败率的影响单独报告。
- **目标**：L1 ≈ 0%（不动），L2 40–55%，L3 70–85%。
- **方法**：用 `tools/tune_level.sh` 扫种子，每个种子 200 局。L2、L3 保留现有色环结构，只换停车场；如果没有种子落进区间，再放宽难度旋钮（急需颜色埋深、依赖链长度）。
- **每关选定后的验证**：
  - 1000 局复测；
  - 求解器在 ctest 预算内有解；
  - 重新生成 `tests/data/L2|L3_solution.json` 和失败回放；
  - 全部 ctest 通过。
- **文档**：更新 RULES.md 4.3 的表格；DECISIONS.md 新增一条。
- **影响**：L2 的停车场会改变，用户已确认接受。

### 第 0 步结果（2026-11-29）
- core：`GameModel::hearts / failCause`、`Vehicle::bumpUntil`、事件 `HeartLost`、`Bumped` 带"扣了 / 连点"标记；`RuleEngine::bumpBlocked`；`GameModel::propsAllowed()`（爱心失败不能用道具解围）；复活按失败原因恢复爱心或 +1 名额；存档 version 2。
- 宿主：FakeGameHost 的复活改走模拟广告弹窗（与"+"共用，文案不同）。
- 表现层：顶栏 3 颗爱心（`assets/ui/icon_heart.png`，`tools/process_icons.py` 生成）、碎裂动画、被点车上方"-1"、震屏（只在表现层）、爱心版失败面板、L1 引导第三步、所有车按下反馈一致。
- 测试：`tests/test_hearts.cpp` 9 个用例；ctest `gamescene_fails_hearts_L1`；`--expect fail-hearts|fail-deadlock`。ctest 16/16 通过。
- monkey 改为 85% 点能开出的车、15% 任意车，否则每局几秒就因爱心输掉，测不到后期。
- 误点率实测见 RULES.md 4.3（P = 0 时与原值逐局相同）。

### 第 1 步结果（2026-11-29，D28）
- 种子：L2 20262 → **20105**，L3 30413 → **30185**（各扫 400 个种子，L2 有 5 个、L3 有 8 个落在区间；候选 1000 局复测 + ctest 预算求解后选最接近区间中点的）。
- 启发式 +1（P = 0）：L1 0.0% / L2 48.4% / L3 77.3%；严格启发式 0.0% / 90.1% / 100%。求解器：L2 26 步（已证明最短）、L3 28 步。
- 新回放：`tests/data/L2|L3_solution.json`、`docs/replays/L2|L3_fail.json`。
- 测试：简单"玩家"的回放测试在新 L3 上 40 秒收不到水果，改测 L1、L2，并新增"三关解法整局回放两次、都胜利、哈希相同"。ctest 16/16，slow 套件通过。
- `tools/tune_level.sh` 只测启发式 +1，可以两关同时扫描。
- **修复**：`.gitignore` 的 `replays/` 同时忽略了 `docs/replays/`，`L2_fail.json`、`L3_fail.json`（Phase 3）和 `L1_hearts_fail.json` 一直没进仓库，全新 clone 后 3 个 ctest 会失败。改为 `/replays/`（只忽略仓库根目录的自动回放），三个文件已提交。同时提交了用户加入的 `AGENTS.md` 忽略规则。
- 待你决定：L3 严格启发式（不点"+"）1000 局全部失败，见 D28"发现的问题"。
- **15 分钟 monkey 复测**（爱心制 + 新 L2/L3 之后，`farm2 --monkey 900`，2026-11-29）：900 s 游戏时间，无崩溃、无卡死，最慢一帧 51.4 ms（换关加载帧）。27 局打完（6 胜、21 负），另有 17 次复活（monkey 把每次结算面板都计入"44 局"，含复活后继续的局）；172 次道具点击、68 次暂停、47 次存档。monkey 有 15% 的点击会落在任意车上（含被挡的车），所以爱心失败和爱心复活路径都跑到了。与 Phase 3 的 5 局全胜相比负局变多，原因是爱心制和难度上调。

## 6. 第二轮试玩意见（2026-11-30，提出者都是用户）与下一步

> 接手的会话从这里开始。顺序：A → B → C → D，每完成一项提交并推送、按顺序汇报；DECISIONS.md 按 CLAUDE.md 流程追加（下一个编号 D31）。切换会话的条件见 CLAUDE.md "工作流程"（上下文 > 60% 或已自动压缩）。

### 已完成
- L3 接受"困难关靠'+'和道具"：RULES.md 4.3 和 D28 已注明求解器的 28 步解不用"+"、不用道具（核对过 `tests/data/L3_solution.json` 只有 TapLotCar 23 次、TapStallCar 5 次）。提交 `61559f7`。
- **A1 删除车顶叠放水果（D29）✅** `72a1dd1`：水果最后 1/5 路程缩小沉进车斗，车尾只留数字牌；`anim_config` 的 roof* 参数换成 `landFruitSize`。截图 `docs/images/phase4_no_roof.png`。
- **A2 取消外圈压暗（D30）✅** `ecb2c3f`：删除 `BoardView` 亮度插值和 `outerRingBrightness`；D16 压暗部分标 🔁。截图 `docs/images/phase4_bright_rings.png`。
- ctest 16/16。

### B. 道具改为广告获取（未开始，写 D31）
用户要求：
3. 每种道具开局库存 0，库存由 `IGameHost` 管理，跨关卡保留。
4. 点道具按钮弹"道具说明"面板：图标、名称、一段动图或示意的用法说明（例："飞碟：把停车场中任意一辆车直接吊上轨道，无视遮挡"）。
   - 库存 0：面板底部"取消"+"看广告获得 1 个"（走 FakeGameHost 模拟广告），看完直接进入该道具的使用状态；
   - 库存 > 0：第一次点击显示说明 +"使用"按钮，之后点击直接进入使用状态（说明可通过长按或说明按钮再看）。
5. 道具按钮角标：库存 0 显示小广告标（`icon_ad.png`），> 0 显示数量。
6. 难度口径不变（启发式 +1 不用道具）。更新 RULES.md 道具一行。

实现要点（AI 读过代码后的计划）：
- `IGameHost`（core/controller/IGameHost.h）加 `requestPropAd(PropType, std::function<void(bool)>)`；`FakeGameHost`（app/FakeGameHost.h）的 `stock_` 现在是每关 `{3,3,3}` 并随 host 每关重建（main.cpp `load()` 里 `make_unique<FakeGameHost>()`）→ 改为开局 0，host 跨关保留（把 host 提到 load() 外面，或库存放到一个持久对象里）；`Ad` 枚举加 `Prop`，弹窗文案 `prop_ad_*`。离线 / monkey `autoGrant` 仍直接批准。
- "第一次点击才显示说明"的记录放宿主（每种道具一个 `seenInfo` 标记），不进 core。
- 表现层：`HudView::drawProps` 加角标；新增道具说明面板（GameScene `onPropTap` 现在直接进入选择状态，改为先开面板）；面板里的"示意"可以先用该道具已有的动画（飞碟吊车、抓钩、翻转）做循环小演示，或静态示意图。
- 测试：`tests/test_controller.cpp`、`tests/test_hearts.cpp` 的 TestHost 都要实现新接口；core 的 `useProp` 逻辑不变。monkey 点道具时需要先走面板（离线自动批准广告）。
- 现有 ctest 里有用到道具的：`monkey_soak_2min`；core 测试 `Props: …` 用 TestHost 库存 3，不受影响。

### C. 第 2 步：图标与界面皮肤（未开始）
7. 接入 `assets_raw/icons/` 13 张图标，替换所有代码画的占位图。
   - `tools/process_icons.py` 已有：`TRANSPARENT` 7 张按 alpha 裁边 + 预乘缩放（目前只处理过 `icon_heart`，用 `--only`）；`CHECKERBOARD` 6 张（claw_open、claw_closed、ufo_side、icon_shuffle、icon_pause、icon_prop_count）待写：沿外圈粗描边去除画进 RGB 的棋盘格背景。
   - 去底后逐张检查透明度，截一张图标总览给用户，边缘不能有白边或棋盘格残留。AI_USAGE.md 注明由用户用 AI 生图工具生成。
8. 界面皮肤（用户会放到 `assets_raw/ui/`：ui_panel、ui_ribbon、ui_btn_green、ui_btn_blue、ui_btn_orange、ui_btn_gray、ui_close、ui_badge）：九宫格切片，重做所有弹窗（暂停、胜利、失败、道具说明、广告确认、"+"扩容、复活）和按钮。
   - 去掉现在按钮上的灰色高光条；统一布局：标题横幅 + 内容区 + 按钮区，间距一致，文字居中；弹出缩放回弹，关闭缩小淡出；
   - ui_btn_green、ui_btn_blue 的棋盘格背景画进了 RGB，需要去底，其余真透明；
   - 按钮下方用代码叠一层同色系深色底座（约按钮高度 12%）和柔和投影，按下沉到底座、松开回弹；
   - ui_panel 按边框宽度九宫格切片，四角不拉伸；
   - **皮肤未就位前先做第 7 项和其他步骤，不要阻塞。**
9. 完成后截图：道具说明面板（库存 0）、暂停面板、失败面板、胜利面板、道具栏，以及图标总览。
- 现有弹窗代码：`HudView::drawPanelFrame / drawButtons / drawResult / drawOverlay`，`DrawUtil::drawButton3D`（灰色高光条在这里），广告弹窗在 `app/main.cpp` 的 `AdDialog`。

### 已完成（2026-11-30，本会话后半）
- B 道具改为看广告获取（D31）`a52cd1f`；C7 13 张图标（D32）`2f63e57`；C8 界面皮肤（D33）`9d4611f`、`b2f58c7`、`0744290`（逐张透明度检查 + 清除 alpha 薄雾）。
- D 网页版（D34）：本地构建、内置浏览器验证完成，**等用户在电脑和手机上本地试玩**；确认后补 README 的 itch.io 上传步骤。

### 2026-11-30 下午
- D 网页版（D34）✅：用户 iPhone 真机测试通过（HiDPI 和可见区域修复后）；README 已写 itch.io 上传步骤（`tools/build_web.sh zip`）`6f4ee25`。
- D35 道具栏放大 + 判定区外扩 ✅ `767cf78`（真机试玩发现）。
- 第 3 步（去"半成品感"）进行中：
  - D36 开始界面、关卡过渡、顶栏去中英混搭 ✅ `7d97da6`；
  - 质量审查：`ref/` 没有视频，对照 `ref/layout_reference_ring.png`，最显廉价的 10 处已列给用户，**等用户确认**后再改；
  - 站酷快乐体：本机没有，需从 Google Fonts 仓库下载 `ZCOOLKuaiLe-Regular.ttf`（1.5 MB）和 `OFL.txt`（4.4 KB），**等用户同意下载**；之后用 `tools/subset_font.py --src` 子集化（标题、按钮、提示、数字统一）。
  - 统一圆角 / 描边 / 投影：面板和按钮已由 D33 皮肤统一；提示条、toast、顶栏、停车场框在审查清单里。

### D. 网页版（A、B、C 之后）
10. Emscripten 编译成 WebAssembly（raylib PLATFORM_WEB）：core 不改，只在 app/view 适配；鼠标 + 触屏，竖屏自适应窗口；音频首次点击后启动；存读档用浏览器本地存储；输出到 `web/`，可直接上传 itch.io HTML5 项目；README 写构建命令和上传步骤。**需要安装 emsdk 时，先告诉用户命令和用途，确认后再装。**

### 仍待做（第 3–7 步，原计划）
- 第 3 步去"半成品感"：先做质量审查（ref/ 视频抽帧或 `ref/layout_reference_ring.png` 对照）列出最廉价的 10 处给用户看后再改；字体统一换站酷快乐体（ZCOOL KuaiLe，OFL），去掉"LEVEL 2"中英混搭；开始界面 + 关卡过渡；统一圆角 / 描边 / 投影。（与 C8 皮肤有重叠，按皮肤统一。）
- 第 4 步音效：CC0（如 Kenney），**下载前先给来源链接等用户确认**；静音开关；来源写进 AI_USAGE.md。
- 第 5 步录制管线：`--record` 管道直送 ffmpeg（1080×1920、60fps、H.264 CRF 18），按事件时间混音；保留 PNG 序列模式。
- 第 6 步视频素材与文档（VIDEO_SCRIPT、ARCHITECTURE、EXTENSION_EXAMPLE 彩虹炸弹、SELF_REVIEW、AI_USAGE、README），分镜新增"误点扣爱心 → 看广告复活"。
- 第 7 步《代码走读》。

### 之后（第 2–7 步，每步完成后汇报）
- 第 2 步图标：用户补充的要求——
  - 6 张图（claw_open、claw_closed、ufo_side、icon_shuffle、icon_pause、icon_prop_count）的棋盘格背景是画进图里的（RGB，无 alpha），要沿外圈粗描边去除背景；其余 7 张已是真透明；
  - 新增 `icon_heart.png` 用于顶栏爱心；
  - 去底后逐张检查透明度，截一张图标总览给用户确认，边缘不能有白边或棋盘格残留。
- 第 4 步音效：下载前先给出来源链接，等用户确认后再下载。
- 本会话已很长，建议在新会话中执行，从本节开始。

## 7. Phase 4.5：试玩反馈驱动的玩法升级（2026-11-30 起）

状态总览：
- 第 3 步质量审查 10 条全部完成（D37 ✅）：`0dff2b9`、`e1561ca`、`4d35e92`、`2c87a83`。
- 第 4 步音效：用户已同意来源（Kenney 6 个 CC0 包 + OpenGameArt "Happy Clappy Loop" 作背景音乐），**挪到 Phase 4.5 最后（F）做**，届时新增倒计时滴答、超时、×2 切换的音效。
- 来源：用户本人和几位朋友手机试玩；参考图在 `ref/feedback/`（ref_l0 / ref_l1 是同类游戏的引导关和第 1 关，cover_now 是现在的封面，stats_bug 是结算截图，friend_feedback_hearts 是朋友对爱心制的意见）。

### 第 0 步：结算"使用道具"显示 0 ✅ `5720221`（D38）
- 计数移入 core：`GameModel::stats {propsUsed, revives}`，规则执行道具 / 复活时加 1；快照第 3 版；胜利面板三张统计卡（用时 / 道具 / 复活）；`tests/test_stats.cpp` 2 个用例；ctest 16/16。

### 第 1 步：A–F 方案（只出方案，**等用户确认**；D39–D44 记为 ⏳）
- A 水果总量 + 屏幕外补给池（D39）；B 限时取代爱心（D40）；C 停车场扩容（D41）；D 基础提速 + ×2（D42）；E 封面重做（D43）；F 音效（D44，最后做）。
- 方案全文见本会话给用户的答复（各条改动文件、测试、layout.json / CLAUDE.md 改动、工作量、题面冲突检查、排序与可砍项）；用户确认后按确认结果更新 DECISIONS 的这几条。
- 建议顺序：D → B → A → C → E → F。时间不够时先砍 E（只做一个方案）、再把 C 缩到"L3 约 50–60 辆"。
- 待用户拍板的点（同时写在 D39–D42 的"待定"里）：复活次数是否超时 / 死局共用 2 次；看广告弹窗时是否暂停倒计时；车辆缩放是否按关卡不同；L3 的车数（75 辆 ≈ 车宽 57 px，手机上约 21 pt）；为停车场腾高度是否允许候车区和车道整体上移约 60 px（布局锁定例外）；星级阈值；顶栏排布。

### 下一步
- 用户确认第 1 步方案后，按确认的顺序逐条实现：每条 ctest 全绿 → 整体截图 → 提交推送；涉及难度的附 farm_sim 统计；每两三条重建一次网页版。
- 本会话已经发生过自动压缩：按 CLAUDE.md，在新会话中继续，从本节开始。

# 进度记录

> 更新于 2026-11-29（A 组修复完成，道具接入，2b 打磨进行中）。另请阅读 `docs/DECISIONS.md`（决策记录，长期维护，规则见 CLAUDE.md）。接手的会话请先读本文件、`CLAUDE.md`、`FARM2_PLAN.md`（第 3.0 节和第 4 节）以及 `docs/RULES.md`。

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

### 2b 打磨（进行中）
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

## 4. 下一步：Phase 2（表现层，完整可玩）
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
- 下一步：用户的 Phase 4 简报（爱心制、难度上调、图标接入、去"半成品感"、音效、录制管线、视频与文档、代码走读），先出第 0–1 步执行计划。

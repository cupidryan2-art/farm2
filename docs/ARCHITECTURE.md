# Farm 二测 · 架构说明

Farm 二测：环形轨道模式 demo。C++17 + raylib 5.5，CMake 构建，桌面版（macOS）。逻辑分辨率 1080 × 1920 竖屏，规则固定 60 tick/s，表现层按 tick 插值。

本文按题面"架构说明"的要求分四节：**模块职责 / 数据流 / 状态流 / 扩展点**，之后是**主流程追踪**（从点车到对局结束，每一步的文件和函数）和**一测评分要点对照表**（六个机制的实现位置与测试名）。关键设计决策的来龙去脉见 [DECISIONS.md](DECISIONS.md)（开头有索引）；规则见 [RULES.md](RULES.md)。

架构图（同一张图另导出为 [images/architecture.png](images/architecture.png)，1080 × 1920，视频结尾使用）：

```mermaid
flowchart TB
    subgraph app["app/ 入口与宿主模拟"]
        main["main.cpp<br/>交互循环 · 离线回放 · 录制 / 渲染"]
        host["FakeGameHost<br/>(实现 IGameHost)"]
        input["InputLog / Platform<br/>指针 · 窗口 · 音频设备"]
    end
    subgraph view["view/ 表现层（raylib）"]
        scene["GameScene<br/>固定步长时钟 · 输入 · 绘制"]
        views["BoardView · VehicleView · FxView · HudView"]
        audio["AudioView（订阅 EventBus + UiBus）"]
    end
    subgraph core["core/ 纯 C++17 玩法核心（不含 raylib）"]
        ctl["controller/<br/>GameController · EventBus · IGameHost · IPropHandler"]
        rules["game/RuleEngine<br/>每 tick：指令 → 行驶 → 接触 → 补位 → 时限 → 胜负"]
        model["game/GameModel · SlotManager · RouteNetwork · Snapshot"]
        board["board/<br/>BoardModel · RingLayout · TrackPath · RefillPlanner"]
        parking["parking/<br/>ParkingLot · ParkingGenerator"]
        common["common/ Rng · Hash · Vec2f · Obb · Assert"]
    end
    tools["tools/farm_sim<br/>无界面模拟 · 求解器 · 难度统计"]
    tests["tests/（doctest）+ ctest"]
    assets[("assets/<br/>layout.json · levels · 美术 · 音频")]

    main --> scene
    main --> host
    input --> main
    scene -->|"点击 → Command"| ctl
    ctl -->|"submit / step"| rules
    rules --> model
    rules --> board
    rules --> parking
    rules -->|"GameEvent"| ctl
    ctl -->|"EventBus 通知"| views
    ctl -->|"EventBus 通知"| audio
    ctl -->|"看广告 · 道具库存"| host
    views -->|"读取模型 + 插值"| model
    tools --> rules
    tests --> rules
    assets --> core
    assets --> view
```

## 1. 模块职责

| 模块 | 目录 / 主要类 | 职责 | 不做什么 |
|---|---|---|---|
| 公共 | `core/common/`：`Rng`、`Hasher`、`Vec2f`、`Obb`、`FARM_ASSERT` | 自实现区间映射的确定性随机数；状态哈希；几何；断言 | 不读系统时间，不用 `std::uniform_*_distribution` |
| 棋盘（上半区） | `core/board/`：`TrackPath`、`RingLayout`、`BoardModel`、`RefillPlanner` | Ω 轨道中心线（弧长参数化）；同心环格子与每格的接触弧长 `contactS`；水果占用与屏幕外补给队列；补位的 plan / validate / commit 事务 | 不知道车，不知道停车场 |
| 停车场（下半区） | `core/parking/`：`ParkingLot`、`ParkingGenerator` | 半格网格、车的占位、出库射线与遮挡者；"密铺 + 依赖图无环"生成 | 不知道水果 |
| 规则 | `core/game/`：`RuleEngine`、`GameModel`（`Vehicle`、`GameStats`）、`SlotManager`、`RouteNetwork`、`World`、`LevelConfig`、`Snapshot` | 每个逻辑 tick 推进全部规则：指令、行驶与车距、冲突区预约、接触与仲裁、补位、名额、时限、胜负；关卡与布局加载；存档、回放、状态哈希 | 不画任何东西，不等待动画 |
| 控制 | `core/controller/`：`GameController`、`EventBus`、`IGameHost`、`IPropHandler`（`UfoProp`、`ClawProp`、`ShuffleProp`） | 把玩家操作变成带 tick 的 `Command`；固定 60 Hz 步进与暂停；把规则事件发布到总线；道具与复活经宿主（看广告）；记录输入 | 不碰规则内部状态，只经 `RuleEngine` 的公开接口 |
| 表现 | `view/`：`GameScene`、`BoardView`、`VehicleView`、`FxView`、`HudView`、`StartScreen`、`AudioView`、`Viewport` | 逻辑分辨率画布；按 tick 插值画车和水果；补位、收集、道具动画；HUD、菜单、弹窗；音效；F1 调试面板 | 不改规则状态，动画结束不回调规则 |
| 宿主与入口 | `app/`：`main.cpp`、`FakeGameHost`、`Platform.h`、`InputLog.h` | 窗口与输入；模拟平台（广告弹窗、道具库存、偏好、存档）；离线回放、截图、录制输入、渲染视频 | 不含玩法规则 |
| 工具 | `tools/`：`farm_sim`、`process_assets.py`、`process_audio.py`、`extract_route.py`、`subset_font.py`、`check_core_deps.sh` | 无界面模拟（策略、求解器、失败率、停车场烘焙）；资源处理 | 不参与运行时 |

边界由构建保证：`farm_core` 目标拿不到 raylib 头文件，`tools/check_core_deps.sh` 接入 ctest（`core_has_no_engine_includes`），core 一旦 include 引擎头文件测试即失败。棋盘和停车场两个半区互不依赖，由 `RuleEngine` 组合；同一个检查脚本也保证 `core/board` 与 `core/parking` 互不 include。

## 2. 数据流

1. **配置 → 世界**：`loadWorld`（`core/game/World.cpp`）读 `assets/layout.json`、`levels/<id>.json`、`color_table.json`、`anim_config.json`、`route_centerline.json`，生成 `RouteNetwork`、`RingLayout`、停车场（烘焙文件 `levels/<id>.lot.json`）和补给队列（`buildSupply`）。`World` 只读。
2. **输入 → 指令**：`GameScene::pointer` 做命中检测 → `GameController::tapVehicle / useProp / tapPlus / requestRevive` → 生成带 tick 的 `Command`，同时记进回放（`Replay`）→ `RuleEngine::submit` 放入待处理队列。
3. **规则推进**：游戏里实际走的路径是 `GameScene::update`（`view/GameScene.cpp`）：它自己维护累加器，按墙钟时间（×2 时加倍）累计，每满 1/60 s 调一次 `GameScene::Impl::tick` → `GameController::stepOnce` → `RuleEngine::step`；暂停菜单、道具说明或看广告弹窗打开时直接停表（不累计、不推进）。录制和离线渲染用帧时钟，同样每帧 1/60 s。`GameController::update` 是控制器自带的同类累加器，只在单元测试里用。一个 tick 内依次：应用到期指令 → 轨道与场外车辆行驶（车身检查、冲突区）→ 收集接触结算 → 车驶离环形段时补位 → tick + 1 → 时限 → 胜负判定。全部改动只落在 `GameModel`。
4. **事件 → 表现**：规则把 `GameEvent` 攒在 `RuleEngine` 里，`GameController::publishEvents` 在 tick 结束后发布到 `EventBus`；`VehicleView`、`FxView`、`HudView`、`AudioView` 订阅，只启动动画和声音；补位计划经 `drainRefills` 交给 `BoardView::onRefill` 播放。
5. **绘制**：`GameScene::draw` 读取 `GameModel` 和上一 tick 的位姿，用 `renderTick`（tick + 插值系数）插值；所有动画都是 `renderTick` 的函数，暂停、×2、离线渲染时自然一致。
6. **持久化**：`saveSnapshot / loadSnapshot / stateHash`（`core/game/Snapshot.cpp`）覆盖全部规则状态（含补给池、剩余时间、统计）；回放 = 关卡 + 指令序列；视频录制另存每帧输入（`app/InputLog.h`），离线以同一时钟重放。
7. **宿主**：道具库存、看广告、复活、偏好都经 `IGameHost`；桌面版由 `FakeGameHost` 模拟。

## 3. 状态流

**车辆**（`VehicleState`，`core/game/GameTypes.h`；只在 `RuleEngine::setState` 中改变；同一张图的 PNG 版：[images/vehicle_states.png](images/vehicle_states.png)）：

```mermaid
stateDiagram-v2
    [*] --> InParking
    InParking --> ToEntrance: 点击且出口无遮挡、有名额（预占名额）
    InParking --> ToEntrance: 飞碟吊起（无视遮挡，仍占名额）
    ToEntrance --> OnTrack: 汇入点有空档
    OnTrack --> Leaving: 满载经过分流点
    Leaving --> Gone: 车身完全出屏（释放名额，幂等）
    OnTrack --> ToSlot: 未满经过分流点
    ToSlot --> Parked: 停进自己的候车位（名额保留）
    Parked --> ToEntrance: 再次点击（倒车出位）
    Parked --> Stashed: 抓钩放入暂存位（释放名额）
    Stashed --> ToEntrance: 点击且有名额（空中送回）
    Gone --> [*]
```

**对局**（`Outcome` + `FailCause`）：Playing →（场上和补给池都收完）Win；Playing →（倒计时归零，立即）Fail / Timeout；Playing →（静止时无车可用）Fail / Deadlock；Fail →（看广告复活，每关 2 次共用：超时 +30 s，死局 +1 名额；或死局时用道具解围）Playing。

**水果**：格子有水果且 `tick ≥ readyTick` 才可收集；补位移入的水果在自己的移动结束（`readyTick`）前不可收集。

**界面**：`Overlay` None / Pause / Levels / PropInfo；暂停、道具说明、广告弹窗打开时逻辑时钟停止（倒计时也停）。

## 4. 扩展点

| 扩展点 | 接口 / 文件 | 用法 |
|---|---|---|
| 平台接入（广告、库存、埋点、偏好） | `IGameHost`（`core/controller/IGameHost.h`） | 换平台只实现这一个接口；桌面版是 `app/FakeGameHost.h` |
| 新道具 | `IPropHandler`（`core/controller/PropHandlers.h`）+ 一种 `CommandType` | 完整示例见 [EXTENSION_EXAMPLE.md](EXTENSION_EXAMPLE.md)（彩虹炸弹） |
| 声音、埋点、教学等旁路功能 | `EventBus::subscribe`、`GameScene::onEvent / onUi` | 只订阅，不改规则；`AudioView` 就是这样接入的 |
| 关卡 | `assets/levels/<id>.json`（环配色、补给池、停车场旋钮、时限）+ `farm_sim --bake-lot` | 不改代码；`farm_sim` 给出失败率和有解证明 |
| 布局 | `assets/layout.json` | 所有尺寸只写在这里，`tests/test_layout.cpp`、`test_routes.cpp` 校验 |
| 易变算法 | `planRefill`（纯函数）、`ParkingGenerator`、`RouteNetwork`、`buildSupply` | 各自独立、可单测；换算法不动 `RuleEngine` |
| 另一种布局（矩形模式） | `board/` 与 `parking/` 两个半区互不依赖 | 上半区可换成矩形格子，下半区和名额规则复用 |

## 5. 主流程追踪：从点车到对局结束

行号对应本次提交（`file:line` 是函数或分支的起始行）。

| # | 发生了什么 | 文件 · 函数（行号） |
|---|---|---|
| 1 | 玩家按下停车场里的一辆车 | `view/GameScene.cpp:487` `GameScene::pointer` → `view/VehicleView.cpp:234` `VehicleView::hit`（命中检测） |
| 2 | 生成指令并记录 | `core/controller/GameController.cpp:54` `GameController::tapVehicle` → `:48` `submit`（`Command{tick, TapLotCar, id}`，写入回放） |
| 3 | 下一个逻辑 tick 应用指令 | `core/game/RuleEngine.cpp:685` `RuleEngine::step` → `:235` `apply`，`:252` `case TapLotCar`：出口无遮挡且有名额 → `core/game/SlotManager.cpp:27` `SlotManager::reserve`（预占名额、绑定候车位）、`startRoute(LotExit)`、`setState(ToEntrance)`；被挡 → `RuleEngine.cpp:653` `bumpBlocked`（撞一下弹回）；名额满 → `SlotsFull` 事件 |
| 4 | 场外行驶与通行 | `RuleEngine.cpp:497` `moveRoutes`：车身检查 `:440` `bodyBlocked`、冲突区预约 `:164` `zonesOn`、汇入空档 `:474` `mergeGapFree` |
| 5 | 环形段行驶与收集 | `RuleEngine.cpp:379` `moveTrack`：越过内圈格子的 `contactS` 时记 `Contact{精确时刻}`（`:415`）；`:591` `resolveContacts` 按 `:585` `orderContacts` 的顺序结算（时刻、再 vehicleId），同色、已就绪、有容量才收（`FruitCollected` 事件） |
| 6 | 驶离环形段 → 补位 | `RuleEngine.cpp:606` `refillIfNeeded` → `core/board/RefillPlanner.cpp:21` `planRefill`（纯函数）→ `:191` `commitRefill`（整批校验后原子替换），`RefillCommitted` 事件；`view/BoardView.cpp:37` `BoardView::onRefill` 按依赖顺序播放 |
| 7 | 分流点 | `RuleEngine.cpp:424` 满载 → `Leaving`；`:429` 未满 → `ToSlot` → 停进候车位 `Parked` |
| 8 | 离场释放名额 | `RuleEngine.cpp:432` `Leaving` 且车尾完全出屏（`core/game/World.cpp:98` 算出的 `goneS`）→ `Gone` → `RuleEngine.cpp:371` `release`（断言只允许 Gone / Stashed）→ `SlotManager.cpp:39` `SlotManager::release`（幂等） |
| 9 | 时限与胜负 | `RuleEngine.cpp:709` 倒计时最后 10 秒每秒 `TimerTick` → `:665` `evaluateOutcome`：收完 → Win；归零 → Fail / Timeout；静止且无车可用 → Fail / Deadlock |
| 10 | 通知表现层 | `core/controller/GameController.cpp:93` `publishEvents` → `EventBus` → `VehicleView / FxView / HudView`、`view/AudioView.cpp:132` `AudioView::onGame`（结算面板、星级、音效） |
| 11 | 复活或重试 | 失败面板 → `GameController.cpp:79` `requestRevive` → `IGameHost::requestRevive`（模拟广告）→ `Command Revive` → `RuleEngine.cpp:290` `case Revive`（+30 s 或 +1 名额）→ 回到 Playing |

## 6. 一测评分要点对照表

| 机制 | 实现位置 | 测试 |
|---|---|---|
| Leaving 状态：满载车开出屏幕前一直占名额 | `RuleEngine::moveTrack`（分流点 → `Leaving`，`goneS` 处 → `Gone`）；`World::goneS` 按车长算"完全出屏" | `Quota: taken at dispatch, kept while Leaving, released exactly once when Gone` |
| 名额释放幂等 | `SlotManager::release`（重复释放无效果）；`RuleEngine::release` 的 `FARM_ASSERT`（只允许 Gone / Stashed） | `SlotManager: reserve binds a stall, release is idempotent, capacity limits`；上一条 |
| 补位是事务（plan / commit） | `core/board/RefillPlanner.cpp`：`planRefill`（纯函数，虚拟占用表）、`validateRefill`、`commitRefill`（副本上落地再替换，补给池同一事务） | `Refill: plan is pure, cascades outward, commit is atomic, playback follows dependencies`；`Supply (D39): plan is pure; …`；`Supply (D39): an invalid plan changes nothing, the pool included; …` |
| 补位按依赖顺序播放 | `RefillMove::dependsOn / order / startTick`（腾空目标格的那一步先开始）；`BoardView::onRefill` 按 `startTick` 播放 | 上一条；`Refill (D14): every move keeps its radial index, on random boards` |
| 多车按精确接触时刻仲裁 | `RuleEngine::moveTrack` 记录 `Contact::time`（弧长换算的小数时刻）；`resolveContacts` 先按时刻、再按 vehicleId。如实说明：单车道的最小车距大于每 tick 位移，同一格同一 tick 两车接触在几何上不会发生，这条仲裁是防御性设计 | `resolveContacts: one column, two cars in one tick - …`（直接构造接触列表）；`Contacts in the same tick: …`（排序函数；引擎里前车先收、后车碰不到）；`A full car never collects` |
| 规则不依赖动画回调 | 所有影响规则的时间（行驶、接触、`readyTick`、离场、倒计时）都在 `RuleEngine::step` 内按 tick 推进；`EventBus` 只通知 | `readyTick: a refilled fruit is not collectable until its move has finished`；`Controller: fixed 60 Hz steps independent of frame time; …`；ctest `speed_x1_x2_identical_L1/L2/L3`、`render_twice_identical`、`render_matches_recording_L1` |

一测加分清单的对应：

| 加分项 | 实现 | 测试 / 证据 |
|---|---|---|
| 宿主接入 | `IGameHost` + `FakeGameHost`（广告弹窗、库存、偏好） | `Props via ads (D31): …` |
| 动画与美术调度 | 表现层按 `renderTick` 插值（`view/Interp.h`），8 方向贴图 + 残余角旋转（`view/SpriteDir.h`） | `interpolate: …`、`pickSpriteDir: …` |
| 易变算法隔离 | `planRefill`、`ParkingGenerator`、`RouteNetwork`、`buildSupply` 独立于 `RuleEngine` | `Refill …`、`Baked lots == regenerated lots`、`Lot exit routes …` |
| 暂停与恢复 | `GameScene::update`：暂停菜单、道具说明、看广告弹窗打开时不累计时间、不调用 `GameController::stepOnce`，逻辑 tick（含倒计时）停住；所有游戏动画都是逻辑时钟的函数，一起冻结，菜单动画走墙钟 | ctest `pause_freezes_game`（走真实的 `GameScene` 路径：第 600 tick 点暂停按钮，到第 900 帧逻辑 tick 仍是 600） |
| 上下区域可独立复用 | `core/board/` 与 `core/parking/` 互不 include，只在 `RuleEngine` 里组合 | ctest `core_has_no_engine_includes`（`tools/check_core_deps.sh` 同时检查两个目录互不 include）；模块依赖见上图 |
| 存档读档 | `saveSnapshot / loadSnapshot`，读档后继续 = 不存档 | `Snapshot: save mid-game (cars driving, refill in flight), load, continue == never saved`；ctest `save_state_L1`、`load_state_continues_L1`、`loaded_game_recording_replays_L1` |

## 7. 运行模式（同一套代码）

| 模式 | 命令 | 用途 |
|---|---|---|
| 交互 | `./build/app/farm2` | 正常游玩 |
| 离线回放 / 截图 | `--replay FILE --shot TICK:out.png`、`--via-taps`、`--expect win` | ctest 通过真实点击路径回放 |
| 无界面模拟 | `./build/tools/farm_sim …` | 策略失败率、求解器、停车场烘焙 |
| 录制 → 渲染 | `--record-input take.json`，`--render take.json out.mp4` | 视频素材（见 README） |

# Farm 二测 · 扩展示例：新增道具"彩虹炸弹"

题面要求："至少说明新增一种道具需要改哪些文件、类或模块。" 本文以一个新道具为例，写出要改的真实文件路径、类和函数，以及要加的测试。模块关系见 [ARCHITECTURE.md](ARCHITECTURE.md) 第 1、4 节。

## 1. 道具设计

**彩虹炸弹**：选中候车位上停着的一辆车，最内圈所有与它同色、已就绪的水果立即飞进这辆车，直到装满（不足就装完为止）；然后照常补位，这辆车自动重新发车、离场。

规则上的约束（保持现有规则自洽）：

- **只能对停着的车（`Parked`）使用**，且它的颜色必须在当前最内圈（否则按钮置灰，与抓钩、飞碟的"无目标"处理相同）。
- 水果仍然进同色的车，**每种颜色的容量总和 = 水果总数**这条不变（[RULES.md](RULES.md) 第 3 节），不会出现收不完的水果。
- 收集仍然发生在逻辑 tick 内：在 `RuleEngine::apply` 里一次结算，每个水果发一条 `FruitCollected` 事件，表现层沿用现有的"水果飞进车"动画，不需要新的规则回调。
- 名额不变：车还占着原来的名额，满载后按 Leaving → Gone 正常释放。
- 死局后使用视为"用道具解围"（D23）；超时失败不能用道具（D40），与现有道具一致。

## 2. 要改的文件

### core（规则层，纯 C++）

| 文件 | 类 / 函数 | 改动 |
|---|---|---|
| `core/controller/IGameHost.h` | `enum class PropType`、`kPropTypeCount` | 加 `Rainbow`，数量 3 → 4（宿主的库存、看广告接口自动覆盖新道具） |
| `core/controller/GameController.cpp` | `nameOf(PropType)`、构造函数里的 `props_` | 加 `"rainbow"`；注册 `props_[Rainbow] = std::make_unique<RainbowProp>()` |
| `core/controller/PropHandlers.h` | 新类 `RainbowProp : IPropHandler` | `type()` 返回 `Rainbow`；`needsTarget()` 为 true；`canUse()`：目标是 `Parked` 且颜色在最内圈（`RuleEngine::parkedUseful()` 已经给出这组车）；`command()` 返回 `{tick, CommandType::PropRainbow, target}` |
| `core/game/GameTypes.h` | `enum class CommandType` | 加 `PropRainbow`；`EventType::PropUsed` 的注释补上 `3 = rainbow` |
| `core/game/World.cpp` | `nameOf(CommandType)` | 加 `"PropRainbow"`（回放 JSON 用名字存指令） |
| `core/game/Snapshot.cpp` | 指令名解析循环（`for (... i <= PropShuffle ...)`） | 上界改为 `PropRainbow`，否则含新道具的回放读不回来 |
| `core/game/RuleEngine.cpp` | `RuleEngine::apply` 新增 `case CommandType::PropRainbow` | 校验 `propOk`、目标是 `Parked`；发 `PropUsed`（a = 3）；遍历最内圈同色、已就绪的格子：`BoardModel::take`、车的 `load` + 1，每个发 `FruitCollected`（接触时刻取当前 tick）；装满或取完后：`refillIfNeeded()`，若已满则 `startRoute(StallToMerge)` + `setState(ToEntrance)`（与点击停着的车相同的发车路径）；`++m_.stats.propsUsed`；`rescue()` |

`RuleEngine` 的其余部分（行驶、仲裁、名额、胜负）不用改：收走的水果走的是同一套补位事务和胜负判定。

### view（表现层）

| 文件 | 类 / 函数 | 改动 |
|---|---|---|
| `assets/layout.json` | `props` 节 | 道具栏从 3 个按钮变 4 个：`pitch` 330 → 约 250，按钮宽度相应缩小（`tests/test_layout.cpp` 会校验不压停车场） |
| `view/HudView.h/.cpp` | `propRect`（按 `i - 1` 居中 → 按数量居中）、`drawProps(const std::array<PropUi, 3>&, …)`、`drawPropIcon`、`drawPropDemo`、`names[3]` / `keys[3]` 数组 | 数组长度改为 `kPropTypeCount`，加彩虹炸弹的图标和说明面板里的循环示意 |
| `view/GameScene.cpp` | `Impl::propStates()`（`std::array<PropUi, 3>`，其中 `for (int i = 0; i < 3; ++i)`）、`GameScene::tap` 和 `GameScene::pointer` 里命中道具按钮的两处 `for (int i = 0; i < 3; ++i)` | 3 改为 `kPropTypeCount`（否则第 4 个按钮点不到） |
| `view/GameScene.cpp` | `GameScene::draw` 里选目标时的提示横幅：`d.hud->drawBanner(d.ctx->str(d.select == 0 ? "prop_hint_ufo" : "prop_hint_claw") …, d.select == 0 ? "ui/icon_ufo.png" : "ui/icon_claw.png")` | 二选一改成按道具查表：彩虹炸弹用 `prop_hint_rainbow`（"选择候车位上的一辆车，同色水果会全部飞进它"）和 `ui/prop_rainbow.png` |
| `view/GameScene.cpp` | `Impl::onPropTap` 的"无目标"提示 | 无目标时提示 `prop_no_target_rainbow` |
| `view/FxView.cpp` | `onEvent` | 不用改：每个 `FruitCollected` 已经会播放"水果飞进车"；可选加一个彩虹光圈（`PropUsed` a = 3） |
| `view/AudioView.cpp` | `soundFor`（`PropUsed`） | `a == 3` → `"prop_rainbow"` |
| `assets/i18n/strings_zh.json` | `props.rainbow`、`prop_desc.rainbow`、`prop_hint_rainbow`、`prop_no_target_rainbow` | 名称、说明、提示文案；新字要跑 `python3 tools/subset_font.py` 重新子集化字体 |
| `assets_raw/icons/` → `assets/ui/prop_rainbow.png` | `tools/process_assets.py` | 新图标（AI 生图），在 `docs/AI_USAGE.md`"资源说明"登记生成工具与提示词 |
| `assets_raw/audio/` → `assets/audio/prop_rainbow.ogg` | `tools/process_audio.py` 的 `SOUNDS` 表、`assets/audio/audio.json` | 从已有的 Kenney CC0 包挑一个音效，登记来源 |

### app（宿主模拟）

| 文件 | 改动 |
|---|---|
| `app/FakeGameHost.h` | `stock_` 的初始化 `{0, 0, 0}` → 4 个 0（数组长度已是 `kPropTypeCount`） |

## 3. 要加的测试

| 测试 | 文件 | 验证什么 |
|---|---|---|
| `Props: rainbow fills a parked car with the inner ring's fruits of its color` | `tests/test_controller.cpp` | 对停着的车使用后：车的装载量 = min(容量, 最内圈同色就绪水果数)；这些格子变空并生成补位；车自动发车，满载后 Leaving → Gone，名额只释放一次 |
| `Props: rainbow refuses a car whose color is not on the inner ring / a lot car` | `tests/test_controller.cpp` | `canUse` 为 false，强行提交的指令被规则拒绝（`NotWaiting`），库存不减 |
| `Props: rainbow keeps capacity == fruits per color and the game winnable` | `tests/test_controller.cpp` | 用完后用 `RuleEngine` 跑到底（或 `farm_sim` 的求解器）仍能获胜 |
| `Sound events (D44): each prop is announced once, …`（扩充） | `tests/test_sound_events.cpp` | 彩虹炸弹的 `PropUsed`（a = 3）先于它引起的 `FruitCollected` |
| `Stats: …`（扩充） | `tests/test_stats.cpp` | `propsUsed` 计数、存档读档、回放一致 |
| `Replay: …`（扩充） | `tests/test_snapshot.cpp` | 含 `PropRainbow` 的回放写成 JSON 再读回，状态哈希相同 |
| `Props via ads (D31): …`（扩充） | `tests/test_controller.cpp` | 库存 0 时看广告得 1 个 |
| 道具栏布局 | `tests/test_layout.cpp` | 4 个按钮及其点击区不重叠、不压停车场（底边 1748） |
| ctest `sound_check_*` | `CMakeLists.txt`（已有） | `prop_rainbow.ogg` 能解码、事件有对应音效 |

## 4. 不需要改的地方

- `SlotManager`、`RefillPlanner`、`RouteNetwork`、停车场生成器：彩虹炸弹只复用它们。
- `EventBus` 与所有订阅者的接口：新道具只是多一种事件参数。
- 存档格式版本：道具库存在宿主里，对局里只多了一种指令和计数，`saveSnapshot` 不变。
- `farm_sim` 的难度口径：难度测量不使用道具（D18），不受影响。

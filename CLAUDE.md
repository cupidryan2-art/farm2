# CLAUDE.md — Farm 二测协作规则

本文件是本项目里 Claude Code 必须遵守的规则，交付时随源码一起提交。完整的需求和分阶段计划见 `FARM2_PLAN.md`。

## 项目概况
- Farm 二测：环形轨道模式 demo。C++17 + raylib 5.5，CMake 构建，macOS 开发。
- 逻辑分辨率 1080×1920 竖屏，默认窗口 540×960；逻辑固定 60 tick/s，表现层插值。
- 目录：`core/`（纯 C++ 玩法核心）、`view/`（raylib 表现层）、`app/`（入口与宿主模拟）、`tools/`（离线工具）、`tests/`（doctest）、`assets/`（处理后的资源与配置）、`docs/`。

## 硬性规则
1. **core 禁止 include raylib**，也不得依赖任何引擎或平台头文件，只用 C++17 标准库。
   - CMake 层面：`farm_core` 目标拿不到 raylib 的头文件路径。
   - 检查脚本 `tools/check_core_deps.sh` 已接入 ctest，违反即测试失败。
2. **题面是基线。** 题面已有的规则不得改写；圆形模式按题面"车辆经过时收集"（沿途扫掠）实现。所有补全规则在 `docs/RULES.md` 中写明"题面未定义，我的设定是……及理由"。`FARM2_PLAN.md` 第 1.2 节也没覆盖的规则，先问用户并给出建议方案。
3. **规则不依赖动画回调。** 所有影响规则的时间（行驶、接触、readyTick、离场）都在逻辑 tick 内推进；表现层只做插值和播放，EventBus 只通知、不阻塞规则。
4. **名额释放**只在车辆逻辑状态 Leaving → Gone 时发生，释放幂等并有断言保护。
5. **补位是事务**：plan 为纯函数（不消耗任何状态），整批校验后一次 commit；失败不得部分落地。播放顺序由目标格依赖决定。
6. **多车仲裁**按精确接触时刻排序，时刻相同再按 vehicleId。
7. **确定性**：随机数只用 `core/common/Rng`（自实现区间映射）；不用 `std::uniform_*_distribution`、不读系统时间。
8. **结论要有验证**：用单元测试、`farm_sim` 无界面模拟或截图证明；文档只写已经实现并验证过的内容，未完成项写进 `docs/SELF_REVIEW.md`。
9. **不留调试绘制**：调试内容只出现在 F1 调试面板中。
10. 所有占位资源、AI 生成资源和第三方资源（含授权）都记录在 `docs/AI_USAGE.md` 的"资源说明"中。
11. **布局已锁定**（2026-11-29，车辆比例 0.90 版本，见 `assets/layout.json` 与 FARM2_PLAN.md 第 3.0 节）：之后不再调整布局。只有在出现**视觉穿帮**或**路线走不通**（测试失败、车辆重叠、路线压到水果或停着的车）时才允许改动，并且必须先向用户说明原因和改动范围、得到确认后再改。

## 布局规范（摘要，完整内容见 FARM2_PLAN.md 第 3.0 节）
- 所有布局尺寸只写在 `assets/layout.json`，代码里不写死；`tests/test_layout.cpp`、`tests/test_routes.cpp` 校验这些数值。
- 竖屏从上到下：
  - HUD 安全区；
  - 收集区：Ω 圆环外沿直径 ≈ 屏宽 50%，水果每圈约 18 个，"x/5 +" 牌子在岛上并绑定名额状态，路面有淡色方向箭头；
  - 候车区：两腿下方的平台，每个车位两条淡色标线，车停在中间，车头朝上偏左 8°（D17，2026-11-29 由 20° 改为 8°，整排下移 3 px）；
  - 单向车道；
  - 停车场：铺满屏宽，22×8 个半格；
  - 道具栏：贴近屏幕底部。
- 汇入点在左腿约 15% 屏宽处，分流点在右腿约 85% 处：
  - 满载车沿右腿开出屏幕，完全出屏才算 Gone；
  - 未满车在分流点转入平台；
  - 场外路线由 core 的 `RouteNetwork` 生成，测试保证不穿水果、不碰候车位和停车场的车。
- 车辆：每种车型全场一个缩放值（轨道上车宽 ≈ 路宽 71%）。停车场：车只朝上、左、右；车宽 1 格，车长 小 1.5 / 中 2 / 大 2.5 格；容量 小 2 / 中 3 / 大 4；用"密铺 + 依赖图无环"生成，并由 farm_sim 校验有解。
- 难度旋钮：停车场依赖链深度、急需颜色的埋深。配色：L1 每圈单色，L2 每圈 2–3 段。
- 调试线只在 F1 调试面板中显示，默认关闭。

## 工作流程
- 每个 Phase 结束：跑全部测试 → 按 `FARM2_PLAN.md` 的验收清单逐条自检 → 停下来向用户汇报（做了什么、命令输出或截图、发现的问题）→ 用户确认后提交并推送到 GitHub 私有仓库 `farm2`。
- 原始资料 `ref/`、`assets_raw/` 不进仓库；`assets/` 由 `tools/process_assets.py` 生成并提交。
- **切换会话**：只有在以下两种情况之一发生时，才先更新 `docs/PROGRESS.md`（写清已完成、进行中、下一步）并提交，再提醒用户切换会话：
  1. 上下文使用超过 60%；
  2. 本会话已经发生过自动压缩（上下文被摘要）。
  其他情况一律不主动建议切换会话，也不因为"会话看起来很长"而停下工作。

## 决策记录（docs/DECISIONS.md，长期要求）
- 出现以下任一情况，就在 `docs/DECISIONS.md` 追加一条，格式与现有条目一致（来源、问题、备选、决定、理由、提出者、状态）：
  - 用户试玩或评审时提出问题；
  - 发现约束、需要用户在方案之间做选择；
  - 规则、布局、架构有任何改动。
- "提出者"如实区分"我"（用户）和"AI"，不得把 AI 的提议写成用户的，也不得反过来。
- 实现并验证后，把状态从 ⏳ 改为 ✅，并写上对应的测试名或提交号。
- 最终交付时，DECISIONS.md 要被 ARCHITECTURE.md 的"关键设计决策"一节、SELF_REVIEW.md、AI_USAGE.md 的"人工复核方式"引用。

## 常用命令
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/app/farm2                       # 运行
./build/app/farm2 --screenshot out.png  # 渲染若干帧后截图并退出
python3 tools/process_assets.py         # assets_raw → assets
python3 tools/extract_route.py          # 路线.png → assets/route_centerline.json + 叠加图
python3 tools/subset_font.py            # 子集化中文字体
```

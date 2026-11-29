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

## 布局规范（摘要，完整内容见 FARM2_PLAN.md 第 3.0 节）
- 所有布局尺寸只写在 `assets/layout.json`，代码里不写死；`tests/test_layout.cpp` 校验这些数值。
- 竖屏从上到下：
  - HUD 安全区：任何内容不高于 `safeBottom`。
  - 收集区：Ω 圆环外沿直径 ≈ 屏宽 50%；水果每圈约 18 个，间隙 ≤ 5%，外圈大内圈小，不压道路，与轨道上的车有可见间隙；"2/5 +" 牌子在圆环内的岛上。
  - 候车区：两腿下方的米色平台，只画淡色停车标线，车斜停、车头朝左腿方向。
  - 停车场：铺满屏宽，20×9 个半格，空位只能是细缝。
  - 道具栏：贴近屏幕底部。
- 名额只通过 "2/5 +" 牌子显示和扩容，不画车位框。
- 停车场：车只朝上、左、右；车宽 1 格，车长 小 1.5 / 中 2 / 大 2.5 格；容量 小 2 / 中 3 / 大 4，每色容量总和 = 该色水果数。用"密铺 + 依赖图无环"生成，等价于倒序构造；之后再用 farm_sim 校验有解。
- 难度靠两个旋钮：停车场依赖链深度、急需颜色被埋的深度。配色：L1 每圈单色，L2 每圈 2–3 段，L3 更碎并带少量混色。
- 车辆显示：每种车型全场一个缩放值；停车场里不显示数字；剩余容量用车尾旁的小圆牌显示；收到的水果单列叠放在车顶。
- 调试线（中心线、拟合圆、路径等）只在 F1 调试面板中显示，默认关闭。

## 工作流程
- 每个 Phase 结束：跑全部测试 → 按 `FARM2_PLAN.md` 的验收清单逐条自检 → 停下来向用户汇报（做了什么、命令输出或截图、发现的问题）→ 用户确认后提交并推送到 GitHub 私有仓库 `farm2`。
- 原始资料 `ref/`、`assets_raw/` 不进仓库；`assets/` 由 `tools/process_assets.py` 生成并提交。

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

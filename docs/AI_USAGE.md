# AI 使用说明（随开发逐阶段更新）

> 本文件目前只记录 Phase 0 的内容，后续每个 Phase 结束时补充。

## 1. AI 参与的环节
| 阶段 | AI（Claude Code）做了什么 | 人工复核方式 |
|---|---|---|
| Phase 0 | 阅读需求与一测答卷，起草 Phase 0 执行计划 | 计划经本人确认后才开始执行 |
| Phase 0 | 编写 CMake 工程、`core/common`（Types / Vec2f / Assert / Rng）、`core/board/TrackPath`、view 基础设施、Phase 0 演示场景 | 一次通过的 clean build；ctest 全部通过；阅读代码 |
| Phase 0 | 编写资源处理脚本 `tools/process_assets.py`、`tools/subset_font.py`、`tools/extract_route.py` | 目视检查叠加图 `docs/images/route_overlay.png` 与运行截图 |
| Phase 0 | 目视识别 9 张编号水果图对应的水果种类（见第 2 节） | 本人核对 |

## 2. 资源说明
### 2.1 题目提供的资源（`assets_raw/`，处理后放在 `assets/`）
- **水果**：`水果资源_1…9.png` 没有名称，按图像内容对应为：1 桃子、2 李子、3 火龙果、4 柠檬、5 蓝莓、6 橙子、7 西瓜、8 草莓、9 青苹果。重命名为 `fruits/fruit_<英文名>.png`。
- **车辆**：240 张 `Gameitems_盒子_{小|中|大}_{8 方向}_{10 色}.png`，重命名为 `cars/car_{s|m|l}_{方向}_{颜色}.png`，图片内容未做任何修改。
- **轨道**：`路线.png` 原样使用，存为 `track/route.png`。中心线由 `tools/extract_route.py` 从图中提取，保存为 `route_centerline.json`。
- **数字字体**：BMFont `fnt_bian`（车身数字）和 `btn_prop_num`（HUD 文本，如 "2/5"）。`fnt_bian.fnt` 头部声明的字符数（13）与实际字符（12）不一致，处理脚本只把这个计数改成实际值，字形数据没有改动。

### 2.2 第三方资源
- **中文字体**：Noto Sans CJK SC Bold（SIL Open Font License 1.1，© Adobe / Google），取自本机已安装的字体文件，没有另外下载。用 fontTools 只保留界面用到的 226 个字符，输出为 `assets/fonts/ui_zh.otf`，字体内的版权与授权信息保留不删。
  - 待办（Phase 4）：在仓库中附上 OFL 1.1 全文。
- **代码依赖**（CMake FetchContent 在构建时拉取，不提交进仓库）：raylib 5.5（zlib）、nlohmann/json 3.11.3（MIT）、doctest 2.4.11（MIT）。

### 2.3 程序绘制 / 占位资源
- Phase 0 演示场景里的背景渐变、"2/5 +" 牌子都由代码绘制（圆角矩形），属于临时效果，Phase 2 会重做。
- 尚未使用任何 AI 生成的图片。

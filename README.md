# Farm 2 · 环形轨道模式 demo

C++17 + raylib 5.5，CMake 构建。纯 C++ 玩法核心（`core/`，不依赖引擎）+ raylib 表现层（`view/`）+ 宿主模拟（`app/`）。
完整的规则说明见 `docs/RULES.md`，设计决策见 `docs/DECISIONS.md`。

> 本 README 在 Phase 4 第 6 步会补全（操作说明、目录导览等）；目前写明构建、运行和网页版。

## 桌面版（macOS）

环境：CMake ≥ 3.20、Apple Clang（Xcode 命令行工具）、Python 3（资源工具）。依赖（raylib 5.5、nlohmann/json 3.11.3、doctest 2.4.11）在第一次配置时自动下载。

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

按键：P 暂停，S / L 存档 / 读档，R 重开，F1 调试面板。

## 网页版（WebAssembly）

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

### 3. 上传 itch.io

（待本地试玩确认后补充。）

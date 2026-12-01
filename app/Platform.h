#pragma once
// What differs between the desktop app and the web build (Emscripten, PLATFORM_WEB). App layer
// only: core and view do not know which platform they run on.
//  - storage: the quick save lives in a file on desktop and in the browser's localStorage on the
//    web (the page's files are gone after a reload);
//  - window: on the web the canvas follows the browser window (portrait or landscape, the
//    viewport letterboxes the 1080x1920 canvas);
//  - pointer: mouse, or the first touch on phones;
//  - audio: browsers only allow audio after a user gesture, so the audio device is opened on
//    the first press (desktop: at start).
#include <raylib.h>

#include <cstdio>
#include <algorithm>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>

#ifndef __EMSCRIPTEN__
#define GLFW_INCLUDE_NONE  // raylib's own GLFW (desktop): only for the click latch below
#include <GLFW/glfw3.h>
#endif
#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#include <emscripten/em_js.h>
#include <emscripten/html5.h>
EM_JS_DEPS(farm2_platform, "$UTF8ToString,$stringToUTF8,$lengthBytesUTF8,malloc");
// clang-format off
EM_JS(void, farm2_storage_set, (const char* key, const char* value), {
    try { localStorage.setItem(UTF8ToString(key), UTF8ToString(value)); } catch (e) {}
});
EM_JS(char*, farm2_storage_get, (const char* key), {
    var v = null;
    try { v = localStorage.getItem(UTF8ToString(key)); } catch (e) {}
    if (v === null) return 0;
    var n = lengthBytesUTF8(v) + 1, p = _malloc(n);
    stringToUTF8(v, p, n);
    return p;
});
// The visible area (D34): window.visualViewport excludes the mobile browser's address and tool
// bars (100vh / innerHeight may not), with the safe-area insets (notch, home indicator) read
// from env(safe-area-inset-*) through a hidden probe element. out[0..9] = canvas pixel width,
// height (CSS x min(devicePixelRatio, 3)), CSS width, height, CSS left, top, then the insets
// left, top, right, bottom in canvas pixels.
EM_JS(void, farm2_viewport_metrics, (int* out), {
    var vv = window.visualViewport;
    var cssW = vv ? vv.width : window.innerWidth, cssH = vv ? vv.height : window.innerHeight;
    var left = vv ? vv.offsetLeft : 0, top = vv ? vv.offsetTop : 0;
    var dpr = Math.min(window.devicePixelRatio || 1, 3);
    var probe = Module.farm2SafeProbe;
    if (!probe) {
        probe = document.createElement('div');
        probe.style.cssText = 'position:fixed;left:0;top:0;width:0;height:0;visibility:hidden;pointer-events:none;' +
            'padding:env(safe-area-inset-top) env(safe-area-inset-right) env(safe-area-inset-bottom) env(safe-area-inset-left)';
        document.body.appendChild(probe);
        Module.farm2SafeProbe = probe;
    }
    var cs = getComputedStyle(probe);
    var v = [Math.round(cssW * dpr), Math.round(cssH * dpr), Math.round(cssW), Math.round(cssH), Math.round(left), Math.round(top),
             Math.round(parseFloat(cs.paddingLeft) * dpr || 0), Math.round(parseFloat(cs.paddingTop) * dpr || 0),
             Math.round(parseFloat(cs.paddingRight) * dpr || 0), Math.round(parseFloat(cs.paddingBottom) * dpr || 0)];
    for (var i = 0; i < 10; i++) HEAP32[(out >> 2) + i] = v[i];
});
EM_JS(void, farm2_place_canvas, (int left, int top), {
    var c = Module.canvas;
    c.style.left = left + 'px';
    c.style.top = top + 'px';
});
// Pointer (web): tracked here with Pointer Events (mouse, touch and pen alike) instead of
// raylib's web touch state, which can keep a lifted finger "down" until the next touch.
// Positions are in canvas pixels. A press shorter than one frame (fast tap, slow phone) is
// latched until the next frame reads it.
EM_JS(void, farm2_install_pointer, (), {
    var c = Module.canvas, st = { down: false, pressed: false, x: -1, y: -1, id: -1 };
    Module.farm2Ptr = st;
    function at(e) {
        var r = c.getBoundingClientRect();
        st.x = (e.clientX - r.left) * c.width / r.width;
        st.y = (e.clientY - r.top) * c.height / r.height;
    }
    c.addEventListener('pointerdown', function (e) {
        if (st.down && e.pointerId !== st.id) return;  // a second finger is ignored
        st.id = e.pointerId; st.down = true; st.pressed = true; at(e);
        try { c.setPointerCapture(e.pointerId); } catch (err) {}
        e.preventDefault();
    });
    c.addEventListener('pointermove', function (e) { if (!st.down || e.pointerId === st.id) at(e); });
    function up(e) { if (e.pointerId !== st.id) return; at(e); st.down = false; st.id = -1; }
    c.addEventListener('pointerup', up);
    c.addEventListener('pointercancel', up);
});
// bit 0: down now; bit 1: pressed since the last call (cleared)
EM_JS(int, farm2_read_pointer, (float* xy), {
    var st = Module.farm2Ptr;
    if (!st) return 0;
    HEAPF32[xy >> 2] = st.x;
    HEAPF32[(xy >> 2) + 1] = st.y;
    var f = (st.down ? 1 : 0) | (st.pressed ? 2 : 0);
    st.pressed = false;
    return f;
});
// clang-format on
#endif

namespace farm::app {

inline bool isWeb() {
#ifdef __EMSCRIPTEN__
    return true;
#else
    return false;
#endif
}

// key: a file path on desktop, a localStorage key on the web
inline bool storageWrite(const std::string& key, const std::string& text) {
#ifdef __EMSCRIPTEN__
    farm2_storage_set(("farm2:" + key).c_str(), text.c_str());
    return true;
#else
    std::ofstream out(key);
    out << text;
    return static_cast<bool>(out);
#endif
}

inline std::optional<std::string> storageRead(const std::string& key) {
#ifdef __EMSCRIPTEN__
    char* p = farm2_storage_get(("farm2:" + key).c_str());
    if (!p) return std::nullopt;
    std::string s(p);
    free(p);
    return s;
#else
    std::ifstream in(key);
    if (!in) return std::nullopt;
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
#endif
}

// Web: the canvas covers the visible area at the device's pixel density (call once per frame;
// polling also catches resize, visualViewport resize and orientation changes). Three sizes are
// kept equal, or the GL viewport ends up smaller than the canvas: the canvas's pixel size
// (emscripten_set_canvas_element_size), raylib's screen size (SetWindowSize: its window-size
// callback also resets the render size and the GL viewport) -- and the CSS size stays the
// visible area (emscripten_set_element_css_size). Pointer positions are measured in canvas
// pixels (farm2_install_pointer), so they match GetScreenWidth/Height directly.
// Returns the safe-area insets in canvas pixels (left, top, right, bottom).
struct Insets {
    float l = 0, t = 0, r = 0, b = 0;
};
inline Insets fitWindow() {
#ifdef __EMSCRIPTEN__
    int m[10];
    farm2_viewport_metrics(m);
    static int last[6] = {0, 0, 0, 0, -1, -1};
    if (m[0] > 0 && m[1] > 0 &&
        (m[0] != last[0] || m[1] != last[1] || m[2] != last[2] || m[3] != last[3] || m[4] != last[4] || m[5] != last[5] ||
         m[0] != GetScreenWidth() || m[1] != GetScreenHeight())) {
        emscripten_set_canvas_element_size("#canvas", m[0], m[1]);
        SetWindowSize(m[0], m[1]);
        emscripten_set_element_css_size("#canvas", m[2], m[3]);  // after SetWindowSize, which may restyle it
        farm2_place_canvas(m[4], m[5]);
        for (int i = 0; i < 6; ++i) last[i] = m[i];
    }
    return {static_cast<float>(m[6]), static_cast<float>(m[7]), static_cast<float>(m[8]), static_cast<float>(m[9])};
#else
    return {};
#endif
}

// The pointer in screen pixels and whether it is down.
// Desktop: the mouse. Web: Pointer Events (see farm2_install_pointer). On both, a click that
// started and ended between two frames still counts as "down" for one frame: on macOS a trackpad
// tap-to-click can deliver press and release in the same event poll, and raylib's per-frame
// IsMouseButtonDown never sees it (step 5: such taps were missing from an input recording).
#ifndef __EMSCRIPTEN__
inline bool& pressLatch() {
    static bool latched = false;
    return latched;
}
inline GLFWmousebuttonfun& raylibButtonCallback() {
    static GLFWmousebuttonfun f = nullptr;
    return f;
}
inline void latchingButtonCallback(GLFWwindow* w, int button, int action, int mods) {
    if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_PRESS) pressLatch() = true;
    if (raylibButtonCallback()) raylibButtonCallback()(w, button, action, mods);  // raylib keeps working as before
}
#endif
struct Pointer {
    Vector2 pos;
    bool down;
};
#ifndef __EMSCRIPTEN__
// Desktop: macOS shrinks a window that does not fit the screen when it is created (a 960-point
// tall window on a smaller display came out 581 points tall) without raylib being told, so raylib
// kept drawing and mapping the mouse for 960 points: the picture was squeezed and every click
// landed ~40% too high. Right after InitWindow, size the window to fit the monitor's work area
// (keeping 9:16); the resize goes through raylib's own callback, so its screen size, viewport
// and mouse mapping all agree again.
inline void fitWindowToMonitor(int wantW, int wantH) {
    GLFWwindow* win = glfwGetCurrentContext();
    if (!win) return;
    int count = 0;
    GLFWmonitor** monitors = glfwGetMonitors(&count);
    const int cur = GetCurrentMonitor();
    GLFWmonitor* mon = (monitors && cur >= 0 && cur < count) ? monitors[cur] : glfwGetPrimaryMonitor();
    int ax = 0, ay = 0, aw = 0, ah = 0;
    if (mon) glfwGetMonitorWorkarea(mon, &ax, &ay, &aw, &ah);
    if (aw <= 0 || ah <= 0) return;
    const float k = std::min({1.f, static_cast<float>(ah - 64) / static_cast<float>(wantH), static_cast<float>(aw - 32) / static_cast<float>(wantW)});
    const int w = static_cast<int>(static_cast<float>(wantW) * k), h = static_cast<int>(static_cast<float>(wantH) * k);
    int cw = 0, ch = 0;
    glfwGetWindowSize(win, &cw, &ch);
    if (w == cw && h == ch && w == GetScreenWidth() && h == GetScreenHeight()) return;  // already consistent
    SetWindowSize(w, h);
    glfwPollEvents();  // deliver the resize to raylib now
    int fw = 0, fh = 0;
    glfwGetWindowSize(win, &fw, &fh);
    if (fw != GetScreenWidth() || fh != GetScreenHeight()) SetWindowSize(fw, fh);  // what macOS really gave us
    SetWindowPosition(ax + (aw - fw) / 2, ay + std::max(0, (ah - fh) / 2));
}
// step 5 diagnosis: the window in points (GLFW) next to raylib's screen and render sizes
inline std::string windowUnits() {
    int w = 0, h = 0;
    glfwGetWindowSize(glfwGetCurrentContext(), &w, &h);
    int fw = 0, fh = 0;
    glfwGetFramebufferSize(glfwGetCurrentContext(), &fw, &fh);
    int px = 0, py = 0;
    glfwGetWindowPos(glfwGetCurrentContext(), &px, &py);
    double cx = 0, cy = 0;
    glfwGetCursorPos(glfwGetCurrentContext(), &cx, &cy);
    const Vector2 m = GetMousePosition(), dpi = GetWindowScaleDPI();
    char s[256];
    std::snprintf(s, sizeof s, "at %d,%d points %d x %d (framebuffer %d x %d), raylib screen %d x %d, render %d x %d, dpi %.2f; cursor glfw %.0f,%.0f raylib %.0f,%.0f", px, py, w, h, fw, fh,
                  GetScreenWidth(), GetScreenHeight(), GetRenderWidth(), GetRenderHeight(), dpi.x, cx, cy, m.x, m.y);
    return s;
}
#else
inline std::string windowUnits() { return {}; }
#endif
inline void installInput() {
#ifdef __EMSCRIPTEN__
    farm2_install_pointer();
#else
    raylibButtonCallback() = glfwSetMouseButtonCallback(glfwGetCurrentContext(), latchingButtonCallback);
#endif
}
inline Pointer pointer() {
#ifdef __EMSCRIPTEN__
    float xy[2];
    const int f = farm2_read_pointer(xy);
    return {{xy[0], xy[1]}, (f & 1) != 0 || (f & 2) != 0};
#else
    const bool down = IsMouseButtonDown(MOUSE_BUTTON_LEFT) || pressLatch();
    pressLatch() = false;
    return {GetMousePosition(), down};
#endif
}

// Audio needs a user gesture in browsers: open the device on the first press there.
class AudioGate {
public:
    AudioGate() = default;
    AudioGate(const AudioGate&) = delete;
    AudioGate& operator=(const AudioGate&) = delete;
    // The sounds (AudioView, declared after the gate) are unloaded first; then the device closes.
    ~AudioGate() {
        if (opened_ && IsAudioDeviceReady()) CloseAudioDevice();
    }
    void startup() {
        if (!isWeb()) open();
    }
    void onPress() {
        if (!opened_) open();
    }
    bool ready() const { return opened_ && IsAudioDeviceReady(); }

private:
    void open() {
        InitAudioDevice();
        opened_ = true;
    }
    bool opened_ = false;
};

} // namespace farm::app

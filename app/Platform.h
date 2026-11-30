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

#include <fstream>
#include <optional>
#include <sstream>
#include <string>

#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#include <emscripten/em_js.h>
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
EM_JS(int, farm2_browser_width, (), { return window.innerWidth | 0; });
EM_JS(int, farm2_browser_height, (), { return window.innerHeight | 0; });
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

// Web: keep the canvas the size of the browser window (call once per frame).
inline void fitWindow() {
#ifdef __EMSCRIPTEN__
    const int w = farm2_browser_width(), h = farm2_browser_height();
    if (w > 0 && h > 0 && (w != GetScreenWidth() || h != GetScreenHeight())) SetWindowSize(w, h);
#endif
}

// The pointer in screen pixels and whether it is down.
// Desktop: the mouse. Web: Pointer Events (see farm2_install_pointer); a tap that started and
// ended between two frames still counts as "down" for one frame.
struct Pointer {
    Vector2 pos;
    bool down;
};
inline void installInput() {
#ifdef __EMSCRIPTEN__
    farm2_install_pointer();
#endif
}
inline Pointer pointer() {
#ifdef __EMSCRIPTEN__
    float xy[2];
    const int f = farm2_read_pointer(xy);
    return {{xy[0], xy[1]}, (f & 1) != 0 || (f & 2) != 0};
#else
    return {GetMousePosition(), IsMouseButtonDown(MOUSE_BUTTON_LEFT)};
#endif
}

// Audio needs a user gesture in browsers: open the device on the first press there.
class AudioGate {
public:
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

#pragma once
// Fixed logical canvas (1080x1920 portrait) rendered into a texture, then scaled uniformly
// (letterboxed) into the window. All game drawing happens in logical coordinates.
#include <raylib.h>

namespace farm::view {

inline constexpr int kLogicalW = 1080;
inline constexpr int kLogicalH = 1920;

class Viewport {
public:
    Viewport() = default;
    ~Viewport();
    Viewport(const Viewport&) = delete;
    Viewport& operator=(const Viewport&) = delete;

    void init();                       // after InitWindow
    void release();                    // frees the canvas (idempotent); call before CloseWindow
    void beginLogical();               // BeginTextureMode on the logical canvas
    void endLogical();
    void present(Color letterbox);     // draws the canvas scaled into the window (inside BeginDrawing)

    Vector2 screenToLogical(Vector2 screen) const;
    // Screen margins (pixels) the canvas must stay out of: a phone's notch / home indicator
    // (web build, env(safe-area-inset-*)). The 9:16 canvas is fitted and centred inside the rest.
    void setInsets(float left, float top, float right, float bottom) { insets_ = {left, top, right, bottom}; }
    bool exportPng(const char* path, float scale = 1.f) const;  // logical canvas; scale < 1 shrinks (recording)
    const RenderTexture2D& canvas() const { return canvas_; }

private:
    Rectangle destRect() const;
    RenderTexture2D canvas_{};
    Rectangle insets_{0, 0, 0, 0};  // left, top, right, bottom
    bool ready_ = false;
};

} // namespace farm::view

#include "view/Viewport.h"

#include <algorithm>

namespace farm::view {

Viewport::~Viewport() { release(); }

void Viewport::release() {
    if (ready_) UnloadRenderTexture(canvas_);
    ready_ = false;
}

void Viewport::init() {
    canvas_ = LoadRenderTexture(kLogicalW, kLogicalH);
    SetTextureFilter(canvas_.texture, TEXTURE_FILTER_BILINEAR);
    ready_ = true;
}

void Viewport::beginLogical() { BeginTextureMode(canvas_); }
void Viewport::endLogical() { EndTextureMode(); }

Rectangle Viewport::destRect() const {
    // the area left after the safe-area margins; the canvas is fitted and centred in it
    const float x0 = insets_.x, y0 = insets_.y;
    const float sw = std::max(1.f, static_cast<float>(GetScreenWidth()) - insets_.x - insets_.width);
    const float sh = std::max(1.f, static_cast<float>(GetScreenHeight()) - insets_.y - insets_.height);
    const float scale = std::min(sw / kLogicalW, sh / kLogicalH);
    const float w = kLogicalW * scale, h = kLogicalH * scale;
    return {x0 + (sw - w) * 0.5f, y0 + (sh - h) * 0.5f, w, h};
}

void Viewport::present(Color letterbox) {
    ClearBackground(letterbox);
    // Render textures are stored upside down in OpenGL: flip with a negative source height.
    const Rectangle src{0, 0, static_cast<float>(kLogicalW), -static_cast<float>(kLogicalH)};
    DrawTexturePro(canvas_.texture, src, destRect(), {0, 0}, 0.f, WHITE);
}

Vector2 Viewport::screenToLogical(Vector2 screen) const {
    const Rectangle d = destRect();
    return {(screen.x - d.x) * kLogicalW / d.width, (screen.y - d.y) * kLogicalH / d.height};
}

bool Viewport::exportPng(const char* path, float scale) const {
    Image img = LoadImageFromTexture(canvas_.texture);
    ImageFlipVertical(&img);
    if (scale > 0.f && scale < 1.f)
        ImageResize(&img, static_cast<int>(static_cast<float>(img.width) * scale), static_cast<int>(static_cast<float>(img.height) * scale));
    const bool ok = ExportImage(img, path);
    UnloadImage(img);
    return ok;
}

} // namespace farm::view

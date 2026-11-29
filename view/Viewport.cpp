#include "view/Viewport.h"

#include <algorithm>

namespace farm::view {

Viewport::~Viewport() {
    if (ready_) UnloadRenderTexture(canvas_);
}

void Viewport::init() {
    canvas_ = LoadRenderTexture(kLogicalW, kLogicalH);
    SetTextureFilter(canvas_.texture, TEXTURE_FILTER_BILINEAR);
    ready_ = true;
}

void Viewport::beginLogical() { BeginTextureMode(canvas_); }
void Viewport::endLogical() { EndTextureMode(); }

Rectangle Viewport::destRect() const {
    const float sw = static_cast<float>(GetScreenWidth());
    const float sh = static_cast<float>(GetScreenHeight());
    const float scale = std::min(sw / kLogicalW, sh / kLogicalH);
    const float w = kLogicalW * scale, h = kLogicalH * scale;
    return {(sw - w) * 0.5f, (sh - h) * 0.5f, w, h};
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

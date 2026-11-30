#pragma once
// Text helpers that center on the *visible* glyph box rather than the line box, so fonts
// with unusual metrics (tall line boxes, glyphs low in the box) sit exactly where asked.
#include <raylib.h>

namespace farm::view {

struct TextBox {
    float width = 0, top = 0, bottom = 0;  // top/bottom relative to the draw origin
};

TextBox measureVisible(const Font& font, const char* text, float size, float spacing);
void drawTextCentered(const Font& font, const char* text, Vector2 center, float size,
                      float spacing, Color color);

} // namespace farm::view

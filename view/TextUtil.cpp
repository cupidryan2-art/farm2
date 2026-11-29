#include "view/TextUtil.h"

#include "view/DrawUtil.h"

#include <algorithm>
#include <cfloat>

namespace farm::view {

TextBox measureVisible(const Font& font, const char* text, float size, float spacing) {
    const float scale = size / static_cast<float>(font.baseSize);
    TextBox box;
    box.width = MeasureTextEx(font, text, size, spacing).x;
    float top = FLT_MAX, bottom = -FLT_MAX;
    int count = 0;
    int* cps = LoadCodepoints(text, &count);
    for (int i = 0; i < count; ++i) {
        const int g = GetGlyphIndex(font, cps[i]);
        if (font.recs[g].height <= 0) continue;
        top = std::min(top, static_cast<float>(font.glyphs[g].offsetY) * scale);
        bottom = std::max(bottom, (static_cast<float>(font.glyphs[g].offsetY) + font.recs[g].height) * scale);
    }
    UnloadCodepoints(cps);
    if (top == FLT_MAX) top = bottom = 0;
    box.top = top;
    box.bottom = bottom;
    return box;
}

void drawTextCentered(const Font& font, const char* text, Vector2 center, float size,
                      float spacing, Color color) {
    const TextBox b = measureVisible(font, text, size, spacing);
    const Vector2 origin{center.x - b.width * 0.5f, center.y - (b.top + b.bottom) * 0.5f};
    DrawTextEx(font, text, origin, size, spacing, ua(color));
}

} // namespace farm::view

#pragma once
// UI skin (D33): the user's AI-generated panel / ribbon / button / close / badge art
// (assets/ui/skin, cut by tools/process_icons.py --skin) drawn as nine- / three-patches.
//  - panels: nine-patch, the rounded corners are never stretched; soft drop shadow;
//  - buttons: three-patch sprite on a code-drawn plinth of the same hue (12% of the height) and
//    a soft shadow; `press` in [0, 1] sinks the button onto the plinth, negative lifts it (the
//    spring back after a release);
//  - everything honours the global UI alpha (DrawUtil uiAlpha) so a closing panel fades out.
#include <raylib.h>

#include <cstdint>
#include <map>
#include <string>

#include "view/ResourceManager.h"

namespace farm::view {

enum class SkinButton : uint8_t { Green, Blue, Orange, Gray };

class Skin {
public:
    explicit Skin(ResourceManager& res);

    void panel(Rectangle r) const;                       // a popup's body
    void tile(Rectangle r, Color tint = WHITE) const;    // prop button tiles (smaller corners)
    void pill(Rectangle r, Color tint = WHITE) const;    // top-bar pills, pause button
    void ribbon(Vector2 center, float width) const;      // a popup's title banner (height 130)
    // Returns the face rectangle (where the label goes) after the press offset.
    Rectangle button(Rectangle r, SkinButton b, float press = 0.f) const;
    void close(Vector2 center, float size, float press = 0.f) const;
    void badge(Vector2 center, float size) const;
    static Color plinthColor(SkinButton b);  // dark color of the same hue (also the label outline)

private:
    void npatch(const std::string& name, Rectangle r, Color tint) const;
    struct Insets { int l = 0, t = 0, r = 0, b = 0; };
    ResourceManager& res_;
    std::map<std::string, Insets> insets_;
};

} // namespace farm::view

#pragma once
// Owns every texture / font. Keys are paths relative to the asset root
// ("cars/car_m_up_green.png"). Textures get bilinear filtering and mipmaps.
// A missing texture is replaced by a magenta placeholder and logged once.
#include <raylib.h>

#include <string>
#include <unordered_map>

namespace farm::view {

class ResourceManager {
public:
    explicit ResourceManager(std::string assetRoot);
    ~ResourceManager();
    ResourceManager(const ResourceManager&) = delete;
    ResourceManager& operator=(const ResourceManager&) = delete;

    // Frees every texture and font now (idempotent). Must run while the GL context is alive:
    // the app calls it before CloseWindow(); the destructor only repeats it for anything left.
    void unloadAll();

    const std::string& root() const { return root_; }
    std::string path(const std::string& rel) const { return root_ + "/" + rel; }

    const Texture2D& texture(const std::string& rel);
    // BMFont (.fnt + page png). Unused since the UI font switch (step 3); kept for tools.
    const Font& bmFont(const std::string& rel);
    // Subset TTF/OTF with an explicit charset file (UTF-8 text of every glyph needed).
    const Font& ttfFont(const std::string& rel, const std::string& charsetRel, int pixelSize);
    // The one UI font (ZCOOL KuaiLe subset, tools/subset_font.py): every title, button, hint and
    // number. Glyphs are rasterized at 128 px so 190 px titles stay sharp on 3x screens.
    const Font& uiFont() { return ttfFont("fonts/ui_zh.ttf", "fonts/ui_zh_charset.txt", 128); }

private:
    std::string root_;
    std::unordered_map<std::string, Texture2D> textures_;
    std::unordered_map<std::string, Font> fonts_;
    Texture2D placeholder_{};
};

} // namespace farm::view

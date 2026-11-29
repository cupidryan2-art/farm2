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

    const std::string& root() const { return root_; }
    std::string path(const std::string& rel) const { return root_ + "/" + rel; }

    const Texture2D& texture(const std::string& rel);
    // BMFont (.fnt + page png), e.g. "fonts/fnt_bian.fnt".
    const Font& bmFont(const std::string& rel);
    // Subset TTF/OTF with an explicit charset file (UTF-8 text of every glyph needed).
    const Font& ttfFont(const std::string& rel, const std::string& charsetRel, int pixelSize);

private:
    std::string root_;
    std::unordered_map<std::string, Texture2D> textures_;
    std::unordered_map<std::string, Font> fonts_;
    Texture2D placeholder_{};
};

} // namespace farm::view

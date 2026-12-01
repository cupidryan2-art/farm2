#include "view/ResourceManager.h"

#include <string>
#include <utility>

namespace farm::view {

ResourceManager::ResourceManager(std::string assetRoot) : root_(std::move(assetRoot)) {}

ResourceManager::~ResourceManager() { unloadAll(); }

void ResourceManager::unloadAll() {
    for (auto& [k, t] : textures_) UnloadTexture(t);
    for (auto& [k, f] : fonts_) UnloadFont(f);
    if (placeholder_.id != 0) UnloadTexture(placeholder_);
    textures_.clear();
    fonts_.clear();
    placeholder_ = {};
}

const Texture2D& ResourceManager::texture(const std::string& rel) {
    if (auto it = textures_.find(rel); it != textures_.end()) return it->second;
    Texture2D tex = LoadTexture(path(rel).c_str());
    if (tex.id == 0) {
        TraceLog(LOG_WARNING, "ResourceManager: missing texture %s, using placeholder", rel.c_str());
        if (placeholder_.id == 0) {
            Image img = GenImageChecked(64, 64, 16, 16, MAGENTA, BLACK);
            placeholder_ = LoadTextureFromImage(img);
            UnloadImage(img);
        }
        return textures_.emplace(rel, placeholder_).first->second;
    }
    GenTextureMipmaps(&tex);
    SetTextureFilter(tex, TEXTURE_FILTER_TRILINEAR);
    return textures_.emplace(rel, tex).first->second;
}

const Font& ResourceManager::bmFont(const std::string& rel) {
    if (auto it = fonts_.find(rel); it != fonts_.end()) return it->second;
    Font f = LoadFont(path(rel).c_str());
    SetTextureFilter(f.texture, TEXTURE_FILTER_BILINEAR);
    return fonts_.emplace(rel, f).first->second;
}

const Font& ResourceManager::ttfFont(const std::string& rel, const std::string& charsetRel,
                                     int pixelSize) {
    const std::string key = rel + "@" + std::to_string(pixelSize);
    if (auto it = fonts_.find(key); it != fonts_.end()) return it->second;
    char* text = LoadFileText(path(charsetRel).c_str());
    int count = 0;
    int* codepoints = text ? LoadCodepoints(text, &count) : nullptr;
    Font f = LoadFontEx(path(rel).c_str(), pixelSize, codepoints, count);
    if (codepoints) UnloadCodepoints(codepoints);
    if (text) UnloadFileText(text);
    SetTextureFilter(f.texture, TEXTURE_FILTER_BILINEAR);
    return fonts_.emplace(key, f).first->second;
}

} // namespace farm::view

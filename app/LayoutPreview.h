#pragma once
// Static layout preview (review step before Phase 1): fruit rings, track, slots, generated
// parking lot and prop bar, all driven by assets/layout.json + a level file.
#include <memory>
#include <string>

namespace farm::view { class ResourceManager; }

namespace farm::app {

class LayoutPreview {
public:
    // Returns nullptr (and prints the reason) if any config fails to load / validate.
    static std::unique_ptr<LayoutPreview> create(view::ResourceManager& res, const std::string& levelId);
    virtual ~LayoutPreview() = default;
    virtual void draw(bool debug) = 0;
};

} // namespace farm::app

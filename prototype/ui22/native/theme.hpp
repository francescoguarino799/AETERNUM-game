#pragma once
// Phase 2.2, native prototype: the design tokens of assets/ui/theme/tokens.json, read once. Every colour and size of
// the components comes from here; sizes are logical units at 100% and are multiplied by the one interface scale.

#include <filesystem>
#include <map>
#include <string>

#include "render/map_renderer.hpp"
#include "common/ns.hpp"

namespace ui22::native {

class Theme {
public:
    std::string load(const std::filesystem::path& tokens);  // "" or the error
    [[nodiscard]] render::Rgba color(const std::string& token, float alpha = 1.0f) const;
    [[nodiscard]] float size(const std::string& token) const;   // typography sizes, spaces, sizes (unscaled)
    float scale = 1.0f;                                          // effective scale of this frame
    [[nodiscard]] float px(const std::string& token) const { return size(token) * scale; }
    [[nodiscard]] float px(float logical) const { return logical * scale; }

private:
    std::map<std::string, render::Rgba> colors_;
    std::map<std::string, float> sizes_;
};

}  // namespace ui22::native

#pragma once
// The design tokens of assets/ui/theme/tokens.json (phase 2.2), read once: every colour and size of the components
// comes from here. Sizes are logical units; the canvas applies the effective scale.
//
// Loading checks the file before anything is drawn with it: every token the components use must be there, and every
// reference inside the file (the contrast pairs) must name a colour that exists. A token missing at run time (a
// typo in new code) is logged once and drawn in magenta, impossible to miss.

#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "render/map_renderer.hpp"

namespace aeternum::ui {

using render::Rgba;

class Theme {
public:
    // "" or the error (the file, then the missing token or the broken reference).
    [[nodiscard]] std::string load(const std::filesystem::path& tokens);
    [[nodiscard]] std::string load_text(const std::string& json, const std::string& source = "tokens");
    [[nodiscard]] bool loaded() const { return !colors_.empty(); }

    [[nodiscard]] Rgba color(std::string_view token, float alpha = 1.0f) const;
    [[nodiscard]] float size(std::string_view token) const;  // typography sizes, spaces, sizes
    [[nodiscard]] bool has(std::string_view token) const;
    [[nodiscard]] float line_height(std::string_view kind) const;  // "body" or "title": a factor of the size
    // The font file of a typography family ("ui", "ui.semibold", "historic", "historic.caps"), relative to the root.
    [[nodiscard]] std::string font_file(std::string_view family) const;
    [[nodiscard]] const std::vector<float>& user_scale_steps() const { return scale_steps_; }

    // The tokens the components of src/ui use: a theme without one of them is rejected.
    [[nodiscard]] static const std::vector<std::string>& required();

private:
    std::map<std::string, Rgba, std::less<>> colors_;
    std::map<std::string, float, std::less<>> sizes_;
    std::map<std::string, float, std::less<>> line_heights_;
    std::map<std::string, std::string, std::less<>> fonts_;
    std::vector<float> scale_steps_;
    mutable std::set<std::string, std::less<>> unknown_;
};

// "#RRGGBB" to a colour; false when the text is not one.
[[nodiscard]] bool parse_hex(std::string_view hex, Rgba& out);

}  // namespace aeternum::ui

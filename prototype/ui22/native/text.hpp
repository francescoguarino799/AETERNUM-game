#pragma once
// Phase 2.2, native prototype: text for the interface. What render::FontAtlas of the game does not do yet, and what
// phase 2.2b must bring into it: glyphs beyond U+017F (punctuation, €, minus), kerning, a bake at the exact pixel size of
// each text size (crisp at every scale), UTF-8 wrapping and an ellipsis that never cuts a character. Glyphs go into an
// RGBA atlas drawn with MapRenderer::overlay_image_part, so the game's renderer is used unchanged.

#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "render/map_renderer.hpp"
#include "common/ns.hpp"

namespace ui22::native {

enum class Face { Ui, UiBold, Historic };

class Fonts {
public:
    Fonts();
    ~Fonts();
    std::string load(const std::filesystem::path& ui, const std::filesystem::path& ui_bold, const std::filesystem::path& historic);  // "" or the error
    void release();
    // Sizes are pixels (already scaled). Text is UTF-8.
    [[nodiscard]] float measure(Face face, float size, const std::string& text);
    [[nodiscard]] float ascent(Face face, float size);
    [[nodiscard]] float line_height(Face face, float size) { return size * 1.35f; }
    void draw(render::MapRenderer& r, Face face, float size, const std::string& text, float x, float baseline, render::Rgba color);
    // Lines no wider than max_width, broken at spaces (a word longer than a line is broken between characters).
    [[nodiscard]] std::vector<std::string> wrap(Face face, float size, const std::string& text, float max_width);
    // The text, or its longest start that fits followed by "…"; never cuts a UTF-8 sequence.
    [[nodiscard]] std::string ellipsize(Face face, float size, const std::string& text, float max_width);
    [[nodiscard]] int baked_sizes() const { return static_cast<int>(atlases_.size()); }
    [[nodiscard]] int missing_glyphs() const { return missing_; }

private:
    struct Atlas;
    Atlas& atlas(Face face, float size);
    std::vector<unsigned char> data_[3];
    std::map<std::pair<int, int>, std::unique_ptr<Atlas>> atlases_;  // (face, pixel size)
    int missing_ = 0;
};

std::vector<std::uint32_t> utf8_decode(const std::string& s);
std::string utf8_encode(std::uint32_t cp);

}  // namespace ui22::native

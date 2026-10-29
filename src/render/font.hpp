#pragma once
// TrueType text for the map and the interface (stb_truetype). Glyphs of the
// Latin-1 and Latin Extended-A ranges are packed once into an alpha atlas;
// characters the font does not have are folded to ASCII (map::ascii_fold).
//
// Fonts are files in assets/fonts (IM FELL English, SIL Open Font License,
// see THIRD_PARTY.md). Nothing is drawn with synthetic or distorted glyphs.

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "render/gl.hpp"

namespace aeternum::render {

struct GlyphQuad {
    float x0, y0, x1, y1;  // pixels, origin at the pen position (baseline)
    float s0, t0, s1, t1;  // atlas coordinates
    float advance;
};

class FontAtlas {
public:
    FontAtlas() = default;
    FontAtlas(const FontAtlas&) = delete;
    FontAtlas& operator=(const FontAtlas&) = delete;
    ~FontAtlas();

    // Bakes the font at `pixel_height` (texture filtering makes it usable
    // from about a third to twice that size). Returns "" or the error.
    [[nodiscard]] std::string load(const std::filesystem::path& ttf, float pixel_height);
    [[nodiscard]] bool loaded() const { return texture_ != 0; }
    [[nodiscard]] gl::GLuint texture() const { return texture_; }
    [[nodiscard]] float pixel_height() const { return pixel_height_; }
    [[nodiscard]] float ascent() const { return ascent_; }

    // Width in pixels of `text` (UTF-8) at `size` pixels, with extra spacing between letters.
    [[nodiscard]] float measure(const std::string& text, float size, float tracking = 0.0f) const;
    // Quads for `text` with the pen starting at (x, baseline).
    void layout(const std::string& text, float x, float baseline, float size, float tracking,
                std::vector<GlyphQuad>& out) const;

private:
    [[nodiscard]] const GlyphQuad* glyph(std::uint32_t codepoint) const;
    [[nodiscard]] std::vector<std::uint32_t> codepoints(const std::string& text) const;

    gl::GLuint texture_ = 0;
    float pixel_height_ = 0;
    float ascent_ = 0;
    std::uint32_t first_ = 32;
    std::vector<GlyphQuad> glyphs_;   // first_ .. first_ + size - 1
    std::vector<bool> present_;       // the font has this glyph
};

}  // namespace aeternum::render

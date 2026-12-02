#pragma once
// The interface's typefaces (the typography families of the tokens), one atlas per face and per pixel size: text is
// baked at the size it is drawn at, so it stays sharp at every interface scale. Sizes are em sizes, as in the tokens;
// a character a font lacks is drawn as the visible replacement glyph and logged (render::FontAtlas).
//
// Without OpenGL (unit tests) the atlases hold the metrics only: measuring, wrapping and cutting work the same.

#include <cmath>
#include <filesystem>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "render/font.hpp"

namespace aeternum::ui {

class Theme;

enum class Face { Ui, UiBold, Historic, HistoricCaps };

class Fonts {
public:
    // The four families of the theme, from `root`. "" or the error.
    [[nodiscard]] std::string load(const Theme& theme, const std::filesystem::path& root);
    [[nodiscard]] bool loaded() const { return !files_[0].empty(); }

    // The atlas of `face` baked at `px` pixels (rounded to whole pixels, at least 6).
    [[nodiscard]] const render::FontAtlas& atlas(Face face, float px);
    // Metrics in pixels at `px`.
    [[nodiscard]] float measure(Face face, float px, const std::string& text, bool tabular = false) {
        return atlas(face, px).measure(text, std::round(px), 0.0f, tabular);
    }
    [[nodiscard]] float ascent(Face face, float px) { return atlas(face, px).ascent(std::round(px)); }
    [[nodiscard]] float descent(Face face, float px) { return atlas(face, px).descent(std::round(px)); }
    [[nodiscard]] std::vector<std::string> wrap(Face face, float px, const std::string& text, float width) {
        return atlas(face, px).wrap(text, std::round(px), width);
    }
    [[nodiscard]] std::string ellipsize(Face face, float px, const std::string& text, float width) {
        return atlas(face, px).ellipsize(text, std::round(px), width);
    }
    // Characters asked for that a face lacks, over all its sizes.
    [[nodiscard]] std::set<std::uint32_t> missing(Face face) const;
    // Drops the atlases (their textures with them); the next request bakes again.
    void release() { atlases_.clear(); }
    [[nodiscard]] std::size_t atlas_count() const { return atlases_.size(); }

private:
    std::filesystem::path files_[4];
    std::map<std::pair<int, int>, std::unique_ptr<render::FontAtlas>> atlases_;
};

}  // namespace aeternum::ui

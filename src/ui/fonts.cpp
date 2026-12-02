#include "ui/fonts.hpp"

#include <algorithm>
#include <iostream>

#include "ui/theme.hpp"

namespace aeternum::ui {

std::string Fonts::load(const Theme& theme, const std::filesystem::path& root) {
    const char* families[4] = {"ui", "ui.semibold", "historic", "historic.caps"};
    std::filesystem::path files[4];
    for (int i = 0; i < 4; ++i) {
        const std::string file = theme.font_file(families[i]);
        if (file.empty()) return std::string("no font for the family ") + families[i];
        files[i] = root / file;
        std::error_code ec;
        if (!std::filesystem::is_regular_file(files[i], ec)) return "cannot open font " + files[i].generic_string();
    }
    atlases_.clear();
    std::copy(std::begin(files), std::end(files), std::begin(files_));
    return {};
}

const render::FontAtlas& Fonts::atlas(Face face, float px) {
    const int size = std::max(6, static_cast<int>(std::lround(px)));
    auto& slot = atlases_[{static_cast<int>(face), size}];
    if (!slot) {
        slot = std::make_unique<render::FontAtlas>();
        render::FontOptions options;
        options.size = render::SizeMode::Em;
        options.missing = render::MissingGlyph::Replace;
        options.oversampling = 1;  // drawn at the size it is baked at
        // Phase 2.11: IM FELL lacks most Vietnamese letters (and the combining marks): those come from Source Sans 3,
        // which has them, at IM FELL's heights; the small capitals' face draws them as small capitals.
        if (face == Face::Historic || face == Face::HistoricCaps) {
            options.fallback = files_[static_cast<int>(Face::Ui)];
            options.small_caps = face == Face::HistoricCaps;
        }
        if (const std::string e = slot->load(files_[static_cast<int>(face)], static_cast<float>(size), options); !e.empty()) {
            std::cerr << "AETERNUM: " << e << "\n";
        }
    }
    return *slot;
}

std::set<std::uint32_t> Fonts::missing(Face face) const {
    std::set<std::uint32_t> out;
    for (const auto& [key, atlas] : atlases_) {
        if (key.first == static_cast<int>(face)) out.insert(atlas->missing().begin(), atlas->missing().end());
    }
    return out;
}

}  // namespace aeternum::ui

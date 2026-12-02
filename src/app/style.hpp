#pragma once
// One palette for the strategic interface (docs/interface.md): bronze grounds,
// antique gold, parchment and ink, wine for what is active. The panels around
// the map (top bar, left bar, minimap, national panel, tooltips) take their
// colours from here instead of a copy per file.
//
// Phase 2.2b: a colour whose role has a design token, and whose token is also the
// nearest colour (ΔE under 10), now refers to it (src/ui/palette.hpp, generated
// from assets/ui/theme/tokens.json). The others keep their value until their screen
// is redesigned: the role of each is in docs/reports/gui/PHASE_2_2B_COLOR_MIGRATION.md.

#include "render/map_renderer.hpp"
#include "ui/palette.hpp"

namespace aeternum::app::style {

inline constexpr render::Rgba kGround{20, 16, 11, 246};       // bars and frames
inline constexpr render::Rgba kGroundSoft{34, 27, 18, 240};   // inset plaques, inactive buttons
inline constexpr render::Rgba kBronze{70, 50, 28, 255};       // hover
inline constexpr render::Rgba kGold{198, 162, 92, 255};
inline constexpr render::Rgba kGoldBright{238, 206, 134, 255};
inline constexpr render::Rgba kGoldDim{124, 96, 56, 255};
inline constexpr render::Rgba kParchment = ui::palette::with_alpha(ui::palette::surface_document, 252);
inline constexpr render::Rgba kParchmentDeep{220, 202, 162, 255};
inline constexpr render::Rgba kInk = ui::palette::ink_document;
inline constexpr render::Rgba kInkSoft{98, 76, 52, 255};
inline constexpr render::Rgba kRuleInk{120, 92, 60, 170};
inline constexpr render::Rgba kWine{122, 32, 26, 255};
inline constexpr render::Rgba kText{236, 224, 196, 255};
inline constexpr render::Rgba kTextDim{176, 160, 126, 255};
inline constexpr render::Rgba kGood{138, 186, 104, 255};
inline constexpr render::Rgba kBad{222, 118, 94, 255};
inline constexpr render::Rgba kGoodInk = ui::palette::document_success;
inline constexpr render::Rgba kBadInk = ui::palette::document_danger;

[[nodiscard]] constexpr render::Rgba with_alpha(render::Rgba c, float alpha) {
    return render::Rgba{c.r, c.g, c.b, static_cast<std::uint8_t>(static_cast<float>(c.a) * alpha)};
}

}  // namespace aeternum::app::style

#pragma once
// Sea zones in the game (docs/seas.md): colours, names of categories and
// passages. Pure logic over the WorldMap, no graphics. Sea zones are
// navigation areas: they have no owner.

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "world/world_map.hpp"

namespace aeternum::game {

using Rgba = std::array<std::uint8_t, 4>;

// One colour per feature of the sea_zones layer. `strong` (map mode 6):
// a tone per basin, alternating so that linked zones differ; otherwise the
// ocean colour with a slight variation per zone (zones readable, land first).
[[nodiscard]] std::vector<Rgba> sea_colors(const world::WorldMap& map, bool strong);
[[nodiscard]] Rgba basin_color(std::string_view basin);
// Land on the sea map (mode 6): coastal provinces a darker parchment than interior ones.
[[nodiscard]] std::vector<Rgba> coast_colors(const world::WorldMap& map);

[[nodiscard]] std::string_view sea_category_name(std::string_view category);  // "ocean" -> "oceano"
[[nodiscard]] std::string_view passage_name(std::string_view type);           // "strait" -> "stretto"

}  // namespace aeternum::game

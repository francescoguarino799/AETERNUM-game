#include "game/seas.hpp"

#include <algorithm>

namespace aeternum::game {

namespace {

constexpr Rgba kOcean{19, 46, 58, 255};  // the renderer's ocean (map_renderer.cpp)

Rgba scaled(Rgba c, double f) {
    auto ch = [&](std::uint8_t v) { return static_cast<std::uint8_t>(std::clamp(v * f, 0.0, 255.0)); };
    return {ch(c[0]), ch(c[1]), ch(c[2]), c[3]};
}

}  // namespace

Rgba basin_color(std::string_view basin) {
    // Restrained atlas tones: all water, told apart by hue, never bright.
    if (basin.find("Atlantico") != std::string_view::npos) return {24, 62, 82, 255};
    if (basin.find("Mediterraneo") != std::string_view::npos) return {30, 78, 80, 255};
    if (basin.find("Indiano") != std::string_view::npos) return {36, 64, 74, 255};
    if (basin.find("Pacifico") != std::string_view::npos) return {22, 52, 72, 255};
    if (basin.find("Artico") != std::string_view::npos) return {52, 74, 86, 255};
    if (basin.find("Australe") != std::string_view::npos) return {44, 66, 80, 255};
    return {58, 70, 62, 255};  // inland seas
}

std::vector<Rgba> sea_colors(const world::WorldMap& map, bool strong) {
    const geo::MapLayer* layer = map.layer(world::layer_id::kSeaZones);
    std::vector<Rgba> colors(layer != nullptr ? layer->features.size() : 0, kOcean);
    // Three shades, greedily so that zones linked by a passage differ.
    std::vector<int> shade(map.sea_zones.size(), -1);
    for (std::size_t i = 0; i < map.sea_zones.size(); ++i) {
        bool used[3] = {false, false, false};
        for (const world::SeaLink& l : map.sea_zones[i].links) {
            if (l.zone < shade.size() && shade[l.zone] >= 0) used[shade[l.zone]] = true;
        }
        shade[i] = !used[0] ? 0 : !used[1] ? 1 : !used[2] ? 2 : static_cast<int>(i % 3);
    }
    static constexpr double kShade[3] = {1.0, 0.9, 1.1};
    static constexpr double kSubtle[3] = {1.0, 0.95, 1.05};
    for (std::size_t i = 0; i < map.sea_zones.size(); ++i) {
        const world::SeaZoneRecord& z = map.sea_zones[i];
        if (z.feature >= colors.size()) continue;
        colors[z.feature] = strong ? scaled(basin_color(z.basin), kShade[shade[i]]) : scaled(kOcean, kSubtle[shade[i]]);
    }
    return colors;
}

std::vector<Rgba> coast_colors(const world::WorldMap& map) {
    const geo::MapLayer* layer = map.layer(world::layer_id::kProvinces);
    std::vector<Rgba> colors(layer != nullptr ? layer->features.size() : 0, Rgba{230, 220, 194, 255});
    for (const world::ProvinceRecord& p : map.provinces) {
        if (p.feature < colors.size() && !p.sea_zones.empty()) colors[p.feature] = Rgba{204, 182, 140, 255};
    }
    return colors;
}

std::string_view sea_category_name(std::string_view category) {
    if (category == "ocean") return "oceano";
    if (category == "sea") return "mare";
    if (category == "gulf") return "golfo";
    if (category == "strait") return "stretto o canale";
    if (category == "inland_sea") return "mare interno";
    return category;
}

std::string_view passage_name(std::string_view type) {
    if (type == "open_sea") return "mare aperto";
    if (type == "narrow") return "passaggio stretto";
    if (type == "strait") return "stretto";
    return type;
}

}  // namespace aeternum::game

#include "game/map_query.hpp"

#include <algorithm>
#include <cmath>


namespace aeternum::game {

namespace {

constexpr Rgba kUnowned{207, 198, 173, 255};
// Provinces without a holder keep the parchment family, so that colour always
// means "a documented polity" (docs/history.md).
constexpr Rgba kUninhabited{228, 224, 212, 255};
constexpr Rgba kContested{190, 176, 146, 255};

map::FeatureIndex index_for(const geo::MapLayer* layer, double cell) {
    return layer != nullptr ? map::FeatureIndex(*layer, cell) : map::FeatureIndex();
}

}  // namespace

MapQuery::MapQuery(const world::WorldMap& map)
    : map_(map),
      provinces_(map.layer(world::layer_id::kProvinces)),
      land_(map.layer(world::layer_id::kLand10m)),
      lakes_(map.layer(world::layer_id::kLakes10m)),
      marine_(map.layer(world::layer_id::kMarine)),
      countries_(map.layer(world::layer_id::kModernCountries)),
      seas_(map.layer(world::layer_id::kSeaZones)),
      province_index_(index_for(provinces_, 0.5)),
      land_index_(index_for(land_, 1.0)),
      lake_index_(index_for(lakes_, 1.0)),
      marine_index_(index_for(marine_, 2.0)),
      country_index_(index_for(countries_, 2.0)),
      sea_index_(index_for(seas_, 2.0)) {
    if (seas_ != nullptr) {
        zone_by_feature_.assign(seas_->features.size(), UINT32_MAX);
        for (std::uint32_t i = 0; i < map.sea_zones.size(); ++i) {
            if (map.sea_zones[i].feature < zone_by_feature_.size()) zone_by_feature_[map.sea_zones[i].feature] = i;
        }
    }
    if (provinces_ != nullptr) {
        province_by_feature_.assign(provinces_->features.size(), UINT32_MAX);
        for (std::uint32_t i = 0; i < map.provinces.size(); ++i) {
            if (map.provinces[i].feature < province_by_feature_.size()) province_by_feature_[map.provinces[i].feature] = i;
        }
    }
}

std::optional<std::uint32_t> MapQuery::province_of_feature(std::uint32_t feature) const {
    if (feature >= province_by_feature_.size() || province_by_feature_[feature] == UINT32_MAX) return std::nullopt;
    return province_by_feature_[feature];
}

PickResult MapQuery::pick(geo::LonLat point) const {
    PickResult result;
    std::optional<std::uint32_t> province;
    if (const auto hit = province_index_.pick(point)) province = province_of_feature(*hit);
    if (const auto lake = lake_index_.pick(point)) {
        result.kind = PickKind::Lake;
        result.layer = world::layer_id::kLakes10m;
        result.feature = *lake;
        result.province = province;
        return result;
    }
    if (province) {
        result.kind = PickKind::Province;
        result.layer = world::layer_id::kProvinces;
        result.feature = map_.provinces[*province].feature;
        result.province = province;
        return result;
    }
    if (const auto land = land_index_.pick(point)) {
        result.kind = PickKind::Land;
        result.layer = world::layer_id::kLand10m;
        result.feature = *land;
        return result;
    }
    if (const auto zone = sea_index_.pick(point); zone && *zone < zone_by_feature_.size() && zone_by_feature_[*zone] != UINT32_MAX) {
        result.kind = PickKind::SeaZone;
        result.layer = world::layer_id::kSeaZones;
        result.feature = *zone;
        result.sea_zone = zone_by_feature_[*zone];
        return result;
    }
    if (const auto sea = marine_index_.pick(point)) {
        result.kind = PickKind::Sea;
        result.layer = world::layer_id::kMarine;
        result.feature = *sea;
        return result;
    }
    return result;
}

std::optional<std::uint32_t> MapQuery::modern_country(geo::LonLat point) const { return country_index_.pick(point); }

std::vector<Rgba> political_colors(const world::WorldMap& map, const world::Campaign* campaign) {
    const geo::MapLayer* layer = map.layer(world::layer_id::kProvinces);
    std::vector<Rgba> colors(layer != nullptr ? layer->features.size() : 0, kUnowned);
    for (const world::ProvinceRecord& p : map.provinces) {
        if (campaign == nullptr || p.feature >= colors.size()) continue;
        const world::ProvinceState* state = campaign->state(p.id);
        // Phase 4.7: a province the scenario does not describe (outside a regional scenario) is not "without holder".
        colors[p.feature] = state == nullptr ? kOutsideScenario : political_color(*campaign, *state);
    }
    return colors;
}

std::vector<Rgba> occupation_colors(const world::WorldMap& map, const world::Campaign* campaign, const std::map<std::string, int>* revolts) {
    const geo::MapLayer* layer = map.layer(world::layer_id::kProvinces);
    std::vector<Rgba> colors(layer != nullptr ? layer->features.size() : 0, Rgba{0, 0, 0, 0});
    if (campaign == nullptr) return colors;
    for (const world::ProvinceRecord& p : map.provinces) {
        if (p.feature >= colors.size()) continue;
        const world::ProvinceState* state = campaign->state(p.id);
        if (state == nullptr) continue;
        if (state->controller.size() > 2 && state->controller[0] == '~' && state->controller[1] == 'R') {  // ED-3.2: held by a revolt
            colors[p.feature] = Rgba{kRebel[0], kRebel[1], kRebel[2], 235};
            continue;
        }
        if (revolts && (state->controller.empty() || state->controller == state->owner))
            if (const auto r = revolts->find(p.id); r != revolts->end())
                colors[p.feature] = Rgba{kRebel[0], kRebel[1], kRebel[2], static_cast<std::uint8_t>(std::clamp(r->second, 0, 255))};
        if (state->controller.empty() || state->controller == state->owner) continue;
        const world::Nation* occupier = campaign->nation(state->controller);
        if (occupier == nullptr) continue;
        // The occupier's colour, a little darker: the lines stay visible on a similar fill.
        colors[p.feature] = Rgba{static_cast<std::uint8_t>(occupier->color[0] * 3 / 4), static_cast<std::uint8_t>(occupier->color[1] * 3 / 4),
                                 static_cast<std::uint8_t>(occupier->color[2] * 3 / 4), 235};
    }
    return colors;
}

Rgba political_color(const world::Campaign& campaign, const world::ProvinceState& state) {
    if (const world::Nation* owner = campaign.nation(state.owner); owner != nullptr) {
        const Rgba full{owner->color[0], owner->color[1], owner->color[2], 255};
        if (state.attribution != "uncertain") return full;
        // Doubtful hold: the holder's colour washed towards parchment.
        Rgba c{};
        for (std::size_t i = 0; i < 3; ++i) c[i] = static_cast<std::uint8_t>((full[i] * 11 + kUnowned[i] * 9) / 20);
        c[3] = 255;
        return c;
    }
    if (state.attribution == "uninhabited") return kUninhabited;
    if (state.attribution == "contested_frontier") return kContested;
    return kUnowned;
}

Rgba review_color(std::string_view status, bool automatic) {
    // Saturated tones for geometries a person has touched; light tones of the
    // same hue for automatic ones. All stay clearly apart from the land colour.
    if (status == "in_review") return automatic ? Rgba{240, 196, 150, 255} : Rgba{222, 138, 64, 255};
    if (status == "verified") return automatic ? Rgba{176, 214, 160, 255} : Rgba{96, 152, 84, 255};
    if (status == "needs_revision") return automatic ? Rgba{236, 168, 156, 255} : Rgba{200, 84, 66, 255};
    if (status == "rejected") return Rgba{150, 150, 150, 255};
    return automatic ? Rgba{245, 226, 140, 255} : Rgba{214, 178, 60, 255};  // draft
}

std::vector<Rgba> review_colors(const world::WorldMap& map) {
    const geo::MapLayer* layer = map.layer(world::layer_id::kProvinces);
    std::vector<Rgba> colors(layer != nullptr ? layer->features.size() : 0, kUnowned);
    for (const world::ProvinceRecord& p : map.provinces) {
        if (p.feature < colors.size()) colors[p.feature] = review_color(p.boundary_status, p.generation_method == "automatic");
    }
    return colors;
}

std::vector<Rgba> province_colors(const world::WorldMap& map) {
    const geo::MapLayer* layer = map.layer(world::layer_id::kProvinces);
    std::vector<Rgba> colors(layer != nullptr ? layer->features.size() : 0, kUnowned);
    for (const world::ProvinceRecord& p : map.provinces) {
        if (p.feature >= colors.size()) continue;
        std::uint32_t hash = 2166136261u;
        for (const char c : p.id) hash = (hash ^ static_cast<std::uint8_t>(c)) * 16777619u;
        // Pastel: fixed lightness and saturation, hue from the hash.
        const double hue = static_cast<double>(hash % 360u) / 60.0;
        const double chroma = 0.32;
        const double x = chroma * (1.0 - std::abs(std::fmod(hue, 2.0) - 1.0));
        double r = 0, g = 0, b = 0;
        switch (static_cast<int>(hue)) {
            case 0: r = chroma; g = x; break;
            case 1: r = x; g = chroma; break;
            case 2: g = chroma; b = x; break;
            case 3: g = x; b = chroma; break;
            case 4: r = x; b = chroma; break;
            default: r = chroma; b = x; break;
        }
        const double m = 0.62;
        auto channel = [&](double v) { return static_cast<std::uint8_t>(std::lround((v + m) * 255.0)); };
        colors[p.feature] = {channel(r), channel(g), channel(b), 255};
    }
    return colors;
}

}  // namespace aeternum::game

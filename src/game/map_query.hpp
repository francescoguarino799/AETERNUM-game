#pragma once
// What is under the cursor, and how to describe it. Pure logic over the
// WorldMap and the campaign: no graphics, fully testable.

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "geo/types.hpp"
#include "map/picking.hpp"
#include "world/campaign.hpp"
#include "world/world_map.hpp"

namespace aeternum::game {

enum class PickKind { None, Province, Lake, Land, SeaZone, Sea };

struct PickResult {
    PickKind kind = PickKind::None;
    std::string_view layer;       // layer id holding the feature
    std::uint32_t feature = 0;    // feature index in that layer
    std::optional<std::uint32_t> province;  // province record index, also for lakes inside a province
    std::optional<std::uint32_t> sea_zone;  // sea zone record index (PickKind::SeaZone)
};

class MapQuery {
public:
    explicit MapQuery(const world::WorldMap& map);

    // Priority: lake, province, land (1:10m, includes minor islands), sea
    // zone, named sea, open ocean. Picking always uses the most detailed data.
    [[nodiscard]] PickResult pick(geo::LonLat point) const;

    // Modern country under a point (orientation only; never political data).
    [[nodiscard]] std::optional<std::uint32_t> modern_country(geo::LonLat point) const;

    [[nodiscard]] std::optional<std::uint32_t> province_of_feature(std::uint32_t feature) const;

private:
    const world::WorldMap& map_;
    const geo::MapLayer* provinces_;
    const geo::MapLayer* land_;
    const geo::MapLayer* lakes_;
    const geo::MapLayer* marine_;
    const geo::MapLayer* countries_;
    const geo::MapLayer* seas_;
    map::FeatureIndex province_index_, land_index_, lake_index_, marine_index_, country_index_, sea_index_;
    std::vector<std::uint32_t> province_by_feature_;
    std::vector<std::uint32_t> zone_by_feature_;
};

using Rgba = std::array<std::uint8_t, 4>;

// Phase 4.7: a province the campaign does not describe at all (outside a regional scenario): a cool, muted grey, apart
// from the parchment of the provinces the scenario leaves without holder.
inline constexpr Rgba kOutsideScenario{132, 138, 136, 255};
// Political map: owner colour, a neutral tone for provinces without owner, kOutsideScenario for those not described.
[[nodiscard]] std::vector<Rgba> political_colors(const world::WorldMap& map, const world::Campaign* campaign);
// Occupation (docs/military.md): per province feature, the colour of the state
// that controls it when that is not its owner (the hatch of the political map),
// alpha 0 otherwise. Only the `controller` of the campaign counts: an enemy army
// in the province, or an occupation still under way, is not an occupation.
// ED-3.2: a province held by a revolt (controller "~R<id>") takes kRebel at full strength; `revolts` (province ->
// alpha, game::revolt_areas) adds the provinces that support a movement, fainter, where no occupier is drawn.
inline constexpr Rgba kRebel{70, 26, 34, 255};  // dark oxblood: apart from the battle red and from every state colour's darkening
[[nodiscard]] std::vector<Rgba> occupation_colors(const world::WorldMap& map, const world::Campaign* campaign,
                                                  const std::map<std::string, int>* revolts = nullptr);
// Colour of one province: the holder's colour (washed when the attribution is
// uncertain), parchment when no polity holds it, lighter when uninhabited.
[[nodiscard]] Rgba political_color(const world::Campaign& campaign, const world::ProvinceState& state);
// Colour of one boundary status; automatic geometries use a lighter tone.
[[nodiscard]] Rgba review_color(std::string_view boundary_status, bool automatic);
// Review map: colour by boundary_status; automatic drafts lighter than manual geometries.
[[nodiscard]] std::vector<Rgba> review_colors(const world::WorldMap& map);
// Province map: a distinct, deterministic pastel per province id.
[[nodiscard]] std::vector<Rgba> province_colors(const world::WorldMap& map);

}  // namespace aeternum::game

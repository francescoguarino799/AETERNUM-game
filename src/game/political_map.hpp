#pragma once
// Political borders derived from ownership (docs/political-map.md). The holder
// of every province feature is read from the campaign; a border segment is
// "international" when the holders on its two sides differ (a province without
// holder counts as a side of its own, two provinces without holder never make
// a border). Province geometries are never touched: only which shared
// segments are drawn, and the colours, follow the owners.
//
// A change of holder re-examines only the segments of that province, so the
// map updates in place without rebuilding the world. Pure logic, no GL.

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "game/cartography.hpp"
#include "geo/types.hpp"
#include "world/campaign.hpp"
#include "world/world_map.hpp"

namespace aeternum::game {

class PoliticalMap {
public:
    // `map` and `edges` must outlive this object.
    PoliticalMap(const world::WorldMap& map, const ProvinceEdges& edges);

    // Reads every holder from the campaign (null = nobody holds anything).
    void rebuild(const world::Campaign* campaign);

    struct Change {
        bool ok = false;
        std::string error;
        std::uint32_t feature = 0;
        std::string before, after;            // tags ("" = no holder)
        std::size_t segments_rechecked = 0;   // border segments re-examined (only those of the province)
        std::size_t borders_changed = 0;      // segments whose border state flipped
    };
    // Development tool and tests (no conquest or treaty exists yet): gives the
    // province to `tag` ("" = no holder) in the campaign held in memory and
    // refreshes only what the province touches. Nothing is written to disk.
    Change set_owner(world::Campaign& campaign, std::string_view province_id, std::string_view tag);

    [[nodiscard]] const std::string& owner_of_feature(std::uint32_t feature) const;
    // International borders as segment end points (pairs), ready to draw.
    [[nodiscard]] const std::vector<geo::LonLat>& borders() const { return vertices_; }
    [[nodiscard]] std::size_t border_segments() const { return vertices_.size() / 2; }

    // Province features held by a nation.
    [[nodiscard]] std::vector<std::uint32_t> features_of(std::string_view tag) const;
    // The land boundary of a nation's territory: its shared segments with
    // provinces held by someone else or by nobody (pairs of points).
    [[nodiscard]] std::vector<geo::LonLat> outline_of(std::string_view tag) const;
    // Contiguous parts of a nation's territory over the land adjacency of the
    // drawn shapes: an island or an exclave is a part of its own. Largest first.
    [[nodiscard]] std::vector<std::vector<std::uint32_t>> parts_of(std::string_view tag) const;

private:
    [[nodiscard]] bool differs(std::size_t segment) const;
    void refresh_vertices();

    const world::WorldMap& map_;
    const ProvinceEdges& edges_;
    std::vector<std::string> owner_;                       // by feature
    std::vector<char> border_;                             // by segment of edges_
    std::vector<std::vector<std::uint32_t>> segments_of_;  // by feature: its segment indices
    std::vector<geo::LonLat> vertices_;
};

}  // namespace aeternum::game

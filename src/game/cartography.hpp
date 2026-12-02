#pragma once
// Cartographic layer of the map: shared province edges (adjacency of the
// drawn shapes, borders between groups), the atlas colouring and the labels.
// Pure logic over the WorldMap, tested without a window.

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "game/map_query.hpp"
#include "geo/types.hpp"
#include "world/world_map.hpp"

namespace aeternum::game {

// Edges shared by two province features of the drawn layer. Shared vertices
// are equal in the stored coordinates, so a shared edge is found from both
// sides even when one side has an extra collinear vertex.
struct SharedSegment {
    geo::LonLat a, b;
    std::uint32_t left = 0, right = 0;  // feature indices
};

struct ProvinceEdges {
    std::vector<SharedSegment> segments;
    std::vector<std::vector<std::uint32_t>> neighbours;  // per feature, sorted
};

[[nodiscard]] ProvinceEdges shared_province_edges(const world::WorldMap& map);

// Segment end points (pairs) where the group key of the two features differs:
// owners in the political map, regions otherwise. Empty keys never border.
[[nodiscard]] std::vector<geo::LonLat> group_borders(const ProvinceEdges& edges, const std::vector<std::string>& key_by_feature);

// Group key per feature: owner tag when the campaign assigns one (political),
// else the region of the province record.
[[nodiscard]] std::vector<std::string> group_keys(const world::WorldMap& map, const world::Campaign* campaign, bool by_owner);

// Muted atlas palette; neighbouring provinces never share a colour (greedy
// colouring of the adjacency graph, deterministic).
[[nodiscard]] std::vector<Rgba> atlas_colors(const world::WorldMap& map, const ProvinceEdges& edges);

enum class LabelKind { Continent, Ocean, Sea, Range, Desert, Province, SeaZone };

struct LabelCandidate {
    std::string text;
    geo::LonLat at;
    LabelKind kind = LabelKind::Province;
    float size = 12.0f;      // pixels
    float tracking = 0.0f;   // extra pixels between letters
    double priority = 0.0;   // higher first
    bool uppercase = false;
    std::string province;    // LabelKind::Province: its id (P1: the scenes on the map keep clear of it)
};

// Labels that make sense at this zoom (pixels per degree), with size and priority.
// sea_zones (map mode 6): names of the sea zones instead of the Natural Earth
// ocean and sea names, sized by how large the zone is on screen.
[[nodiscard]] std::vector<LabelCandidate> label_candidates(const world::WorldMap& map, double pixels_per_degree, bool sea_zones = false);

struct ScreenBox {
    float x0, y0, x1, y1;
};

// Greedy placement: by priority, a label is kept if its box (plus margin)
// overlaps no label kept before. Returns the indices of the kept labels.
[[nodiscard]] std::vector<std::size_t> place_labels(const std::vector<ScreenBox>& boxes, const std::vector<double>& priority,
                                                    float margin);

// Where a label may go (phase 2.4): wholly inside the view less `margin`, clear of every panel and bar (`panels`:
// the surfaces of the interface, nothing is ever drawn under them), and clear of the map's markers (`markers`: armies)
// unless it is the name of a state (`state_name`), which the markers may cover in part but never hide.
[[nodiscard]] bool label_fits(const ScreenBox& box, float view_w, float view_h, float margin, const std::vector<ScreenBox>& panels,
                              const std::vector<ScreenBox>& markers, bool state_name);

// Upper case for labels, keeping accented Latin letters (UTF-8).
[[nodiscard]] std::string to_upper(const std::string& text);

}  // namespace aeternum::game

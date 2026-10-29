#pragma once
// Topological validation of all province sets as one land partition
// (docs/topology.md). Works on the official files, without the game or
// OpenGL. Complements checks.hpp (per-set structure, rings, revisions,
// sources) with what needs every province at once:
//
//   duplicates       identical geometries, near-total overlaps
//   overlaps         areal overlaps classified (numeric, real, duplicate)
//   borders          neighbours whose borders run side by side without being
//                    shared, vertices a few metres apart
//   rings            repeated segments, zero-width spikes
//   multipart        tiny fragments far from the rest, parts touching
//   coordinates      projection round trip of every vertex
//   gaps             land not covered, classified (sliver, island, lake,
//                    land, unclassified) with the nearby provinces
//   graph            adjacency of the whole world (land border, point
//                    contact, proximity, declared straits and naval links),
//                    saved and compared
//
// Pairs come from a sort-and-sweep index over bounding boxes, never from a
// comparison of every province with every other.

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "geo/types.hpp"
#include "provinces/checks.hpp"
#include "provinces/model.hpp"
#include "provinces/report.hpp"

namespace aeternum::provinces {

struct TopologyTolerances {
    double numeric_overlap_km2 = 0.0001;  // below: rounding noise, not reported
    double overlap_km2 = 0.01;            // above: an areal overlap (same as Tolerances)
    double duplicate_fraction = 0.95;     // overlap covering this share of the smaller province = duplicate
    double near_vertex_m = 5.0;           // neighbours' vertices closer than this but not equal
    double border_gap_m = 500.0;          // a vertex this close to the neighbour's border but not on it
    double source_precision_m = 100.0;    // below: within the precision of Natural Earth 1:10m (counted, not listed)
    double sliver_width_km = 0.5;         // gaps thinner than this along borders or coasts: precision
    double fragment_fraction = 0.001;     // a part smaller than this share of the province...
    double fragment_far_km = 500.0;       // ...and farther than this from the other parts is suspicious
    double proximity_km = 10.0;           // provinces this close without touching: proximity edge
    double gap_km2 = 0.05;                // gaps smaller than this are ignored (Tolerances::gap_km2)
};

// One province of the global partition.
struct ProvinceRef {
    const Dataset* set = nullptr;
    const Province* province = nullptr;
    geo::Bounds bounds;
};

[[nodiscard]] std::vector<ProvinceRef> land_provinces(const std::vector<Dataset>& sets);

// Pairs of boxes that intersect (after growing them by `margin` degrees),
// including pairs across the antimeridian. Sorted, each pair once (i < j).
[[nodiscard]] std::vector<std::pair<std::uint32_t, std::uint32_t>> candidate_pairs(const std::vector<geo::Bounds>& boxes,
                                                                                    double margin);

struct GraphEdge {
    std::string a, b;  // a < b
    AdjacencyType type = AdjacencyType::LandBorder;
    double shared_km = 0.0;  // land border length
    double gap_km = 0.0;     // proximity distance
    friend bool operator==(const GraphEdge&, const GraphEdge&) = default;
};

struct AdjacencyGraph {
    std::vector<GraphEdge> edges;  // sorted by (a, b, type)
    [[nodiscard]] std::vector<std::string> neighbours(const std::string& id, AdjacencyType type) const;
};

// Land borders and point contacts from shared vertices of all sets; proximity
// within proximity_km; declared links of every set.
[[nodiscard]] AdjacencyGraph build_graph(const std::vector<Dataset>& sets, const TopologyTolerances& t);
[[nodiscard]] std::string graph_to_json(const AdjacencyGraph& graph);
[[nodiscard]] std::optional<AdjacencyGraph> graph_from_json(const std::string& text, std::string& error);
// Graph checks: unknown ids, duplicates, asymmetry of a saved graph against
// the one the geometries give now.
void check_graph(const AdjacencyGraph& graph, const std::vector<Dataset>& sets, Report& report);
void compare_graphs(const AdjacencyGraph& saved, const AdjacencyGraph& current, Report& report, const std::string& label);

struct TopologyOptions {
    TopologyTolerances tolerances;
    const geo::MultiPolygon* land = nullptr;   // gaps are checked only with land
    const geo::MultiPolygon* lakes = nullptr;  // lets gaps in lakes be told apart
    std::vector<std::string> only;             // incremental: these provinces and their neighbours
};

struct TopologyResult {
    AdjacencyGraph graph;
    std::size_t provinces = 0;
    std::size_t pairs_checked = 0;
    double land_km2 = 0, covered_land_km2 = 0, gap_km2 = 0;
};

[[nodiscard]] TopologyResult check_topology(const std::vector<Dataset>& sets, const TopologyOptions& options, Report& report);

// Incremental mode: the structural checks (check_integrity) of the listed
// provinces only, without the findings about a set as a whole (seeds, links,
// extent), which a partial set would get wrong. Returns how many of the ids
// were found.
std::size_t check_listed_integrity(const std::vector<Dataset>& sets, const std::vector<std::string>& ids, Report& report);

// The eight regions of the regional checks (docs/topology.md): europe
// (with the Mediterranean shores), africa, asia, north_america,
// central_america (with the Caribbean), south_america, oceania, islands
// (ocean islands without land neighbours).
inline constexpr std::string_view kRegions[] = {"europe", "africa", "asia", "north_america", "central_america",
                                                 "south_america", "oceania", "islands"};
[[nodiscard]] std::string region_of(const Province& province, bool has_land_neighbour);

}  // namespace aeternum::provinces

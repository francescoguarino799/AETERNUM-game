#pragma once
// Navigation network of the sea zones (docs/seas.md), computed from the
// official geometries of every set:
//
//   passages   two sea zones are connected where their boundaries coincide
//              over water for at least passage_min_km (zones are water, so a
//              shared boundary is a real passage; touching at a point is not)
//   types      open sea (wide passage), narrow passage, strait (a declared
//              strait lies on the passage)
//   coasts     a land province is coastal on a zone where the part of its
//              boundary shared with no other land province runs along the
//              zone (within coast_m); a coast is not a port
//   straits    position checked against the water, width measured across the
//              Natural Earth coast, provinces on the shores, consistency with
//              the passages
//
// The graph is deterministic, saved as JSON (aeternum-navigation/1) next to
// the sea set and in the game map, and compared with what the geometries give.

#include <optional>
#include <string>
#include <vector>

#include "geo/types.hpp"
#include "provinces/model.hpp"
#include "provinces/report.hpp"

namespace aeternum::provinces {

struct NavigationTolerances {
    double contact_m = 10.0;         // zone boundaries closer than this coincide (zones share their boundaries exactly)
    double passage_min_km = 1.0;     // shorter shared water boundary: a point contact, not navigable
    double narrow_km = 50.0;         // passages narrower than this are narrow (unless a strait is declared there)
    double coast_m = 1000.0;         // land boundary this close to a zone's coastline is coast (source coasts differ slightly)
    double coast_min_km = 1.0;       // less coast than this does not make a province coastal...
    double coast_min_fraction = 0.25;  // ...unless it is this share of a small island's perimeter
    double strait_reach_km = 150.0;  // a strait's point must lie this close to the passage between its zones
    double strait_search_km = 200.0;  // width measurement: farthest shore looked for
};

enum class PassageType { OpenSea, Narrow, Strait };

struct NavEdge {
    std::string a, b;  // a < b
    PassageType type = PassageType::OpenSea;
    double passage_km = 0;  // length of the shared water boundary
    geo::LonLat at;         // a point on the passage (for drawing and checks)
    std::string strait;     // declared strait on this passage, if any
};

struct ZoneNode {
    std::string id;
    SeaCategory category = SeaCategory::Sea;
    bool isolated = false;  // declared
    geo::LonLat at;         // representative point (label, routes)
    double area_km2 = 0;
};

struct CoastContact {
    std::string zone;
    double coast_km = 0;
};

struct LandCoast {
    std::string province;
    std::vector<CoastContact> zones;  // sorted by zone id
    double coast_km = 0;              // total coast along sea zones
    std::size_t island_parts = 0;     // parts with no land border at all (islands) touching the sea
};

struct StraitInfo {
    std::string id;
    std::vector<std::string> zones;
    bool in_water = false;
    std::string zone_at;                // zone containing the point
    std::optional<double> width_km;     // across the Natural Earth coast, if both shores were found
    std::vector<std::string> shores;    // land provinces on the shores
    bool connected = false;             // its zones share a passage
    std::optional<double> passage_distance_km;  // from the point to that passage
    std::optional<geo::LonLat> passage_at;      // nearest point of that passage
};

struct PointContact {
    std::string a, b;
    double shared_km = 0;
    geo::LonLat at;
};

struct NavigationGraph {
    std::vector<ZoneNode> zones;    // sorted by id
    std::vector<NavEdge> edges;     // sorted by (a, b)
    std::vector<LandCoast> coasts;  // coastal land provinces, sorted by id
    std::vector<StraitInfo> straits;
    std::vector<PointContact> point_contacts;  // touching zones without a navigable passage

    [[nodiscard]] const ZoneNode* zone(const std::string& id) const;
    [[nodiscard]] std::vector<std::string> neighbours(const std::string& zone) const;
    // Shortest route by distance between zone points (Dijkstra); empty when
    // unreachable. The route lists the zones crossed, both ends included.
    [[nodiscard]] std::vector<std::string> route(const std::string& from, const std::string& to) const;
    // Connected components of the zones, largest first, each sorted.
    [[nodiscard]] std::vector<std::vector<std::string>> components() const;
};

// `land`: Natural Earth land for strait widths (optional: widths stay unknown).
[[nodiscard]] NavigationGraph build_navigation(const std::vector<Dataset>& sets, const geo::MultiPolygon* land,
                                               const NavigationTolerances& t = {});

[[nodiscard]] std::string navigation_to_json(const NavigationGraph& graph);
[[nodiscard]] std::optional<NavigationGraph> navigation_from_json(const std::string& text, std::string& error);
[[nodiscard]] std::string_view to_string(PassageType v);

struct MaritimeCheckOptions {
    NavigationTolerances tolerances;
    const geo::MultiPolygon* land = nullptr;   // coverage of the water and zones on land need it
    const NavigationGraph* saved = nullptr;    // navigation.json, compared with the regenerated graph
    double overlap_km2 = 0.01;
    bool check_overlaps = true;
    double sliver_width_m = 5.0;  // overlaps narrower than this are rounding along a shared boundary
    double gap_km2 = 0.05;
};

struct MaritimeResult {
    double water_km2 = 0, covered_km2 = 0, gap_km2 = 0;
    std::size_t gap_pieces = 0;
};

// Sea checks (codes "sea.*", category "sea"): overlaps between zones, zones on
// land, water without zone, unknown or isolated zones, unreachable zones,
// straits, coast links, saved graph against the geometries.
MaritimeResult check_maritime(const std::vector<Dataset>& sets, const NavigationGraph& graph, const MaritimeCheckOptions& options,
                              Report& report);

}  // namespace aeternum::provinces

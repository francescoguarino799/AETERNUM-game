#pragma once
// Everything the engine needs to draw and query the planet, produced by the
// importer and loaded from data/geo/build/world.aegeo.
//
// Layers are kept strictly apart:
//   physical          land_*, lakes_*, rivers_*, marine     (Natural Earth)
//   modern_reference  modern_borders, modern_countries     (reference only)
//   provinces         provinces                            (game units)
//   sea zones         sea_zones                            (navigation areas, docs/seas.md)
// Ownership is NOT stored here: it comes from a campaign (campaign.hpp).

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "geo/map_layer.hpp"

namespace aeternum::world {

namespace layer_id {
inline constexpr std::string_view kLand110m = "land_110m";
inline constexpr std::string_view kLand50m = "land_50m";
inline constexpr std::string_view kLand10m = "land_10m";
inline constexpr std::string_view kLakes50m = "lakes_50m";
inline constexpr std::string_view kLakes10m = "lakes_10m";
inline constexpr std::string_view kRivers50m = "rivers_50m";
inline constexpr std::string_view kRivers10m = "rivers_10m";
inline constexpr std::string_view kMarine = "marine";
inline constexpr std::string_view kModernBorders = "modern_borders";
inline constexpr std::string_view kModernCountries = "modern_countries";
inline constexpr std::string_view kProvinces = "provinces";
inline constexpr std::string_view kRelief = "relief";        // mountain ranges (Natural Earth regions, Range/mtn)
inline constexpr std::string_view kGraticule = "graticule";  // meridians and parallels every 15 degrees
inline constexpr std::string_view kSeaZones = "sea_zones";   // sea zones of the navigation network
}  // namespace layer_id

struct ProvinceRecord {
    std::string id;
    std::string name;
    std::string set_id;
    std::string region;     // designer-defined, may be empty
    std::string continent;  // continent_id of the province (geographic attribute)
    std::string boundary_status;    // draft | in_review | verified | needs_revision | rejected
    std::string generation_method;  // automatic | manual | manual_corrected
    std::string geometry_source;    // generated_draft | gameplay_approximation | historical_reconstruction | adopted_dataset | modern_reference
    std::string kind;               // land (sea zones are SeaZoneRecord)
    std::string created_at;         // YYYY-MM-DD or "unknown" (official province metadata)
    std::string modified_at;
    geo::LonLat seed;
    geo::LonLat label_point;  // inside the shape
    double area_km2 = 0.0;
    std::uint32_t feature = 0;  // index in the "provinces" layer
    std::vector<std::uint32_t> neighbors;  // land adjacency (province indices)
    // Sea zones along the coast (indices in WorldMap::sea_zones): empty for an
    // interior province. A coast is not a port.
    std::vector<std::uint32_t> sea_zones;
    std::uint32_t island_parts = 0;  // parts that are islands touching the sea
};

// A navigable passage from a sea zone to another (docs/seas.md).
struct SeaLink {
    std::uint32_t zone = 0;   // the other zone
    std::string type;         // open_sea | narrow | strait
    double passage_km = 0.0;  // length of the shared water boundary
    geo::LonLat at;           // a point on the passage
    std::string strait;       // strait ids on this passage (comma separated), may be empty
};

// A sea zone: a navigation area, never political territory.
struct SeaZoneRecord {
    std::string id;
    std::string name;
    std::string category;  // ocean | sea | gulf | strait | inland_sea
    std::string basin;     // region of the sea set (e.g. "Oceano Atlantico")
    std::string boundary_status;
    bool isolated = false;  // declared not connected to the world ocean
    geo::LonLat label_point;
    double area_km2 = 0.0;
    std::uint32_t feature = 0;  // index in the "sea_zones" layer
    std::vector<SeaLink> links;
    std::vector<std::uint32_t> coasts;  // coastal land provinces (indices in WorldMap::provinces)
};

struct StraitRecord {
    std::string id;
    std::string name;
    geo::LonLat at;
    std::uint32_t zone_a = 0, zone_b = 0;  // indices in WorldMap::sea_zones
    double width_km = -1.0;                // measured on Natural Earth 1:10m, -1 = unknown
    std::string position_source;           // ne:<feature> | manual
    std::vector<std::uint32_t> shores;     // land provinces on the shores
};

// A map label from the data (never placed by hand): oceans and seas from the
// Natural Earth marine polygons, continents and mountain ranges from the
// Natural Earth physical regions. Province names come from the records.
struct MapLabel {
    std::string text;   // Italian name where Natural Earth has one
    std::string kind;   // continent | ocean | sea | range | desert
    geo::LonLat at;     // inside the largest polygon of the feature
    int rank = 0;       // Natural Earth scalerank: 0 = most important
    double area_km2 = 0.0;
};

struct WorldMap {
    std::uint64_t fingerprint = 0;  // hash of sources + definitions + importer version
    std::string source_summary;     // e.g. "Natural Earth 5.1.2"
    std::vector<geo::MapLayer> layers;
    std::vector<ProvinceRecord> provinces;
    std::vector<MapLabel> labels;
    std::vector<SeaZoneRecord> sea_zones;
    std::vector<StraitRecord> straits;

    [[nodiscard]] const geo::MapLayer* layer(std::string_view id) const {
        for (const geo::MapLayer& l : layers) {
            if (l.id == id) return &l;
        }
        return nullptr;
    }

    [[nodiscard]] const ProvinceRecord* province(std::string_view id) const {
        for (const ProvinceRecord& p : provinces) {
            if (p.id == id) return &p;
        }
        return nullptr;
    }
};

}  // namespace aeternum::world

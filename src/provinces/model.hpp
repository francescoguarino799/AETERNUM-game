#pragma once
// Official province model (docs/provinces.md).
//
//   data/world/provinces/<set>/set.json          region definition, seeds for
//                                                draft generation, straits,
//                                                documented exceptions
//   data/world/provinces/<set>/provinces.geojson official geometries with
//                                                status, method, sources, revision
//
// Ownership is not here: it belongs to campaigns. Province ids never change
// when names, owners or shapes change.

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "geo/types.hpp"
#include "sources/model.hpp"

namespace aeternum::provinces {

inline constexpr std::string_view kSetSchema = "aeternum-province-set/2";
inline constexpr std::string_view kProvincesSchema = "aeternum-provinces/2";
// Older file schemas this version still reads (migrated in memory, see docs/provinces.md).
inline constexpr std::string_view kProvincesSchemaV1 = "aeternum-provinces/1";

// How the current geometry was produced.
enum class GenerationMethod { Automatic, Manual, ManualCorrected };

// What the geometry claims to be. Geographic accuracy and historical
// verification are different things: only historical_reconstruction and
// adopted_dataset make a historical claim, and only with historical sources.
enum class GeometrySource {
    GeneratedDraft,            // algorithmic draft over Natural Earth coasts; no historical claim
    GameplayApproximation,     // drawn or corrected by a contributor for gameplay (was "manual_drawing")
    HistoricalReconstruction,  // drawn from historical sources (source_refs required)
    AdoptedDataset,            // taken as is from a registered historical dataset (source_refs required)
    ModernReference,           // follows contemporary administrative or cartographic data (e.g. ISTAT); never historical
};
inline constexpr std::size_t kGeometrySourceCount = 5;

enum class Coverage {
    CompleteLand,  // every bit of land inside the extent must belong to a province
    Partial,       // the set is still being expanded; gaps are reported, not errors
};

// Geographic nature of a province. Land provinces are political territory;
// sea zones (docs/seas.md) are navigation areas, never owned like land; lake
// zones can be stored but are not supported yet.
enum class ProvinceKind { Land, Sea, Lake };

// What kind of water a sea zone is. "Inland sea": water not connected to the
// world ocean (the Caspian), navigable inside but isolated by geography.
enum class SeaCategory { Ocean, Sea, Gulf, Strait, InlandSea };

// Sea-zone attributes (kind "sea" only).
struct SeaInfo {
    SeaCategory category = SeaCategory::Sea;
    // Natural Earth marine features (English names) the zone was built from.
    std::vector<std::string> features;
    // Declared isolation: the zone is expected to have no navigable link to
    // the other zones (e.g. the Caspian); the validator then does not report it.
    bool isolated = false;
    std::string isolation_note;
};

enum class LinkType { Strait, Naval };

// Rename changes attributes only, Migrated only the file schema: neither
// touches the geometry, so neither reopens a review.
enum class HistoryAction { Generated, Edit, Review, Migrated, Rename, Repair };

// Why an id stopped being used. Retired ids are never reused.
enum class RetireReason { Split, Merge, Replace, Retire };

struct HistoryEvent {
    std::string at;  // YYYY-MM-DD
    std::string by;  // github:<user>, person:<name>, assistant:<name>, automation:<name>
    HistoryAction action = HistoryAction::Edit;
    std::optional<sources::ReviewStatus> from;  // review events only
    std::optional<sources::ReviewStatus> to;
    std::string note;
    std::string geometry_hash;  // geometry after this event
    std::string tool;           // optional: program that produced the change ("aeternum_provinces 0.2.0", "qgis 3.40")
};

struct Revision {
    std::string created_at;              // YYYY-MM-DD of the first history event
    std::string modified_at;             // YYYY-MM-DD of the last history event
    std::string geometry_hash;           // last recorded geometry
    std::string verified_geometry_hash;  // geometry that was approved (empty unless verified)
    std::vector<HistoryEvent> history;
};

// Language variant of the name ("la": "Mediolanum"). Keys are BCP 47 tags;
// the sources of a name are provenance claims (field "names.<lang>").
struct NameVariant {
    std::string lang;
    std::string name;
};

struct Province {
    std::string id;    // stable key: never derived from name, order or position
    std::string name;  // main name shown in the game
    std::vector<NameVariant> names;
    ProvinceKind kind = ProvinceKind::Land;
    std::optional<SeaInfo> sea;  // kind "sea" only
    std::string region_id;
    std::string continent_id;
    sources::ReviewStatus boundary_status = sources::ReviewStatus::Draft;
    GenerationMethod generation_method = GenerationMethod::Automatic;
    GeometrySource geometry_source = GeometrySource::GeneratedDraft;
    std::vector<sources::Citation> source_refs;  // sources of the GEOMETRY only
    std::string notes;
    std::vector<std::string> predecessors;  // retired ids this province was split, merged or replaced from
    std::optional<double> area_km2;  // derived, stored for review; checked against the geometry
    Revision revision;

    std::string geometry_type;      // as written in the file
    geo::MultiPolygon raw_geometry; // rings exactly as written (closing points included)
    geo::MultiPolygon geometry;     // closing points dropped, otherwise untouched
    std::size_t feature_index = 0;  // position in provinces.geojson
};

// Tombstone of an id that is no longer used. Kept forever in
// provinces.geojson ("retired") so the id cannot come back with another meaning.
struct RetiredProvince {
    std::string id;
    std::string name;  // last name, for readers of old saves and campaigns
    std::string at;
    std::string by;
    RetireReason reason = RetireReason::Retire;
    std::vector<std::string> successors;  // ids that took over its land (empty for retire)
    std::string note;
    std::string last_geometry_hash;
};

struct Region {
    std::string id;
    std::string name;
};

struct Seed {
    std::string id;
    geo::LonLat seed;
    std::string seed_source;
    std::string name;       // used only when a draft creates a new province
    std::string region_id;  // idem
};

struct Link {
    std::string a;
    std::string b;
    LinkType type = LinkType::Strait;
    std::string note;
};

// generation.method "sea_zones" (docs/seas.md): one zone from the water of
// one or more Natural Earth marine features. Several zones naming the same
// feature split it among their seeds (a documented gameplay convention).
struct SeaZoneRule {
    std::string id;
    std::string name;
    std::string name_en;
    SeaCategory category = SeaCategory::Sea;
    std::string region_id;  // basin (a region of the set)
    std::vector<std::string> features;
    std::optional<geo::LonLat> seed;
    bool isolated = false;
    std::string note;
};

// A strait or strategic passage (docs/seas.md): a place where two sea zones
// connect through a narrow passage. Geography only: crossing conditions are
// stored for later phases and have no effect yet.
struct Strait {
    std::string id;
    std::string name;
    std::string name_en;
    geo::LonLat at;
    // "ne:<feature>" when the position is the representative point of a
    // Natural Earth marine feature, "manual" when entered by hand.
    std::string position_source;
    std::vector<std::string> zones;  // the sea zones it connects (two)
    std::string crossing = "open";   // reserved for later phases: always "open" now
    sources::ReviewStatus status = sources::ReviewStatus::Draft;
    std::string note;
};

// A documented exception downgrades matching issues (code + province) to
// "exception": still reported, never blocking.
struct DocumentedException {
    std::string code;
    std::string province;  // empty = whole set
    std::string note;
};

// How the extent of a set is given.
enum class ExtentMode {
    Ring,         // a hand-drawn ring in set.json
    Provinces,    // the union of the set's own provinces (sets built from administrative units)
    WorldExcept,  // the whole world minus the extents of other sets (the world set)
};

// How land borders are found.
enum class AdjacencyMode {
    Sampled,      // boundaries sampled every ~200 m (any data, e.g. hand-drawn)
    SharedEdges,  // exact shared edges (topological data such as administrative units)
};

// Rules that turn modern administrative units into provisional provinces
// (generation.method "admin_units"). Every value is documented in docs/world.md.
struct AdminRules {
    double small_country_km2 = 3000;       // a country smaller than this is one province
    double fragmented_median_km2 = 3000;   // countries whose median unit is smaller are grouped by region...
    double region_min_median_km2 = 1000;   // ...when the regions then have a median in this range
    double region_max_median_km2 = 40000;
    double tiny_km2 = 1000;                // smaller units join the same-country neighbour with the longest shared border
    double island_merge_km = 100;          // isolated tiny units join the nearest same-country province within this distance
    std::vector<std::pair<std::string, std::string>> country_mode;  // ADM0_A3 -> "units" | "region" | "country"
};

struct ProvinceSetDefinition {
    std::string id;
    std::string name;
    std::string purpose;  // "pilot", "production", ...
    std::string description;
    geo::MultiPolygon extent;
    ExtentMode extent_mode = ExtentMode::Ring;
    std::vector<std::string> extent_except;  // WorldExcept: ids of the sets left out
    AdjacencyMode adjacency = AdjacencyMode::Sampled;
    std::string generation_method = "voronoi_land";  // "voronoi_land" | "admin_units"
    std::string admin_dataset = "admin1_10m";        // manifest dataset of the units (admin_units)
    std::vector<std::pair<std::string, std::vector<std::string>>> assign;  // admin_units: province id -> unit codes
    std::optional<AdminRules> admin_rules;           // admin_units without assign: automatic grouping
    std::vector<std::string> exclude_units_of;       // admin_units: units already used by these sets are skipped
    std::string marine_dataset = "marine_10m";       // sea_zones: manifest dataset of the marine features
    std::vector<SeaZoneRule> sea_zones;              // sea_zones: the zones and their features
    std::vector<Strait> straits;                     // sea sets: straits and strategic passages
    Coverage coverage = Coverage::Partial;
    std::string continent_id;  // default for new drafts
    std::vector<Region> regions;
    std::vector<Seed> seeds;
    std::vector<Link> links;
    std::vector<DocumentedException> exceptions;
};

struct Dataset {
    std::filesystem::path dir;
    ProvinceSetDefinition set;
    std::vector<Province> provinces;
    std::vector<RetiredProvince> retired;
    std::string file_schema;  // schema of provinces.geojson as read; kProvincesSchema after migration

    [[nodiscard]] Province* find(std::string_view id);
    [[nodiscard]] const RetiredProvince* find_retired(std::string_view id) const;
    [[nodiscard]] const Province* find(std::string_view id) const;
    [[nodiscard]] std::filesystem::path set_file() const { return dir / "set.json"; }
    [[nodiscard]] std::filesystem::path provinces_file() const { return dir / "provinces.geojson"; }
};

inline constexpr std::string_view kContinents[] = {"africa",  "antarctica",    "asia",          "europe",
                                                   "oceania", "north_america", "south_america"};

[[nodiscard]] std::string_view to_string(GenerationMethod v);
[[nodiscard]] std::string_view to_string(GeometrySource v);
[[nodiscard]] std::string_view to_string(Coverage v);
[[nodiscard]] std::string_view to_string(LinkType v);
[[nodiscard]] std::string_view to_string(HistoryAction v);
[[nodiscard]] std::string_view to_string(ProvinceKind v);
[[nodiscard]] std::string_view to_string(SeaCategory v);
[[nodiscard]] std::optional<SeaCategory> parse_sea_category(std::string_view s);
[[nodiscard]] std::string_view to_string(RetireReason v);
[[nodiscard]] std::optional<ProvinceKind> parse_province_kind(std::string_view s);
[[nodiscard]] std::optional<RetireReason> parse_retire_reason(std::string_view s);

// Province ids: lowercase snake_case, at most 64 characters, starting with a
// letter (the key rule shared with campaigns, world::is_valid_key).
[[nodiscard]] bool is_valid_province_id(std::string_view id);
// BCP 47 language tag in the simple form used here: "it", "la", "fr", "de-CH", "grc".
[[nodiscard]] bool is_valid_lang_tag(std::string_view tag);
[[nodiscard]] std::optional<GenerationMethod> parse_generation_method(std::string_view s);
[[nodiscard]] std::optional<GeometrySource> parse_geometry_source(std::string_view s);
[[nodiscard]] std::optional<Coverage> parse_coverage(std::string_view s);
[[nodiscard]] std::optional<LinkType> parse_link_type(std::string_view s);
[[nodiscard]] std::optional<HistoryAction> parse_history_action(std::string_view s);

// Geometry fingerprint independent of cosmetic differences (ring start
// vertex, orientation, polygon order, precision beyond 1e-7 degrees).
[[nodiscard]] std::string geometry_hash(const geo::MultiPolygon& geometry);

}  // namespace aeternum::provinces

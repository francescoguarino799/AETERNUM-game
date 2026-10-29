#pragma once
// Province validator: geometry integrity, relations between provinces,
// adjacency, coverage, revision protection and source references.
// Every tolerance is explicit (docs/provinces.md, "Tolleranze").

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "geo/types.hpp"
#include "provinces/model.hpp"
#include "provinces/report.hpp"
#include "sources/model.hpp"

namespace aeternum::provinces {

struct Tolerances {
    double overlap_km2 = 0.01;            // overlaps smaller than this are numerical noise
    double gap_km2 = 0.05;                // unassigned land pieces smaller than this are ignored
    double outside_extent_km2 = 0.05;     // province area allowed outside the set extent
    double sea_warning_fraction = 0.01;   // province area over sea: warning above 1% ...
    double sea_warning_km2 = 1.0;         // ... and 1 km2
    double sea_error_fraction = 0.25;     // error above 25%
    double shared_border_min_km = 1.0;    // shorter shared borders are only a point contact
    double contact_km = 0.05;             // boundaries closer than 50 m are touching
    double strait_max_km = 30.0;          // land gaps up to this width may be a strait
    bool list_gaps = true;                // false: gaps only in the summary (the topology check lists them)
    double area_metadata_fraction = 0.005;// stored area_km2 may differ by 0.5%
};

struct CheckOptions;
struct CheckOptions {
    Tolerances tolerances;
    std::string today;                           // YYYY-MM-DD, for dates in the history
    const sources::Registry* registry = nullptr; // source checks skipped when null
    const geo::MultiPolygon* land = nullptr;     // land/coverage checks skipped when null
};

enum class AdjacencyType {
    LandBorder,       // shared land boundary of at least shared_border_min_km
    PointContact,     // touch at a point or along a very short stretch
    SeaContact,       // boundaries meet only over water
    Strait,           // declared strait link across a narrow sea
    Naval,            // declared naval link (future sea zones)
    StraitCandidate,  // separated by a narrow sea, not declared: needs a decision
    Proximity,        // close (proximity_km) without touching: not a border (graph only)
};

struct Adjacency {
    std::string a;
    std::string b;
    AdjacencyType type = AdjacencyType::LandBorder;
    double shared_km = 0.0;  // approximate length of the shared boundary
    double gap_km = 0.0;     // minimum distance when not touching
    std::optional<geo::LonLat> at;  // a shared vertex (topological data), for locating point contacts
};

struct CoverageSummary {
    double land_km2 = 0.0;      // land inside the extent
    double covered_km2 = 0.0;   // land inside the extent covered by provinces
    std::map<std::string, double> km2_by_status;
    std::map<std::string, std::size_t> count_by_status;
    double automatic_km2 = 0.0;
    double manual_km2 = 0.0;
    double gap_km2 = 0.0;
    std::size_t gap_pieces = 0;
    std::size_t provinces_with_errors = 0;
    bool fully_verified = false;
};

struct ValidationResult {
    Report report;
    std::vector<Adjacency> adjacency;
    std::optional<CoverageSummary> coverage;
};

void check_integrity(const Dataset& dataset, Report& report);
void check_revisions(const Dataset& dataset, const std::string& today, Report& report);
void check_sources(const Dataset& dataset, const sources::Registry& registry, Report& report);
[[nodiscard]] std::vector<Adjacency> compute_adjacency(const Dataset& dataset, const Tolerances& tolerances,
                                                       const geo::MultiPolygon* land);
// Straits can be measured only against the land: without it declared links are not checked.
void check_adjacency(const Dataset& dataset, const std::vector<Adjacency>& adjacency, Report& report,
                     bool land_known = true);
[[nodiscard]] CoverageSummary check_coverage(const Dataset& dataset, const geo::MultiPolygon& land,
                                             const Tolerances& tolerances, Report& report);
void check_across_sets(const std::vector<Dataset>& datasets, Report& report);

[[nodiscard]] ValidationResult validate_dataset(const Dataset& dataset, const CheckOptions& options);

[[nodiscard]] std::string_view to_string(AdjacencyType type);

// Land restricted to the extent of a set (shared by validator and generator).
[[nodiscard]] geo::MultiPolygon land_in_extent(const geo::MultiPolygon& land, const geo::MultiPolygon& extent);

}  // namespace aeternum::provinces

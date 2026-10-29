#pragma once
// Draft generation: Voronoi partition of the real land among the seeds of a
// set (world/partition.hpp). Only automatic drafts are (re)generated; every
// other geometry is preserved and its area is excluded from the drafts.

#include <set>
#include <string>
#include <vector>

#include "geo/types.hpp"
#include "provinces/admin_units.hpp"
#include "provinces/model.hpp"
#include "provinces/report.hpp"

namespace aeternum::provinces {

inline constexpr std::string_view kCoastSourceId = "natural_earth_5_1_2";

struct GenerateOptions {
    std::string today;
    std::string by = "automation:aeternum_provinces";
    std::string note;  // recorded in the history instead of the default text
    std::string coast_version = "5.1.2";  // Natural Earth version of the land used (pinned in source_refs)
    // false (default): seeds of protected provinces still compete, so land
    // they no longer cover stays unassigned and is reported as a gap.
    // true: an explicit choice to let the neighbouring drafts take that land
    // (used after a province was redrawn smaller, e.g. on a modern reference).
    bool fill_around_protected = false;
    // admin_units: also regenerate manual provinces that are not under review or
    // verified (an explicit choice, e.g. when a set changes method).
    bool include_manual = false;
};

struct GenerateResult {
    Dataset dataset;  // the updated dataset (not written to disk)
    std::vector<std::string> created, updated, unchanged, preserved, orphaned, retired;
    Report report;    // parameters and partition problems
};

[[nodiscard]] GenerateResult generate_drafts(const Dataset& input, const geo::MultiPolygon& land,
                                             const GenerateOptions& options);

// generation.method "admin_units" (provinces/admin_units.hpp): provinces from
// modern administrative units, by explicit assignment or by rules. Units in
// excluded_codes (used by other sets) are skipped; taken_ids are ids of other
// sets. Existing provinces keep their id through their unit list.
[[nodiscard]] GenerateResult generate_admin_units(const Dataset& input, const std::vector<AdminUnit>& units,
                                                  const std::set<std::string>& excluded_codes,
                                                  const std::set<std::string>& taken_ids, const GenerateOptions& options);
// Unit codes used by the provinces of a set (from their "units=" locators).
[[nodiscard]] std::set<std::string> admin_units_used(const Dataset& dataset);

}  // namespace aeternum::provinces

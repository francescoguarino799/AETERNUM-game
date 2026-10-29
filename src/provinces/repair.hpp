#pragma once
// Controlled repairs of province geometries (docs/topology.md §6).
//
// Only repairs that cannot change the meaning of a province are attempted:
//   remove_duplicate_vertices   the same vertex twice in a row
//   remove_spikes               zero-width spikes (out to a point and straight back)
//   normalize_orientation       outer rings counter-clockwise, holes clockwise
//   drop_degenerate_rings       rings with no area (fewer than 3 distinct points)
// Each repair runs on a copy and is kept only if the province has no new
// geometry error, its area changes by less than the tolerance and the
// borders it shares with its neighbours keep their length. Anything else is
// rejected and stays a finding for manual review. Verified (and in-review)
// provinces are skipped unless include_verified is set with a reason.

#include <string>
#include <vector>

#include "provinces/model.hpp"

namespace aeternum::provinces {

struct RepairOptions {
    std::string by;      // author recorded in the history
    std::string today;   // YYYY-MM-DD
    bool include_verified = false;
    std::string reason;  // required with include_verified
    double max_area_change_km2 = 0.001;      // absolute tolerance...
    double max_area_change_fraction = 1e-6;  // ...or relative, whichever is larger
    double max_border_change_km = 0.001;     // shared border length with each neighbour
};

struct RepairAction {
    std::string set, province;
    std::vector<std::string> operations;  // what was (or would be) done
    double area_before_km2 = 0, area_after_km2 = 0;
    std::string hash_before, hash_after;
    bool applied = false;
    std::string rejected;  // reason when not applied
};

struct RepairResult {
    Dataset dataset;  // with the accepted repairs (nothing written)
    std::vector<RepairAction> actions;
};

[[nodiscard]] RepairResult plan_repairs(const Dataset& dataset, const RepairOptions& options);
[[nodiscard]] std::string repair_log_json(const std::vector<RepairAction>& actions, const std::string& backup);

}  // namespace aeternum::provinces

#pragma once
// Provisional provinces from modern first-level administrative units
// (Natural Earth admin-1, docs/world.md). The units give real, recognisable
// boundaries that follow coasts, rivers and watersheds where the modern
// borders do; they are modern data and never a claim about 1444.
//
//   assign  explicit province -> units table (the Italian pilot)
//   rules   automatic grouping by documented thresholds (the world set):
//           1. a country smaller than small_country_km2 is one province;
//           2. an over-fragmented country is grouped by its own administrative
//              regions when that gives regions of plausible size;
//           3. a tiny unit joins the same-country neighbour with the longest
//              shared border (isolated islets: the nearest same-country province);
//           4. everything else stays one unit = one province.

#include <optional>
#include <string>
#include <vector>

#include "geo/issues.hpp"
#include "geo/types.hpp"
#include "geodata/geodata.hpp"
#include "provinces/model.hpp"
#include "provinces/report.hpp"

namespace aeternum::provinces {

struct AdminUnit {
    std::string code;          // NE adm1_code, e.g. "ITA-5442" (stable key)
    std::string name;          // NE name
    std::string name_it;       // NE name_it (may be empty)
    std::string region;        // NE region (administrative level above, may be empty)
    std::string country;       // ADM0_A3
    std::string country_name;
    std::string country_name_it;
    std::string continent_id;  // from the country (kContinents)
    geo::MultiPolygon geometry;  // cleaned, open rings
    double area_km2 = 0;
};

// Reads the units of `dataset_id` from the Natural Earth manifest and the
// continent of each country from countries_50m.
[[nodiscard]] std::optional<std::vector<AdminUnit>> load_admin_units(const geodata::Paths& paths,
                                                                     const std::string& dataset_id, geo::IssueLog& log);

// Land of the game map (Natural Earth 1:10m land + minor islands) that no
// unit covers: islets missing from admin-1 and slivers where the two
// coastlines differ. Each piece joins the nearest unit within max_km (by
// vertex distance), so every set built from the units covers the game land
// the same way. Pieces farther away stay uncovered and are reported.
struct IslandAttachment {
    std::size_t pieces = 0, attached = 0, left = 0;
    double attached_km2 = 0, left_km2 = 0;
};
IslandAttachment attach_uncovered_land(std::vector<AdminUnit>& units, const geo::MultiPolygon& land, double max_km);

struct AdminGroup {
    std::string id;     // proposed stable id (kept from an existing province when the units match)
    std::string name;
    std::string rule;   // "unit", "country", "region", "merged" (+ details)
    std::string country;
    std::string country_name;  // Italian where Natural Earth has it
    std::string continent_id;
    std::vector<std::size_t> units;  // indices into the unit list
    double area_km2 = 0;
};

// Groups the units not marked in `excluded` by the rules.
[[nodiscard]] std::vector<AdminGroup> group_admin_units(const std::vector<AdminUnit>& units, const std::vector<bool>& excluded,
                                                        const AdminRules& rules, Report& report);

// Stable key of a group: its sorted unit codes joined by ','. Stored in the
// province's source locator ("units=...") so a regeneration keeps the id.
[[nodiscard]] std::string group_key(const std::vector<AdminUnit>& units, const std::vector<std::size_t>& members);

// Rounds to the 1e-7 degree grid of the official files, removes duplicate
// vertices and zero-width spikes, then splits pinches: what is validated is
// exactly what is written and read back. A spike's two ends count as the
// same point within `spike_tolerance` degrees (default ~10 cm).
[[nodiscard]] geo::MultiPolygon snap_to_file_grid(const geo::MultiPolygon& polygons, double spike_tolerance = 1e-6);

// Splits rings that touch themselves at a vertex into simple outer rings and holes.
[[nodiscard]] geo::MultiPolygon split_pinches(const geo::MultiPolygon& polygons);

// ASCII lowercase snake_case slug for ids ("Valle d'Aosta" -> "valle_d_aosta").
[[nodiscard]] std::string slug(std::string_view text);

}  // namespace aeternum::provinces

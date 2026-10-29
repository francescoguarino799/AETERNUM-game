#pragma once
// Reading and writing the official province format.

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "provinces/model.hpp"
#include "provinces/report.hpp"

namespace aeternum::provinces {

[[nodiscard]] std::optional<ProvinceSetDefinition> parse_set(std::string_view text, std::string_view context,
                                                             Report& report);
// File-level content of provinces.geojson besides the features.
struct ProvincesFileExtras {
    std::string schema;  // as written: kProvincesSchema or an older readable schema
    std::vector<RetiredProvince> retired;
};

// Reads schema 2 and, migrating in memory, schema 1 (kind = land, dates from
// the history). Problems are reported with the feature and field involved.
[[nodiscard]] std::optional<std::vector<Province>> parse_provinces(std::string_view text, std::string_view context,
                                                                   const std::string& set_id, Report& report,
                                                                   ProvincesFileExtras* extras = nullptr);

// set.json + provinces.geojson of one directory. A missing provinces.geojson
// yields an empty province list (a set that has not been drafted yet).
[[nodiscard]] std::optional<Dataset> load_dataset(const std::filesystem::path& dir, Report& report);

// Every set directory under data/world/provinces, sorted.
[[nodiscard]] std::vector<std::filesystem::path> dataset_dirs(const std::filesystem::path& provinces_root);

// Canonical, diff-friendly GeoJSON (one ring per line, 7 decimals, closed
// rings, fixed key order). Writes atomically. Returns "" or an error.
[[nodiscard]] std::string save_provinces(const Dataset& dataset);
[[nodiscard]] std::string provinces_to_geojson(const std::string& set_id, const std::vector<Province>& provinces,
                                               const std::vector<RetiredProvince>& retired = {});

// Rewrites provinces.geojson in the current schema after copying the original
// to provinces.geojson.<old schema>.bak (never overwritten). Geometries,
// statuses and hashes are unchanged; a "migrated" event is added to every
// province. Returns "" or an error; does nothing if already current.
[[nodiscard]] std::string migrate_provinces_file(Dataset& dataset, const std::string& by, const std::string& today);

// Union of the land provinces (extent of an "extent": "provinces" set).
[[nodiscard]] geo::MultiPolygon union_of_provinces(const Dataset& dataset);
// Resolves "extent": {"world_except": [...]} once every set is loaded.
void resolve_extents(std::vector<Dataset>& datasets, Report& report);

// created_at / modified_at implied by the history ("unknown" when empty).
void derive_dates(Province& p);

// Closing points dropped; nothing else changed.
[[nodiscard]] geo::MultiPolygon open_rings(const geo::MultiPolygon& raw);
// Closing point appended to every ring, as written to GeoJSON.
[[nodiscard]] geo::MultiPolygon closed_rings(const geo::MultiPolygon& open);

}  // namespace aeternum::provinces

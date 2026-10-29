#pragma once
// Shared access to the downloaded geographic data: repository paths, the
// Natural Earth download manifest, and the cleaned 1:10m land used as the
// physical reference by the importer and by the province tools.

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "geo/geojson.hpp"
#include "geo/issues.hpp"
#include "geo/types.hpp"

namespace aeternum::geodata {

struct Paths {
    std::filesystem::path root;
    [[nodiscard]] std::filesystem::path manifest() const { return root / "data/geo/sources.json"; }
    [[nodiscard]] std::filesystem::path raw_dir() const { return root / "data/geo/raw"; }
    [[nodiscard]] std::filesystem::path provinces_dir() const { return root / "data/world/provinces"; }
    [[nodiscard]] std::filesystem::path registry() const { return root / "data/sources/registry.json"; }
    [[nodiscard]] std::filesystem::path output() const { return root / "data/geo/build/world.aegeo"; }
    [[nodiscard]] std::filesystem::path report() const { return root / "data/geo/build/import_report.txt"; }
    [[nodiscard]] std::filesystem::path reports_dir() const { return root / "build/reports"; }
};

struct Dataset {
    std::string id;
    std::string file;
    std::string layer;  // "physical" | "modern_reference"
};

struct Manifest {
    std::string provider;
    std::string version;
    std::vector<Dataset> datasets;
    [[nodiscard]] const Dataset* find(const std::string& id) const;
};

[[nodiscard]] std::optional<Manifest> load_manifest(const std::filesystem::path& path, geo::IssueLog& log);

// Validates, repairs and splits at the antimeridian every polygon of a feature.
[[nodiscard]] geo::MultiPolygon clean_polygons(const geo::Feature& feature, const std::string& context,
                                               geo::IssueLog& log);

// Natural Earth 1:10m land plus minor islands, cleaned exactly as the
// importer does. Optional `within` keeps only polygons touching that box.
[[nodiscard]] std::optional<geo::MultiPolygon> load_fine_land(const Paths& paths, geo::IssueLog& log,
                                                              const geo::Bounds* within = nullptr);

// Reads one manifest dataset as GeoJSON (for reference exports).
[[nodiscard]] std::optional<geo::GeoJsonDocument> load_dataset(const Paths& paths, const Manifest& manifest,
                                                               const std::string& dataset_id,
                                                               std::vector<std::string> keep_properties,
                                                               geo::IssueLog& log);

// Repository root: the first ancestor of `start` holding data/geo/sources.json.
[[nodiscard]] std::filesystem::path find_root(const std::filesystem::path& start);

}  // namespace aeternum::geodata

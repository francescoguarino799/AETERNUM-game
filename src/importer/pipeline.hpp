#pragma once
// The geographic import pipeline: data/geo/raw (Natural Earth GeoJSON) +
// data/world/provinces -> WorldMap -> data/geo/build/world.aegeo.
//
//   read -> validate/repair -> split at antimeridian -> triangulate -> layers
//   official province geometries -> repaired copy -> adjacency -> province layer

#include <cstdint>
#include <filesystem>
#include <iosfwd>
#include <optional>
#include <string>
#include <vector>

#include "geo/issues.hpp"
#include "geodata/geodata.hpp"
#include "world/world_map.hpp"

namespace aeternum::importer {

// Bump whenever the importer would produce different output for the same input.
inline constexpr std::uint32_t kImporterVersion = 8;

// Paths and manifest are shared with the province tools (src/geodata).
using Paths = geodata::Paths;
using Dataset = geodata::Dataset;
using Manifest = geodata::Manifest;
using geodata::load_manifest;

// Hash of everything the output depends on (manifest, raw file sizes,
// province definitions, importer version). Same inputs = same fingerprint.
[[nodiscard]] std::uint64_t compute_fingerprint(const Paths& paths);

struct LayerStats {
    std::string id;
    std::size_t features = 0;
    std::size_t vertices = 0;
    std::size_t triangles = 0;
    double area_km2 = 0.0;
};

struct ImportResult {
    std::optional<world::WorldMap> map;
    geo::IssueLog log;
    std::vector<LayerStats> stats;
};

// Runs the whole pipeline. `progress` receives one line per stage.
[[nodiscard]] ImportResult run_import(const Paths& paths, std::ostream& progress);

// Writes `result.log` and the layer statistics as a text report.
void write_report(const std::filesystem::path& path, const ImportResult& result);

}  // namespace aeternum::importer

#pragma once
// Reference layers for drawing: derived WGS84 copies of registered datasets
// (data/reference/build/<dataset>/<layer>.geojson, written by
// `aeternum_provinces import-reference`). They are shown under the province
// being edited, can be snapped to and copied from; they are never game data.

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "geo/types.hpp"

namespace aeternum::editor {

struct ReferenceFeature {
    std::string id;    // ref_id (e.g. ISTAT COD_REG)
    std::string name;  // ref_name (e.g. "Valle d'Aosta/Vallée d'Aoste")
    geo::MultiPolygon geometry;  // open rings
    geo::Bounds bounds;
};

struct ReferenceLayer {
    std::string name;             // file stem: "regioni", "province", "comuni"
    std::string dataset;          // parent directory: "istat_2026_g"
    std::string source;           // registry id from the file header
    std::string dataset_version;  // from the file header
    std::vector<ReferenceFeature> features;

    [[nodiscard]] const ReferenceFeature* at(geo::LonLat point) const;
    [[nodiscard]] const ReferenceFeature* find(const std::string& id) const;
    // Nearest reference vertex within `tolerance` degrees (screen-like distance).
    [[nodiscard]] std::optional<geo::LonLat> nearest_vertex(geo::LonLat point, double tolerance) const;
};

// Reads one derived reference file. The header must name a source.
[[nodiscard]] std::optional<ReferenceLayer> load_reference(const std::filesystem::path& path, std::string& error);

// Every *.geojson under data/reference/build/*/, sorted (comuni last: largest).
[[nodiscard]] std::vector<std::filesystem::path> reference_files(const std::filesystem::path& root);

}  // namespace aeternum::editor

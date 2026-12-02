#pragma once
// Minimal ESRI shapefile reader for reference datasets (polygon shapes, DBF
// attributes, .prj coordinate system). Only what the reference importer
// needs: types 5, 15 and 25 (Polygon, PolygonZ, PolygonM; Z and M ignored)
// and 3, 13, 23 (PolyLine and its Z/M forms: river centrelines for the
// environment import),
// character and numeric DBF fields read as text, UTF-8 or ASCII text.
//
// The original files are never modified: the importer writes a separate,
// derived GeoJSON (see docs/editor.md).

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "geo/transverse_mercator.hpp"
#include "geo/types.hpp"

namespace aeternum::geodata {

struct ShapeRecord {
    std::map<std::string, std::string> fields;  // DBF values, trimmed
    geo::MultiPolygon polygons;                 // lon/lat, outer rings CCW, holes CW, open rings
    std::vector<geo::Ring> lines;               // polyline parts (polyline files only), lon/lat
};

struct Shapefile {
    std::string crs_name;
    std::vector<std::string> field_names;  // DBF order
    std::vector<ShapeRecord> records;
    std::size_t null_shapes = 0;
};

// Reads <path>.shp, <path>.dbf and <path>.prj (path with or without .shp).
// Returns nullopt with `error` set on a missing, truncated or unsupported file.
[[nodiscard]] std::optional<Shapefile> read_shapefile(const std::filesystem::path& path, std::string& error);

// Builds polygons from shapefile rings already in lon/lat: rings that are
// clockwise in the file are outer rings, the others holes of the outer ring
// that contains them. Output follows the project convention (outer CCW).
[[nodiscard]] geo::MultiPolygon assemble_rings(std::vector<geo::Ring> rings);

}  // namespace aeternum::geodata

namespace aeternum::geodata {

// Header of a derived reference file: where it comes from and what was done.
struct ReferenceInfo {
    std::string source;           // registry id
    std::string dataset_version;  // e.g. "2026-01-01 generalizzata"
    std::string original;         // repository-relative path of the original .shp
    std::string generated_at;     // YYYY-MM-DD
    std::string id_field;         // DBF field used as feature id
    std::string name_field;       // DBF field used as feature name
};

// Derived GeoJSON (RFC 7946, WGS84 lon/lat, 7 decimals, closed rings):
// every DBF field is kept, plus "ref_id" and "ref_name"; the collection
// carries "aeternum_reference" with the provenance and the transformation.
[[nodiscard]] std::string reference_geojson(const Shapefile& shapefile, const ReferenceInfo& info);

}  // namespace aeternum::geodata

#pragma once
// GeoJSON (RFC 7946) FeatureCollection reader for Polygon, MultiPolygon,
// LineString, MultiLineString and Point geometries. Geometry is returned
// as parsed (closing points included); validation happens in a later stage.

#include <cstddef>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "geo/issues.hpp"
#include "geo/types.hpp"

namespace aeternum::geo {

struct Feature {
    std::size_t index = 0;  // position in the source FeatureCollection
    // Scalar properties converted to text (numbers keep JSON formatting).
    std::map<std::string, std::string> properties;
    MultiPolygon polygons;
    std::vector<LineString> lines;
    std::vector<LonLat> points;
    // Whole "properties" object as JSON text, when GeoJsonOptions::keep_raw_properties.
    std::string raw_properties;
    // Geometry type as written in the file ("Polygon", "MultiPolygon", ...).
    std::string geometry_type;

    [[nodiscard]] std::string property(const std::string& key, std::string fallback = {}) const {
        const auto it = properties.find(key);
        return it == properties.end() ? fallback : it->second;
    }
};

struct GeoJsonOptions {
    // Only these properties are kept (memory: Natural Earth carries dozens of
    // translated names per feature). Empty = keep every scalar property.
    std::vector<std::string> keep_properties;
    // Also keep the complete "properties" object (nested values included).
    bool keep_raw_properties = false;
};

struct GeoJsonDocument {
    std::string name;  // FeatureCollection "name" member, if present
    std::vector<Feature> features;
};

// `context` prefixes every issue (usually the file name).
[[nodiscard]] std::optional<GeoJsonDocument> parse_geojson(std::string_view text, const GeoJsonOptions& options,
                                                           std::string_view context, IssueLog& log);

[[nodiscard]] std::optional<GeoJsonDocument> read_geojson_file(const std::filesystem::path& path,
                                                               const GeoJsonOptions& options, IssueLog& log);

}  // namespace aeternum::geo

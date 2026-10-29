#include "geo/geojson.hpp"

#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>

namespace aeternum::geo {

namespace {

using nlohmann::json;

// Throws std::runtime_error with a readable message; caught per feature.
LonLat read_position(const json& value) {
    if (!value.is_array() || value.size() < 2 || !value[0].is_number() || !value[1].is_number()) {
        throw std::runtime_error("position must be [lon, lat] numbers");
    }
    return LonLat{value[0].get<double>(), value[1].get<double>()};
}

std::vector<LonLat> read_positions(const json& value) {
    if (!value.is_array()) throw std::runtime_error("expected an array of positions");
    std::vector<LonLat> points;
    points.reserve(value.size());
    for (const json& p : value) points.push_back(read_position(p));
    return points;
}

Polygon read_polygon(const json& rings) {
    if (!rings.is_array() || rings.empty()) throw std::runtime_error("polygon needs at least one ring");
    Polygon polygon;
    polygon.outer = read_positions(rings[0]);
    for (std::size_t i = 1; i < rings.size(); ++i) polygon.holes.push_back(read_positions(rings[i]));
    return polygon;
}

void read_geometry(const json& geometry, Feature& feature) {
    if (geometry.is_null()) throw std::runtime_error("feature has a null geometry");
    if (!geometry.is_object() || !geometry.contains("type")) throw std::runtime_error("geometry has no type");
    const std::string type = geometry["type"].get<std::string>();
    if (type == "GeometryCollection") {
        for (const json& member : geometry.at("geometries")) read_geometry(member, feature);
        return;
    }
    const json& coordinates = geometry.at("coordinates");
    if (type == "Polygon") {
        feature.polygons.push_back(read_polygon(coordinates));
    } else if (type == "MultiPolygon") {
        if (!coordinates.is_array()) throw std::runtime_error("MultiPolygon coordinates must be an array");
        for (const json& polygon : coordinates) feature.polygons.push_back(read_polygon(polygon));
    } else if (type == "LineString") {
        feature.lines.push_back(read_positions(coordinates));
    } else if (type == "MultiLineString") {
        if (!coordinates.is_array()) throw std::runtime_error("MultiLineString coordinates must be an array");
        for (const json& line : coordinates) feature.lines.push_back(read_positions(line));
    } else if (type == "Point") {
        feature.points.push_back(read_position(coordinates));
    } else if (type == "MultiPoint") {
        for (const LonLat& p : read_positions(coordinates)) feature.points.push_back(p);
    } else {
        throw std::runtime_error("unsupported geometry type '" + type + "'");
    }
}

std::string scalar_text(const json& value) {
    if (value.is_string()) return value.get<std::string>();
    if (value.is_boolean()) return value.get<bool>() ? "true" : "false";
    return value.dump();
}

}  // namespace

std::optional<GeoJsonDocument> parse_geojson(std::string_view text, const GeoJsonOptions& options,
                                             std::string_view context, IssueLog& log) {
    const std::string where(context);
    json root;
    try {
        root = json::parse(text.begin(), text.end());
    } catch (const json::parse_error& e) {
        log.error("geojson.syntax", where + ": invalid JSON (" + e.what() + ")");
        return std::nullopt;
    }
    if (!root.is_object() || root.value("type", "") != "FeatureCollection" || !root.contains("features") ||
        !root["features"].is_array()) {
        log.error("geojson.structure", where + ": expected a FeatureCollection with a 'features' array");
        return std::nullopt;
    }

    GeoJsonDocument document;
    if (root.contains("name") && root["name"].is_string()) document.name = root["name"].get<std::string>();
    const json& features = root["features"];
    document.features.reserve(features.size());
    for (std::size_t i = 0; i < features.size(); ++i) {
        const json& source = features[i];
        Feature feature;
        feature.index = i;
        try {
            if (!source.is_object() || source.value("type", "") != "Feature") {
                throw std::runtime_error("not a Feature object");
            }
            if (options.keep_raw_properties && source.contains("properties") && source["properties"].is_object()) {
                feature.raw_properties = source["properties"].dump();
            }
            if (source.contains("geometry") && source["geometry"].is_object() && source["geometry"].contains("type") &&
                source["geometry"]["type"].is_string()) {
                feature.geometry_type = source["geometry"]["type"].get<std::string>();
            }
            if (source.contains("properties") && source["properties"].is_object()) {
                for (const auto& [key, value] : source["properties"].items()) {
                    if (value.is_null() || value.is_object() || value.is_array()) continue;
                    if (!options.keep_properties.empty() &&
                        std::find(options.keep_properties.begin(), options.keep_properties.end(), key) ==
                            options.keep_properties.end()) {
                        continue;
                    }
                    feature.properties.emplace(key, scalar_text(value));
                }
            }
            read_geometry(source.contains("geometry") ? source["geometry"] : json(), feature);
        } catch (const std::exception& e) {
            log.error("geojson.feature", where + " feature " + std::to_string(i) + ": " + e.what());
            continue;
        }
        document.features.push_back(std::move(feature));
    }
    return document;
}

std::optional<GeoJsonDocument> read_geojson_file(const std::filesystem::path& path, const GeoJsonOptions& options,
                                                 IssueLog& log) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        log.error("geojson.missing", path.generic_string() + ": cannot open file");
        return std::nullopt;
    }
    std::ostringstream buffer;
    buffer << file.rdbuf();
    return parse_geojson(buffer.str(), options, path.filename().generic_string(), log);
}

}  // namespace aeternum::geo

#include "geo/layer_builder.hpp"

#include <array>
#include <cmath>
#include <mapbox/earcut.hpp>

#include "geo/geometry.hpp"

namespace aeternum::geo {

namespace {

using EarcutPoint = std::array<double, 2>;

bool is_cut_edge(LonLat a, LonLat b) {
    const bool on_meridian = (std::abs(a.lon) == 180.0 && a.lon == b.lon);
    const bool on_pole = (std::abs(a.lat) == 90.0 && a.lat == b.lat);
    return on_meridian || on_pole;
}

std::vector<LonLat> flatten(const Polygon& polygon) {
    std::vector<LonLat> points = polygon.outer;
    for (const Ring& hole : polygon.holes) points.insert(points.end(), hole.begin(), hole.end());
    return points;
}

}  // namespace

std::vector<std::uint32_t> triangulate(const Polygon& polygon) {
    std::vector<std::vector<EarcutPoint>> rings;
    rings.reserve(1 + polygon.holes.size());
    auto add = [&](const Ring& ring) {
        std::vector<EarcutPoint> out;
        out.reserve(ring.size());
        for (const LonLat& p : ring) out.push_back({p.lon, p.lat});
        rings.push_back(std::move(out));
    };
    add(polygon.outer);
    for (const Ring& hole : polygon.holes) add(hole);
    return mapbox::earcut<std::uint32_t>(rings);
}

double triangulated_area_deg2(const Polygon& polygon, const std::vector<std::uint32_t>& indices) {
    const std::vector<LonLat> points = flatten(polygon);
    double area = 0.0;
    for (std::size_t i = 0; i + 2 < indices.size(); i += 3) {
        const LonLat a = points[indices[i]];
        const LonLat b = points[indices[i + 1]];
        const LonLat c = points[indices[i + 2]];
        area += std::abs((b.lon - a.lon) * (c.lat - a.lat) - (c.lon - a.lon) * (b.lat - a.lat)) * 0.5;
    }
    return area;
}

LayerBuilder::LayerBuilder(std::string id, LayerKind kind) {
    layer_.id = std::move(id);
    layer_.kind = kind;
}

std::uint32_t LayerBuilder::push_vertex(LonLat p) {
    layer_.coords.push_back(static_cast<float>(p.lon));
    layer_.coords.push_back(static_cast<float>(p.lat));
    return layer_.vertex_count() - 1;
}

std::uint32_t LayerBuilder::add_polygons(std::string key, std::string name, std::string category,
                                         const MultiPolygon& polygons, IssueLog& log) {
    MapFeature feature;
    feature.key = std::move(key);
    feature.name = std::move(name);
    feature.category = std::move(category);
    feature.ring_first = static_cast<std::uint32_t>(layer_.rings.size());
    feature.fill_first = static_cast<std::uint32_t>(layer_.fill_indices.size());
    feature.outline_first = static_cast<std::uint32_t>(layer_.outline_indices.size());

    for (const Polygon& polygon : polygons) {
        const std::uint32_t base = layer_.vertex_count();
        auto add_ring = [&](const Ring& ring, bool hole) {
            const std::uint32_t first = layer_.vertex_count();
            for (const LonLat& p : ring) push_vertex(p);
            const auto count = static_cast<std::uint32_t>(ring.size());
            layer_.rings.push_back(RingRange{first, count, hole});
            for (std::uint32_t i = 0; i < count; ++i) {
                const std::uint32_t j = (i + 1) % count;
                if (!is_cut_edge(ring[i], ring[j])) {
                    layer_.outline_indices.push_back(first + i);
                    layer_.outline_indices.push_back(first + j);
                }
            }
        };
        add_ring(polygon.outer, false);
        for (const Ring& hole : polygon.holes) add_ring(hole, true);

        const std::vector<std::uint32_t> triangles = triangulate(polygon);
        const double expected = polygon_area_deg2(polygon);
        const double actual = triangulated_area_deg2(polygon, triangles);
        if (expected > 0.0 && std::abs(actual - expected) > expected * 0.01) {
            log.warn("triangulation.area",
                     feature.key + ": triangulated area differs from polygon area by " +
                         std::to_string(static_cast<int>(std::round(std::abs(actual - expected) / expected * 100.0))) +
                         "%");
        }
        for (const std::uint32_t index : triangles) layer_.fill_indices.push_back(base + index);
        feature.bounds.extend(bounds_of(polygon));
        feature.area_km2 += polygon_area_km2(polygon);
    }

    feature.ring_count = static_cast<std::uint32_t>(layer_.rings.size()) - feature.ring_first;
    feature.fill_count = static_cast<std::uint32_t>(layer_.fill_indices.size()) - feature.fill_first;
    feature.outline_count = static_cast<std::uint32_t>(layer_.outline_indices.size()) - feature.outline_first;
    layer_.features.push_back(std::move(feature));
    return static_cast<std::uint32_t>(layer_.features.size() - 1);
}

std::uint32_t LayerBuilder::add_lines(std::string key, std::string name, std::string category,
                                      const std::vector<LineString>& lines) {
    MapFeature feature;
    feature.key = std::move(key);
    feature.name = std::move(name);
    feature.category = std::move(category);
    feature.ring_first = static_cast<std::uint32_t>(layer_.rings.size());
    feature.outline_first = static_cast<std::uint32_t>(layer_.outline_indices.size());
    for (const LineString& line : lines) {
        if (line.size() < 2) continue;
        const std::uint32_t first = layer_.vertex_count();
        for (const LonLat& p : line) {
            push_vertex(p);
            feature.bounds.extend(p);
        }
        const auto count = static_cast<std::uint32_t>(line.size());
        layer_.rings.push_back(RingRange{first, count, false});
        for (std::uint32_t i = 0; i + 1 < count; ++i) {
            layer_.outline_indices.push_back(first + i);
            layer_.outline_indices.push_back(first + i + 1);
        }
    }
    feature.ring_count = static_cast<std::uint32_t>(layer_.rings.size()) - feature.ring_first;
    feature.outline_count = static_cast<std::uint32_t>(layer_.outline_indices.size()) - feature.outline_first;
    layer_.features.push_back(std::move(feature));
    return static_cast<std::uint32_t>(layer_.features.size() - 1);
}

}  // namespace aeternum::geo

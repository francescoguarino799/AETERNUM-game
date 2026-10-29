#include "geo/geometry.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace aeternum::geo {

namespace {
constexpr double kDegToRad = std::numbers::pi / 180.0;
}

double signed_area_deg2(const Ring& ring) {
    const std::size_t n = ring.size();
    if (n < 3) return 0.0;
    double sum = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        const LonLat& a = ring[i];
        const LonLat& b = ring[(i + 1) % n];
        sum += a.lon * b.lat - b.lon * a.lat;
    }
    return sum * 0.5;
}

double ring_area_km2(const Ring& ring) {
    // Area on the sphere: R^2 |sum of the integral of sin(lat) d(lon)| along
    // the edges. Edges are straight in lon/lat (as drawn by the map), so the
    // integral has a closed form: dlon (cos a - cos b) / dlat. Evaluating
    // sin(lat) at the vertices only (trapezoids) is wrong by thousands of km2
    // on edges thousands of km long and gives a zero-width sliver an area.
    const std::size_t n = ring.size();
    if (n < 3) return 0.0;
    double sum = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        const LonLat& a = ring[i];
        const LonLat& b = ring[(i + 1) % n];
        const double dlon = (b.lon - a.lon) * kDegToRad;
        const double fa = a.lat * kDegToRad, fb = b.lat * kDegToRad;
        const double dlat = fb - fa;
        const double mean_sin = std::abs(dlat) < 1e-9 ? std::sin((fa + fb) * 0.5) : (std::cos(fa) - std::cos(fb)) / dlat;
        sum += dlon * mean_sin;
    }
    return std::abs(sum) * kEarthRadiusKm * kEarthRadiusKm;
}

double great_circle_km(LonLat a, LonLat b) {
    constexpr double rad = std::numbers::pi / 180.0;
    const double dlat = (b.lat - a.lat) * rad, dlon = (b.lon - a.lon) * rad;
    const double h = std::sin(dlat / 2) * std::sin(dlat / 2) + std::cos(a.lat * rad) * std::cos(b.lat * rad) * std::sin(dlon / 2) * std::sin(dlon / 2);
    return 2.0 * kEarthRadiusKm * std::asin(std::sqrt(std::min(1.0, h)));
}

double polygon_area_km2(const Polygon& polygon) {
    double area = ring_area_km2(polygon.outer);
    for (const Ring& hole : polygon.holes) area -= ring_area_km2(hole);
    return std::max(0.0, area);
}

double polygon_area_deg2(const Polygon& polygon) {
    double area = std::abs(signed_area_deg2(polygon.outer));
    for (const Ring& hole : polygon.holes) area -= std::abs(signed_area_deg2(hole));
    return std::max(0.0, area);
}

double area_km2(const MultiPolygon& polygons) {
    double total = 0.0;
    for (const Polygon& p : polygons) total += polygon_area_km2(p);
    return total;
}

bool point_in_ring(LonLat point, const Ring& ring) {
    bool inside = false;
    const std::size_t n = ring.size();
    for (std::size_t i = 0, j = n - 1; i < n; j = i++) {
        const LonLat& a = ring[i];
        const LonLat& b = ring[j];
        if ((a.lat > point.lat) != (b.lat > point.lat)) {
            const double x = (b.lon - a.lon) * (point.lat - a.lat) / (b.lat - a.lat) + a.lon;
            if (point.lon < x) inside = !inside;
        }
    }
    return inside;
}

bool point_in_polygon(LonLat point, const Polygon& polygon) {
    if (!point_in_ring(point, polygon.outer)) return false;
    for (const Ring& hole : polygon.holes) {
        if (point_in_ring(point, hole)) return false;
    }
    return true;
}

bool point_in_multipolygon(LonLat point, const MultiPolygon& polygons) {
    for (const Polygon& p : polygons) {
        if (point_in_polygon(point, p)) return true;
    }
    return false;
}

Bounds bounds_of(const Ring& ring) {
    Bounds b;
    for (const LonLat& p : ring) b.extend(p);
    return b;
}

Bounds bounds_of(const Polygon& polygon) { return bounds_of(polygon.outer); }

Bounds bounds_of(const MultiPolygon& polygons) {
    Bounds b;
    for (const Polygon& p : polygons) b.extend(bounds_of(p));
    return b;
}

void normalize_orientation(Polygon& polygon) {
    if (signed_area_deg2(polygon.outer) < 0.0) std::reverse(polygon.outer.begin(), polygon.outer.end());
    for (Ring& hole : polygon.holes) {
        if (signed_area_deg2(hole) > 0.0) std::reverse(hole.begin(), hole.end());
    }
}

LonLat interior_point(const Polygon& polygon) {
    if (polygon.outer.empty()) return {};
    // Scan a few horizontal lines through the polygon and take the midpoint of
    // the widest interior span: robust for concave shapes and holes.
    const Bounds b = bounds_of(polygon);
    LonLat best = polygon.outer.front();
    double best_width = -1.0;
    constexpr int kLines = 9;
    for (int line = 1; line <= kLines; ++line) {
        const double lat = b.min_lat + (b.max_lat - b.min_lat) * line / (kLines + 1);
        std::vector<double> crossings;
        auto collect = [&](const Ring& ring) {
            const std::size_t n = ring.size();
            for (std::size_t i = 0, j = n - 1; i < n; j = i++) {
                const LonLat& p = ring[i];
                const LonLat& q = ring[j];
                if ((p.lat > lat) != (q.lat > lat)) {
                    crossings.push_back((q.lon - p.lon) * (lat - p.lat) / (q.lat - p.lat) + p.lon);
                }
            }
        };
        collect(polygon.outer);
        for (const Ring& hole : polygon.holes) collect(hole);
        std::sort(crossings.begin(), crossings.end());
        for (std::size_t i = 0; i + 1 < crossings.size(); i += 2) {
            const double width = crossings[i + 1] - crossings[i];
            if (width > best_width) {
                best_width = width;
                best = LonLat{(crossings[i] + crossings[i + 1]) * 0.5, lat};
            }
        }
    }
    return best;
}

}  // namespace aeternum::geo

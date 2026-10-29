#pragma once
// Planar helpers shared by the province validator and the topology checks:
// a local kilometre frame, a uniform-grid segment index for distance queries,
// planar areas of boolean-operation pieces and segment intersection.

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <optional>
#include <unordered_map>
#include <vector>

#include "geo/geometry.hpp"
#include "geo/types.hpp"

namespace aeternum::provinces {

// ---------------------------------------------------------------------------
// Local planar frame in kilometres (equirectangular around a latitude).

struct KmFrame {
    double kx = 111.32;
    double ky = 110.574;
    explicit KmFrame(double lat0) : kx(111.32 * std::cos(lat0 * std::numbers::pi / 180.0)) {}
    [[nodiscard]] geo::Vec2 to_km(geo::LonLat p) const { return {p.lon * kx, p.lat * ky}; }
};

struct Segment {
    geo::Vec2 a, b;
};

// Boundary segments of a geometry with a uniform grid for proximity queries.
class SegmentIndex {
public:
    SegmentIndex(const geo::MultiPolygon& geometry, const KmFrame& frame, double cell_km) : cell_(cell_km) {
        auto add_ring = [&](const geo::Ring& ring) {
            for (std::size_t i = 0; i < ring.size(); ++i) {
                const Segment s{frame.to_km(ring[i]), frame.to_km(ring[(i + 1) % ring.size()])};
                const std::size_t id = segments_.size();
                segments_.push_back(s);
                const auto [x0, x1] = std::minmax(s.a.x, s.b.x);
                const auto [y0, y1] = std::minmax(s.a.y, s.b.y);
                for (long long cx = cell(x0); cx <= cell(x1); ++cx) {
                    for (long long cy = cell(y0); cy <= cell(y1); ++cy) grid_[key(cx, cy)].push_back(id);
                }
            }
        };
        for (const geo::Polygon& p : geometry) {
            add_ring(p.outer);
            for (const geo::Ring& h : p.holes) add_ring(h);
        }
    }

    // Distance to the nearest segment, searching up to `radius` km.
    [[nodiscard]] double distance(geo::Vec2 p, double radius) const { return nearest(p, radius).first; }

    // Distance and closest boundary point, searching up to `radius` km.
    [[nodiscard]] std::pair<double, geo::Vec2> nearest(geo::Vec2 p, double radius) const {
        double best = std::numeric_limits<double>::infinity();
        geo::Vec2 point = p;
        for (long long cx = cell(p.x - radius); cx <= cell(p.x + radius); ++cx) {
            for (long long cy = cell(p.y - radius); cy <= cell(p.y + radius); ++cy) {
                const auto it = grid_.find(key(cx, cy));
                if (it == grid_.end()) continue;
                for (const std::size_t id : it->second) {
                    const Segment& s = segments_[id];
                    const double dx = s.b.x - s.a.x, dy = s.b.y - s.a.y;
                    const double len2 = dx * dx + dy * dy;
                    const double t = len2 > 0 ? std::clamp(((p.x - s.a.x) * dx + (p.y - s.a.y) * dy) / len2, 0.0, 1.0) : 0.0;
                    const geo::Vec2 c{s.a.x + t * dx, s.a.y + t * dy};
                    const double dist = std::hypot(c.x - p.x, c.y - p.y);
                    if (dist < best) {
                        best = dist;
                        point = c;
                    }
                }
            }
        }
        return {best, point};
    }

    [[nodiscard]] const std::vector<Segment>& segments() const { return segments_; }

private:
    [[nodiscard]] long long cell(double v) const { return static_cast<long long>(std::floor(v / cell_)); }
    static long long key(long long x, long long y) { return x * 1'000'003LL + y; }
    double cell_;
    std::vector<Segment> segments_;
    std::unordered_map<long long, std::vector<std::size_t>> grid_;
};

inline double km2(const geo::MultiPolygon& m) { return geo::area_km2(m); }

// Area of the results of boolean operations (gaps, overlaps, sea, outside).
// Those results often contain degenerate slivers that go out and back along
// the same line: their planar area is zero. (area_km2 used to give them an
// area with vertex-only trapezoids; it now integrates each edge exactly.)
// Planar area in a local km frame is exact for them and accurate enough for
// the small pieces being measured.
inline double piece_km2(const geo::Polygon& p) {
    const geo::Bounds b = geo::bounds_of(p);
    const double lat = (b.min_lat + b.max_lat) * 0.5;
    return geo::polygon_area_deg2(p) * 111.32 * std::cos(lat * std::numbers::pi / 180.0) * 110.574;
}

inline double pieces_km2(const geo::MultiPolygon& m) {
    double total = 0.0;
    for (const geo::Polygon& p : m) total += piece_km2(p);
    return total;
}

inline geo::MultiPolygon normalized(const geo::MultiPolygon& m) {
    geo::MultiPolygon out = m;
    for (geo::Polygon& p : out) geo::normalize_orientation(p);
    return out;
}

inline std::optional<geo::LonLat> representative(const geo::MultiPolygon& m) {
    if (m.empty()) return std::nullopt;
    const auto largest = std::max_element(m.begin(), m.end(), [](const geo::Polygon& a, const geo::Polygon& b) {
        return geo::polygon_area_km2(a) < geo::polygon_area_km2(b);
    });
    return geo::interior_point(*largest);
}

// Proper crossing or collinear overlap of segments p1-p2 and q1-q2.
inline std::optional<geo::LonLat> segments_intersect(geo::LonLat p1, geo::LonLat p2, geo::LonLat q1, geo::LonLat q2) {
    auto cross = [](geo::LonLat a, geo::LonLat b, geo::LonLat c) { return (b.lon - a.lon) * (c.lat - a.lat) - (b.lat - a.lat) * (c.lon - a.lon); };
    auto on_segment = [](geo::LonLat a, geo::LonLat b, geo::LonLat c) {
        return std::min(a.lon, b.lon) <= c.lon && c.lon <= std::max(a.lon, b.lon) && std::min(a.lat, b.lat) <= c.lat &&
               c.lat <= std::max(a.lat, b.lat);
    };
    const double d1 = cross(q1, q2, p1), d2 = cross(q1, q2, p2), d3 = cross(p1, p2, q1), d4 = cross(p1, p2, q2);
    if (((d1 > 0 && d2 < 0) || (d1 < 0 && d2 > 0)) && ((d3 > 0 && d4 < 0) || (d3 < 0 && d4 > 0))) {
        const double t = d1 / (d1 - d2);
        return geo::LonLat{p1.lon + (p2.lon - p1.lon) * t, p1.lat + (p2.lat - p1.lat) * t};
    }
    if (d1 == 0 && on_segment(q1, q2, p1)) return p1;
    if (d2 == 0 && on_segment(q1, q2, p2)) return p2;
    if (d3 == 0 && on_segment(p1, p2, q1)) return q1;
    if (d4 == 0 && on_segment(p1, p2, q2)) return q2;
    return std::nullopt;
}

struct RingCrossing {
    std::size_t i = 0, j = 0;  // edges (i, i+1) and (j, j+1), i < j
    geo::LonLat at;
};

// Crossings between non-adjacent edges of an open ring (no closing point).
// Sweep over x: edges are sorted by their west end and only edges overlapping
// in x are compared, so rings with tens of thousands of vertices stay fast.
inline std::vector<RingCrossing> ring_self_intersections(const geo::Ring& ring, std::size_t max) {
    std::vector<RingCrossing> out;
    const std::size_t n = ring.size();
    if (n < 4) return out;
    std::vector<std::size_t> order(n);
    for (std::size_t k = 0; k < n; ++k) order[k] = k;
    auto west = [&](std::size_t k) { return std::min(ring[k].lon, ring[(k + 1) % n].lon); };
    auto east = [&](std::size_t k) { return std::max(ring[k].lon, ring[(k + 1) % n].lon); };
    std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return west(a) < west(b); });
    std::vector<std::size_t> active;
    for (std::size_t oi = 0; oi < n && out.size() < max; ++oi) {
        const std::size_t cur = order[oi];
        const double x0 = west(cur);
        active.erase(std::remove_if(active.begin(), active.end(), [&](std::size_t k) { return east(k) < x0; }), active.end());
        for (const std::size_t other : active) {
            if (out.size() >= max) break;
            const std::size_t i = std::min(cur, other), j = std::max(cur, other);
            if (j == i + 1 || (i == 0 && j == n - 1)) continue;  // adjacent edges share a vertex
            const geo::LonLat a1 = ring[i], a2 = ring[(i + 1) % n];
            const geo::LonLat b1 = ring[j], b2 = ring[(j + 1) % n];
            if (std::max(b1.lat, b2.lat) < std::min(a1.lat, a2.lat) || std::min(b1.lat, b2.lat) > std::max(a1.lat, a2.lat)) {
                continue;
            }
            if (const auto hit = segments_intersect(a1, a2, b1, b2)) out.push_back({i, j, *hit});
        }
        active.push_back(cur);
    }
    return out;
}


}  // namespace aeternum::provinces

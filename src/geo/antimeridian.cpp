#include "geo/antimeridian.hpp"

#include <cmath>

#include "geo/clip.hpp"
#include "geo/geometry.hpp"

namespace aeternum::geo {

namespace {

// Rewrites longitudes so no edge jumps by more than 180 degrees. Returns the
// shift to add to the first point so the closing edge is continuous too:
// 0 for ordinary rings, +/-360 for rings that go once around a pole.
double unwrap(Ring& ring) {
    double offset = 0.0;
    for (std::size_t i = 1; i < ring.size(); ++i) {
        const double raw_prev = ring[i - 1].lon - offset;
        const double delta = ring[i].lon - raw_prev;
        if (delta > 180.0) offset -= 360.0;
        if (delta < -180.0) offset += 360.0;
        ring[i].lon += offset;
    }
    // Closing edge (last -> first) decides whether the ring encircles a pole.
    const double closing = ring.front().lon - ring.back().lon;
    if (closing > 180.0) return -360.0;
    if (closing < -180.0) return 360.0;
    return 0.0;
}

double mean_latitude(const Ring& ring) {
    double sum = 0.0;
    for (const LonLat& p : ring) sum += p.lat;
    return ring.empty() ? 0.0 : sum / static_cast<double>(ring.size());
}

}  // namespace

bool ring_crosses_antimeridian(const Ring& ring) {
    const std::size_t n = ring.size();
    for (std::size_t i = 0; i < n; ++i) {
        if (std::abs(ring[(i + 1) % n].lon - ring[i].lon) > 180.0) return true;
    }
    return false;
}

MultiPolygon split_polygon_at_antimeridian(const Polygon& polygon, IssueLog* log) {
    bool crosses = ring_crosses_antimeridian(polygon.outer);
    for (const Ring& hole : polygon.holes) crosses = crosses || ring_crosses_antimeridian(hole);
    if (!crosses) return {polygon};

    Polygon unwrapped;
    unwrapped.outer = polygon.outer;
    const double drift = unwrap(unwrapped.outer);
    if (drift != 0.0) {
        // The ring circles a pole: finish the turn (back to the first point,
        // one full revolution later), then close along the pole itself.
        const double pole = mean_latitude(unwrapped.outer) < 0.0 ? -90.0 : 90.0;
        const LonLat first = unwrapped.outer.front();
        unwrapped.outer.push_back(LonLat{first.lon + drift, first.lat});
        unwrapped.outer.push_back(LonLat{first.lon + drift, pole});
        unwrapped.outer.push_back(LonLat{first.lon, pole});
        if (log != nullptr) log->warn("antimeridian.polar_ring", "ring encircling a pole closed through the pole");
    }
    const Bounds outer_bounds = bounds_of(unwrapped.outer);
    for (const Ring& source : polygon.holes) {
        Ring hole = source;
        unwrap(hole);
        // Move the hole next to its outer ring if unwrapping put it a turn away.
        const double centre = (bounds_of(hole).min_lon + bounds_of(hole).max_lon) * 0.5;
        double shift = 0.0;
        if (centre > outer_bounds.max_lon) shift = -360.0;
        if (centre < outer_bounds.min_lon) shift = 360.0;
        for (LonLat& p : hole) p.lon += shift;
        unwrapped.holes.push_back(std::move(hole));
    }
    normalize_orientation(unwrapped);

    MultiPolygon pieces;
    const MultiPolygon window = rectangle(-180.0, -90.0, 180.0, 90.0);
    for (const double shift : {-360.0, 0.0, 360.0}) {
        for (Polygon& piece : clip_intersection(translate({unwrapped}, shift, 0.0), window)) {
            pieces.push_back(std::move(piece));
        }
    }
    return pieces;
}

std::vector<LineString> split_line_at_antimeridian(const LineString& line) {
    std::vector<LineString> parts;
    LineString current;
    for (std::size_t i = 0; i < line.size(); ++i) {
        if (i > 0) {
            const LonLat a = line[i - 1];
            const LonLat b = line[i];
            const double delta = b.lon - a.lon;
            if (std::abs(delta) > 180.0) {
                // Crossing eastward (a near +180, b near -180) or westward.
                const double edge = delta < 0.0 ? 180.0 : -180.0;
                const double b_unwrapped = b.lon + (delta < 0.0 ? 360.0 : -360.0);
                const double t = (edge - a.lon) / (b_unwrapped - a.lon);
                const double lat = a.lat + (b.lat - a.lat) * t;
                current.push_back(LonLat{edge, lat});
                if (current.size() >= 2) parts.push_back(std::move(current));
                current = LineString{LonLat{-edge, lat}};
            }
        }
        current.push_back(line[i]);
    }
    if (current.size() >= 2) parts.push_back(std::move(current));
    return parts;
}

}  // namespace aeternum::geo

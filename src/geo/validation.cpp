#include "geo/validation.hpp"

#include <cmath>
#include <cstdio>
#include <string>

#include "geo/clip.hpp"
#include "geo/geometry.hpp"

namespace aeternum::geo {

namespace {
// Natural Earth vertices on the antimeridian are written as exactly +/-180;
// allow a hair of floating-point noise before calling a coordinate invalid.
constexpr double kRangeTolerance = 1e-9;
constexpr double kMinRingArea = 1e-12;  // deg^2

std::string where(std::string_view context) { return std::string(context); }
}  // namespace

bool sanitize_ring(Ring& ring, std::string_view context, IssueLog& log) {
    std::size_t dropped = 0;
    Ring clean;
    clean.reserve(ring.size());
    for (const LonLat& p : ring) {
        if (!std::isfinite(p.lon) || !std::isfinite(p.lat)) {
            ++dropped;
            continue;
        }
        if (!clean.empty() && clean.back() == p) continue;
        clean.push_back(p);
    }
    if (dropped > 0) {
        log.error("ring.non_finite", where(context) + ": " + std::to_string(dropped) + " non-finite vertices removed");
    }
    if (clean.size() >= 2 && clean.front() == clean.back()) {
        clean.pop_back();
    }
    bool out_of_range = false;
    for (LonLat& p : clean) {
        if (p.lon < -180.0 - kRangeTolerance || p.lon > 180.0 + kRangeTolerance ||
            p.lat < -90.0 - kRangeTolerance || p.lat > 90.0 + kRangeTolerance) {
            out_of_range = true;
        }
        p.lat = std::clamp(p.lat, -90.0, 90.0);
    }
    if (out_of_range) {
        log.error("ring.out_of_range", where(context) + ": coordinates outside lon [-180,180] / lat [-90,90]");
    }
    if (clean.size() < 3) {
        log.warn("ring.degenerate", where(context) + ": ring with fewer than 3 distinct points dropped");
        ring.clear();
        return false;
    }
    // Degenerate = every vertex on one line. The signed area cannot be used:
    // a self-intersecting bow-tie has zero signed area but real surface.
    const LonLat a = clean[0];
    const LonLat b = clean[1];
    bool collinear = true;
    for (std::size_t i = 2; i < clean.size() && collinear; ++i) {
        const LonLat c = clean[i];
        const double cross = (b.lon - a.lon) * (c.lat - a.lat) - (b.lat - a.lat) * (c.lon - a.lon);
        collinear = std::abs(cross) < kMinRingArea;
    }
    if (collinear) {
        log.warn("ring.zero_area", where(context) + ": zero-area ring dropped");
        ring.clear();
        return false;
    }
    ring = std::move(clean);
    return true;
}

MultiPolygon repair_polygon(const Polygon& input, std::string_view context, IssueLog& log) {
    Polygon polygon;
    polygon.outer = input.outer;
    if (!sanitize_ring(polygon.outer, context, log)) return {};
    for (std::size_t i = 0; i < input.holes.size(); ++i) {
        Ring hole = input.holes[i];
        if (sanitize_ring(hole, std::string(context) + " hole " + std::to_string(i), log)) {
            polygon.holes.push_back(std::move(hole));
        }
    }
    normalize_orientation(polygon);

    const double before = polygon_area_deg2(polygon);
    MultiPolygon repaired = clip_union({polygon});
    double after = 0.0;
    for (const Polygon& p : repaired) after += polygon_area_deg2(p);

    if (repaired.empty()) {
        log.warn("polygon.empty", where(context) + ": polygon has no area after repair");
        return {};
    }
    // A valid polygon survives the union unchanged; self-intersections or holes
    // that leave the outer ring change its area or split it. Integer rounding
    // in the clipper (1e-7 deg) moves the area of small islands by ~1e-6
    // relative, so only changes above 0.01% are reported as repairs.
    const double tolerance = std::max(1e-9, before * 1e-4);
    if (repaired.size() > 1 || std::abs(after - before) > tolerance) {
        const double change = before > 0.0 ? std::abs(after - before) / before * 100.0 : 100.0;
        char percent[32];
        std::snprintf(percent, sizeof percent, "%.4f%%", change);
        log.warn("polygon.repaired", where(context) + ": invalid geometry repaired (self-intersection or bad hole), " +
                                         std::to_string(repaired.size()) + " part(s), area change " + percent);
    }
    return repaired;
}

}  // namespace aeternum::geo

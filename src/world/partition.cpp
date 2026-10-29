#include "world/partition.hpp"

#include <cmath>
#include <limits>
#include <numbers>

#include "geo/clip.hpp"
#include "geo/geometry.hpp"

namespace aeternum::world {

namespace {

using geo::LonLat;
using geo::Ring;

// Keeps the part of convex `ring` closer to `keep` than to `other`, in a plane
// where x is multiplied by `kx` (Sutherland-Hodgman against the bisector).
Ring clip_half_plane(const Ring& ring, LonLat keep, LonLat other, double kx) {
    const double mx = (keep.lon + other.lon) * 0.5 * kx;
    const double my = (keep.lat + other.lat) * 0.5;
    const double nx = (keep.lon - other.lon) * kx;
    const double ny = keep.lat - other.lat;
    auto side = [&](LonLat p) { return (p.lon * kx - mx) * nx + (p.lat - my) * ny; };
    Ring out;
    const std::size_t n = ring.size();
    for (std::size_t i = 0; i < n; ++i) {
        const LonLat current = ring[i];
        const LonLat previous = ring[(i + n - 1) % n];
        const double sc = side(current);
        const double sp = side(previous);
        auto crossing = [&] {
            const double t = sp / (sp - sc);
            return LonLat{previous.lon + (current.lon - previous.lon) * t, previous.lat + (current.lat - previous.lat) * t};
        };
        if (sc >= 0.0) {
            if (sp < 0.0) out.push_back(crossing());
            out.push_back(current);
        } else if (sp >= 0.0) {
            out.push_back(crossing());
        }
    }
    return out;
}

}  // namespace

std::vector<ProvinceShape> partition_provinces(const ProvinceSet& set, const geo::MultiPolygon& land,
                                               geo::IssueLog& log) {
    std::vector<ProvinceShape> shapes;
    const geo::Bounds extent_bounds = geo::bounds_of(set.extent);
    if (extent_bounds.empty() || set.provinces.empty()) return shapes;

    geo::MultiPolygon nearby;
    for (const geo::Polygon& polygon : land) {
        if (geo::bounds_of(polygon).intersects(extent_bounds)) nearby.push_back(polygon);
    }
    const geo::MultiPolygon set_land = geo::clip_intersection(nearby, set.extent);
    if (set_land.empty()) {
        log.error("partition.no_land", set.id + ": the extent contains no land");
        return shapes;
    }

    const double mid_lat = (extent_bounds.min_lat + extent_bounds.max_lat) * 0.5;
    const double kx = std::cos(mid_lat * std::numbers::pi / 180.0);
    auto distance2 = [kx](LonLat a, LonLat b) {
        const double dx = (a.lon - b.lon) * kx;
        const double dy = a.lat - b.lat;
        return dx * dx + dy * dy;
    };

    // 1. Attach every seed to one landmass: the one containing it, or the
    //    nearest one for coastal seeds that fall in water (e.g. a lagoon city).
    const std::size_t n = set.provinces.size();
    std::vector<std::size_t> seed_land(n, 0);
    for (std::size_t i = 0; i < n; ++i) {
        const LonLat seed = set.provinces[i].seed;
        std::size_t best = 0;
        double best_d = std::numeric_limits<double>::infinity();
        bool inside = false;
        for (std::size_t l = 0; l < set_land.size() && !inside; ++l) {
            if (geo::point_in_polygon(seed, set_land[l])) {
                best = l;
                inside = true;
                break;
            }
            for (const LonLat& v : set_land[l].outer) {
                if (const double d = distance2(seed, v); d < best_d) {
                    best_d = d;
                    best = l;
                }
            }
        }
        seed_land[i] = best;
        if (!inside) {
            log.warn("partition.seed_offshore",
                     set.id + "/" + set.provinces[i].id + ": seed is in water; attached to the nearest land");
        }
    }

    // 2. Voronoi among the seeds of the same landmass only, so a province never
    //    jumps across a strait. Landmasses without seeds (small islands) go
    //    whole to the province with the nearest seed.
    std::vector<geo::MultiPolygon> pieces(n);
    for (std::size_t l = 0; l < set_land.size(); ++l) {
        const geo::Polygon& landmass = set_land[l];
        std::vector<std::size_t> members;
        for (std::size_t i = 0; i < n; ++i) {
            if (seed_land[i] == l) members.push_back(i);
        }
        if (members.empty()) {
            const LonLat probe = geo::interior_point(landmass);
            std::size_t nearest = 0;
            for (std::size_t i = 1; i < n; ++i) {
                if (distance2(probe, set.provinces[i].seed) < distance2(probe, set.provinces[nearest].seed)) nearest = i;
            }
            pieces[nearest].push_back(landmass);
            continue;
        }
        const geo::Bounds box = geo::bounds_of(landmass).expanded(1.0);
        const Ring start{{box.min_lon, box.min_lat}, {box.max_lon, box.min_lat}, {box.max_lon, box.max_lat},
                         {box.min_lon, box.max_lat}};
        for (const std::size_t i : members) {
            const ProvinceDefinition& self = set.provinces[i];
            Ring cell = start;
            for (const std::size_t j : members) {
                if (j == i || cell.size() < 3) continue;
                if (set.provinces[j].seed == self.seed) {
                    log.error("partition.same_seed", set.id + "/" + self.id + ": same seed as '" + set.provinces[j].id + "'");
                    continue;
                }
                cell = clip_half_plane(cell, self.seed, set.provinces[j].seed, kx);
            }
            if (cell.size() < 3) continue;
            geo::Polygon cell_polygon{cell, {}};
            geo::normalize_orientation(cell_polygon);
            for (geo::Polygon& piece : geo::clip_intersection({cell_polygon}, {landmass})) {
                pieces[i].push_back(std::move(piece));
            }
        }
    }

    for (std::size_t i = 0; i < n; ++i) {
        ProvinceShape shape;
        shape.definition = i;
        shape.geometry = pieces[i].size() > 1 ? geo::clip_union(pieces[i]) : std::move(pieces[i]);
        if (shape.geometry.empty()) {
            log.error("partition.empty", set.id + "/" + set.provinces[i].id + ": the province received no land");
        }
        shapes.push_back(std::move(shape));
    }
    return shapes;
}

std::vector<std::pair<std::size_t, std::size_t>> land_adjacency(const std::vector<geo::MultiPolygon>& shapes,
                                                                double tolerance_deg) {
    std::vector<geo::Bounds> bounds;
    bounds.reserve(shapes.size());
    for (const geo::MultiPolygon& shape : shapes) bounds.push_back(geo::bounds_of(shape).expanded(tolerance_deg));

    std::vector<std::pair<std::size_t, std::size_t>> pairs;
    for (std::size_t a = 0; a < shapes.size(); ++a) {
        if (shapes[a].empty()) continue;
        const geo::MultiPolygon grown = geo::clip_offset(shapes[a], tolerance_deg);
        for (std::size_t b = a + 1; b < shapes.size(); ++b) {
            if (shapes[b].empty() || !bounds[a].intersects(bounds[b])) continue;
            double overlap = 0.0;
            for (const geo::Polygon& p : geo::clip_intersection(grown, shapes[b])) overlap += geo::polygon_area_deg2(p);
            // A shared border of length L yields ~ L * tolerance of overlap;
            // touching at a single corner yields at most ~ tolerance^2.
            if (overlap > 3.0 * tolerance_deg * tolerance_deg) pairs.emplace_back(a, b);
        }
    }
    return pairs;
}

}  // namespace aeternum::world

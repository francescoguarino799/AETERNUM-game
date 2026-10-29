#pragma once
// Basic geographic value types. Coordinates are WGS84 degrees (as in Natural
// Earth): longitude in [-180, 180], latitude in [-90, 90], latitude grows north.

#include <algorithm>
#include <limits>
#include <vector>

namespace aeternum::geo {

struct LonLat {
    double lon = 0.0;
    double lat = 0.0;
    friend bool operator==(const LonLat&, const LonLat&) = default;
};

// A point in projected map space (units depend on the Projection).
struct Vec2 {
    double x = 0.0;
    double y = 0.0;
    friend bool operator==(const Vec2&, const Vec2&) = default;
};

// Ring of a polygon. Stored WITHOUT the duplicated closing point that GeoJSON
// requires; the edge from back() to front() is implicit.
using Ring = std::vector<LonLat>;
using LineString = std::vector<LonLat>;

// Normalized orientation (see normalize_orientation): outer ring
// counter-clockwise, holes clockwise, with longitude as x and latitude as y.
struct Polygon {
    Ring outer;
    std::vector<Ring> holes;
};

using MultiPolygon = std::vector<Polygon>;

struct Bounds {
    double min_lon = std::numeric_limits<double>::infinity();
    double min_lat = std::numeric_limits<double>::infinity();
    double max_lon = -std::numeric_limits<double>::infinity();
    double max_lat = -std::numeric_limits<double>::infinity();

    [[nodiscard]] bool empty() const { return min_lon > max_lon || min_lat > max_lat; }

    void extend(LonLat p) {
        min_lon = std::min(min_lon, p.lon);
        min_lat = std::min(min_lat, p.lat);
        max_lon = std::max(max_lon, p.lon);
        max_lat = std::max(max_lat, p.lat);
    }

    void extend(const Bounds& other) {
        if (other.empty()) return;
        extend(LonLat{other.min_lon, other.min_lat});
        extend(LonLat{other.max_lon, other.max_lat});
    }

    [[nodiscard]] bool contains(LonLat p) const {
        return p.lon >= min_lon && p.lon <= max_lon && p.lat >= min_lat && p.lat <= max_lat;
    }

    [[nodiscard]] bool intersects(const Bounds& o) const {
        return !empty() && !o.empty() && min_lon <= o.max_lon && o.min_lon <= max_lon &&
               min_lat <= o.max_lat && o.min_lat <= max_lat;
    }

    [[nodiscard]] Bounds expanded(double margin) const {
        return Bounds{min_lon - margin, min_lat - margin, max_lon + margin, max_lat + margin};
    }
};

}  // namespace aeternum::geo

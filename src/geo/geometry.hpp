#pragma once
// Planar and spherical measurements on geographic polygons.

#include "geo/types.hpp"

namespace aeternum::geo {

// Mean Earth radius used for area estimates (IUGG mean radius).
inline constexpr double kEarthRadiusKm = 6371.0088;

// Shoelace area in degrees^2 with lon as x and lat as y. Positive = CCW.
[[nodiscard]] double signed_area_deg2(const Ring& ring);

// Spherical area of a ring in km^2 (always >= 0).
// Uses A = R^2 / 2 * sum((lon[i+1] - lon[i-1]) * sin(lat[i])), exact for
// edges that follow parallels and very accurate for short edges.
[[nodiscard]] double ring_area_km2(const Ring& ring);

// Outer area minus hole areas.
[[nodiscard]] double polygon_area_km2(const Polygon& polygon);
[[nodiscard]] double polygon_area_deg2(const Polygon& polygon);
[[nodiscard]] double area_km2(const MultiPolygon& polygons);

// Great-circle distance in km (haversine, kEarthRadiusKm). Satisfies the
// triangle inequality, which army pathfinding relies on (docs/military.md).
[[nodiscard]] double great_circle_km(LonLat a, LonLat b);

// Even-odd crossing test; points exactly on an edge may go either way.
[[nodiscard]] bool point_in_ring(LonLat point, const Ring& ring);
// Inside the outer ring and outside every hole.
[[nodiscard]] bool point_in_polygon(LonLat point, const Polygon& polygon);
[[nodiscard]] bool point_in_multipolygon(LonLat point, const MultiPolygon& polygons);

[[nodiscard]] Bounds bounds_of(const Ring& ring);
[[nodiscard]] Bounds bounds_of(const Polygon& polygon);
[[nodiscard]] Bounds bounds_of(const MultiPolygon& polygons);

// Makes the outer ring CCW and holes CW (in lon/lat space).
void normalize_orientation(Polygon& polygon);

// A point guaranteed to lie inside the polygon (not merely its bounds), used for
// labels and attribute lookups. Falls back to the first vertex on failure.
[[nodiscard]] LonLat interior_point(const Polygon& polygon);

}  // namespace aeternum::geo

#pragma once
// Polygon boolean operations (Clipper2 backend). All results come back with
// normalized orientation and holes attached to their outer ring.

#include "geo/types.hpp"

namespace aeternum::geo {

// Decimal places kept by the integer clipping engine: 1e-7 degrees ~ 1 cm.
inline constexpr int kClipPrecision = 7;

[[nodiscard]] MultiPolygon clip_union(const MultiPolygon& polygons);
[[nodiscard]] MultiPolygon clip_intersection(const MultiPolygon& subject, const MultiPolygon& clip);
[[nodiscard]] MultiPolygon clip_difference(const MultiPolygon& subject, const MultiPolygon& clip);
// Grows (delta > 0) or shrinks polygons by `delta` degrees, mitred joins.
[[nodiscard]] MultiPolygon clip_offset(const MultiPolygon& polygons, double delta);

// subject minus clip, computed tile by tile (squares of tile_deg over the
// subject's bounds, each with only the polygons that touch it). One boolean
// operation over the whole world (thousands of polygons with nested holes)
// proved unreliable; tiles keep every operation small. Pieces are split at
// the tile lines.
[[nodiscard]] MultiPolygon clip_difference_tiled(const MultiPolygon& subject, const MultiPolygon& clip, double tile_deg = 30.0);

[[nodiscard]] MultiPolygon rectangle(double min_lon, double min_lat, double max_lon, double max_lat);
[[nodiscard]] MultiPolygon translate(const MultiPolygon& polygons, double dlon, double dlat);

}  // namespace aeternum::geo

#pragma once
// Antimeridian (+/-180 deg) handling.
//
// A ring "crosses" when one edge jumps by more than 180 degrees of longitude:
// in lon/lat space that edge would run the wrong way round the planet. Such
// rings are unwrapped into a continuous longitude range, closed through the
// pole if they encircle it, and cut back into the [-180, 180] window.

#include <vector>

#include "geo/issues.hpp"
#include "geo/types.hpp"

namespace aeternum::geo {

[[nodiscard]] bool ring_crosses_antimeridian(const Ring& ring);

// Returns the polygon unchanged when nothing crosses, otherwise its pieces,
// all inside lon [-180, 180]. Orientation of the result is normalized.
[[nodiscard]] MultiPolygon split_polygon_at_antimeridian(const Polygon& polygon, IssueLog* log = nullptr);

// Cuts a line wherever consecutive points jump across the antimeridian,
// inserting the interpolated crossing point on both sides.
[[nodiscard]] std::vector<LineString> split_line_at_antimeridian(const LineString& line);

}  // namespace aeternum::geo

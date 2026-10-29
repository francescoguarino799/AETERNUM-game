#pragma once
// Geometry validation and repair applied to every imported polygon.

#include <string_view>

#include "geo/issues.hpp"
#include "geo/types.hpp"

namespace aeternum::geo {

// Removes the closing duplicate, consecutive duplicates and non-finite points;
// reports out-of-range coordinates. Returns false when the ring is unusable
// (fewer than 3 distinct points or zero area); the caller then drops it.
bool sanitize_ring(Ring& ring, std::string_view context, IssueLog& log);

// Full repair of one polygon: sanitize rings, normalize orientation, then
// resolve self-intersections and overlapping holes with a boolean union.
// The result may contain several polygons (e.g. a bow-tie becomes two).
// Emits "polygon.repaired" when the union changed the area noticeably.
[[nodiscard]] MultiPolygon repair_polygon(const Polygon& polygon, std::string_view context, IssueLog& log);

}  // namespace aeternum::geo

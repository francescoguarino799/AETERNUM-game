#pragma once
// Levels of detail for long lists of line segments (phase 2.4): the borders between states are ~224,000 segments, and
// drawing every one wide at the scale of the whole world costs a frame's worth of time for detail nobody can see.
// Segments are joined into polylines where one ends where the next begins (the order they come in), each polyline is
// simplified with Douglas-Peucker to a tolerance in map units, and the level whose tolerance stays under half a pixel
// on screen is drawn. Pure math, tested in tests/test_map_view.cpp.

#include <array>
#include <cstddef>
#include <vector>

#include "geo/types.hpp"

namespace aeternum::map {

// Tolerances of the levels, in map units (degrees in the equirectangular projection); level 0 keeps everything.
inline constexpr std::array<double, 4> kLineLodTolerance{0.0, 0.01, 0.04, 0.12};

// `pairs`: segments as consecutive pairs of points (GL_LINES). Returns the simplified segments in the same form; the
// end points of every polyline are kept, so borders still meet.
[[nodiscard]] std::vector<geo::Vec2> simplify_segments(const std::vector<geo::Vec2>& pairs, double tolerance);

// The coarsest level whose tolerance is at most `max_error_px` pixels at this zoom.
[[nodiscard]] std::size_t line_lod_level(double pixels_per_unit, double max_error_px = 0.5);

}  // namespace aeternum::map

#include "map/line_lod.hpp"

#include <cmath>
#include <utility>

namespace aeternum::map {

namespace {

double distance_to_segment(geo::Vec2 p, geo::Vec2 a, geo::Vec2 b) {
    const double dx = b.x - a.x, dy = b.y - a.y;
    const double len2 = dx * dx + dy * dy;
    double t = len2 > 0 ? ((p.x - a.x) * dx + (p.y - a.y) * dy) / len2 : 0.0;
    t = t < 0 ? 0 : (t > 1 ? 1 : t);
    const double ex = a.x + t * dx - p.x, ey = a.y + t * dy - p.y;
    return std::sqrt(ex * ex + ey * ey);
}

// Douglas-Peucker on one polyline, without recursion; appends the kept segments to `out`.
void simplify_polyline(const std::vector<geo::Vec2>& line, double tolerance, std::vector<geo::Vec2>& out) {
    if (line.size() < 2) return;
    std::vector<bool> keep(line.size(), false);
    keep.front() = keep.back() = true;
    std::vector<std::pair<std::size_t, std::size_t>> stack{{0, line.size() - 1}};
    while (!stack.empty()) {
        const auto [first, last] = stack.back();
        stack.pop_back();
        double worst = -1;
        std::size_t index = first;
        for (std::size_t i = first + 1; i < last; ++i) {
            const double d = distance_to_segment(line[i], line[first], line[last]);
            if (d > worst) worst = d, index = i;
        }
        if (worst > tolerance && index > first) {
            keep[index] = true;
            stack.emplace_back(first, index);
            stack.emplace_back(index, last);
        }
    }
    std::size_t previous = 0;
    for (std::size_t i = 1; i < line.size(); ++i) {
        if (!keep[i]) continue;
        out.push_back(line[previous]);
        out.push_back(line[i]);
        previous = i;
    }
}

}  // namespace

std::vector<geo::Vec2> simplify_segments(const std::vector<geo::Vec2>& pairs, double tolerance) {
    if (tolerance <= 0) return pairs;
    std::vector<geo::Vec2> out;
    out.reserve(pairs.size() / 2);
    std::vector<geo::Vec2> line;
    for (std::size_t i = 0; i + 1 < pairs.size(); i += 2) {
        const geo::Vec2 a = pairs[i], b = pairs[i + 1];
        if (!line.empty() && line.back().x == a.x && line.back().y == a.y) {
            line.push_back(b);  // continues the polyline
            continue;
        }
        simplify_polyline(line, tolerance, out);
        line = {a, b};
    }
    simplify_polyline(line, tolerance, out);
    return out;
}

std::size_t line_lod_level(double pixels_per_unit, double max_error_px) {
    std::size_t level = 0;
    for (std::size_t k = 1; k < kLineLodTolerance.size(); ++k)
        if (kLineLodTolerance[k] * pixels_per_unit <= max_error_px) level = k;
    return level;
}

}  // namespace aeternum::map

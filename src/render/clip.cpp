#include "render/clip.hpp"

#include <algorithm>
#include <cmath>

namespace aeternum::render {

ClipRect intersect(const ClipRect& a, const ClipRect& b) {
    const float x0 = std::max(a.x, b.x), y0 = std::max(a.y, b.y);
    const float x1 = std::min(a.x + a.w, b.x + b.w), y1 = std::min(a.y + a.h, b.y + b.h);
    if (x1 <= x0 || y1 <= y0) return ClipRect{x0, y0, 0, 0};
    return ClipRect{x0, y0, x1 - x0, y1 - y0};
}

ClipRect to_framebuffer(const ClipRect& logical, float scale) {
    return ClipRect{logical.x * scale, logical.y * scale, logical.w * scale, logical.h * scale};
}

std::array<int, 4> scissor_box(const ClipRect& rect, int width, int height) {
    // Pixel i covers [i, i + 1): it is inside when its centre i + 0.5 is.
    const auto edge = [](float v, int limit) { return std::clamp(static_cast<int>(std::ceil(v - 0.5f)), 0, limit); };
    const int x0 = edge(rect.x, width), x1 = edge(rect.x + std::max(0.0f, rect.w), width);
    const int y0 = edge(rect.y, height), y1 = edge(rect.y + std::max(0.0f, rect.h), height);
    return {x0, height - y1, x1 - x0, y1 - y0};
}

int corner_steps(float radius) { return std::clamp(static_cast<int>(std::ceil(radius / 2.0f)), 2, 8); }

std::vector<std::array<float, 2>> rounded_outline(float x, float y, float w, float h, float r, int steps) {
    constexpr float kQuarter = 1.5707963f;
    const float centres[4][2] = {{x + w - r, y + r}, {x + w - r, y + h - r}, {x + r, y + h - r}, {x + r, y + r}};
    std::vector<std::array<float, 2>> points;
    points.reserve(static_cast<std::size_t>(4 * (steps + 1)));
    for (int c = 0; c < 4; ++c) {
        const float start = -kQuarter + kQuarter * static_cast<float>(c);  // the top right corner starts pointing up
        for (int i = 0; i <= steps; ++i) {
            const float a = start + kQuarter * static_cast<float>(i) / static_cast<float>(steps);
            points.push_back({centres[c][0] + r * std::cos(a), centres[c][1] + r * std::sin(a)});
        }
    }
    return points;
}

}  // namespace aeternum::render

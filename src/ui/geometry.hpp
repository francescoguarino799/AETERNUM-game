#pragma once
// Geometry of the interface (phase 2.2b). Coordinates are logical units: what the design tokens measure, before the
// effective scale (display density times the user's interface scale) that the canvas applies once. A rectangle is
// render::ClipRect, so that the area drawn, the area clipped and the area that takes a click are one value.

#include <algorithm>
#include <limits>

#include "render/clip.hpp"

namespace aeternum::ui {

using Rect = render::ClipRect;
using render::intersect;

struct Size {
    float w = 0, h = 0;
};

struct Insets {
    float left = 0, top = 0, right = 0, bottom = 0;
    [[nodiscard]] static Insets all(float v) { return {v, v, v, v}; }
    [[nodiscard]] static Insets xy(float x, float y) { return {x, y, x, y}; }
    [[nodiscard]] float horizontal() const { return left + right; }
    [[nodiscard]] float vertical() const { return top + bottom; }
};

// Limits of one length.
struct Constraints {
    float min = 0;
    float max = std::numeric_limits<float>::infinity();
    [[nodiscard]] float clamp(float v) const { return std::max(min, std::min(max, v)); }
};

[[nodiscard]] inline Rect inset(const Rect& r, const Insets& in) {
    return Rect{r.x + in.left, r.y + in.top, std::max(0.0f, r.w - in.horizontal()), std::max(0.0f, r.h - in.vertical())};
}

// Cuts a band off one side of `r` and returns it; `r` keeps the rest, less `gap`.
[[nodiscard]] inline Rect take_top(Rect& r, float h, float gap = 0) {
    h = std::min(h, r.h);
    const Rect band{r.x, r.y, r.w, h};
    const float used = std::min(r.h, h + gap);
    r.y += used, r.h -= used;
    return band;
}
[[nodiscard]] inline Rect take_bottom(Rect& r, float h, float gap = 0) {
    h = std::min(h, r.h);
    const Rect band{r.x, r.y + r.h - h, r.w, h};
    r.h -= std::min(r.h, h + gap);
    return band;
}
[[nodiscard]] inline Rect take_left(Rect& r, float w, float gap = 0) {
    w = std::min(w, r.w);
    const Rect band{r.x, r.y, w, r.h};
    const float used = std::min(r.w, w + gap);
    r.x += used, r.w -= used;
    return band;
}
[[nodiscard]] inline Rect take_right(Rect& r, float w, float gap = 0) {
    w = std::min(w, r.w);
    const Rect band{r.x + r.w - w, r.y, w, r.h};
    r.w -= std::min(r.w, w + gap);
    return band;
}

// A rectangle of `size` centred in `area` (it may stick out if larger).
[[nodiscard]] inline Rect centered(const Rect& area, Size size) {
    return Rect{area.x + (area.w - size.w) * 0.5f, area.y + (area.h - size.h) * 0.5f, size.w, size.h};
}

}  // namespace aeternum::ui

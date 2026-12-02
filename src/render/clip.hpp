#pragma once
// Rectangles that clip the interface overlay (MapRenderer::push_overlay_clip) and the hit tests of the interface
// (ui::Context): one definition, so that what is visible, what is clipped and what takes a click are the same area.
// Pure arithmetic, no OpenGL: tested in tests/test_ui_render.cpp.

#include <array>
#include <vector>

namespace aeternum::render {

struct ClipRect {
    float x = 0, y = 0, w = 0, h = 0;  // origin top left, y down

    [[nodiscard]] bool empty() const { return w <= 0 || h <= 0; }
    [[nodiscard]] bool contains(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
};

// The part of both; an empty rectangle (w = h = 0) when they do not meet.
[[nodiscard]] ClipRect intersect(const ClipRect& a, const ClipRect& b);

// A rectangle in logical units (the interface's coordinates) in framebuffer pixels: multiplied by the effective
// scale, display density times the user's interface scale (docs/reports/gui/PHASE_2_2_DESIGN_SYSTEM.md).
[[nodiscard]] ClipRect to_framebuffer(const ClipRect& logical, float scale);

// The OpenGL scissor box {x, y, width, height} of a rectangle in framebuffer pixels: origin bottom left, whole
// pixels, the pixels whose centre is inside, kept within a framebuffer `width` by `height`.
[[nodiscard]] std::array<int, 4> scissor_box(const ClipRect& rect, int width, int height);

// Segments per corner of a rounded rectangle: 2 for a 2 px radius, 8 from 16 px.
[[nodiscard]] int corner_steps(float radius);
// The outline of a rounded rectangle, clockwise from the top of the top right corner, steps + 1 points per corner
// (MapRenderer::overlay_rounded_rect fills it, overlay_rounded_frame joins two of them).
[[nodiscard]] std::vector<std::array<float, 2>> rounded_outline(float x, float y, float w, float h, float radius, int steps);

}  // namespace aeternum::render

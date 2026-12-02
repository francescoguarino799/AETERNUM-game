#include "game/hud_chrome.hpp"

#include <algorithm>
#include <cmath>

namespace aeternum::game {

FitResult fit_items(const std::vector<float>& widths, float gap, float available, float more_width) {
    const int count = static_cast<int>(widths.size());
    float total = 0;
    for (int i = 0; i < count; ++i) total += widths[static_cast<std::size_t>(i)] + (i > 0 ? gap : 0.0f);
    if (total <= available) return {count, 0};
    // Not all of them: as many as fit before the overflow button.
    const float room = available - more_width - gap;
    float used = 0;
    int shown = 0;
    for (; shown < count; ++shown) {
        const float next = used + widths[static_cast<std::size_t>(shown)] + (shown > 0 ? gap : 0.0f);
        if (next > room) break;
        used = next;
    }
    return {shown, count - shown};
}

ChromeLayout layout_chrome(float width, float height, int rail_entries, int minimap_controls, double world_aspect) {
    ChromeLayout l;
    l.width = width;
    l.height = height;
    l.compact = width < kCompactBreakpoint;
    l.single_panel = width < kWideBreakpoint;
    l.top_bar = {0, 0, width, kTopBarHeight};
    l.rail = {0, kTopBarHeight, kRailWidth, height};

    // Column: square entries of 40 with a gap of 4, down to 32; then the last place is an «Altro» button.
    constexpr float kGap = 4, kMax = 40, kMin = 32, kTop = 10, kBottom = 10;
    const float avail = std::max(0.0f, height - kTopBarHeight - kTop - kBottom);
    const int n = std::max(0, rail_entries);
    float size = kMax;
    int shown = n;
    if (n > 0) {
        size = std::clamp((avail - static_cast<float>(n - 1) * kGap) / static_cast<float>(n), kMin, kMax);
        if (static_cast<float>(n) * size + static_cast<float>(n - 1) * kGap > avail) {
            const int places = std::max(1, static_cast<int>(std::floor((avail + kGap) / (kMin + kGap))));
            shown = std::max(0, places - 1);
            size = kMin;
        }
    }
    const float x0 = (kRailWidth - size) * 0.5f;
    float y = kTopBarHeight + kTop;
    for (int i = 0; i < shown; ++i) {
        l.rail_buttons.push_back({x0, y, x0 + size, y + size});
        y += size + kGap;
    }
    if (shown < n) {
        l.rail_overflow = n - shown;
        l.rail_more = {x0, y, x0 + size, y + size};
    }

    // Minimap: beside the column at the bottom left; a sixth of the width, between 180 and 288, and never taller than
    // a third of what is under the bar (a short window shrinks it rather than letting it climb over the map).
    constexpr float kPad = 6, kMargin = 10, kControls = 28;
    const double aspect = std::max(0.5, world_aspect);
    float mw = std::clamp(width * 0.16f, 180.0f, 288.0f);
    const float controls = minimap_controls > 0 ? kControls + kPad : 0.0f;
    const float max_h = std::max(80.0f, (height - kTopBarHeight) / 3.0f - controls - 2 * kPad);  // never under 160 wide: five controls of 28
    if (mw / static_cast<float>(aspect) > max_h) mw = max_h * static_cast<float>(aspect);
    const float mh = mw / static_cast<float>(aspect);
    const float fx0 = kRailWidth + kMargin, fy1 = height - kMargin;
    l.minimap_frame = {fx0, fy1 - mh - controls - 2 * kPad, fx0 + mw + 2 * kPad, fy1};
    l.minimap = {fx0 + kPad, l.minimap_frame.y0 + kPad, fx0 + kPad + mw, l.minimap_frame.y0 + kPad + mh};
    if (minimap_controls > 0) {
        constexpr float kControlGap = 4;
        const float cw = (mw - static_cast<float>(minimap_controls - 1) * kControlGap) / static_cast<float>(minimap_controls);
        for (int i = 0; i < minimap_controls; ++i) {
            const float cx = l.minimap.x0 + static_cast<float>(i) * (cw + kControlGap);
            l.minimap_controls.push_back({cx, l.minimap.y1 + kPad, cx + cw, l.minimap.y1 + kPad + kControls});
        }
    }
    return l;
}

ScreenBox left_column(const ChromeLayout& l, float gap) {
    const float x = l.rail.x1 + gap, top = l.top_bar.y1 + gap, bottom = l.minimap_frame.y0 - gap;
    const float width = std::clamp((l.width - x) * 0.45f, std::min(320.0f, l.width - x - gap), 460.0f);
    return {x, top, x + std::max(0.0f, width), std::max(top, bottom)};
}

std::vector<float> share_column(float room, const std::vector<float>& want) {
    std::vector<float> out(want.size(), 0.0f);
    if (want.empty() || room <= 0) return out;
    float wanted = 0;
    for (const float w : want) wanted += w;
    if (wanted <= room) return want;
    const float share = room / static_cast<float>(want.size());
    float left = room;
    for (std::size_t i = 0; i < want.size(); ++i) left -= (out[i] = std::min(want[i], share));
    for (std::size_t i = 0; i < want.size(); ++i) {
        const float more = std::min(want[i] - out[i], left);
        out[i] += more;
        left -= more;
    }
    return out;
}

LensLayout map_lens_layout(const ChromeLayout& l, float right, int buttons) {
    LensLayout out;
    if (buttons <= 0) return out;
    const float n = static_cast<float>(buttons);
    const float top = l.top_bar.y1 + 16, above_compass = l.height - 150, bottom_edge = l.height - 12;
    const auto height = [&](float h) { return n * h + (n - 1) * kLensGap + 2 * kLensPad; };
    float w = kLensWide, h = kLensTall, bottom = above_compass;
    if (height(h) > bottom - top) {
        out.labels = false;
        w = h = kLensCompact;
        if (height(h) > bottom - top) bottom = bottom_edge;  // a window too short: beside the compass
    }
    const float total = height(h);
    const float y0 = std::max(top, top + (bottom - top - total) * 0.5f);
    const float x1 = right - 12, x0 = x1 - w - 2 * kLensPad;
    out.frame = {x0, y0, x1, y0 + total};
    for (int k = 0; k < buttons; ++k) {
        const float by = y0 + kLensPad + static_cast<float>(k) * (h + kLensGap);
        out.buttons.push_back({x0 + kLensPad, by, x0 + kLensPad + w, by + h});
    }
    return out;
}

}  // namespace aeternum::game

#include "ui/frame.hpp"

#include <algorithm>
#include <cmath>

#include "ui/theme.hpp"

namespace aeternum::ui {

std::vector<SlicePart> nine_slice(const Rect& r, float slice, int texture_size, int slice_px) {
    std::vector<SlicePart> parts;
    if (r.empty() || texture_size <= 0 || slice_px <= 0 || 2 * slice_px > texture_size) return parts;
    const float s = std::min({slice, r.w * 0.5f, r.h * 0.5f});  // corners stay square
    const float t = static_cast<float>(slice_px) / static_cast<float>(texture_size);
    const float xs[4] = {r.x, r.x + s, r.x + r.w - s, r.x + r.w};
    const float ys[4] = {r.y, r.y + s, r.y + r.h - s, r.y + r.h};
    const float us[4] = {0.0f, t, 1.0f - t, 1.0f};
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) {
            if (row == 1 && col == 1) continue;  // the centre: the panel's own surface
            const Rect dest{xs[col], ys[row], xs[col + 1] - xs[col], ys[row + 1] - ys[row]};
            if (dest.empty()) continue;
            parts.push_back(SlicePart{dest, UvRect{us[col], us[row], us[col + 1], us[row + 1]}});
        }
    }
    return parts;
}

std::vector<std::uint8_t> ornament_pixels(const Theme& theme, int size, int slice) {
    std::vector<std::uint8_t> px(static_cast<std::size_t>(size) * static_cast<std::size_t>(size) * 4, 0);
    const Rgba gold = theme.color("accent.gold"), bright = theme.color("text.gold");
    // Over-blend one pixel with a colour at a coverage 0..1.
    const auto put = [&](int x, int y, Rgba c, float cover) {
        if (x < 0 || y < 0 || x >= size || y >= size || cover <= 0) return;
        std::uint8_t* p = &px[(static_cast<std::size_t>(y) * static_cast<std::size_t>(size) + static_cast<std::size_t>(x)) * 4];
        const float a = std::clamp(cover, 0.0f, 1.0f) * static_cast<float>(c.a) / 255.0f;
        const float under = static_cast<float>(p[3]) / 255.0f;
        const float out = a + under * (1 - a);
        if (out <= 0) return;
        const auto mix = [&](std::uint8_t top, std::uint8_t bottom) {
            return static_cast<std::uint8_t>(std::lround((static_cast<float>(top) * a + static_cast<float>(bottom) * under * (1 - a)) / out));
        };
        p[0] = mix(c.r, p[0]), p[1] = mix(c.g, p[1]), p[2] = mix(c.b, p[2]);
        p[3] = static_cast<std::uint8_t>(std::lround(out * 255.0f));
    };
    // The rules run the whole length of each side, the same at every point: stretching an edge changes nothing.
    const auto rule = [&](int offset, int width, Rgba c, float cover) {
        for (int i = offset; i < size - offset; ++i) {
            for (int k = 0; k < width; ++k) {
                put(i, offset + k, c, cover), put(i, size - 1 - offset - k, c, cover);
                put(offset + k, i, c, cover), put(size - 1 - offset - k, i, c, cover);
            }
        }
    };
    rule(1, 2, gold, 1.0f);    // the outer rule
    rule(6, 1, gold, 0.55f);   // the inner rule, fainter
    // A lozenge in each corner, between the two rules' corner, anti-aliased.
    const float c0 = static_cast<float>(slice) * 0.42f, r = static_cast<float>(slice) * 0.20f;
    for (int y = 0; y < slice; ++y) {
        for (int x = 0; x < slice; ++x) {
            const float d = std::fabs(static_cast<float>(x) + 0.5f - c0) + std::fabs(static_cast<float>(y) + 0.5f - c0);
            const float cover = std::clamp(r + 0.5f - d, 0.0f, 1.0f);
            if (cover <= 0) continue;
            put(x, y, bright, cover), put(size - 1 - x, y, bright, cover);
            put(x, size - 1 - y, bright, cover), put(size - 1 - x, size - 1 - y, bright, cover);
        }
    }
    return px;
}

}  // namespace aeternum::ui

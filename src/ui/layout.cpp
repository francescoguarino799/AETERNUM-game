#include "ui/layout.hpp"

#include <cmath>

namespace aeternum::ui {

Layout arrange(Axis axis, const Rect& area, const std::vector<Item>& items, float gap, Insets padding, Align align, Align justify) {
    Layout out;
    const bool row = axis == Axis::Row;
    const Rect inner = inset(area, padding);
    const float main_len = row ? inner.w : inner.h, cross_len = row ? inner.h : inner.w;
    const std::size_t n = items.size();
    float gaps = n > 1 ? gap * static_cast<float>(n - 1) : 0.0f;
    for (const Item& it : items) gaps += row ? it.margin.horizontal() : it.margin.vertical();
    const float avail = std::max(0.0f, main_len - gaps);

    std::vector<float> size(n);
    float used = 0;
    for (std::size_t i = 0; i < n; ++i) used += size[i] = items[i].main.clamp(items[i].basis);

    // Free space to the items that grow, a shortage from those that shrink; an item that reaches a limit is frozen
    // and the rest is shared again among the others.
    std::vector<bool> frozen(n, false);
    for (int round = 0; round < static_cast<int>(n) + 1; ++round) {
        const float free = avail - used;
        if (std::fabs(free) < 0.01f) break;
        float weight = 0;
        for (std::size_t i = 0; i < n; ++i) {
            if (frozen[i]) continue;
            weight += free > 0 ? items[i].grow : items[i].shrink * std::max(items[i].basis, 1.0f);
        }
        if (weight <= 0) break;
        bool clamped = false;
        used = 0;
        for (std::size_t i = 0; i < n; ++i) {
            if (!frozen[i]) {
                const float share = free > 0 ? items[i].grow : items[i].shrink * std::max(items[i].basis, 1.0f);
                const float wanted = size[i] + free * share / weight;
                size[i] = items[i].main.clamp(wanted);
                if (share > 0 && size[i] != wanted) frozen[i] = clamped = true;
            }
            used += size[i];
        }
        if (!clamped) break;
    }

    const float total = used + gaps;
    out.overflow = total > main_len + 0.01f;
    out.content = total + (row ? padding.horizontal() : padding.vertical());
    float pen = 0;
    const float leftover = std::max(0.0f, main_len - total);
    if (justify == Align::Center) pen = leftover * 0.5f;
    else if (justify == Align::End) pen = leftover;

    for (std::size_t i = 0; i < n; ++i) {
        const Insets& m = items[i].margin;
        const float before = row ? m.left : m.top, after = row ? m.right : m.bottom;
        const float cross_before = row ? m.top : m.left, cross_room = cross_len - (row ? m.vertical() : m.horizontal());
        const float len = items[i].cross < 0 ? cross_room : items[i].cross;  // as CSS: stretch only fills an unset length
        float off = cross_before;
        if (align == Align::Center) off += (cross_room - len) * 0.5f;
        else if (align == Align::End) off += cross_room - len;
        pen += before;
        out.rects.push_back(row ? Rect{inner.x + pen, inner.y + off, size[i], len} : Rect{inner.x + off, inner.y + pen, len, size[i]});
        pen += size[i] + after + gap;
    }
    return out;
}

}  // namespace aeternum::ui

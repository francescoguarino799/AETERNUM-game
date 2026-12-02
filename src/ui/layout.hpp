#pragma once
// Rows and columns (phase 2.2b): what RmlUi's flexbox gave the prototype, reduced to what the game's screens need.
// Items are laid along the main axis with a gap between them and padding around them: each has a basis, may grow
// into the free space, may shrink down to its minimum, and never goes past its maximum. When even the minimums do
// not fit, the result says so (overflow) instead of overlapping silently: the caller scrolls, wraps or moves the
// item to a menu (the tab bar's "More").

#include <vector>

#include "ui/geometry.hpp"

namespace aeternum::ui {

enum class Axis { Row, Column };
enum class Align { Start, Center, End, Stretch };

struct Item {
    float basis = 0;        // preferred length on the main axis
    float grow = 0;         // share of the free space (0: keeps its basis)
    float shrink = 1;       // share of a shortage, down to main.min (0: never shrinks)
    Constraints main{};     // limits on the main axis
    float cross = -1;       // length across; -1 takes the whole cross length
    Insets margin{};        // space around this item only (on top of the gap between items)
};

struct Layout {
    std::vector<Rect> rects;  // one per item, in order
    float content = 0;        // main length used, padding included
    bool overflow = false;    // the items do not fit even at their minimums
};

// `justify` places the items along the main axis when none grows; `align` places them across.
[[nodiscard]] Layout arrange(Axis axis, const Rect& area, const std::vector<Item>& items, float gap = 0, Insets padding = {},
                             Align align = Align::Stretch, Align justify = Align::Start);

}  // namespace aeternum::ui

#pragma once
// The frame of the strategic HUD (phase 2.5, docs/interface.md): top bar, navigation column, minimap, in logical units
// of the interface (ui::Context: screen scale × the player's scale). Pure geometry, so the rules can be tested:
// - the top bar is 52 high and the column 52 wide, at every size;
// - below 1600 logical units of width only one side panel is open at a time, below 1366 the bar is compact (the
//   secondary indicators go into «Altro»);
// - nothing disappears without a trace: what does not fit goes into an overflow menu that says how many it holds;
// - the minimap stands at the bottom left beside the column and shrinks before it covers anything.

#include <vector>

#include "game/hud.hpp"

namespace aeternum::game {

inline constexpr float kTopBarHeight = 52.0f;
inline constexpr float kRailWidth = 52.0f;
inline constexpr float kWideBreakpoint = 1600.0f;     // below: one side panel at a time
inline constexpr float kCompactBreakpoint = 1366.0f;  // below: compact bar

// How many of the items (widths, in order) fit in `available` with `gap` between them. When not all of them fit,
// room is kept for an overflow button `more_width` wide; `overflow` is how many it holds. shown + overflow = count.
struct FitResult {
    int shown = 0;
    int overflow = 0;
};
[[nodiscard]] FitResult fit_items(const std::vector<float>& widths, float gap, float available, float more_width);

struct ChromeLayout {
    float width = 0, height = 0;
    bool compact = false;       // narrower than kCompactBreakpoint
    bool single_panel = false;  // narrower than kWideBreakpoint
    ScreenBox top_bar{0, 0, 0, 0};
    ScreenBox rail{0, 0, 0, 0};          // the whole column, under the bar
    std::vector<ScreenBox> rail_buttons;  // the entries shown, top to bottom
    int rail_overflow = 0;                // entries in the column's «Altro» menu (0: none)
    ScreenBox rail_more{0, 0, 0, 0};      // its button, when rail_overflow > 0
    ScreenBox minimap_frame{0, 0, 0, 0};  // surface, map and controls
    ScreenBox minimap{0, 0, 0, 0};        // the map inside
    std::vector<ScreenBox> minimap_controls;
};

// `rail_entries`: the column's entries; `world_aspect`: width / height of the world map.
[[nodiscard]] ChromeLayout layout_chrome(float width, float height, int rail_entries, int minimap_controls, double world_aspect);

// Phase 2.8: the left column of the panels (journal, army, battle or siege): beside the navigation column, from under the
// bar to above the minimap, 45% of the rest of the width between 320 and 460 logical units (less only on a window too
// narrow for 320). `gap`: the space around it.
[[nodiscard]] ScreenBox left_column(const ChromeLayout& l, float gap);
// The heights of surfaces stacked in `room`: each what it wants when all fit; otherwise an equal share first, then what
// is left in order. Never more than `room` in all.
[[nodiscard]] std::vector<float> share_column(float room, const std::vector<float>& want);

// Phase 2.9: the map-mode selector, a column against `right` (the window's edge, or the panel open there), between the
// bar and the compass, centred. Each button shows its icon and its name; when the names do not fit in the height, the
// icons alone (`labels` false); when not even those fit above the compass, it may come down beside it.
struct LensLayout {
    std::vector<ScreenBox> buttons;
    ScreenBox frame{0, 0, 0, 0};  // the surface around them
    bool labels = true;
};
inline constexpr float kLensWide = 76, kLensTall = 54, kLensCompact = 44, kLensGap = 4, kLensPad = 5;
[[nodiscard]] LensLayout map_lens_layout(const ChromeLayout& l, float right, int buttons);

}  // namespace aeternum::game

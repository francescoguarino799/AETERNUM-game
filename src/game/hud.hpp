#pragma once
// The strategic interface around the map (docs/interface.md): what the top bar
// says about the governed state, the diplomatic marks of the national panel,
// the province panel, the minimap's geometry, the panel's slide and the layout
// of the fixed parts. Pure logic: the drawing is in src/app/hud_ui.cpp.
// Every number comes from the simulation; an indicator the simulation does not
// have (prestige, manpower, population) is not shown.

#include <string>
#include <vector>

#include "game/cartography.hpp"
#include "game/map_query.hpp"
#include "geo/types.hpp"
#include "game/state_card.hpp"
#include "sim/economy.hpp"
#include "sim/military.hpp"
#include "world/campaign.hpp"
#include "world/world_map.hpp"

namespace aeternum::game {

// --- top bar ----------------------------------------------------------------------------

enum class IndicatorIcon { Treasury, Stability, Debt, Provinces, Army, Wars };

struct Indicator {
    IndicatorIcon icon = IndicatorIcon::Treasury;
    std::string value;    // as shown ("1.234,5", "+1,50", "14")
    std::string delta;    // change shown beside it ("+5,6"), "" = none
    int trend = 0;        // colour of the delta: +1 good, -1 bad, 0 neutral
    std::string title;    // first line of the tooltip
    std::string tooltip;  // what the number is and where it comes from
};

// Indicators of `tag` (the player's state). `rules` may be null (no economy):
// the economic indicators are then left out. Empty when the state has no country.
[[nodiscard]] std::vector<Indicator> strategic_indicators(const sim::GameState& state, const sim::EconomyRules* rules, const std::string& tag);

// --- national panel: relations ----------------------------------------------------------

// Relations of the dataset and of the simulation (wars declared in play are
// relations too), split as the panel shows them.
enum class RelationSide { Bond, Hostile };
struct RelationMark {
    std::string tag;    // the other state
    std::string label;  // "alleanza", "in guerra", "vassallo di"... (relation_label)
    RelationSide side = RelationSide::Bond;
};
[[nodiscard]] std::vector<RelationMark> relation_marks(const world::Campaign& campaign, const std::string& tag);

// --- province panel ---------------------------------------------------------------------

// The "Provincia" tab for the province `province` (record index): holder and
// controller kept apart, attribution, culture and religion when recorded,
// economy, occupation in progress, armies present, siege (not simulated).
// `state` and `military` may be null (no campaign running).
void add_province_tab(StateCard& card, const world::Campaign& campaign, const world::WorldMap& map, std::uint32_t province,
                      const sim::GameState* state, const sim::MilitaryRules* military);

// The panel's reading order: Provincia, Governo, Società, Economia, Guerra,
// Diplomazia, Storia, Simbolo; any other tab after them, in its order. The
// panel shows "Panoramica" (head, facts, description, relations) before them.
void order_tabs(StateCard& card);

// --- minimap ----------------------------------------------------------------------------

// The whole world (map units: x in [-width/2, width/2], y in [min_y, max_y])
// drawn in `box`. The camera's view may cross the date line: up to two rectangles.
struct MinimapGeometry {
    ScreenBox box{0, 0, 0, 0};
    double world_width = 360, min_y = -90, max_y = 90;
    [[nodiscard]] geo::Vec2 to_box(geo::Vec2 world) const;
    [[nodiscard]] geo::Vec2 to_world(float x, float y) const;  // a point of the box
    // The view [left, right] x [bottom, top], clipped to the box.
    [[nodiscard]] std::vector<ScreenBox> view(double left, double right, double bottom, double top) const;
};

// --- slide of the national panel ---------------------------------------------------------

struct PanelSlide {
    float t = 0;  // 0 hidden, 1 open
    float seconds = 0.18f;
    // Moves towards open/closed; without animation it jumps.
    void advance(double dt, bool open, bool animate);
    [[nodiscard]] float eased() const;  // ease-out of t
    [[nodiscard]] bool visible() const { return t > 0.0f; }
};

// --- layout -----------------------------------------------------------------------------

struct HudLayout {
    float scale = 1;
    ScreenBox top_bar{0, 0, 0, 0};
    std::vector<ScreenBox> rail;  // buttons of the left bar, top to bottom
    ScreenBox rail_box{0, 0, 0, 0};
    ScreenBox minimap{0, 0, 0, 0};           // the map inside the frame
    ScreenBox minimap_frame{0, 0, 0, 0};     // frame and the controls under the map
    std::vector<ScreenBox> minimap_controls;  // under the minimap
    ScreenBox panel{0, 0, 0, 0};             // national panel when fully open
    float left_column = 0;                    // x where the left panels (journal, army) start
};
// `w`, `h`: drawable pixels; `ps`: drawable pixels per window coordinate.
[[nodiscard]] HudLayout layout_hud(float w, float h, float ps, int rail_buttons, int minimap_controls, double world_aspect);

[[nodiscard]] bool overlaps(const ScreenBox& a, const ScreenBox& b);

// The map-mode selector (docs/cartography.md): a narrow column of `buttons` square
// buttons standing against `right` (the window's edge, or the national panel's
// left edge when it is open), centred between the top bar and the compass, which
// keeps the bottom-right corner. Far from the minimap and the left rail.
[[nodiscard]] std::vector<ScreenBox> map_lens_boxes(const HudLayout& layout, float right, float window_height, int buttons);

}  // namespace aeternum::game

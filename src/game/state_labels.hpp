#pragma once
// Names of the states on the political map (docs/political-map.md). Anchors
// depend only on who holds what: they are computed once and again after a
// change of holder, never per frame. Per frame, `layout_state_label` turns an
// anchor into a size for the current zoom; the app places the labels together
// with the geographic ones so that they never overlap. Pure logic, no GL.

#include <functional>
#include <string>
#include <vector>

#include "game/map_query.hpp"
#include "game/political_map.hpp"
#include "geo/types.hpp"
#include "world/campaign.hpp"
#include "world/world_map.hpp"

namespace aeternum::game {

struct StateLabelAnchor {
    std::string tag;
    std::string text;      // the campaign's name, without a trailing parenthesis ("Confederazione elvetica")
    geo::LonLat at;        // inside the territory: a point of one of its provinces
    double width_deg = 0;  // room for the text around `at` (degrees of longitude / latitude)
    double height_deg = 0;
    double area_km2 = 0;   // of the territory part the label stands for
    bool primary = true;   // false: a large detached part of the same state
};

// Map name of a state: the campaign name with a trailing "(...)" removed; the
// state card keeps the full name.
[[nodiscard]] std::string map_label_text(const std::string& name);

// One label per state on its largest contiguous part; a second one only for a
// detached part that is itself large (at least a third of the main part and
// 50 000 km²). Islands and exclaves smaller than that carry no label.
[[nodiscard]] std::vector<StateLabelAnchor> state_label_anchors(const world::Campaign& campaign, const world::WorldMap& map,
                                                                const PoliticalMap& political, const MapQuery& query);

// Width of `text` (no letter spacing) at font size `size`; the app passes the
// real font metrics, tests a fake.
using MeasureText = std::function<float(const std::string& text, float size)>;

struct StateLabelLayout {
    bool visible = false;
    float size = 0;                  // pixels
    float tracking = 0;              // pixels between letters
    std::vector<std::string> lines;  // one or two lines, upper case
    double priority = 0;
};

inline constexpr float kStateLabelMin = 11.0f;  // smaller than this the name is not readable
inline constexpr float kStateLabelMax = 30.0f;

// Size grows continuously with the zoom (proportional to the territory on
// screen) between kStateLabelMin and kStateLabelMax, so it never jumps. A long
// name is split on two lines when that lets it be larger. Too small to read:
// not visible at this zoom (it appears when zooming in).
[[nodiscard]] StateLabelLayout layout_state_label(const StateLabelAnchor& anchor, double pixels_per_degree,
                                                  const MeasureText& measure);

}  // namespace aeternum::game

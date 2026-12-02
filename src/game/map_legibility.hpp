#pragma once
// P1 (docs/reports/gui/PHASE_P1_REPORT.md): where a drawing on the map may stand so that it does not cover a name.
// Drawing only: the simulation's positions are read, never written; every result is a function of its inputs (the same
// screen gives the same layout), with no state kept between frames.
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include "game/cartography.hpp"

namespace aeternum::game {

// Boxes on the screen in a uniform grid, so that "does this box touch any of them" looks at the few cells it covers
// instead of at every box (hundreds of names and armies on a continent).
class BoxIndex {
public:
    explicit BoxIndex(float cell = 64.0f) : cell_(cell) {}
    void add(const ScreenBox& box);
    [[nodiscard]] bool hits(const ScreenBox& box) const;
    // Indices (in the order added) of the boxes it overlaps, each once.
    void query(const ScreenBox& box, std::vector<std::size_t>& out) const;
    [[nodiscard]] const std::vector<ScreenBox>& boxes() const { return boxes_; }
    [[nodiscard]] bool empty() const { return boxes_.empty(); }

private:
    [[nodiscard]] std::int64_t key(int cx, int cy) const { return (static_cast<std::int64_t>(cx) << 32) ^ static_cast<std::uint32_t>(cy); }
    float cell_;
    std::vector<ScreenBox> boxes_;
    std::unordered_map<std::int64_t, std::vector<std::size_t>> cells_;
};

[[nodiscard]] bool boxes_overlap(const ScreenBox& a, const ScreenBox& b);

// A drawing around its anchor point (window pixels): a part that scales with it (figures, a city) and a part that
// does not (the strength plate, read at one size). Both relative to the anchor; an empty box (x1 <= x0) is no part.
struct FitRequest {
    float x = 0, y = 0;
    ScreenBox scaled{0, 0, 0, 0};
    ScreenBox fixed{0, 0, 0, 0};
    float top_fixed = 0;  // pixels above the scaled part that do not scale (a mark drawn at a fixed size above it)
};
struct Fit {
    float dx = 0, dy = 0, scale = 1;
    bool clear = true;  // false: no candidate was free; the drawing keeps its place at the smallest scale
    bool moved() const { return dx != 0 || dy != 0; }
};
struct FitRules {
    std::vector<float> scales{1.0f, 0.8f, 0.65f};  // tried in this order, first in place, then moved
    float max_shift = 0;                            // window pixels; 0: never moved
    float pad = 0;                                  // kept free around every blocker
};
// The box the request covers with this fit.
[[nodiscard]] ScreenBox fitted_box(const FitRequest& r, const Fit& f);
// First smaller in place, then moved: every scale where it stands; then every scale with the shifts that put it just
// beside a box it touches (below, above, left, right of each), nearest first, within max_shift. A candidate is taken
// when its box touches no blocker (plus pad) and `allowed` accepts it (null: any). Deterministic: the candidates are in
// a fixed order and ties keep it.
[[nodiscard]] Fit fit_clear(const FitRequest& r, const BoxIndex& blockers, const FitRules& rules,
                            const std::function<bool(const ScreenBox& box, float x, float y)>& allowed = {});

// Formations of one state whose boxes touch on screen are drawn as one, the strongest leading. Leader based, not
// transitive: an army joins the first group (strongest first, then by id) whose leader's box it touches, so a group
// never reaches further than one box from its leader. `alone` (selected, fighting) never joins nor leads others.
struct ClusterItem {
    std::uint64_t id = 0;
    std::string owner;
    ScreenBox box{0, 0, 0, 0};
    int men = 0;
    bool alone = false;
};
// Groups of indices into `items`, the leader first; every item in exactly one group; groups ordered by leader id.
[[nodiscard]] std::vector<std::vector<std::size_t>> cluster_overlapping(const std::vector<ClusterItem>& items);

}  // namespace aeternum::game

#pragma once
// Phase 4.7 (docs/start-screen.md, docs/reports/PHASE_4_7_COUNTRY_SELECTION_REPORT.md): the choice of the state the
// player leads. Pure logic over the scenario as its files describe it and the world map, no graphics: what a point of
// the map is (a state, a province without holder, a province the scenario does not define, water), the territory of
// each state (indexed once per scenario), the card of a state from the scenario's data only, and the selection itself
// (highlighted, then confirmed), checked again against the data just before the campaign starts. Nothing here
// changes the scenario, the world or a game: a click only moves the highlight.

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "game/map_query.hpp"
#include "game/start_screen.hpp"
#include "world/campaign.hpp"
#include "world/scenario.hpp"
#include "world/world_map.hpp"

namespace aeternum::game {

inline constexpr const char* kNotAvailable = "Non disponibile";

// --- what a point of the map is ---------------------------------------------------------------------------------

// Five conditions the screen never confuses: a province held by a state of the scenario; one the scenario defines
// without a holder (no polity identified, uninhabited, contested); one the scenario does not define at all (outside a
// regional scenario: not "without sovereignty", simply not described); water; nothing (outside the map).
enum class PickScope { State, Unowned, OutsideScenario, Water, Nothing };

struct CountryPick {
    PickScope scope = PickScope::Nothing;
    std::optional<std::uint32_t> province;  // province record index, when the point is in a province
    std::string tag;                        // the holder (PickScope::State)
    bool selectable = false;                // a state that can start a campaign
    std::string message;                    // what the screen says about it (empty for a selectable state)
};
[[nodiscard]] CountryPick classify_pick(const world::Campaign& scenario, const world::WorldMap& map, const NationCatalog& catalog, const PickResult& pick);

// --- the territory of each state ----------------------------------------------------------------------------------

struct Territory {
    std::vector<std::uint32_t> provinces;  // province record indices, in map order
    std::size_t parts = 0;                 // pieces connected by land (straits and contacts of the topology included)
    std::size_t largest_part = 0;          // provinces in the largest piece
    std::size_t enclaves = 0;              // pieces without a coast whose land neighbours all belong to one other state (the
                                           // whole state, when it is one such piece)
    double area_km2 = 0.0;
    std::vector<std::uint32_t> main;       // the largest provinces by area, at most three
    std::optional<std::uint32_t> capital;  // the capital, when the state holds it
};

// Built once when a scenario is shown; every lookup afterwards is a map find, never a scan of the provinces.
class TerritoryIndex {
public:
    static TerritoryIndex build(const world::Campaign& scenario, const world::WorldMap& map);
    [[nodiscard]] const Territory* of(std::string_view tag) const;
    [[nodiscard]] std::size_t defined() const { return defined_; }    // map provinces the scenario describes
    [[nodiscard]] std::size_t outside() const { return outside_; }    // map provinces it does not
    [[nodiscard]] bool regional() const { return outside_ > 0; }

private:
    std::map<std::string, Territory, std::less<>> by_tag_;
    std::size_t defined_ = 0, outside_ = 0;
};

// --- the card of a state ------------------------------------------------------------------------------------------

struct CardFact {
    std::string label, value;
    bool missing = false;  // kNotAvailable, or a value that says the scenario does not give it: shown quieter
};
struct CardBlock {
    std::string title;
    std::vector<CardFact> facts;
};
// Political, territorial, military, economic and diplomatic blocks, from the scenario's files only. A value the
// scenario does not give is "Non disponibile" (never zero, never made up); what the rules of the engine create at the
// start (armies, treasuries, dynasties) is said to come from the rules.
[[nodiscard]] std::vector<CardBlock> nation_card(const world::Scenario& scenario, const world::WorldMap& map, const TerritoryIndex& territory,
                                                 const NationEntry& entry);

// --- the selection ------------------------------------------------------------------------------------------------

// What the start screen holds between the choice of the scenario and the start of the campaign. The scenario part is
// the catalog's world::ScenarioSelection (not a second model of scenarios).
struct CountrySelection {
    world::ScenarioSelection scenario;
    std::string highlighted;  // the state shown on the map, in the list and on the card
    std::string confirmed;    // the state the player decided to lead ("" until "Gioca")

    // A state of the scenario only; anything else leaves the selection as it was. Moving the highlight withdraws an
    // earlier confirmation: the choice stays reversible until the campaign starts.
    bool highlight(const NationCatalog& catalog, std::string_view tag);
    void clear();
    // The highlighted state becomes the confirmed one if it can start a campaign.
    StartCheck confirm(const NationCatalog& catalog);
};

// The last check before the campaign is built: the scenario read again from its files must be the one chosen (same
// data version, same content), loadable, and still have the confirmed state, with a territory to start from.
[[nodiscard]] StartCheck check_launch(const CountrySelection& selection, const world::Scenario* fresh, const world::ScenarioReport& report);

// --- interaction --------------------------------------------------------------------------------------------------

// A press that moves more than a few pixels is a drag of the map, not a click: the release then selects nothing.
struct ClickGesture {
    static constexpr float kThreshold = 4.0f;  // logical pixels, Manhattan distance
    float x0 = 0, y0 = 0;
    bool pressed = false, moved = false;
    void press(float x, float y);
    bool move(float x, float y);  // true once the press became a drag
    bool release();               // true when it was a click
};

// Up/Down in the list: the next or previous row of the filtered list (first or last when nothing is highlighted).
[[nodiscard]] std::string step_nation(const NationCatalog& catalog, const std::vector<std::size_t>& rows, std::string_view current, int delta);

// Escape: first the highlight goes, then the screen.
enum class EscapeAction { ClearHighlight, Leave };
[[nodiscard]] EscapeAction on_escape(const CountrySelection& selection);

// The view that frames a set of map points (projected world units) inside the free part of the window (pixels): the
// camera's centre and scale, the scale kept within [min_ppu, max_ppu].
struct ViewFit {
    double center_x = 0, center_y = 0, pixels_per_unit = 1;
};
struct ScreenRect {
    double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
};
[[nodiscard]] std::optional<ViewFit> fit_view(const std::vector<geo::Vec2>& points, double viewport_w, double viewport_h, const ScreenRect& free,
                                              double min_ppu, double max_ppu, double margin = 0.12);

}  // namespace aeternum::game

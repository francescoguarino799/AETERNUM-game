#pragma once
// What the RmlUi prototype shows (docs/rmlui-evaluation.md): a view of the
// campaign built only through the existing functions of the simulation
// (forecast, provinces_held, regiments_of, ...). It is rebuilt from the state
// whenever it is shown; it is not a second model of the nations, and it holds
// no number of its own. No RmlUi here: the view is tested without a window.

#include <string>
#include <vector>

#include "sim/clock.hpp"
#include "sim/economy.hpp"
#include "sim/military.hpp"
#include "sim/simulation.hpp"

namespace aeternum::ui_rml {

struct HudLine {
    std::string label;
    std::string value;
    bool operator==(const HudLine&) const = default;
};

// A tooltip: a title and an explanation with the numbers of the mechanic.
struct HudTip {
    std::string key;  // the element: treasury, pause, speed, ...
    std::string title;
    std::string text;
    bool operator==(const HudTip&) const = default;
};

struct HudView {
    // The state shown: the one selected on the map, otherwise the one played.
    std::string tag;
    bool played = false;  // the player's own state
    std::string state_name, government, status, capital, ruler, provinces;
    std::string emblem;  // absolute path of the image, "" = placeholder

    // Calendar and clock.
    std::string date;
    bool paused = true;
    int speed = 1;
    std::vector<int> speed_levels;  // 1 .. number of speeds of data/rules/time.json
    std::string pause_label;

    // Economy (empty strings when the economy does not run).
    bool has_economy = false;
    std::string treasury, balance, income, expenses, debt, stability, development;
    bool balance_negative = false;
    std::vector<HudLine> income_lines, expense_lines;

    // Land forces (docs/military.md).
    std::string regiments, armies, training, upkeep, commanders;
    std::vector<std::string> wars;

    std::vector<HudTip> tips;
    [[nodiscard]] const HudTip* tip(const std::string& key) const;

    bool operator==(const HudView&) const = default;
};

struct HudSources {
    const sim::GameState* state = nullptr;
    const sim::EconomyRules* economy = nullptr;  // null: the economy does not run
    const sim::MilitaryRules* military = nullptr;
    const sim::SimulationClock* clock = nullptr;
    std::string selected;  // tag of the state selected on the map, "" = none
    std::string emblem;    // absolute path of its symbol, "" = none documented
};

// The view of `sources`; the state shown is the selected one, or the player's.
[[nodiscard]] HudView make_hud_view(const HudSources& sources);

}  // namespace aeternum::ui_rml

#pragma once
// Who governs a state, as the map and the panels say it (docs/rulers.md): the
// short name under the state's name on the map, and the lines of its tooltip
// (full name, title, age on the game's date, religion, culture). Only what the
// data document is shown; an unknown value is said to be unknown, never guessed.
// Pure logic, no GL.

#include <optional>
#include <string>
#include <vector>

#include "sim/date.hpp"
#include "sim/simulation.hpp"
#include "world/campaign.hpp"

namespace aeternum::game {

// Age in whole years on `today` of someone born on a documented partial date
// ("1389-09-27", "1389-09", "1389"), or nothing when the date cannot tell it:
// every day the partial date allows must give the same age. Dates before 1582
// are the Julian calendar of the sources, as the game's own; a day Wikidata labels
// Gregorian before then may be either, and both readings must agree.
[[nodiscard]] std::optional<int> documented_age(const std::string& birth, const std::string& calendar, const sim::Date& today);

struct RulerIdentity {
    bool person = false;      // an identified person; false: a council, a vacancy, unknown
    bool generated = false;   // a character the game made (a successor during the game)
    std::string short_name;   // under the state's name on the map; "" = nothing to show
    std::string full_name;    // first line of the tooltip
    std::string title;        // office, or the kind of government
    std::string age;          // "Età: 55 anni", or why it is not known
    std::string religion;     // "Religione: …"
    std::string culture;      // "Cultura: …"
    std::string origin;       // where the identity comes from
    [[nodiscard]] std::vector<std::string> tooltip() const;
};

// The ruler of `tag` now, in a game: the court's ruler, or what governs a state
// without one (the scenario's governance).
[[nodiscard]] RulerIdentity ruler_identity(const sim::GameState& state, const std::string& tag);

}  // namespace aeternum::game

#pragma once
// What the player is told (phase 2.5, docs/simulation.md): the entries the rules
// wrote in the campaign log, reduced to those about the state played and to the
// few that concern the whole world. The log stays the only record and is saved
// with the game; this only reads it, so a loaded game tells the same story.

#include <cstddef>
#include <string>
#include <vector>

#include "sim/simulation.hpp"

namespace aeternum::sim {

struct Notice {
    int day = 0;  // serial day the rule ran
    std::string kind, subject, text;
    bool own = false;      // about the state played
    bool warning = false;  // needs the player's attention: deficit, forced loan, bankruptcy, end of the reign
};

// Log entries from index `from` that concern the player or the world, in order:
// for the state played its monthly accounts, deficits, forced loans, bankruptcy,
// the end of its ruler's reign and its own recorded actions; for every state the
// end of a reign and a bankruptcy; the scenario's messages. Rules without a
// handler and the routine of other states are left out. `from` past the end
// gives nothing.
[[nodiscard]] std::vector<Notice> notices(const GameState& state, std::size_t from = 0);

// The last `count` notices of the whole campaign, newest first (the journal).
[[nodiscard]] std::vector<Notice> recent_notices(const GameState& state, std::size_t count);

}  // namespace aeternum::sim

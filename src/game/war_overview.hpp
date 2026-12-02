#pragma once
// Phase 2.8: the wars of the state played, for the war panel of the HUD (docs/interface.md). Only what the campaign
// records: the two sides, who began it, its declared goal and how far it has come, the negotiating score of the game
// (sim::negotiating_score, the same the "Guerra" tab shows), battles won and men lost, provinces each side occupies of
// the other and the sieges under way between them. Pure: reads the state, changes nothing.

#include <cstdint>
#include <string>
#include <vector>

#include "sim/military.hpp"

namespace aeternum::game {

struct WarFront {
    std::string enemy, enemy_name;
    bool we_began = false;
    bool recorded = false;         // a war record exists (the scenario's wars of 1444 may have none)
    // Phase 2.9: who declared it and when are known. A war of the scenario gets a record with the motive "unstated" the
    // first month (sim/war_peace.cpp): its first state is not the one that declared it, its start is the day the
    // record was opened, not the war's; neither is shown.
    bool declared_known = false;
    std::string goal;              // Italian (sim::war_goal_name); "" without a record
    int goal_progress = -1;        // thousandths, for the side that declared it; -1: the goal names nothing
    std::string for_state_name;    // the state defended or to be freed, if any
    int start = 0;                 // serial day; 0 without a record
    int score = 0;                 // -100..100, for the state played
    int our_battles = 0, their_battles = 0;
    std::int64_t our_losses = 0, their_losses = 0;
    int we_occupy = 0, they_occupy = 0;     // provinces of the other side controlled
    int our_sieges = 0, their_sieges = 0;   // fortified places besieged now
};

// The wars of `player`, in the order of sim::enemies_of. Empty when `player` is at peace or empty.
[[nodiscard]] std::vector<WarFront> war_fronts(const sim::GameState& state, const sim::MilitaryRules& rules, const std::string& player);

}  // namespace aeternum::game

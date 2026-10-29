#pragma once
// The "Diplomazia" tab of the national panel (docs/diplomacy.md): what the
// selected state and the player's think of each other and why, alliances and
// truces, and, for another state than the player's, the diplomatic actions with
// their requirements. Pure logic, from the simulation.

#include <string>

#include "game/state_card.hpp"
#include "sim/diplomacy.hpp"

namespace aeternum::game {

// Adds its sections and buttons to the card's "Diplomazia" tab (the relations of
// the scenario), creating the tab when the state has none. `graph` may be null.
void add_diplomacy_tab(StateCard& card, const sim::GameState& state, const sim::DiplomacyRules& rules, const sim::MovementGraph* graph,
                       const std::string& player);

}  // namespace aeternum::game

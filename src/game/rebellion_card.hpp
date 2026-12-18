#pragma once
// ED-3.2 (docs/reports/phase-ed-3.2/ED_3_2_REPORT.md): the "Rivolte" tab of the state card and what the map shows of
// revolts. Everything is read from the simulation (sim/rebellion.hpp); the actions are those sim::rebel_actions allows.
#include <map>
#include <string>

#include "game/state_card.hpp"
#include "sim/rebellion.hpp"

namespace aeternum::game {

// The tab: discontent of the state's provinces, its movements (each with the government's actions when the state is
// the player's: "reb:<action>:<movement id>"), its civil war, the movements that ended. Added to card.tabs.
void add_rebellion_tab(StateCard& card, const sim::GameState& state, const sim::RebellionContext& context, const std::string& player);

// For the map's hatching (game::occupation_colors): province -> strength 0..255 of the rebel hatching. Provinces held
// by a side are drawn by their controller; this adds those supporting a movement in arms (strong) and those of a
// movement not in arms (faint): the areas of influence.
[[nodiscard]] std::map<std::string, int> revolt_areas(const sim::GameState& state);

}  // namespace aeternum::game

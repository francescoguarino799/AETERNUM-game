#pragma once
// ED-3.3 (docs/reports/phase-ed-3.3/ED_3_3_REPORT.md): the tab "Stato" of the national panel. What the state is now
// (exists, in exile, without territory), how and when it was born, from which states it comes and which took its place,
// its continuity, how its name and emblem were made (a name made by the game is never shown as historical), who
// recognises it, the chronology of its transformations, and the archive of the states dissolved in this game (read
// only: a dissolved state is never selectable as an active state). Built only from the simulation.
#include <string>

#include "game/state_card.hpp"
#include "sim/simulation.hpp"
#include "sim/state_formation.hpp"

namespace aeternum::game {

// Actions (only for the state played): "stf:grant:<movement>" lets an autonomous region go; "stf:recognize:<tag>" and
// "stf:refuse:<tag>" decide on a state founded in play. `context` may be null (no actions, no regions).
void add_state_history_tab(StateCard& card, const sim::GameState& state, const sim::StateContext* context, const std::string& player);
// Runs an "stf:" action of the tab; false with the reason when it cannot.
sim::ActionResult run_state_action(sim::GameState& state, const sim::StateContext& context, const std::string& player, const std::string& id);
// The Italian label of an ED-3.3 event kind ("state_founded" -> "Fondazione").
[[nodiscard]] std::string transformation_label(const std::string& kind);

}  // namespace aeternum::game

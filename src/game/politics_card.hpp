#pragma once
// The "Politica" tab of the national panel (docs/politics/README.md): regime and
// institutions, the government and who holds each office, factions and what they
// want, the families, the crisis and the risk of revolt, the decisions with their
// foreseeable consequences. Every person is named; hovering a name tells who he
// is, a click selects a person or a family for a closer look. Pure logic: the
// drawing is the generic tab of app/panel_ui.cpp.

#include <string>

#include "game/state_card.hpp"
#include "sim/politics.hpp"
#include "sim/statehood.hpp"

namespace aeternum::game {

// What a person is in politics, for a tooltip: full name, age (said generated when
// it is), family, culture, office, faction, interests, temper, career.
[[nodiscard]] std::string person_tip(const sim::GameState& state, const sim::PoliticsRules& rules, std::uint64_t id);

// Phase 2.12: whether the builder below adds its tab (its only condition), for the titles of the tabs without the tab
// (the bar: Application::player_view).
[[nodiscard]] bool has_politics_tab(const StateCard& card, const sim::GameState& state);
// `focus`: "person:<id>" or "family:<id>" selected by the player, or "".
// Phase 3.1: with `statehood`, also the state apart from its government (identity, name, government in office, succession,
// ideology, house), its political chronology and the changes of regime the rules allow.
void add_politics_tab(StateCard& card, const sim::GameState& state, const sim::PoliticsRules& rules, const std::string& player, const std::string& focus,
                      const sim::StatehoodRules* statehood = nullptr);

}  // namespace aeternum::game

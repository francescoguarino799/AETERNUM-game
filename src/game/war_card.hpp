#pragma once
// E4.5: what the "Guerra" tab adds for the player (docs/military.md): why each war, how it stands, offers of peace,
// the siege of the capital, the crown, prisoners, the army of peace, the state of a city and its rebuilding. Pure logic,
// shown by the card that exists; no new graphics. Irreversible orders ask a second, explicit confirmation.

#include <string>

#include "game/state_card.hpp"
#include "sim/diplomacy.hpp"
#include "sim/military.hpp"

namespace aeternum::game {

// Adds its sections and actions to the tab. `province` is the one selected ("" = none).
void add_war_sections(CardTab& tab, const std::string& card_tag, const sim::GameState& state, const sim::MilitaryRules& military, const std::string& player, const sim::MovementGraph* graph, const std::string& province, const sim::DiplomacyRules* diplomacy = nullptr);

// Phase 2.10: the time the last war tab took to build, by part (milliseconds), for the benchmark: wars in course and
// occupations (add_war_tab), goals and drafts, throne, wars and negotiation, offers, capital and crown, prisoners and
// army of peace, the selected province. Diagnostics only: nothing reads it to decide.
struct WarTabLaps {
    static constexpr int kParts = 8;
    static constexpr const char* kNames[kParts] = {"wars_occupations", "goals_drafts", "throne", "negotiation", "offers", "crown", "prisoners_army", "province"};
    double ms[kParts] = {};
};
[[nodiscard]] const WarTabLaps& war_tab_laps();
WarTabLaps& war_tab_laps_mut();

// Is this one of its actions? "war45:..."
[[nodiscard]] bool is_war_action(const std::string& id);
sim::ActionResult run_war_action(sim::GameState& state, const sim::MilitaryRules& military, const sim::DiplomacyRules* diplomacy, const sim::MovementGraph* graph, const std::string& player, const std::string& id);

}  // namespace aeternum::game

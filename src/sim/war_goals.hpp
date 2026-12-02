#pragma once
// E4.5.1: what a war is declared for, and what the player can ask at the end of one. A goal belongs to the war from its
// first day (sim/war_state.hpp): it moves the score, what a winner asks and what a loser finds beside the point.

#include <string>
#include <vector>

#include "sim/diplomacy.hpp"
#include "sim/military.hpp"

namespace aeternum::sim {

// A goal a state could declare against another, and why not when it cannot.
struct WarGoalOption {
    std::string goal, for_state;
    std::string label;
    bool available = false;
    std::string why_not;
};
[[nodiscard]] std::vector<WarGoalOption> war_goal_options(const GameState& state, const MilitaryRules& rules, const std::string& from, const std::string& to);
[[nodiscard]] ActionResult can_declare_for(const GameState& state, const MilitaryRules& rules, const std::string& from, const std::string& to, const std::string& goal, const std::string& for_state);
// Validated first. A subject rising against its overlord suspends the bond for as long as the war lasts.
ActionResult declare_war_for(GameState& state, const DiplomacyRules& diplomacy, const MilitaryRules& rules, const std::string& from, const std::string& to, const std::string& goal, const std::string& for_state = {}, bool record = true);

// E4.5.2: could this state fight this war at all? Land of the target it can march to, and either open or with walls its men could close.
[[nodiscard]] bool can_prosecute_war(const GameState& state, const MilitaryRules& rules, const MovementGraph& graph, const std::string& from, const std::string& to);

// A clause the player may put in a treaty, with what it would cost the other side.
struct ClauseOption {
    PeaceClause clause;
    std::string label;
    int cost = 0;
    bool on_goal = false;
    bool valid = false;
    std::string why_not;
};
[[nodiscard]] std::vector<ClauseOption> clause_options(const GameState& state, const MilitaryRules& rules, const std::string& from, const std::string& to);

// A draft read by the state it is addressed to, without signing anything: what it costs and why it would or would not sign.
struct TreatyPreview {
    bool valid = false, would_accept = false;
    int cost = 0, bearable = 0, gain = 0;
    int resolve = 0, weariness = 0, score = 0;
    std::vector<std::string> reasons;
    std::vector<PeaceClause> counter;
    std::string counter_note;
};
[[nodiscard]] TreatyPreview preview_treaty(const GameState& state, const MilitaryRules& rules, const DiplomacyRules& diplomacy, const std::string& from, const std::string& to, const std::vector<PeaceClause>& clauses);

}  // namespace aeternum::sim

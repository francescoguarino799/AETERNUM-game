#pragma once
// Artificial intelligence of the states the player does not govern (phase 3.20,
// first layer: docs/ai.md). It uses the same actions and the same requirement
// checks as the player; it never changes the state by other means. Every
// decision is a rule on the state of the campaign, in a fixed order, so the
// same campaign always takes the same decisions.

#include "sim/economy.hpp"
#include "sim/military.hpp"

namespace aeternum::sim {

struct AiEconomyPolicy {
    std::int64_t reserve_months = 24000;  // thousandths of a month of income kept before investing
    std::int64_t lower_taxes_below = -2000;  // stability (thousandths) under which high taxes are lowered
    int investments_per_month = 1;
    int max_payback_months = 240;  // a point that pays back later than this is not bought
    // Phase 1.8, an experiment, off in the game (docs/reports/simulation_lab/PHASE_1_8_REPORT.md): fiscal relief. A state
    // at peace, with no debt and no deficit, whose treasury is above relief_reserve_months of income lowers its taxes one
    // level: the money stays with its people and the low level raises stability (economy.json). Under relief_floor_months,
    // or at war, or in deficit, a stable state brings them back to normal. 60: the largest loss of treasury in ten years
    // measured in the runs of phase 1.7 was 58 months of income; 36: half way between it and the investment reserve.
    bool fiscal_relief = false;
    std::int64_t relief_reserve_months = 60;
    std::int64_t relief_floor_months = 36;
};

// Monthly, for every state with land except the player's: repay debt when the
// treasury allows it, lower taxes when stability is very low, and, with no debt
// left, invest the money above the reserve in its least developed province when
// that point pays back within max_payback_months.
void install_economic_ai(Simulation& simulation, const EconomyRules& rules, AiEconomyPolicy policy = {});

// Military AI, first layer (docs/ai.md): keep an army the treasury can pay for,
// fight the wars the state is in. Not strategic: no wars declared, no peace.
struct AiMilitaryPolicy {
    std::int64_t peace_share = 250;        // thousandths of the regiment limit kept in peace
    std::int64_t balance_margin = 200;     // the balance after the new upkeep must stay above this share of the income
    std::int64_t treasury_factor = 2000;   // thousandths: the treasury must hold this many times the recruitment price
    int war_reach_days = 90;               // armies march against enemy provinces within these days
    std::int64_t march_morale = 500;       // thousandths of full morale needed to march against the enemy
};

// Monthly, after the economic AI, for every state with land except the player's:
// disband in a peacetime deficit, recruit infantry in the capital up to the
// target, hire and assign commanders at war, merge armies standing together,
// send rested armies against the nearest enemy province, bring armies home in
// peace. The same actions and checks as the player.
void install_military_ai(Simulation& simulation, const EconomyRules& economy, const MilitaryRules& rules, std::shared_ptr<const MovementGraph> graph,
                         AiMilitaryPolicy policy = {});

// E4.5.1: what a place is worth to whoever would besiege it, thousandths of the enemy's realm, and the share of its men it would give for it.
[[nodiscard]] int siege_worth(const GameState& state, const MilitaryRules& rules, const std::string& tag, const std::string& province);
[[nodiscard]] int siege_loss_accepted(const MilitaryRules& rules, int worth);

}  // namespace aeternum::sim

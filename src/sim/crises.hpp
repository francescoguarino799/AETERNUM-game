#pragma once
// Economic crises (docs/economy_integration.md, Trade phase 6). A crisis is recognised
// from an imbalance the simulation already has, with its cause, and followed until it
// recovers; it adds no penalty of its own: its effects are those the systems already
// apply (a shortage lowers the income of the provinces, a lost credibility the rate and
// the purchasing power of the currency, a closed route the trade), so nothing is counted
// twice. No crisis is ever drawn at random.
//
//   supply      a state whose people lack essential goods (value share of their demand)
//               for some months in a row;
//   financial   a merchant that cannot pay what it owes: liquidity (cash below the month's
//               instalments), late (instalments missed), insolvent (a loan defaulted);
//   commercial  a state whose trade with other markets fell by half against its year,
//               with a cause found among wars, blockades, embargoes and duty changes;
//   monetary    a currency whose credibility collapsed or whose price level ran away.
// Each recovers when its measure stays back past its threshold for some months.

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

#include "geo/issues.hpp"
#include "sim/goods.hpp"
#include "sim/simulation.hpp"

namespace aeternum::sim {

struct CrisisRules {
    int supply_share_permille = 100;      // of the value of the people's essential demand left unmet
    int supply_months = 3;                // in a row to begin
    int recovery_months = 3;              // in a row back under a threshold to end
    int trade_window_months = 12;
    int trade_drop_permille = 500;        // trade below half its year's mean...
    int trade_recover_permille = 800;     // ...back above four fifths to end
    Money trade_minimum = 100;            // d.c. thousandths a month: smaller trade is not watched
    int monetary_credibility = 350, monetary_price_level = 1500;
    int monetary_recover_credibility = 500, monetary_recover_price_level = 1300;
};
// data/rules/crises.json
[[nodiscard]] std::optional<CrisisRules> load_crisis_rules(const std::filesystem::path& path, geo::IssueLog& log);

void crises_month(GameState& state, const CrisisRules& rules, const GoodsRules& goods);
void install_crises(Simulation& simulation, const CrisisRules& rules, const GoodsRules& goods);

// The active crisis of a kind about a subject ("state:TAG", "merchant:ID", a currency id), or none.
[[nodiscard]] const Crisis* active_crisis(const GameState& state, const std::string& kind, const std::string& subject);

}  // namespace aeternum::sim

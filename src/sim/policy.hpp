#pragma once
// Trade policy: duties, concessions and trade treaties (docs/trade_policy.md, Trade phase 5).
//
// Where they act. Duties are paid at a border by the merchants of phase 4 (sim/merchants.hpp)
// on the goods they carry between provinces of two different states: the export duty to
// the seller's state, on the value at departure (the exporter's price); the import duty to
// the buyer's state, on the landed value (the exporter's price plus the carriage). The
// exchanges inside a market of phase 2 are bought and sold by the provinces' own treasuries:
// a duty there would be paid by a state to itself, so none is levied. Without merchants
// (phase 3 alone) there is nobody to pay a duty either.
//
// The order of the conditions for an exchange (one hierarchy, docs/trade_policy.md):
//   1. war: links between enemies closed, enemies never trade (sim/trade.cpp);
//   2. naval blockade: sea links through a blockaded zone closed to its enemies;
//   3. embargo: no exchange between the two states, by anyone (sim/goods.cpp);
//   4. concession: only its beneficiary trades the good with the grantor's provinces in its market;
//   5. duties, less what treaties and concessions exempt: a cost; an exchange whose margin
//      does not pay them is not made.
// Nothing at a later step can undo an earlier one.

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "geo/issues.hpp"
#include "sim/economy.hpp"
#include "sim/goods.hpp"
#include "sim/simulation.hpp"

namespace aeternum::sim {

struct PolicyRules {
    int max_tariff_permille = 500;
    std::vector<int> tariff_levels{0, 50, 100, 250, 500};  // what the card offers
    int reduction_permille = 500;                           // a tariff_reduction treaty takes off this share of the duties
    std::vector<int> treaty_months{60, 120};
    int concession_months = 120;
    int concession_months_max = 240;
    Money concession_fee_per_year = kDucat;  // d.c., paid once at the grant
    int ai_low_treasury_months = 6;          // below: the AI levies its revenue duty
    int ai_high_treasury_months = 24;        // above: it lifts it
    int ai_revenue_tariff_permille = 100;
    // Protection (phase 6): a state that imports much more than it exports in a year (non-essential
    // goods, at base prices) levies a duty on imports; it lifts it when its exports catch up.
    int ai_protective_tariff_permille = 100;
    int ai_deficit_ratio_permille = 1500;    // imports above this share of exports
    Money ai_minimum_imports = kDucat;       // d.c. a year: smaller trade is left alone
};
// data/rules/trade_policy.json
[[nodiscard]] std::optional<PolicyRules> load_policy_rules(const std::filesystem::path& path, geo::IssueLog& log);

// The duty rates of one crossing, thousandths, after the treaties between the two states.
struct DutyRates {
    int export_permille = 0;  // levied by the exporting state
    int import_permille = 0;  // levied by the importing state
};
[[nodiscard]] DutyRates duty_rates(const GameState& state, const PolicyRules& rules, const std::string& exporter, const std::string& importer, const std::string& good);
// The active concession over a good in a market granted by a state, or none.
[[nodiscard]] const Concession* concession_for(const GameState& state, const std::string& market, const std::string& good, const std::string& grantor);
[[nodiscard]] const Treaty* trade_treaty(const GameState& state, const std::string& a, const std::string& b);  // exemption or reduction in force

// Actions, the same for the player and the AI.
// kind: "import" | "export"; good "" = the state's general rate.
[[nodiscard]] ActionResult can_set_tariff(const GameState& state, const PolicyRules& rules, const std::string& tag, const std::string& kind, int permille,
                                          const std::string& good = {});
ActionResult set_tariff(GameState& state, const PolicyRules& rules, const std::string& tag, const std::string& kind, int permille, const std::string& good = {},
                        bool record = true);
[[nodiscard]] ActionResult can_grant_concession(const GameState& state, const PolicyRules& rules, const std::string& grantor, std::uint64_t merchant,
                                                const std::string& market, const std::string& good, int months);
ActionResult grant_concession(GameState& state, const PolicyRules& rules, const std::string& grantor, std::uint64_t merchant, const std::string& market,
                              const std::string& good, int months, std::uint64_t* id = nullptr, bool record = true);
[[nodiscard]] ActionResult can_revoke_concession(const GameState& state, const std::string& grantor, std::uint64_t concession);
ActionResult revoke_concession(GameState& state, const std::string& grantor, std::uint64_t concession, bool record = true);
// kind: "trade_exemption" (no duties between the two) | "tariff_reduction". The other state
// must agree: an AI state answers at once by rule (docs/trade_policy.md); the treaty lasts
// `months` and ends then, or when either party terminates it.
[[nodiscard]] ActionResult can_propose_trade_treaty(const GameState& state, const PolicyRules& rules, const std::string& from, const std::string& to,
                                                    const std::string& kind, int months);
ActionResult propose_trade_treaty(GameState& state, const PolicyRules& rules, const std::string& from, const std::string& to, const std::string& kind, int months,
                                  bool record = true);
// Would `to` accept? The rule of the AI (and the reason when it would not).
[[nodiscard]] ActionResult would_accept_trade_treaty(const GameState& state, const PolicyRules& rules, const std::string& from, const std::string& to,
                                                     const std::string& kind);
[[nodiscard]] ActionResult can_end_trade_treaty(const GameState& state, const std::string& by, const std::string& other);
ActionResult end_trade_treaty(GameState& state, const std::string& by, const std::string& other, bool record = true);

// Monthly: concessions that reach their term expire; in January the AI reviews its duties.
void policy_month(GameState& state, const PolicyRules& rules, const GoodsRules& goods);
void install_policy(Simulation& simulation, const PolicyRules& rules, const GoodsRules& goods);

}  // namespace aeternum::sim

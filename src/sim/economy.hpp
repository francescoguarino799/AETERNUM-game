#pragma once
// Economy of the states (phase 3.4, docs/economy.md): development of the
// provinces, monthly income and expenses item by item, taxation, stability,
// loans and bankruptcy, investment. Every number comes from
// data/rules/economy.json (game design choices) and from the state of the
// campaign; actions check their requirements and say why they are refused.

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "geo/issues.hpp"
#include "sim/simulation.hpp"
#include "world/world_map.hpp"

namespace aeternum::sim {

struct TaxLevel {
    std::string id, name;
    std::int64_t income_permille = 1000;     // income factor, thousandths
    std::int64_t stability_monthly = 0;       // thousandths of a point per month
};

struct EconomyRules {
    int development_base = 3, coastal_bonus = 1, capital_bonus = 2, development_max = 20;
    Money tax_per_development_yearly = 1000, production_per_development_yearly = 500;
    std::int64_t coastal_production_permille = 250;
    std::vector<TaxLevel> tax_levels;
    Money court_per_development_monthly = 20, administration_per_province_monthly = 50;
    std::int64_t administration_growth_permille = 10;  // per province owned
    // P0.3 (docs/audit/ECONOMY_REBALANCING_REPORT.md): the share of the taxes raised that
    // pays their collection, and the monthly upkeep of each development point above the base.
    // 0 when the rules do not give them (older rule files).
    std::int64_t tax_collection_permille = 0;
    Money upkeep_per_development_above_base_monthly = 0;
    std::int64_t stability_min = -3000, stability_max = 3000, income_per_stability_point_permille = 100, stability_drift = 20;
    // Investment: cost = nominal gain of the point x payback time, which grows
    // by `investment_payback_growth_permille` of the base for every point above
    // the base development (docs/economy.md).
    std::int64_t investment_payback_months = 144000;  // thousandths of a month
    std::int64_t investment_payback_growth_permille = 500;
    // Land forces (docs/military.md): each unit type is paid at recruitment and
    // every month; commanders are hired and paid every month.
    struct UnitCosts {
        Money recruit = 0, upkeep_monthly = 0;
    };
    std::map<std::string, UnitCosts> units;
    std::int64_t regiments_per_development_permille = 100;  // limit: 1 regiment per 10 development points (at least 1)
    std::int64_t reinforcement_monthly_permille = 100;      // share of full strength replaced each month
    std::int64_t reinforcement_cost_permille = 1000;        // x the recruitment price of the men replaced
    std::int64_t recruitment_refund_permille = 500;         // returned when a training is cancelled
    Money commander_hire_cost = 15000, commander_upkeep_monthly = 200;
    [[nodiscard]] const UnitCosts* unit(const std::string& type) const {
        const auto it = units.find(type);
        return it == units.end() ? nullptr : &it->second;
    }
    std::int64_t loan_months = 12000;  // thousandths of a month of income
    Money loan_minimum = 1000;
    std::int64_t interest_yearly_permille = 50;
    int max_loans = 5;
    std::int64_t bankruptcy_stability = -3000;
    int credit_ban_months = 60;  // no loans after a bankruptcy
    std::int64_t start_treasury_months = 6000;
};

[[nodiscard]] std::optional<EconomyRules> load_economy_rules(const std::filesystem::path& path, geo::IssueLog& log);

// Sets up the economy of a new campaign (development of every held province,
// a starting treasury) when the state has none yet, and adds the monthly
// "economy" system. A loaded save keeps its economy. `map` gives the coasts;
// without it no province is coastal.
void install_economy(Simulation& simulation, const EconomyRules& rules, const world::WorldMap* map);
// P0.3.3: the taxes of the month closed today (CountryEconomy::tax_pending), paid by each state's
// private economy to its treasury, as far as its money goes; the rest is the month's uncollected
// taxes. Called by the markets system after the day's exchanges.
void collect_taxes(GameState& state);

// What a state would earn and spend this month with its current provinces,
// taxes, stability and debt (the forecast shown to the player).
[[nodiscard]] Ledger forecast(const GameState& state, const EconomyRules& rules, const std::string& tag);
// The same for every state with provinces, in one pass (ledger, provinces held).
[[nodiscard]] std::map<std::string, std::pair<Ledger, int>> forecast_all(const GameState& state, const EconomyRules& rules);
[[nodiscard]] int provinces_held(const GameState& state, const std::string& tag);
[[nodiscard]] int total_development(const GameState& state, const std::string& tag);
[[nodiscard]] Money investment_cost(const GameState& state, const EconomyRules& rules, const std::string& province);
// What one more development point in `province` adds to its owner's monthly
// balance with the owner's current taxes and stability: the income it brings
// minus the court it costs. Same formulas as the monthly accounts.
[[nodiscard]] Money development_gain(const GameState& state, const EconomyRules& rules, const std::string& province);
// Tax and production a province gives its owner this month (only those two
// fields are filled), with the owner's taxes and stability. Empty for a
// province without owner or outside the economy.
[[nodiscard]] Ledger province_income(const GameState& state, const EconomyRules& rules, const std::string& province);
// Interest of a month on `debt` (the accounts and the loan button use the same).
[[nodiscard]] Money monthly_interest(const EconomyRules& rules, Money debt);
[[nodiscard]] Money loan_size(const GameState& state, const EconomyRules& rules, const std::string& tag);

// --- actions (player and AI) -------------------------------------------------------
struct ActionResult {
    bool ok = false;
    std::string reason;  // why not, in Italian, for the interface
};
// Requirements only, without changing anything: the interface shows them on the
// buttons, and the actions below call the same checks before applying.
[[nodiscard]] ActionResult can_set_tax_level(const GameState& state, const EconomyRules& rules, const std::string& tag, int level);
[[nodiscard]] ActionResult can_invest(const GameState& state, const EconomyRules& rules, const std::string& tag, const std::string& province);
[[nodiscard]] ActionResult can_take_loan(const GameState& state, const EconomyRules& rules, const std::string& tag);
[[nodiscard]] ActionResult can_repay_loan(const GameState& state, const std::string& tag);

// `record`: write the action in the campaign log (the player's actions; the AI's
// routine decisions are not recorded, or the log would hold thousands of them).
ActionResult set_tax_level(GameState& state, const EconomyRules& rules, const std::string& tag, int level, bool record = true);
ActionResult invest_in_province(GameState& state, const EconomyRules& rules, const std::string& tag, const std::string& province, bool record = true);
ActionResult take_loan(GameState& state, const EconomyRules& rules, const std::string& tag, bool record = true);
ActionResult repay_loan(GameState& state, const std::string& tag, bool record = true);

[[nodiscard]] std::string format_money(Money m);  // "1.234,5" ducats

}  // namespace aeternum::sim

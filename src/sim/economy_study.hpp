#pragma once
// Economic study of a campaign (Macrophase 3, phase 3.1; docs/economy.md):
// runs the real economy and the economic AI for some months and measures, for
// every state with land, what moved its treasury. Two probes sit in the monthly
// order, after the accounts close and after the AI, so interest, forced loans,
// repayments and investments are told apart and the accounting identity is
// checked every month. Nothing here changes the rules: it only observes them.

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "sim/economy.hpp"

namespace aeternum::sim {

struct StudyOptions {
    int months = 60;
    std::vector<int> checkpoints{12, 36, 60};
    std::vector<std::string> extra_tags{"VEN"};  // always in the sample, as a reference
    // A fixed sample (e.g. the one of an earlier report, to compare like with
    // like); empty = chosen by the rules below from the first day and the run.
    std::vector<std::string> tags;
};

struct StateStudy {
    std::string tag, name;
    std::vector<std::string> roles;       // why it is in the sample
    std::vector<std::string> data_flags;  // initial data that make it a weak reference
    int provinces = 0, development_start = 0, development_end = 0;
    Money treasury_start = 0;
    Ledger first_month;                   // forecast on the first day
    // Affordability on the first day: the cheapest investment of the state.
    Money cheapest_investment = 0, gain_per_point = 0;
    double payback_months = 0, months_to_afford = 0;
    std::map<int, Money> treasury_at;     // month -> treasury after that month
    std::map<int, Ledger> ledger_at;      // month -> accounts of that month
    int loans_end = 0, forced_loans = 0, bankruptcies = 0, deficit_months = 0, investments = 0;
    Money debt_end = 0, debt_max = 0, interest_paid = 0, repaid = 0, forced_borrowed = 0, invest_spent = 0;
    std::vector<std::string> anomalies;
};

struct EconomyStudy {
    int months = 0;
    std::string end_date;
    std::uint64_t checksum = 0;
    std::vector<StateStudy> sample;
    // Every state with land.
    int states = 0, states_in_debt = 0, states_bankrupt = 0, states_with_deficit = 0, states_investing = 0, states_unaffordable_start = 0;
    int anomalies = 0, investments = 0;
    long long development_start = 0, development_end = 0;
    Money treasury_start = 0, treasury_end = 0, debt_end = 0;
    double median_payback_months = 0, median_months_to_afford = 0;
};

// `campaign` is the scenario as loaded; the study builds its own simulation
// (core rules, documented events, economy, economic AI, no player).
[[nodiscard]] EconomyStudy run_economy_study(world::Campaign campaign, const std::string& scenario, const EconomyRules& rules,
                                             const world::WorldMap* map, const StudyOptions& options = {});

// A player who follows a fixed policy with the player's own actions (the AI
// leaves the player's state alone): what each decision is worth over time.
struct PlayerPolicy {
    std::string name;
    int tax_level = 1;
    bool borrow_at_start = false;  // as many loans as allowed on the first day
    bool invest = false;           // every month: invest in the cheapest province while the money is there
    bool repay = false;            // every month: repay loans while the money is there
};
struct PolicyResult {
    std::string tag, policy;
    std::map<int, Money> treasury_at, debt_at;
    std::map<int, int> development_at;
    std::map<int, std::int64_t> stability_at;
    Money interest_paid = 0, income_total = 0;
    int deficit_months = 0, forced_loans = 0, bankruptcies = 0, investments = 0;
    [[nodiscard]] Money net_worth(int month) const { return treasury_at.at(month) - debt_at.at(month); }
};
[[nodiscard]] PolicyResult run_player_policy(world::Campaign campaign, const std::string& scenario, const EconomyRules& rules, const world::WorldMap* map,
                                             const std::string& tag, const PlayerPolicy& policy, int months, const std::vector<int>& checkpoints);
// The policies the report compares.
[[nodiscard]] std::vector<PlayerPolicy> standard_policies(const EconomyRules& rules);

[[nodiscard]] std::string study_markdown(const EconomyStudy& study, const std::vector<PolicyResult>& policies, const std::string& title);
[[nodiscard]] std::string study_json(const EconomyStudy& study, const std::vector<PolicyResult>& policies);

}  // namespace aeternum::sim

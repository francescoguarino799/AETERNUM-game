#pragma once
// Merchants, companies, credit and supply contracts (docs/merchants.md, Trade phase 4).
//
// With merchants installed, the trade between markets is no longer automatic: every
// flow of phase 3 is carried by an actor that buys the goods in the exporting market
// at its price, pays the carriage and sells them in the importing market at its
// price, keeping the margin. An actor buys only with the cash it has (its capital,
// or what it borrowed): no cash, no trade. The opportunities, routes, capacities and
// embargoes are those of phases 3 and 3.1 (sim/trade.hpp): nothing is computed twice.
//
// Actors (GameState::merchants):
//   house    the merchants of a market, as one aggregate; trades from and to its market;
//   guild    houses of one state pooling a share of their capital; trades from and to
//            the markets of its members; shares its profits with them once a year;
//   company  founded by a state with money from its treasury; trades from and to every
//            market where that state holds a province; pays it a dividend once a year.
// The state owns no merchant: its treasury, the actors' capital, loans and contracts
// are kept apart, and every transfer has a reason and goes through the currencies.
//
// A month, inside the system "markets" (sim/goods.cpp), after each market's own
// exchanges and before the prices:
//   1. supply contracts, by id: the seller buys at the exporter's price, carries,
//      delivers to the buyer's provinces, which pay the contract price;
//   2. free trade, the candidates of phase 3 in their order: each shared among the
//      actors that can take it, in proportion to the quantity each can pay for;
// then, in the system "finance": loan instalments, defaults, the credit market;
// once a year (January) dividends and the guilds' shares.

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "geo/issues.hpp"
#include "sim/economy.hpp"
#include "sim/goods.hpp"
#include "sim/simulation.hpp"
#include "sim/trade.hpp"

namespace aeternum::sim {

struct MerchantRules {
    Money house_capital_per_development = 50;   // d.c. thousandths per development point of its market, at the start
    Money house_capital_min = 500;
    int guild_min_houses = 2;
    int guild_share_permille = 200;             // of each member's capital paid into the guild
    int guild_payout_permille = 500;            // of the guild's yearly profit shared with its members
    Money company_capital_min = 5 * kDucat;
    int companies_per_state = 1;
    int company_dividend_permille = 300;        // of the company's yearly profit paid to its state
    int ai_company_treasury_months = 36;        // an AI state founds one when its treasury holds this many months of income
    int ai_company_share_permille = 100;        // of the treasury
    int max_operations = 12;                    // flows an actor takes part in a month
    int loan_rate_permille = 80;                // a year
    int loan_months = 24;
    int loan_default_after = 3;                 // months in a row not paid in full
    int credit_ban_months = 24;
    int leverage_permille = 1000;               // debt at most this share of its capital
    int lend_share_permille = 300;              // of an idle lender's cash lent in a month
    int idle_use_permille = 500;                // a lender used less than this share of its cash last month
    int contract_margin_permille = 100;         // over the landed cost when signed
    int contract_months_max = 24;
    int contract_default_after = 3;             // months in a row below what was due
};
// data/rules/merchants.json
[[nodiscard]] std::optional<MerchantRules> load_merchant_rules(const std::filesystem::path& path, geo::IssueLog& log);

// Creates the houses and guilds a game lacks (new games, saves before format 13) and adds
// the systems of finance. Requires the markets and their trade network (install_goods
// with trade rules and these merchant rules).
void install_merchants(Simulation& simulation, const MerchantRules& rules, const GoodsRules& goods, const TradeRules& trade);
void build_merchants(GameState& state, const MerchantRules& rules);

// The trade between markets carried by the actors (called by markets_month).
// With policy rules, the duties, concessions and trade treaties of phase 5 apply (sim/policy.hpp).
TradeTotals merchant_trade(GameState& state, const GoodsRules& goods, const MerchantRules& rules, const TradeRoutes& routes, TradeBook& book,
                           const struct PolicyRules* policy = nullptr);
// The monthly finance: instalments, defaults, the credit market; in January the dividends.
void finance_month(GameState& state, const MerchantRules& rules);

// P1.3.3: what a capital in `currency` can pay, in d.c.: the most whose value in that currency is not
// more than the capital (docs/merchants.md, "Cassa e arrotondamenti").
[[nodiscard]] Money spendable(const GameState& state, const std::string& currency, Money capital);
// Cash of a party in d.c. (a state's treasury, a merchant's capital).
[[nodiscard]] Money cash_of(const GameState& state, const std::string& party);
[[nodiscard]] std::string party_state(const std::string& tag);
[[nodiscard]] std::string party_merchant(std::uint64_t id);
[[nodiscard]] std::string party_name(const GameState& state, const std::string& party);
// The debt of a party: what it still owes on its active loans, in d.c.
[[nodiscard]] Money debt_of(const GameState& state, const std::string& party);

// Actions, the same for the player and the AI.
[[nodiscard]] ActionResult can_found_company(const GameState& state, const MerchantRules& rules, const std::string& tag, Money capital);
ActionResult found_company(GameState& state, const MerchantRules& rules, const std::string& tag, Money capital, std::uint64_t* id = nullptr, bool record = true);
// A loan of `amount`, in the lender's currency; paid out once, now.
[[nodiscard]] ActionResult can_lend(const GameState& state, const MerchantRules& rules, const std::string& lender, const std::string& borrower, Money amount);
ActionResult lend(GameState& state, const MerchantRules& rules, const std::string& lender, const std::string& borrower, Money amount, std::uint64_t* id = nullptr,
                  bool record = true);
// Repays part of the principal before it is due (at most what is left).
[[nodiscard]] ActionResult can_repay(const GameState& state, std::uint64_t loan, Money amount);
ActionResult repay(GameState& state, std::uint64_t loan, Money amount, bool record = true);
// A supply contract for `months` months of what the buyer's provinces in `to` lack of
// `good` now; origin, seller and price chosen by rule (docs/merchants.md).
[[nodiscard]] ActionResult can_sign_contract(const GameState& state, const GoodsRules& goods, const TradeRules& trade, const MerchantRules& rules, const std::string& buyer,
                                             const std::string& to, const std::string& good, int months, const TradeRoutes* routes = nullptr);
ActionResult sign_contract(GameState& state, const GoodsRules& goods, const TradeRules& trade, const MerchantRules& rules, const std::string& buyer, const std::string& to,
                           const std::string& good, int months, std::uint64_t* id = nullptr, bool record = true, const TradeRoutes* routes = nullptr);
// The buyer may cancel at any time; deliveries stop, what was paid stays paid.
[[nodiscard]] ActionResult can_cancel_contract(const GameState& state, const std::string& buyer, std::uint64_t contract);
ActionResult cancel_contract(GameState& state, const std::string& buyer, std::uint64_t contract, bool record = true);

// The AI of the states: companies and supply contracts, by the rules above (yearly and monthly).
void merchant_ai_states(GameState& state, const GoodsRules& goods, const TradeRules& trade, const MerchantRules& rules);

}  // namespace aeternum::sim

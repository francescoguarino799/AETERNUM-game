#pragma once
// Goods, provincial production, demand, stocks and regional markets (docs/goods.md,
// Trade phase 2). Production, demand and stocks belong to the provinces; prices
// and aggregate exchanges are computed in regional markets of several provinces.
//
// Prices. A market's price is real: millionths of a ducato di conto per unit, at
// the purchasing power of the money of account. In a currency C with rate r(C)
// (millionths of d.c. per unit) and price level pl(C) (thousandths):
//     nominal = real x pl / 1000 x 1e6 / r          (units of C, millionths)
//     real    = nominal x r / 1e6 x 1000 / pl
// A higher price level raises the nominal price; a weaker currency (lower rate)
// raises it too. The exchange value of a nominal price, what it buys at the
// exchange in d.c., is nominal x r / 1e6 = real x pl / 1000.
//
// Order of a month (system "markets", after the accounts of the economy):
//   1. every province, on its own: decay, production, requisition by the armies in
//      it, its own consumption, what it can offer and what it lacks;
//   2. every market and good: requests scaled by what each state can pay, one
//      quantity traded, shared among sellers and buyers by largest remainder in the
//      order of the province ids, then paid between states in the market's currency;
//   3. prices from supply and demand, damped and bounded; storage limits; the
//      supply of essential goods that next month's income of each province follows.

#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "geo/issues.hpp"
#include "sim/currency.hpp"
#include "sim/economy.hpp"
#include "sim/simulation.hpp"
#include "world/world_map.hpp"

namespace aeternum::sim {

struct TradeRules;   // sim/trade.hpp
class TradeRoutes;
struct MerchantRules;  // sim/merchants.hpp
struct PolicyRules;    // sim/policy.hpp

struct GoodsRules {
    struct LatitudeFactor {
        int abs_lat_max_milli = 90'000;  // up to this latitude (north or south)
        int permille = 1000;
    };
    struct Good {
        std::string id, name, category, unit, unit_plural, notes;
        std::int64_t base_price_micro = 0;  // real, millionths of d.c. per unit
        // Production per month, thousandths of a unit per development point (per point
        // above the town threshold when `urban`).
        Quantity per_development = 0;
        bool urban = false, coastal_only = false;
        int coastal_bonus_permille = 0;
        bool area = false;  // produced only inside the box below (a province without geography: nowhere)
        std::vector<std::string> continents;
        int lat_min_milli = -90'000, lat_max_milli = 90'000, lon_min_milli = -180'000, lon_max_milli = 180'000;
        std::vector<LatitudeFactor> latitude;  // a province without geography takes the first
        // Demand per month, thousandths of a unit per development point (above the town
        // threshold when `demand_urban`), and per 1000 men of the armies standing there.
        Quantity demand_per_development = 0;
        bool demand_urban = false;
        Quantity army_per_1000_men = 0;
        bool essential = false;     // a shortage lowers the province's income
        int decay_permille = 0;     // of the stock, every month
        int storage_months = 12;    // stock kept: at most this many months of demand or production
        int start_stock_months = 0; // months of demand in stock at the start
        std::int64_t tonnes_per_unit_milli = 1000;  // what one unit weighs for transport (docs/trade.md)
    };
    std::vector<Good> catalog;
    int town_development = 3;              // development above which a province makes manufactures
    int occupied_production_permille = 500;
    int reserve_months_permille = 1000;    // a province keeps this many months of its demand before selling
    int import_budget_permille = 100;      // share of a treasury a state may spend on goods in a month
    int price_elasticity_permille = 1000;  // full shortage doubles the target price
    int price_smoothing_permille = 250;    // share of the gap to the target closed every month
    int price_min_permille = 250, price_max_permille = 4000;  // of the base price
    int shortage_income_permille = 300;    // income lost at a total shortage of essential goods
    int market_lon_milli = 20'000, market_lat_milli = 15'000;  // cells markets are built within
    // The private economy of each state (P0.3.2, docs/goods.md): the producers and consumers of
    // its provinces, one account in its currency. Off without the "private_economy" section.
    struct PrivateEconomy {
        bool enabled = false;
        int market_dues_permille = 0;           // of the value its provinces sell, to the state
        int purchase_budget_permille = 500;     // of its money, the most it spends on goods in a month
        int start_months_permille = 3000;       // starting capital: months of expected purchases...
        int start_max_treasury_permille = 500;  // ...paid by the treasury, at most this share of it
    } private_economy;
    [[nodiscard]] const Good* good(const std::string& id) const;
};
// data/rules/goods.json
[[nodiscard]] std::optional<GoodsRules> load_goods_rules(const std::filesystem::path& path, geo::IssueLog& log);

// Builds what the state lacks (new games, saves before format 11): the geography of
// the provinces from the map, the markets, the starting stocks. Adds the monthly system.
// With trade rules, also the trade network between the markets (sim/trade.hpp).
// With merchant rules as well, the trade between markets is carried by the merchants (sim/merchants.hpp).
void install_goods(Simulation& simulation, const GoodsRules& rules, const world::WorldMap* map, const TradeRules* trade = nullptr,
                   const MerchantRules* merchants = nullptr, const PolicyRules* policy = nullptr);
// Markets from the map: provinces in the same cell of the grid joined by a land
// border or a shared sea zone. Without a map every province is a market of its own.
void build_markets(GameState& state, const GoodsRules& rules, const world::WorldMap* map);
// Markets given explicitly (groups of province ids), for scenarios and tests.
void build_markets(GameState& state, const GoodsRules& rules, const std::vector<std::vector<std::string>>& groups);
// With trade rules and routes, goods also move between markets (sim/trade.hpp).
void markets_month(GameState& state, const GoodsRules& rules, const TradeRules* trade = nullptr, TradeRoutes* routes = nullptr,
                   const MerchantRules* merchants = nullptr, const PolicyRules* policy = nullptr);

// The state with most development in a market (ties: the lower tag), "" = none.
[[nodiscard]] std::string market_owner(const GameState& state, const Market& market);
// `total` shared in proportion to `weights`: floors, then the largest remainders, ties
// to the lower index. The parts add up to `total` exactly.
[[nodiscard]] std::vector<std::int64_t> share_by_largest_remainder(std::int64_t total, const std::vector<std::int64_t>& weights);

// Pairs of states that may not trade (both orders): the embargoes in force (docs/trade.md).
using TradePairs = std::set<std::pair<std::string, std::string>>;
[[nodiscard]] TradePairs embargo_pairs(const GameState& state);
// One exchange of sellers with buyers: what each seller sold and each buyer got (indices
// of the lists given to allocate_deals). Buyers pay only the sellers of their deal.
struct Deal {
    std::vector<Quantity> sold, got;
};
// Shares at most `limit` between offers and requests. Without a forbidden pair among them:
// one deal, every part in proportion (largest remainder). With one: the buyers by state, in
// the order of their tags, each buying in proportion from the sellers it may trade with.
[[nodiscard]] std::vector<Deal> allocate_deals(Quantity limit, const std::vector<Quantity>& offers, const std::vector<const std::string*>& seller_states,
                                               const std::vector<Quantity>& requests, const std::vector<const std::string*>& buyer_states,
                                               const TradePairs& forbidden, bool by_buyer_state = false);

// What a province would produce and consume of a good this month, from the rules.
[[nodiscard]] Quantity production_of(const GameState& state, const GoodsRules& rules, const GoodsRules::Good& good, const std::string& province);
[[nodiscard]] Quantity demand_of(const GameState& state, const GoodsRules& rules, const GoodsRules::Good& good, const std::string& province);
// What the people of `tag`'s provinces would buy in a month (P0.3.2): for every province and
// good, the demand its own production does not cover, at base prices, d.c. (thousandths).
[[nodiscard]] Money expected_purchases(const GameState& state, const GoodsRules& rules, const std::string& tag);

// Prices between real and nominal (see above); "" = ducati di conto at price level 1000.
[[nodiscard]] std::int64_t to_nominal_micro(const GameState& state, const std::string& currency, std::int64_t real_micro);
[[nodiscard]] std::int64_t to_real_micro(const GameState& state, const std::string& currency, std::int64_t nominal_micro);
// The exchange value in d.c. (millionths) of a nominal price.
[[nodiscard]] std::int64_t exchange_value_micro(const GameState& state, const std::string& currency, std::int64_t nominal_micro);
// A market's price of a good in its currency.
[[nodiscard]] Amount nominal_price(const GameState& state, const Market& market, const std::string& good);  // value: millionths per unit
// The money a quantity costs at a price per unit (millionths of the price's currency).
[[nodiscard]] Money value_of(Quantity quantity, std::int64_t price_micro);
// The same, rounded up: what a buyer pays, so that no quantity, however small, is free.
[[nodiscard]] Money cost_of(Quantity quantity, std::int64_t price_micro);

// A payment between two states: the payer gives `amount` converted into its own
// currency, the payee receives it converted into its own. Fails without the money.
ActionResult pay(GameState& state, const std::string& payer, const std::string& payee, const Amount& amount);

[[nodiscard]] std::string format_quantity(Quantity q);

}  // namespace aeternum::sim

#pragma once
// Trade networks, transport and flows between markets (docs/trade.md, Trade phase 3).
//
// The network: regional markets (sim/goods.hpp) are its nodes; a link joins two
// markets by land (a land border between their provinces) or by sea (coastal
// provinces on the same sea zone, or on two adjacent zones; the open ocean is not
// sailed in this phase). Every link has a stable id, a length in km between the
// centres of its markets, a cost per tonne and a capacity in tonnes per month,
// all design parameters (data/rules/trade.json).
//
// Costs: real millionths of a ducato di conto per tonne; a good's cost per unit is
// its tonnes per unit times that. One convention for every link and good.
//
// A month, after the exchanges inside each market and before the prices:
//   1. which links are open: closed between states at war, closed at sea where a
//      blockade by an enemy holds one of their zones;
//   2. routes, the cheapest paths from each market (Dijkstra; ties to the lower
//      market id, then the lower link id), recomputed only when the open links change;
//   3. candidates: an exporter's surplus and an importer's unmet demand of the same
//      good, joined by a route, when the importer's price beats the exporter's plus
//      the transport (prices compared as their exchange value in d.c.);
//   4. allocation, the best margin per tonne first (ties: good, exporter, importer
//      ids), each flow limited by the surplus, the demand and the capacity left on
//      every link of its route; quantities shared among provinces by largest remainder;
//   4b. embargoes: no exporting province sells to an importing province of a state its
//      own may not trade with (sim/goods.hpp, allocate_deals), whatever the route;
//   5. payment: the importers pay the exporter's price plus the transport, in d.c.,
//      to the exporting states (their carriers move the goods); each state's net is
//      converted once into its currency. No money and no good is made or lost.

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "geo/issues.hpp"
#include "sim/goods.hpp"
#include "sim/simulation.hpp"
#include "world/world_map.hpp"

namespace aeternum::sim {

struct TradeRules {
    struct Mode {
        std::int64_t cost_per_100km_micro = 0;  // per tonne
        std::int64_t cost_per_link_micro = 0;   // per tonne, every link (loading, ports)
        Quantity capacity = 0;                  // thousandths of a tonne per month
    };
    Mode land, sea;
    int sea_zone_hops = 1;  // 0: the same zone; 1: also two adjacent zones
    std::vector<std::string> unsailed_categories{"ocean"};
    std::int64_t max_route_cost_micro = 50'000;  // per tonne
    int max_destinations = 24;                   // routes kept from each market, the cheapest
    bool war_closes_links = true;
    bool blockade_closes_sea = true;
};
// data/rules/trade.json
[[nodiscard]] std::optional<TradeRules> load_trade_rules(const std::filesystem::path& path, geo::IssueLog& log);

// The links of the markets in `state` from the map (empty without one). Kept in the
// state and saved: a loaded game does not depend on the map.
void build_trade_network(GameState& state, const TradeRules& rules, const world::WorldMap* map);

// A cheapest path from one market to another over the open links.
struct Route {
    std::size_t to = 0;            // market index (in the order of GameState::markets)
    std::int64_t cost_micro = 0;   // per tonne
    std::vector<std::size_t> links;  // link indices (in the order of GameState::trade_links), from the start
};

// The routes of the current network, rebuilt only when the open links change.
class TradeRoutes {
public:
    // Opens and closes the links for this month (war, blockades); rebuilds the routes
    // when that changed anything. Returns true when it rebuilt them.
    bool refresh(GameState& state, const TradeRules& rules);
    // The routes over the links as they are now (open or closed), the state untouched.
    void rebuild(const GameState& state, const TradeRules& rules);
    [[nodiscard]] const std::vector<Route>& from(std::size_t market) const { return routes_[market]; }
    [[nodiscard]] std::size_t markets() const { return routes_.size(); }
    [[nodiscard]] std::uint64_t rebuilds() const { return rebuilds_; }

private:
    std::vector<std::vector<Route>> routes_;
    std::string signature_;  // markets, links and which are open
    bool built_ = false;
    std::uint64_t rebuilds_ = 0;
};

// What is left in each market after its own exchanges: lots of surplus offered and of
// demand that can still be paid, by province.
struct TradeLot {
    GoodFlow* flow = nullptr;
    CountryEconomy* owner = nullptr;
    Quantity quantity = 0;
    const std::string* tag = nullptr;  // the owner's tag
};
struct TradeBook {
    // [market index][good index]
    std::vector<std::vector<std::vector<TradeLot>>> offers, wants;
    std::vector<std::string> owner;  // [market index]: the state with most development, "" = none
    TradePairs forbidden;            // states that may not trade with each other (embargoes)
};
// Moves goods between markets along the routes and settles the payments. Returns the
// quantities imported and exported, [market index][good index].
struct TradeTotals {
    std::vector<std::vector<Quantity>> imported, exported;
};
TradeTotals trade_between_markets(GameState& state, const GoodsRules& goods, const TradeRules& rules, const TradeRoutes& routes, TradeBook& book);

// What can be carried this month: a good from an exporter to an importer along a route,
// worth it when the importer's price beats the exporter's plus the transport (prices as
// exchange value in d.c.), not between states at war; best margin per tonne first
// (ties: good, exporter, importer). Shared by the automatic trade of phase 3 and by the
// merchants of phase 4 (sim/merchants.hpp), so the two never differ.
struct TradeCandidate {
    std::int64_t per_tonne = 0;  // margin per tonne, micro-d.c.
    std::size_t good = 0, from = 0, to = 0;
    const Route* route = nullptr;
    std::int64_t transport = 0;  // per unit, micro-d.c.
};
struct TradeOpportunities {
    std::vector<std::vector<Quantity>> offered, wanted;   // [market][good]
    std::vector<std::vector<std::int64_t>> value;         // [market][good]: price as exchange value, micro-d.c. per unit
    std::vector<TradeCandidate> candidates;
    std::vector<Quantity> room;                           // [link]: capacity left this month
};
[[nodiscard]] TradeOpportunities trade_opportunities(const GameState& state, const GoodsRules& goods, const TradeRoutes& routes, const TradeBook& book);
// What a route still carries of a good this month (thousandths of a unit).
[[nodiscard]] Quantity route_room(const TradeOpportunities& o, const TradeCandidate& c, std::int64_t tonnes_per_unit_milli);
// Takes `quantity` of a good off every link of a route (tonnes rounded up) and records it.
void use_route(GameState& state, TradeOpportunities& o, const Route& route, Quantity quantity, std::int64_t tonnes_per_unit_milli);
// A route from one market to another among the cached ones, or none.
[[nodiscard]] const Route* find_route(const TradeRoutes& routes, std::size_t from, std::size_t to);

// A naval blockade of a sea zone by a state (no fleets exist yet: set by scenarios
// and tests; docs/trade.md). It closes the sea links through that zone to the
// blockader's enemies.
void set_naval_blockade(GameState& state, std::uint32_t zone, const std::string& by);
void lift_naval_blockade(GameState& state, std::uint32_t zone);

}  // namespace aeternum::sim

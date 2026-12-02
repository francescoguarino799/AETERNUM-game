#pragma once
// The regional markets and the trade network on the economic map (phase 2.4 of the GUI). Only what the simulation has:
// the markets built by sim/goods (their centre is the mean of their provinces' points), the links of sim/trade (land or
// sea, open or closed and why, the quantity carried last month). Nothing here is estimated or drawn without data: a
// game without the trade network has no markets, and the map says so. Pure logic, tested in tests/test_map_view.cpp.

#include <cstdint>
#include <string>
#include <vector>

#include "game/state_card.hpp"
#include "geo/types.hpp"
#include "sim/simulation.hpp"

namespace aeternum::game {

struct MarketMarker {
    std::string id, name;
    geo::LonLat at;
    std::size_t provinces = 0;
};

struct MarketLink {
    geo::LonLat a, b;   // the centres of its two markets
    bool sea = false;   // land or sea
    bool open = true;
    std::string closed;  // why, when closed: "war", "blockade" (the simulation's words)
    sim::Quantity used = 0;  // thousandths of a tonne carried last month
};

struct MarketMap {
    std::vector<MarketMarker> markets;
    std::vector<MarketLink> links;
    sim::Quantity max_used = 0;     // the busiest link last month (0: nothing carried yet)
    std::size_t open = 0, closed = 0, used = 0;
    [[nodiscard]] bool empty() const { return markets.empty(); }
};

[[nodiscard]] MarketMap market_map(const sim::GameState& state);

// How thick a link is drawn: 0 for one that carried nothing, up to 1 for the busiest (square root of the share, so the
// small flows still show).
[[nodiscard]] float link_weight(sim::Quantity used, sim::Quantity max_used);

// What the economic map says of the trade of one province (its tooltip and the panel's rows): its market, the
// market's provinces and links, what was carried last month. Without the trade network: one row that says so.
[[nodiscard]] std::vector<CardRow> market_rows(const sim::GameState& state, const std::string& province);

}  // namespace aeternum::game

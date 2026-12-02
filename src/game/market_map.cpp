#include "game/market_map.hpp"

#include <algorithm>
#include <cmath>

namespace aeternum::game {

namespace {

geo::LonLat centre_of(const sim::Market& m) { return geo::LonLat{m.lon_milli / 1000.0, m.lat_milli / 1000.0}; }

std::string tonnes(sim::Quantity milli) {
    const std::int64_t t = milli / 1000;
    return t > 0 ? std::to_string(t) + " t" : "meno di 1 t";
}

}  // namespace

MarketMap market_map(const sim::GameState& state) {
    MarketMap out;
    for (const auto& [id, m] : state.markets)
        out.markets.push_back(MarketMarker{id, m.name.empty() ? id : m.name, centre_of(m), m.provinces.size()});
    for (const auto& [id, l] : state.trade_links) {
        const auto a = state.markets.find(l.a), b = state.markets.find(l.b);
        if (a == state.markets.end() || b == state.markets.end()) continue;  // a link to a market that is not there: not drawn
        out.links.push_back(MarketLink{centre_of(a->second), centre_of(b->second), l.mode == "sea", l.open, l.closed, l.used});
        out.max_used = std::max(out.max_used, l.used);
        (l.open ? out.open : out.closed) += 1;
        out.used += l.used > 0 ? 1 : 0;
    }
    return out;
}

float link_weight(sim::Quantity used, sim::Quantity max_used) {
    if (used <= 0 || max_used <= 0) return 0.0f;
    return static_cast<float>(std::sqrt(static_cast<double>(std::min(used, max_used)) / static_cast<double>(max_used)));
}

std::vector<CardRow> market_rows(const sim::GameState& state, const std::string& province) {
    std::vector<CardRow> rows;
    const auto pg = state.province_goods.find(province);
    const auto m = pg == state.province_goods.end() ? state.markets.end() : state.markets.find(pg->second.market);
    if (m == state.markets.end()) {
        rows.push_back({"Commercio", "nessun mercato in questa partita", "la provincia non appartiene a un mercato regionale della simulazione", true});
        return rows;
    }
    std::size_t open = 0, closed = 0, used = 0;
    sim::Quantity carried = 0;
    for (const auto& [id, l] : state.trade_links) {
        if (l.a != m->first && l.b != m->first) continue;
        (l.open ? open : closed) += 1;
        used += l.used > 0 ? 1 : 0;
        carried += l.used;
    }
    rows.push_back({"Mercato", m->second.name.empty() ? m->first : m->second.name, std::to_string(m->second.provinces.size()) + " province"});
    std::string links = std::to_string(open) + (open == 1 ? " aperto" : " aperti");
    if (closed > 0) links += ", " + std::to_string(closed) + (closed == 1 ? " chiuso" : " chiusi");
    rows.push_back({"Collegamenti", links, used > 0 ? "usati l'ultimo mese: " + std::to_string(used) + ", " + tonnes(carried) : "nessuno usato l'ultimo mese"});
    return rows;
}

}  // namespace aeternum::game

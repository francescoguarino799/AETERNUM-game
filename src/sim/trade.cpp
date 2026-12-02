#include "sim/trade.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <limits>
#include <queue>
#include <set>

#include <nlohmann/json.hpp>

#include "sim/numbers.hpp"
#include "sim/military.hpp"

namespace aeternum::sim {

using json = nlohmann::json;

namespace {

__extension__ typedef __int128 Wide;

std::int64_t micro(double v) { return scaled_rule_value(v, 1e6); }

// Great-circle distance between two points in thousandths of a degree, in whole km.
int distance_km(int lat_a, int lon_a, int lat_b, int lon_b) {
    constexpr double kRad = 3.14159265358979323846 / 180.0 / 1000.0, kEarth = 6371.0;
    const double p1 = lat_a * kRad, p2 = lat_b * kRad, dp = (lat_b - lat_a) * kRad, dl = (lon_b - lon_a) * kRad;
    const double h = std::sin(dp / 2) * std::sin(dp / 2) + std::cos(p1) * std::cos(p2) * std::sin(dl / 2) * std::sin(dl / 2);
    return static_cast<int>(std::llround(2.0 * kEarth * std::asin(std::min(1.0, std::sqrt(h)))));
}

TradeRules::Mode mode_from(const json& j) {
    TradeRules::Mode m;
    m.cost_per_100km_micro = micro(j.at("cost_per_tonne_per_100km").get<double>());
    m.cost_per_link_micro = micro(j.value("cost_per_tonne_per_link", 0.0));
    m.capacity = static_cast<Quantity>(std::llround(j.at("capacity_tonnes_monthly").get<double>() * 1000.0));
    if (m.cost_per_100km_micro < 0 || m.cost_per_link_micro < 0 || m.capacity < 0) throw std::runtime_error("costi e capacità non possono essere negativi");
    return m;
}

}  // namespace

std::optional<TradeRules> load_trade_rules(const std::filesystem::path& path, geo::IssueLog& log) {
    try {
        std::ifstream in(path, std::ios::binary);
        if (!in) throw std::runtime_error("file non leggibile");
        const json j = json::parse(in);
        TradeRules r;
        r.land = mode_from(j.at("land"));
        r.sea = mode_from(j.at("sea"));
        r.sea_zone_hops = j.at("sea").value("zone_hops", 1);
        r.unsailed_categories = j.at("sea").value("unsailed_categories", std::vector<std::string>{"ocean"});
        const json& routes = j.at("routes");
        r.max_route_cost_micro = micro(routes.at("max_cost_per_tonne").get<double>());
        r.max_destinations = routes.at("max_destinations");
        const json& war = j.at("war");
        r.war_closes_links = war.value("closes_links_between_enemies", true);
        r.blockade_closes_sea = war.value("blockade_closes_sea_links", true);
        if (r.sea_zone_hops < 0 || r.sea_zone_hops > 1) throw std::runtime_error("sea.zone_hops: 0 o 1");
        if (r.max_destinations <= 0 || r.max_route_cost_micro <= 0) throw std::runtime_error("routes: valori non positivi");
        return r;
    } catch (const std::exception& e) {
        log.error("trade.rules", path.generic_string() + ": " + e.what());
        return std::nullopt;
    }
}

void build_trade_network(GameState& s, const TradeRules& r, const world::WorldMap* map) {
    s.trade_links.clear();
    // Centres of the markets: the mean of their provinces' points.
    for (auto& [id, m] : s.markets) {
        long long lat = 0, lon = 0, n = 0;
        for (const std::string& p : m.provinces)
            if (const auto pg = s.province_goods.find(p); pg != s.province_goods.end() && pg->second.located) {
                lat += pg->second.lat_milli;
                lon += pg->second.lon_milli;
                ++n;
            }
        m.lat_milli = n ? static_cast<int>(lat / n) : 0;
        m.lon_milli = n ? static_cast<int>(lon / n) : 0;
    }
    if (!map) return;
    const auto market_of = [&](const std::string& province) -> const std::string* {
        const auto pg = s.province_goods.find(province);
        return pg == s.province_goods.end() || pg->second.market.empty() ? nullptr : &pg->second.market;
    };
    const auto add = [&](const std::string& x, const std::string& y, const std::string& mode, std::vector<std::uint32_t> zones) {
        const std::string& a = std::min(x, y);
        const std::string& b = std::max(x, y);
        const std::string id = "lnk_" + a + "_" + b + "_" + mode;
        if (s.trade_links.count(id)) return;  // the first found is kept (same zone before adjacent zones)
        const Market& ma = s.markets.at(a);
        const Market& mb = s.markets.at(b);
        const TradeRules::Mode& md = mode == "land" ? r.land : r.sea;
        TradeLink l;
        l.id = id;
        l.a = a;
        l.b = b;
        l.mode = mode;
        l.km = distance_km(ma.lat_milli, ma.lon_milli, mb.lat_milli, mb.lon_milli);
        l.cost_micro = md.cost_per_link_micro + md.cost_per_100km_micro * l.km / 100;
        l.capacity = md.capacity;
        l.zones = std::move(zones);
        s.trade_links[id] = std::move(l);
    };
    // Land: a border between provinces of two markets.
    for (const world::ProvinceRecord& p : map->provinces) {
        const std::string* ma = market_of(p.id);
        if (!ma) continue;
        for (const std::uint32_t n : p.neighbors)
            if (n < map->provinces.size())
                if (const std::string* mb = market_of(map->provinces[n].id); mb && *mb != *ma) add(*ma, *mb, "land", {});
    }
    // Sea: markets on the same sailed zone, then on two adjacent sailed zones.
    const auto sailed = [&](std::uint32_t z) {
        return z < map->sea_zones.size() && std::find(r.unsailed_categories.begin(), r.unsailed_categories.end(), map->sea_zones[z].category) == r.unsailed_categories.end();
    };
    std::map<std::uint32_t, std::set<std::string>> on_zone;
    for (const world::ProvinceRecord& p : map->provinces)
        if (const std::string* m = market_of(p.id))
            for (const std::uint32_t z : p.sea_zones)
                if (sailed(z)) on_zone[z].insert(*m);
    for (const auto& [z, markets] : on_zone)
        for (auto a = markets.begin(); a != markets.end(); ++a)
            for (auto b = std::next(a); b != markets.end(); ++b) add(*a, *b, "sea", {z});
    if (r.sea_zone_hops >= 1)
        for (const auto& [z, markets] : on_zone)
            for (const world::SeaLink& link : map->sea_zones[z].links) {
                if (link.zone <= z || !on_zone.count(link.zone)) continue;
                for (const std::string& a : markets)
                    for (const std::string& b : on_zone.at(link.zone))
                        if (a != b) add(a, b, "sea", {z, link.zone});
            }
}

void set_naval_blockade(GameState& s, std::uint32_t zone, const std::string& by) { s.naval_blockades[zone] = by; }
void lift_naval_blockade(GameState& s, std::uint32_t zone) { s.naval_blockades.erase(zone); }

bool TradeRoutes::refresh(GameState& s, const TradeRules& r) {
    std::map<std::string, std::string> owner;  // market -> the state with most development
    for (const auto& [id, m] : s.markets) owner[id] = market_owner(s, m);
    const auto enemies = [&](const std::string& x, const std::string& y) { return !x.empty() && !y.empty() && x != y && at_war(s, x, y); };
    std::string signature = std::to_string(s.markets.size()) + "/" + std::to_string(s.trade_links.size()) + ":";
    for (auto& [id, l] : s.trade_links) {
        const std::string &oa = owner[l.a], &ob = owner[l.b];
        l.open = true;
        l.closed.clear();
        l.used = 0;
        if (r.war_closes_links && enemies(oa, ob)) {
            l.open = false;
            l.closed = "war";
        }
        if (l.open && l.mode == "sea" && r.blockade_closes_sea)
            for (const std::uint32_t z : l.zones)
                if (const auto b = s.naval_blockades.find(z); b != s.naval_blockades.end() && (enemies(b->second, oa) || enemies(b->second, ob))) {
                    l.open = false;
                    l.closed = "blockade";
                }
        if (!l.open) signature += id + ";";
    }
    if (built_ && signature == signature_) return false;
    signature_ = signature;
    built_ = true;
    rebuild(s, r);
    return true;
}

void TradeRoutes::rebuild(const GameState& s, const TradeRules& r) {
    ++rebuilds_;

    // Indices in the order of the maps (ids): every tie below goes to the lower id.
    std::map<std::string, std::size_t> index;
    for (const auto& [id, m] : s.markets) index[id] = index.size();
    const std::size_t n = index.size();
    struct Edge { std::size_t link, to; std::int64_t cost; };
    std::vector<std::vector<Edge>> adjacent(n);
    std::size_t li = 0;
    for (const auto& [id, l] : s.trade_links) {
        if (l.open) {
            const std::size_t a = index.at(l.a), b = index.at(l.b);
            adjacent[a].push_back({li, b, l.cost_micro});
            adjacent[b].push_back({li, a, l.cost_micro});
        }
        ++li;
    }
    routes_.assign(n, {});
    constexpr std::int64_t kFar = std::numeric_limits<std::int64_t>::max();
    std::vector<std::int64_t> dist(n);
    std::vector<std::size_t> via_node(n), via_link(n);
    std::vector<bool> done(n);
    std::vector<std::size_t> touched;
    for (std::size_t src = 0; src < n; ++src) {
        for (const std::size_t t : touched) {
            dist[t] = kFar;
            done[t] = false;
        }
        if (touched.empty()) std::fill(dist.begin(), dist.end(), kFar);
        touched.clear();
        using Item = std::pair<std::int64_t, std::size_t>;
        std::priority_queue<Item, std::vector<Item>, std::greater<>> queue;
        dist[src] = 0;
        touched.push_back(src);
        queue.push({0, src});
        int kept = 0;
        while (!queue.empty() && kept < r.max_destinations) {
            const auto [d, u] = queue.top();
            queue.pop();
            if (done[u] || d != dist[u]) continue;
            done[u] = true;
            if (u != src) {
                Route route;
                route.to = u;
                route.cost_micro = d;
                for (std::size_t v = u; v != src; v = via_node[v]) route.links.push_back(via_link[v]);
                std::reverse(route.links.begin(), route.links.end());
                routes_[src].push_back(std::move(route));
                ++kept;
            }
            for (const Edge& e : adjacent[u]) {
                const std::int64_t nd = d + e.cost;
                if (nd > r.max_route_cost_micro || done[e.to]) continue;
                // Equal cost: the path through the lower market, then the lower link.
                if (nd < dist[e.to] || (nd == dist[e.to] && (u < via_node[e.to] || (u == via_node[e.to] && e.link < via_link[e.to])))) {
                    if (dist[e.to] == kFar) touched.push_back(e.to);
                    dist[e.to] = nd;
                    via_node[e.to] = u;
                    via_link[e.to] = e.link;
                    queue.push({nd, e.to});
                }
            }
        }
    }
}

TradeOpportunities trade_opportunities(const GameState& s, const GoodsRules& goods, const TradeRoutes& routes, const TradeBook& book) {
    const std::size_t n = s.markets.size(), g = goods.catalog.size();
    TradeOpportunities o;
    if (routes.markets() != n || book.offers.size() != n) return o;
    std::vector<const Market*> markets;
    for (const auto& [id, m] : s.markets) markets.push_back(&m);
    for (const auto& [id, l] : s.trade_links) o.room.push_back(l.open ? l.capacity : 0);

    // What each market offers and wants, and its prices as exchange value in d.c.
    o.offered.assign(n, std::vector<Quantity>(g, 0));
    o.wanted.assign(n, std::vector<Quantity>(g, 0));
    o.value.assign(n, std::vector<std::int64_t>(g, 0));
    for (std::size_t m = 0; m < n; ++m)
        for (std::size_t k = 0; k < g; ++k) {
            for (const TradeLot& lot : book.offers[m][k]) o.offered[m][k] += lot.quantity;
            for (const TradeLot& lot : book.wants[m][k]) o.wanted[m][k] += lot.quantity;
            o.value[m][k] = exchange_value_micro(s, markets[m]->currency, nominal_price(s, *markets[m], goods.catalog[k].id).value);
        }
    std::set<std::pair<std::string, std::string>> wars;  // looked up once, not for every pair
    for (const world::Relation& rel : s.campaign.relations)
        if (rel.type == "war") {
            wars.insert({rel.a, rel.b});
            wars.insert({rel.b, rel.a});
        }
    for (std::size_t e = 0; e < n; ++e)
        for (const Route& route : routes.from(e)) {
            const std::size_t i = route.to;
            const std::string &oe = book.owner[e], &oi = book.owner[i];
            if (!oe.empty() && !oi.empty() && oe != oi && wars.count({oe, oi})) continue;  // no trade with the enemy
            for (std::size_t k = 0; k < g; ++k) {
                if (o.offered[e][k] <= 0 || o.wanted[i][k] <= 0) continue;
                const std::int64_t tonnes = goods.catalog[k].tonnes_per_unit_milli;
                const std::int64_t transport = static_cast<std::int64_t>(static_cast<Wide>(route.cost_micro) * tonnes / 1000);
                const std::int64_t margin = o.value[i][k] - o.value[e][k] - transport;
                if (margin <= 0) continue;
                o.candidates.push_back({static_cast<std::int64_t>(static_cast<Wide>(margin) * 1000 / std::max<std::int64_t>(1, tonnes)), k, e, i, &route, transport});
            }
        }
    std::sort(o.candidates.begin(), o.candidates.end(), [](const TradeCandidate& a, const TradeCandidate& b) {
        if (a.per_tonne != b.per_tonne) return a.per_tonne > b.per_tonne;
        if (a.good != b.good) return a.good < b.good;
        if (a.from != b.from) return a.from < b.from;
        return a.to < b.to;
    });
    return o;
}

Quantity route_room(const TradeOpportunities& o, const TradeCandidate& c, std::int64_t tonnes) {
    Quantity q = std::numeric_limits<Quantity>::max();
    for (const std::size_t l : c.route->links) q = std::min<Quantity>(q, static_cast<Quantity>(static_cast<Wide>(o.room[l]) * 1000 / std::max<std::int64_t>(1, tonnes)));
    return q;
}

void use_route(GameState& s, TradeOpportunities& o, const Route& route, Quantity q, std::int64_t tonnes) {
    std::vector<TradeLink*> links;
    for (auto& [id, l] : s.trade_links) links.push_back(&l);
    const Quantity carried = static_cast<Quantity>((static_cast<Wide>(q) * tonnes + 999) / 1000);
    for (const std::size_t l : route.links) {
        o.room[l] = std::max<Quantity>(0, o.room[l] - carried);
        links[l]->used += carried;
    }
}

const Route* find_route(const TradeRoutes& routes, std::size_t from, std::size_t to) {
    if (from >= routes.markets()) return nullptr;
    for (const Route& r : routes.from(from))
        if (r.to == to) return &r;
    return nullptr;
}

TradeTotals trade_between_markets(GameState& s, const GoodsRules& goods, const TradeRules& /*rules: closures are applied by TradeRoutes::refresh*/,
                                  const TradeRoutes& routes, TradeBook& book) {
    const std::size_t n = s.markets.size(), g = goods.catalog.size();
    TradeTotals totals;
    totals.imported.assign(n, std::vector<Quantity>(g, 0));
    totals.exported.assign(n, std::vector<Quantity>(g, 0));
    s.trade_flows.clear();
    if (routes.markets() != n || book.offers.size() != n) return totals;
    std::vector<const Market*> markets;
    for (const auto& [id, m] : s.markets) markets.push_back(&m);
    TradeOpportunities o = trade_opportunities(s, goods, routes, book);
    auto& offered = o.offered;
    auto& wanted = o.wanted;
    auto& value = o.value;
    const auto& candidates = o.candidates;
    std::map<CountryEconomy*, Money> net;  // d.c.; only applied, never iterated for order-dependent effects
    std::map<CountryEconomy*, Money> sold_value;  // d.c.: what each one's provinces sold (market dues)
    for (const TradeCandidate& c : candidates) {
        const std::int64_t tonnes = goods.catalog[c.good].tonnes_per_unit_milli;
        Quantity q = std::min({offered[c.from][c.good], wanted[c.to][c.good], route_room(o, c, tonnes)});
        if (q <= 0) continue;
        // Out of the exporting provinces, into the importing ones, by largest remainder;
        // under an embargo only between provinces of states that may trade.
        auto& out = book.offers[c.from][c.good];
        auto& in = book.wants[c.to][c.good];
        std::vector<Quantity> offers_left, wants_left;
        std::vector<const std::string*> out_states, in_states;
        for (const TradeLot& lot : out) {
            offers_left.push_back(lot.quantity);
            out_states.push_back(lot.tag);
        }
        for (const TradeLot& lot : in) {
            wants_left.push_back(lot.quantity);
            in_states.push_back(lot.tag);
        }
        const std::vector<Deal> deals = allocate_deals(q, offers_left, out_states, wants_left, in_states, book.forbidden);
        const std::int64_t unit_price = value[c.from][c.good] + c.transport;
        Money paid = 0;
        q = 0;
        for (const Deal& d : deals) {
            Money deal_paid = 0;
            for (std::size_t j = 0; j < in.size(); ++j) {
                if (d.got[j] == 0) continue;
                in[j].quantity -= d.got[j];
                in[j].flow->imported += d.got[j];
                in[j].flow->consumed += d.got[j];
                in[j].flow->unmet -= d.got[j];
                const Money v = cost_of(d.got[j], unit_price);  // rounded up: nothing arrives free
                net[in[j].owner] -= v;
                deal_paid += v;
                q += d.got[j];
            }
            const std::vector<Money> received = share_by_largest_remainder(deal_paid, d.sold);
            for (std::size_t j = 0; j < out.size(); ++j) {
                if (d.sold[j] == 0 && received[j] == 0) continue;
                out[j].quantity -= d.sold[j];
                out[j].flow->stock -= d.sold[j];
                out[j].flow->exported += d.sold[j];
                net[out[j].owner] += received[j];
                sold_value[out[j].owner] += received[j];
            }
            paid += deal_paid;
        }
        if (q <= 0) continue;
        use_route(s, o, *c.route, q, tonnes);
        offered[c.from][c.good] -= q;
        wanted[c.to][c.good] -= q;
        totals.exported[c.from][c.good] += q;
        totals.imported[c.to][c.good] += q;
        s.trade_flows.push_back({goods.catalog[c.good].id, markets[c.from]->id, markets[c.to]->id, q, paid, value_of(q, c.transport),
                                 static_cast<int>(c.route->links.size())});
    }
    // Settlement: each state's net, in d.c., converted once into its currency; with private
    // economies (P0.3.2) the people's, and the sellers' market dues to their state.
    for (const auto& [c, v] : net) {
        if (v == 0) continue;
        const auto national = convert(s, {v, ""}, c->currency);
        if (!national) continue;
        c->trade_balance += national->value;
        if (s.private_economy) {
            c->private_money += national->value;
            trace_private(s, *c, "goods_between_markets", national->value);
        } else {
            c->treasury += national->value;
            trace_treasury(s, *c, "goods_between_markets", national->value);
        }
    }
    if (s.private_economy)
        for (const auto& [c, v] : sold_value) {
            const auto dues = convert(s, {v * goods.private_economy.market_dues_permille / 1000, ""}, c->currency);
            if (!dues || dues->value <= 0) continue;
            c->private_money -= dues->value;
            c->treasury += dues->value;
            trace_private(s, *c, "market_dues", -dues->value);
            trace_treasury(s, *c, "market_dues", dues->value);
        }
    return totals;
}

}  // namespace aeternum::sim

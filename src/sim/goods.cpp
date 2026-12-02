#include "sim/goods.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <limits>
#include <memory>
#include <numeric>
#include <set>

#include <nlohmann/json.hpp>

#include "sim/numbers.hpp"
#include "sim/merchants.hpp"
#include "sim/policy.hpp"
#include "sim/trade.hpp"

namespace aeternum::sim {

using json = nlohmann::json;

namespace {

__extension__ typedef __int128 Wide;

std::int64_t milli(double v) { return scaled_rule_value(v, 1000.0); }
int milli_int(double v) { return scaled_rule_int(v, 1000.0); }

std::vector<Quantity> share(Quantity total, const std::vector<Quantity>& weights) {
    std::vector<Quantity> out(weights.size(), 0);
    Wide sum = 0;
    for (const Quantity w : weights) sum += w;
    if (total <= 0 || sum <= 0) return out;
    std::vector<std::pair<Wide, std::size_t>> rest;
    Quantity given = 0;
    for (std::size_t i = 0; i < weights.size(); ++i) {
        const Wide p = static_cast<Wide>(total) * weights[i];
        out[i] = static_cast<Quantity>(p / sum);
        given += out[i];
        rest.push_back({p % sum, i});
    }
    std::stable_sort(rest.begin(), rest.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    for (std::size_t k = 0; given < total && k < rest.size(); ++k, ++given) ++out[rest[k].second];
    return out;
}

Quantity scale(Quantity q, std::int64_t permille) { return static_cast<Quantity>(static_cast<Wide>(q) * permille / 1000); }

const Currency* currency_by_id(const GameState& s, const std::string& id) {
    if (id.empty()) return nullptr;
    const auto it = s.currencies.find(id);
    return it == s.currencies.end() ? nullptr : &it->second;
}

int development_of(const GameState& s, const std::string& province) {
    const auto it = s.provinces.find(province);
    return it == s.provinces.end() ? 0 : it->second.development;
}


// The currency of the state that holds the most development in the market.
std::string market_currency(const GameState& s, const Market& m) {
    const std::string best = market_owner(s, m);
    if (best.empty()) return {};
    const auto c = s.countries.find(best);
    return c == s.countries.end() ? std::string{} : c->second.currency;
}

void name_markets(GameState& s, const std::map<std::string, std::string>& names) {
    for (auto& [id, m] : s.markets) {
        // Named after its most developed province (ties: the lower id).
        std::string best;
        int most = -1;
        for (const std::string& p : m.provinces)
            if (const int d = development_of(s, p); d > most) {
                most = d;
                best = p;
            }
        const auto n = names.find(best);
        m.name = "mercato di " + (n == names.end() || n->second.empty() ? best : n->second);
        m.currency = market_currency(s, m);
    }
}

void make_markets(GameState& s, const GoodsRules& r, std::vector<std::vector<std::string>> groups, const std::map<std::string, std::string>& names) {
    s.markets.clear();
    for (auto& g : groups) {
        if (g.empty()) continue;
        std::sort(g.begin(), g.end());
        g.erase(std::unique(g.begin(), g.end()), g.end());
        Market m;
        m.id = "mkt_" + g.front();
        m.provinces = g;
        for (const GoodsRules::Good& good : r.catalog) m.goods[good.id].price_micro = good.base_price_micro;
        for (const std::string& p : g) s.province_goods[p].market = m.id;
        s.markets[m.id] = std::move(m);
    }
    name_markets(s, names);
}

}  // namespace

std::vector<std::int64_t> share_by_largest_remainder(std::int64_t total, const std::vector<std::int64_t>& weights) { return share(total, weights); }

TradePairs embargo_pairs(const GameState& s) {
    TradePairs out;
    for (const Treaty& t : s.treaties)
        if (t.type == "embargo") {
            out.insert({t.a, t.b});
            out.insert({t.b, t.a});
        }
    return out;
}

std::vector<Deal> allocate_deals(Quantity limit, const std::vector<Quantity>& offers, const std::vector<const std::string*>& seller_states,
                                 const std::vector<Quantity>& requests, const std::vector<const std::string*>& buyer_states, const TradePairs& forbidden,
                                 bool by_buyer_state) {
    std::vector<Deal> deals;
    const auto blocked = [&](std::size_t q, std::size_t b) {
        return seller_states[q] && buyer_states[b] && forbidden.count({*seller_states[q], *buyer_states[b]}) > 0;
    };
    bool any = by_buyer_state;
    for (std::size_t q = 0; q < offers.size() && !any && !forbidden.empty(); ++q)
        for (std::size_t b = 0; b < requests.size() && !any; ++b) any = blocked(q, b);
    const Quantity offered = std::accumulate(offers.begin(), offers.end(), Quantity{0});
    const Quantity requested = std::accumulate(requests.begin(), requests.end(), Quantity{0});
    if (!any) {
        const Quantity traded = std::max<Quantity>(0, std::min({offered, requested, limit}));
        deals.push_back({share(traded, offers), share(traded, requests)});
        return deals;
    }
    // Buyers by state, in the order of the tags.
    std::map<std::string, std::vector<std::size_t>> groups;
    for (std::size_t b = 0; b < requests.size(); ++b) groups[buyer_states[b] ? *buyer_states[b] : std::string{}].push_back(b);
    std::vector<Quantity> left = offers;
    for (const auto& [tag, members] : groups) {
        if (limit <= 0) break;
        std::vector<Quantity> may(offers.size(), 0), want(requests.size(), 0);
        for (std::size_t q = 0; q < offers.size(); ++q)
            if (!blocked(q, members.front())) may[q] = left[q];
        for (const std::size_t b : members) want[b] = requests[b];
        const Quantity available = std::accumulate(may.begin(), may.end(), Quantity{0});
        const Quantity wanted = std::accumulate(want.begin(), want.end(), Quantity{0});
        const Quantity traded = std::max<Quantity>(0, std::min({available, wanted, limit}));
        if (traded <= 0) continue;
        Deal d{share(traded, may), share(traded, want)};
        for (std::size_t q = 0; q < offers.size(); ++q) left[q] -= d.sold[q];
        limit -= traded;
        deals.push_back(std::move(d));
    }
    return deals;
}

std::string market_owner(const GameState& s, const Market& m) {
    std::map<std::string, int> dev;
    for (const std::string& p : m.provinces)
        if (const world::ProvinceState* ps = s.campaign.state(p); ps && !ps->owner.empty()) dev[ps->owner] += development_of(s, p);
    std::string best;
    int most = -1;
    for (const auto& [tag, d] : dev)
        if (d > most) {
            most = d;
            best = tag;
        }
    return best;
}

const GoodsRules::Good* GoodsRules::good(const std::string& id) const {
    for (const Good& g : catalog)
        if (g.id == id) return &g;
    return nullptr;
}

std::optional<GoodsRules> load_goods_rules(const std::filesystem::path& path, geo::IssueLog& log) {
    try {
        std::ifstream in(path, std::ios::binary);
        if (!in) throw std::runtime_error("file non leggibile");
        const json j = json::parse(in);
        GoodsRules r;
        const json& m = j.at("markets");
        r.town_development = m.at("town_development");
        r.occupied_production_permille = milli_int(m.at("occupied_production").get<double>());
        r.reserve_months_permille = milli_int(m.at("reserve_months").get<double>());
        r.import_budget_permille = milli_int(m.at("import_budget_of_treasury").get<double>());
        r.price_elasticity_permille = milli_int(m.at("price_elasticity").get<double>());
        r.price_smoothing_permille = milli_int(m.at("price_smoothing").get<double>());
        r.price_min_permille = milli_int(m.at("price_min").get<double>());
        r.price_max_permille = milli_int(m.at("price_max").get<double>());
        r.shortage_income_permille = milli_int(m.at("shortage_income_loss").get<double>());
        r.market_lon_milli = milli_int(m.at("cell_degrees").at(0).get<double>());
        r.market_lat_milli = milli_int(m.at("cell_degrees").at(1).get<double>());
        if (m.contains("private_economy")) {
            const json& pe = m.at("private_economy");
            r.private_economy.enabled = true;
            r.private_economy.market_dues_permille = milli_int(pe.at("market_dues").get<double>());
            r.private_economy.purchase_budget_permille = milli_int(pe.at("purchase_budget_of_money").get<double>());
            r.private_economy.start_months_permille = milli_int(pe.at("start_months_of_expected_purchases").get<double>());
            r.private_economy.start_max_treasury_permille = milli_int(pe.at("start_max_share_of_treasury").get<double>());
            if (r.private_economy.purchase_budget_permille <= 0 || r.private_economy.purchase_budget_permille > 1000)
                throw std::runtime_error("private_economy.purchase_budget_of_money: tra 0 e 1");
            if (r.private_economy.start_max_treasury_permille < 0 || r.private_economy.start_max_treasury_permille > 1000)
                throw std::runtime_error("private_economy.start_max_share_of_treasury: tra 0 e 1");
        }
        if (r.price_min_permille <= 0 || r.price_max_permille < r.price_min_permille) throw std::runtime_error("price_min/price_max non validi");
        if (r.market_lon_milli <= 0 || r.market_lat_milli <= 0) throw std::runtime_error("cell_degrees deve essere positivo");
        std::set<std::string> ids;
        for (const json& e : j.at("catalog")) {
            GoodsRules::Good g;
            g.id = e.at("id");
            g.name = e.at("name");
            g.category = e.at("category");
            g.unit = e.at("unit");
            g.unit_plural = e.at("unit_plural");
            g.notes = e.value("notes", "");
            g.base_price_micro = static_cast<std::int64_t>(std::llround(e.at("base_price").get<double>() * 1e6));
            const json& p = e.at("production");
            g.per_development = milli(p.value("per_development", 0.0));
            g.urban = p.value("town", false);
            g.coastal_only = p.value("coastal_only", false);
            g.coastal_bonus_permille = milli_int(p.value("coastal_bonus", 0.0));
            if (p.contains("area")) {
                const json& a = p.at("area");
                g.area = true;
                g.continents = a.value("continents", std::vector<std::string>{});
                g.lat_min_milli = milli_int(a.value("lat_min", -90.0));
                g.lat_max_milli = milli_int(a.value("lat_max", 90.0));
                g.lon_min_milli = milli_int(a.value("lon_min", -180.0));
                g.lon_max_milli = milli_int(a.value("lon_max", 180.0));
            }
            for (const json& f : p.value("latitude", json::array())) g.latitude.push_back({milli_int(f.at(0).get<double>()), milli_int(f.at(1).get<double>())});
            const json& d = e.at("demand");
            g.demand_per_development = milli(d.value("per_development", 0.0));
            g.demand_urban = d.value("town", false);
            g.army_per_1000_men = milli(d.value("army_per_1000_men", 0.0));
            g.essential = d.value("essential", false);
            const json& st = e.at("storage");
            g.decay_permille = milli_int(st.value("decay_monthly", 0.0));
            g.storage_months = st.value("months", 12);
            g.start_stock_months = st.value("start_months", 0);
            g.tonnes_per_unit_milli = static_cast<std::int64_t>(std::llround(e.value("transport", json::object()).value("tonnes_per_unit", 1.0) * 1000.0));
            if (g.tonnes_per_unit_milli <= 0) throw std::runtime_error("merce " + g.id + ": tonnes_per_unit deve essere positivo");
            if (!ids.insert(g.id).second) throw std::runtime_error("merce " + g.id + " ripetuta");
            if (g.base_price_micro <= 0) throw std::runtime_error("merce " + g.id + ": prezzo base non positivo");
            if (g.unit.empty()) throw std::runtime_error("merce " + g.id + ": senza unità di misura");
            if (g.decay_permille < 0 || g.decay_permille > 1000 || g.storage_months < 0) throw std::runtime_error("merce " + g.id + ": conservazione non valida");
            r.catalog.push_back(std::move(g));
        }
        if (r.catalog.empty()) throw std::runtime_error("nessuna merce");
        return r;
    } catch (const std::exception& e) {
        log.error("goods.rules", path.generic_string() + ": " + e.what());
        return std::nullopt;
    }
}

namespace {

// What the rules read of a province, looked up once.
struct Place {
    int development = 0;
    bool coastal = false, located = false, occupied = false;
    int lat_milli = 0, lon_milli = 0;
    const std::string* continent = nullptr;
};

Place place_of(const GameState& s, const std::string& province) {
    Place p;
    if (const auto it = s.provinces.find(province); it != s.provinces.end()) {
        p.development = it->second.development;
        p.coastal = it->second.coastal;
    }
    if (const auto pg = s.province_goods.find(province); pg != s.province_goods.end() && pg->second.located) {
        p.located = true;
        p.lat_milli = pg->second.lat_milli;
        p.lon_milli = pg->second.lon_milli;
        p.continent = &pg->second.continent;
    }
    // Occupation: the land works for whoever holds it, at a loss.
    if (const world::ProvinceState* ps = s.campaign.state(province); ps && !ps->controller.empty() && ps->controller != ps->owner) p.occupied = true;
    return p;
}

Quantity produce(const GoodsRules& r, const GoodsRules::Good& g, const Place& p) {
    if (g.coastal_only && !p.coastal) return 0;
    if (g.area) {
        if (!p.located) return 0;
        if (!g.continents.empty() && std::find(g.continents.begin(), g.continents.end(), *p.continent) == g.continents.end()) return 0;
        if (p.lat_milli < g.lat_min_milli || p.lat_milli > g.lat_max_milli || p.lon_milli < g.lon_min_milli || p.lon_milli > g.lon_max_milli) return 0;
    }
    const int points = g.urban ? std::max(0, p.development - r.town_development) : p.development;
    Quantity q = g.per_development * points;
    if (p.coastal) q += scale(q, g.coastal_bonus_permille);
    if (!g.latitude.empty()) {
        int factor = g.latitude.front().permille;
        if (p.located) {
            factor = 0;
            const int lat = std::abs(p.lat_milli);
            for (const auto& f : g.latitude)
                if (lat <= f.abs_lat_max_milli) {
                    factor = f.permille;
                    break;
                }
        }
        q = scale(q, factor);
    }
    return p.occupied ? scale(q, r.occupied_production_permille) : q;
}

Quantity consume(const GoodsRules& r, const GoodsRules::Good& g, const Place& p) {
    return g.demand_per_development * (g.demand_urban ? std::max(0, p.development - r.town_development) : p.development);
}

}  // namespace

Quantity production_of(const GameState& s, const GoodsRules& r, const GoodsRules::Good& g, const std::string& province) {
    return produce(r, g, place_of(s, province));
}

Quantity demand_of(const GameState& s, const GoodsRules& r, const GoodsRules::Good& g, const std::string& province) {
    return consume(r, g, place_of(s, province));
}

Money expected_purchases(const GameState& s, const GoodsRules& r, const std::string& tag) {
    Money total = 0;
    for (const auto& [id, p] : s.campaign.provinces) {
        if (p.owner != tag || !s.province_goods.count(id)) continue;
        const Place place = place_of(s, id);
        for (const GoodsRules::Good& g : r.catalog) total += value_of(std::max<Quantity>(0, consume(r, g, place) - produce(r, g, place)), g.base_price_micro);
    }
    return total;
}

std::int64_t to_nominal_micro(const GameState& s, const std::string& currency, std::int64_t real_micro) {
    const Currency* c = currency_by_id(s, currency);
    if (!c) return real_micro;
    return muldiv(muldiv(real_micro, c->price_level, 1000), kRateOne, c->rate_micro);
}

std::int64_t to_real_micro(const GameState& s, const std::string& currency, std::int64_t nominal_micro) {
    const Currency* c = currency_by_id(s, currency);
    if (!c) return nominal_micro;
    return muldiv(muldiv(nominal_micro, c->rate_micro, kRateOne), 1000, std::max(1, c->price_level));
}

std::int64_t exchange_value_micro(const GameState& s, const std::string& currency, std::int64_t nominal_micro) {
    const Currency* c = currency_by_id(s, currency);
    return c ? muldiv(nominal_micro, c->rate_micro, kRateOne) : nominal_micro;
}

Amount nominal_price(const GameState& s, const Market& m, const std::string& good) {
    const auto g = m.goods.find(good);
    return {g == m.goods.end() ? 0 : to_nominal_micro(s, m.currency, g->second.price_micro), m.currency};
}

Money value_of(Quantity quantity, std::int64_t price_micro) { return muldiv(quantity, price_micro, kRateOne); }

Money cost_of(Quantity quantity, std::int64_t price_micro) {
    if (quantity <= 0 || price_micro <= 0) return 0;
    // P0.3.5: saturates like muldiv; before, a result beyond int64 was cut to its low bits.
    const Wide v = (static_cast<Wide>(quantity) * price_micro + kRateOne - 1) / kRateOne;
    return v > std::numeric_limits<Money>::max() ? std::numeric_limits<Money>::max() : static_cast<Money>(v);
}

ActionResult pay(GameState& s, const std::string& payer, const std::string& payee, const Amount& amount) {
    const auto from = s.countries.find(payer);
    const auto to = s.countries.find(payee);
    if (from == s.countries.end() || to == s.countries.end()) return {false, "Stato sconosciuto"};
    if (amount.value < 0) return {false, "importo negativo"};
    const auto debit = convert(s, amount, from->second.currency);
    const auto credit = convert(s, amount, to->second.currency);
    if (!debit || !credit) return {false, "valuta sconosciuta"};
    if (from->second.treasury < debit->value) return {false, "il tesoro non basta"};
    from->second.treasury -= debit->value;
    to->second.treasury += credit->value;
    trace_treasury(s, from->second, "payment_sent", -debit->value);
    trace_treasury(s, to->second, "payment_received", credit->value);
    return {true, {}};
}

std::string format_quantity(Quantity q) { return format_money(q); }

void build_markets(GameState& s, const GoodsRules& r, const std::vector<std::vector<std::string>>& groups) { make_markets(s, r, groups, {}); }

void build_markets(GameState& s, const GoodsRules& r, const world::WorldMap* map) {
    std::map<std::string, std::string> names;
    if (!map) {
        std::vector<std::vector<std::string>> alone;
        for (const auto& [id, p] : s.campaign.provinces) alone.push_back({id});
        make_markets(s, r, alone, names);
        return;
    }
    // Union-find over the map's provinces that the campaign knows.
    const auto& provinces = map->provinces;
    std::vector<std::size_t> parent(provinces.size());
    std::iota(parent.begin(), parent.end(), std::size_t{0});
    const auto find = [&](std::size_t x) {
        while (parent[x] != x) x = parent[x] = parent[parent[x]];
        return x;
    };
    const auto join = [&](std::size_t a, std::size_t b) {
        a = find(a);
        b = find(b);
        if (a != b) parent[std::max(a, b)] = std::min(a, b);
    };
    // The label point: always inside the province (seeds are empty for provinces made from admin units).
    const auto cell = [&](const world::ProvinceRecord& p) {
        const auto x = static_cast<long long>(std::floor((p.label_point.lon + 180.0) * 1000.0 / r.market_lon_milli));
        const auto y = static_cast<long long>(std::floor((p.label_point.lat + 90.0) * 1000.0 / r.market_lat_milli));
        return std::pair<long long, long long>{x, y};
    };
    std::vector<bool> known(provinces.size(), false);
    for (std::size_t i = 0; i < provinces.size(); ++i) {
        const world::ProvinceRecord& p = provinces[i];
        if (!s.campaign.provinces.count(p.id)) continue;
        known[i] = true;
        names[p.id] = p.name;
        ProvinceGoods& pg = s.province_goods[p.id];
        pg.located = true;
        pg.lat_milli = milli_int(p.label_point.lat);
        pg.lon_milli = milli_int(p.label_point.lon);
        pg.continent = p.continent;
    }
    std::map<std::uint32_t, std::vector<std::size_t>> by_sea;
    for (std::size_t i = 0; i < provinces.size(); ++i) {
        if (!known[i]) continue;
        for (const std::uint32_t n : provinces[i].neighbors)
            if (n < provinces.size() && known[n] && cell(provinces[n]) == cell(provinces[i])) join(i, n);
        for (const std::uint32_t z : provinces[i].sea_zones) by_sea[z].push_back(i);
    }
    // Along a coast: provinces on the same sea zone and in the same cell.
    for (const auto& [zone, list] : by_sea)
        for (std::size_t a = 0; a < list.size(); ++a)
            for (std::size_t b = a + 1; b < list.size(); ++b)
                if (cell(provinces[list[a]]) == cell(provinces[list[b]])) join(list[a], list[b]);
    std::map<std::size_t, std::vector<std::string>> components;
    for (std::size_t i = 0; i < provinces.size(); ++i)
        if (known[i]) components[find(i)].push_back(provinces[i].id);
    std::vector<std::vector<std::string>> groups;
    for (auto& [root, ids] : components) groups.push_back(std::move(ids));
    // Campaign provinces the map does not have trade alone.
    for (const auto& [id, p] : s.campaign.provinces)
        if (!s.province_goods.count(id) || !s.province_goods[id].located) groups.push_back({id});
    make_markets(s, r, groups, names);
}

void markets_month(GameState& s, const GoodsRules& r, const TradeRules* trade, TradeRoutes* routes, const MerchantRules* merchants, const PolicyRules* policy) {
    const std::size_t goods = r.catalog.size();
    std::map<std::string, Quantity> men;  // of the armies standing in each province
    for (const auto& [id, a] : s.armies) men[a.province] += a.men();

    // One row per province, built once a month: its flows in the order of the
    // catalogue, its owner, its own demand, the stock it had after decay.
    struct Row {
        const std::string* id = nullptr;
        const std::string* tag = nullptr;  // owner with accounts, or none
        CountryEconomy* owner = nullptr;
        ProvinceEconomy* economy = nullptr;
        std::vector<GoodFlow*> flows;
        std::vector<Quantity> pop, held;
        std::vector<Quantity> people_short;  // what the people lacked after their own stock (armies took first)
        std::int64_t affordable = 0;  // permille of its requests its state can pay
    };
    std::vector<Row> rows;
    rows.reserve(s.province_goods.size());
    std::map<std::string, std::size_t> row_of;

    // 1. Every province on its own.
    for (auto& [pid, pg] : s.province_goods) {
        Row row;
        row.id = &pid;
        if (const world::ProvinceState* ps = s.campaign.state(pid); ps && !ps->owner.empty())
            if (const auto c = s.countries.find(ps->owner); c != s.countries.end()) {
                row.tag = &c->first;
                row.owner = &c->second;
            }
        if (const auto pe = s.provinces.find(pid); pe != s.provinces.end()) row.economy = &pe->second;
        const Place place = place_of(s, pid);
        const auto army = men.find(pid);
        const Quantity soldiers = army == men.end() ? 0 : army->second;
        row.flows.resize(goods);
        row.pop.resize(goods);
        row.held.resize(goods);
        row.people_short.resize(goods);
        for (std::size_t k = 0; k < goods; ++k) {
            const GoodsRules::Good& g = r.catalog[k];
            GoodFlow& f = pg.goods[g.id];
            row.flows[k] = &f;
            const Quantity start = f.stock;
            f = GoodFlow{};
            f.spoiled = scale(start, g.decay_permille);
            f.stock = start - f.spoiled;
            row.held[k] = f.stock;
            f.produced = produce(r, g, place);
            f.stock += f.produced;
            const Quantity pop = consume(r, g, place);
            row.pop[k] = pop;
            const Quantity troops = g.army_per_1000_men * soldiers / 1000;
            f.demand = pop + troops;
            f.troops = troops;  // P1.1: read by the armies' supply the same day
            // Armies requisition first, from what is there, and pay nothing.
            f.requisitioned = std::min(f.stock, troops);
            f.stock -= f.requisitioned;
            const Quantity own = std::min(f.stock, pop);
            f.stock -= own;
            f.consumed = f.requisitioned + own;
            f.unmet = f.demand - f.consumed;
            row.people_short[k] = pop - own;
        }
        row_of[pid] = rows.size();
        rows.push_back(std::move(row));
    }
    // Only the people buy (what the armies lacked they did not find on the spot): what
    // they still lack after what was bought in the market and brought from others.
    const auto lack = [](const Row& row, std::size_t k) {
        const GoodFlow& f = *row.flows[k];
        return std::max<Quantity>(0, row.people_short[k] - f.bought - f.imported);
    };

    // 2. Exchanges. What each state would pay at this month's prices, against what it may spend.
    std::map<std::string, std::vector<std::size_t>> members;  // market -> rows
    for (auto& [mid, m] : s.markets) {
        m.currency = market_currency(s, m);
        std::vector<std::size_t>& list = members[mid];
        for (const std::string& p : m.provinces)
            if (const auto it = row_of.find(p); it != row_of.end()) list.push_back(it->second);
    }
    std::map<std::string, Money> cost;  // d.c., by owner
    for (const auto& [mid, m] : s.markets) {
        std::vector<std::int64_t> value(goods);
        for (std::size_t k = 0; k < goods; ++k) value[k] = exchange_value_micro(s, m.currency, nominal_price(s, m, r.catalog[k].id).value);
        for (const std::size_t i : members[mid]) {
            const Row& row = rows[i];
            if (!row.owner) continue;
            Money c = 0;
            for (std::size_t k = 0; k < goods; ++k) c += value_of(lack(row, k), value[k]);
            cost[*row.tag] += c;
        }
    }
    std::map<std::string, std::int64_t> affordable;
    for (const auto& [tag, c] : cost) {
        // Who pays: the private economy of the provinces when there is one (P0.3.2), with at most a
        // share of its money in a month, so it never goes below zero; before, the treasury.
        CountryEconomy& owner = s.countries.at(tag);
        const Money budget = s.private_economy
                                 ? std::max<Money>(0, to_account(s, tag, owner.private_money)) * r.private_economy.purchase_budget_permille / 1000
                                 : std::max<Money>(0, treasury_account(s, tag)) * r.import_budget_permille / 1000;
        affordable[tag] = c <= budget ? 1000 : static_cast<std::int64_t>(static_cast<Wide>(budget) * 1000 / c);
        if (s.trace_money && c > budget) owner.trace.refused_dc += c - budget;  // what its people could not pay this month
    }
    for (Row& row : rows)
        if (row.owner) row.affordable = affordable[*row.tag];

    std::vector<std::pair<CountryEconomy*, Money>> net, sales;  // by owner, in the market's currency: net, and gross sales
    const auto add_to = [](std::vector<std::pair<CountryEconomy*, Money>>& list, CountryEconomy* c, Money v) {
        for (auto& [who, sum] : list)
            if (who == c) {
                sum += v;
                return;
            }
        list.push_back({c, v});
    };
    const auto add_net = [&](CountryEconomy* c, Money v) { add_to(net, c, v); };
    std::vector<std::size_t> sellers, buyers;
    std::vector<Quantity> offers, requests;
    std::vector<const std::string*> seller_states, buyer_states;
    const TradePairs forbidden = embargo_pairs(s);
    // What is left after each market's own exchanges, for the trade between markets.
    const bool between = trade && routes;
    TradeBook book;
    if (between) {
        book.forbidden = forbidden;
        book.offers.assign(s.markets.size(), std::vector<std::vector<TradeLot>>(goods));
        book.wants.assign(s.markets.size(), std::vector<std::vector<TradeLot>>(goods));
        for (const auto& [mid, m] : s.markets) book.owner.push_back(market_owner(s, m));
    }
    std::size_t market_index = 0;
    for (auto& [mid, m] : s.markets) {
        const std::size_t mi = market_index++;
        net.clear();
        sales.clear();
        const std::vector<std::size_t>& list = members[mid];
        for (std::size_t k = 0; k < goods; ++k) {
            const GoodsRules::Good& g = r.catalog[k];
            MarketGood& mg = m.goods[g.id];
            mg.supply = mg.demand = mg.traded = 0;
            sellers.clear();
            buyers.clear();
            offers.clear();
            requests.clear();
            for (const std::size_t i : list) {
                const Row& row = rows[i];
                const GoodFlow& f = *row.flows[k];
                // What the market sees: this month's production and its stocks spread
                // over the months they keep, against what everyone would consume.
                mg.supply += f.produced + row.held[k] / std::max(1, g.storage_months);
                mg.demand += f.demand;
                if (!row.owner) continue;  // no state: no trade
                const Quantity reserve = scale(row.pop[k], r.reserve_months_permille);
                if (f.stock > reserve) {
                    sellers.push_back(i);
                    offers.push_back(f.stock - reserve);
                }
                if (const Quantity q = scale(lack(row, k), row.affordable); q > 0) {
                    buyers.push_back(i);
                    requests.push_back(q);
                }
            }
            seller_states.clear();
            buyer_states.clear();
            for (const std::size_t i : sellers) seller_states.push_back(rows[i].tag);
            for (const std::size_t i : buyers) buyer_states.push_back(rows[i].tag);
            // Embargoes: no seller sells to a buyer of a state it may not trade with.
            const std::vector<Deal> deals = allocate_deals(std::numeric_limits<Quantity>::max(), offers, seller_states, requests, buyer_states, forbidden);
            std::vector<Quantity> sold(sellers.size(), 0), got(buyers.size(), 0);
            for (const Deal& d : deals) {
                for (std::size_t q = 0; q < sellers.size(); ++q) sold[q] += d.sold[q];
                for (std::size_t b = 0; b < buyers.size(); ++b) got[b] += d.got[b];
            }
            const Quantity traded = std::accumulate(got.begin(), got.end(), Quantity{0});
            mg.traded = traded;
            if (between) {
                for (std::size_t q = 0; q < sellers.size(); ++q)
                    if (offers[q] > sold[q]) book.offers[mi][k].push_back({rows[sellers[q]].flows[k], rows[sellers[q]].owner, offers[q] - sold[q], rows[sellers[q]].tag});
                for (std::size_t b = 0; b < buyers.size(); ++b)
                    if (requests[b] > got[b]) book.wants[mi][k].push_back({rows[buyers[b]].flows[k], rows[buyers[b]].owner, requests[b] - got[b], rows[buyers[b]].tag});
            }
            if (traded <= 0) continue;
            // Paid at the market's nominal price, in its currency: in each deal the buyers'
            // payments are shared among its sellers, so the market neither makes nor loses money.
            const std::int64_t price = nominal_price(s, m, g.id).value;
            for (const Deal& d : deals) {
                Money paid = 0;
                for (std::size_t b = 0; b < buyers.size(); ++b) {
                    if (d.got[b] == 0) continue;
                    GoodFlow& f = *rows[buyers[b]].flows[k];
                    f.bought += d.got[b];
                    f.consumed += d.got[b];
                    f.unmet -= d.got[b];
                    const Money v = cost_of(d.got[b], price);
                    add_net(rows[buyers[b]].owner, -v);
                    paid += v;
                }
                const std::vector<Money> received = share(paid, d.sold);  // the money, by the quantities sold
                for (std::size_t q = 0; q < sellers.size(); ++q) {
                    if (d.sold[q] == 0 && received[q] == 0) continue;
                    GoodFlow& f = *rows[sellers[q]].flows[k];
                    f.sold += d.sold[q];
                    f.stock -= d.sold[q];
                    add_net(rows[sellers[q]].owner, received[q]);
                    add_to(sales, rows[sellers[q]].owner, received[q]);
                }
            }
        }
        if (!s.private_economy) {
            // Settlement between states: the net of each, converted into its currency.
            for (const auto& [c, v] : net) {
                if (v == 0) continue;
                const auto national = convert(s, {v, m.currency}, c->currency);
                if (!national) continue;
                c->treasury += national->value;
                c->trade_balance += national->value;
                trace_treasury(s, *c, "goods_in_market", national->value);
            }
            continue;
        }
        // P0.3.2: the sellers and buyers are the provinces' people. Each private economy settles
        // its net in its currency; the market dues are paid by the sellers' economy to their
        // state, on what they sold (the same converted amount on both sides).
        for (const auto& [c, v] : net) {
            if (v == 0) continue;
            const auto national = convert(s, {v, m.currency}, c->currency);
            if (!national) continue;
            c->private_money += national->value;
            c->trade_balance += national->value;
            trace_private(s, *c, "goods_in_market", national->value);
        }
        for (const auto& [c, v] : sales) {
            const Money dues = v * r.private_economy.market_dues_permille / 1000;
            if (dues <= 0) continue;
            const auto national = convert(s, {dues, m.currency}, c->currency);
            if (!national) continue;
            c->private_money -= national->value;
            c->treasury += national->value;
            trace_private(s, *c, "market_dues", -national->value);
            trace_treasury(s, *c, "market_dues", national->value);
        }
    }

    // Between markets, along the routes (sim/trade.hpp): after every market's own
    // exchanges, before any price moves.
    TradeTotals moved;
    if (between) {
        routes->refresh(s, *trade);
        moved = merchants ? merchant_trade(s, r, *merchants, *routes, book, policy) : trade_between_markets(s, r, *trade, *routes, book);
    }

    // 3. Prices, storage, supply.
    market_index = 0;
    for (auto& [mid, m] : s.markets) {
        const std::size_t mi = market_index++;
        for (std::size_t k = 0; k < goods; ++k) {
            const GoodsRules::Good& g = r.catalog[k];
            MarketGood& mg = m.goods[g.id];
            mg.imported = between ? moved.imported[mi][k] : 0;
            mg.exported = between ? moved.exported[mi][k] : 0;
            // What arrives adds to the supply the market sees, what leaves takes from it.
            mg.supply = std::max<Quantity>(0, mg.supply + mg.imported - mg.exported);
            const Wide d = mg.demand, sup = mg.supply;
            const std::int64_t pressure = d + sup > 0 ? static_cast<std::int64_t>((d - sup) * 1000 / (d + sup)) : 0;  // -1000..1000
            const std::int64_t lo = std::max<std::int64_t>(1, g.base_price_micro * r.price_min_permille / 1000), hi = g.base_price_micro * r.price_max_permille / 1000;
            const std::int64_t target = std::clamp<std::int64_t>(g.base_price_micro * (1000 + pressure * r.price_elasticity_permille / 1000) / 1000, lo, hi);
            mg.price_micro = std::clamp<std::int64_t>(mg.price_micro + (target - mg.price_micro) * r.price_smoothing_permille / 1000, lo, hi);
        }
    }
    for (Row& row : rows) {
        Money essential = 0, lacking = 0;
        for (std::size_t k = 0; k < goods; ++k) {
            const GoodsRules::Good& g = r.catalog[k];
            GoodFlow& f = *row.flows[k];
            const Quantity limit = std::max(f.demand, f.produced) * g.storage_months;
            if (f.stock > limit) {
                f.spoiled += f.stock - limit;
                f.stock = limit;
            }
            if (g.essential) {
                essential += value_of(row.pop[k], g.base_price_micro);
                lacking += value_of(lack(row, k), g.base_price_micro);  // armies took first: the shortage is the people's
            }
        }
        if (row.economy)
            row.economy->supply_permille = essential > 0 ? 1000 - static_cast<int>(static_cast<Wide>(lacking) * r.shortage_income_permille / essential) : 1000;
    }
}

void install_goods(Simulation& simulation, const GoodsRules& rules, const world::WorldMap* map, const TradeRules* trade, const MerchantRules* merchants,
                   const PolicyRules* policy) {
    GameState& s = simulation.state();
    if (s.markets.empty()) {
        build_markets(s, rules, map);
        for (auto& [pid, pg] : s.province_goods)
            for (const GoodsRules::Good& g : rules.catalog) pg.goods[g.id].stock = demand_of(s, rules, g, pid) * g.start_stock_months;
    }
    // The private economies (P0.3.2), once: new games, and saves from before them. Their money
    // comes from the treasury, no more than a share of it: some months of what the people of the
    // provinces would buy, so a state that buys more starts its economy with more.
    if (rules.private_economy.enabled && !s.private_economy) {
        s.private_economy = true;
        for (auto& [tag, c] : s.countries) {
            const Money want = expected_purchases(s, rules, tag) * rules.private_economy.start_months_permille / 1000;  // d.c.
            const Money cap = std::max<Money>(0, c.treasury) * rules.private_economy.start_max_treasury_permille / 1000;  // national
            const Money paid = std::min(to_national(s, tag, want), cap);
            if (paid <= 0) continue;
            c.treasury -= paid;
            c.private_money += paid;
            c.private_start = paid;
            trace_treasury(s, c, "private_start", -paid);
            trace_private(s, c, "private_start", paid);
        }
    }
    if (!trade) {
        simulation.add_system("markets", Phase::Monthly, [rules](GameState& st, Rng&) {
            for (auto& [tag, c] : st.countries) c.trade_balance = 0;
            markets_month(st, rules);
            collect_taxes(st);  // P0.3.3: the people pay their taxes after buying what they need
        });
        return;
    }
    // The network once (new games, saves before format 12); the routes are derived
    // and kept by the system, rebuilt when the open links change.
    if (s.trade_links.empty()) build_trade_network(s, *trade, map);
    auto routes = std::make_shared<TradeRoutes>();
    const std::optional<MerchantRules> rules_merchants = merchants ? std::optional<MerchantRules>(*merchants) : std::nullopt;
    const std::optional<PolicyRules> rules_policy = policy ? std::optional<PolicyRules>(*policy) : std::nullopt;
    simulation.add_system("markets", Phase::Monthly, [rules, rules_trade = *trade, routes, rules_merchants, rules_policy](GameState& st, Rng&) {
        for (auto& [tag, c] : st.countries) {
            c.trade_balance = 0;
            c.customs = 0;
            c.customs_base = 0;
        }
        markets_month(st, rules, &rules_trade, routes.get(), rules_merchants ? &*rules_merchants : nullptr, rules_policy ? &*rules_policy : nullptr);
        collect_taxes(st);  // P0.3.3: the people pay their taxes after buying what they need
    });
}

}  // namespace aeternum::sim

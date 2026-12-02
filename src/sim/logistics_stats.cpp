#include "sim/logistics_stats.hpp"

#include <algorithm>

#include <nlohmann/json.hpp>

#include "sim/military.hpp"
#include "sim/simulation.hpp"

namespace aeternum::sim {

using nlohmann::json;

namespace {
const std::string& holder_of(const world::ProvinceState& p) { return p.controller.empty() ? p.owner : p.controller; }
}  // namespace

std::string logistics_territory(const GameState& s, const MilitaryRules& r, const Army& a) {
    const world::ProvinceState* p = s.campaign.state(a.province);
    if (!p) return "stateless";
    const std::string& holder = holder_of(*p);
    if (holder.empty()) return "stateless";
    if (holder == a.owner) return p->owner == a.owner ? "national" : "conquered";
    if (at_war(s, holder, a.owner)) return "enemy";
    return access_relation_of(s, r, holder, a.owner) ? "allied" : "neutral";
}

std::string logistics_activity(const GameState& s, const Army& a) {
    if (a.battle != 0) return "battle";
    if (a.retreating) return "retreat";
    if (a.campaign.quarters) return "quarters";
    if (const auto o = s.occupations.find(a.province); o != s.occupations.end() && o->second.tag == a.owner) return o->second.fortified ? "siege" : "occupying";
    return a.moving() ? "march" : "stationary";
}

void LogisticsStats::observe(const GameState& s, const MilitaryRules& r) {
    for (const auto& [id, a] : s.armies) {
        const int men = a.men();
        if (men <= 0) continue;
        const std::string territory = logistics_territory(s, r, a);
        Cell& c = cells_[territory + "|" + logistics_activity(s, a)];
        if (territory != "national" && territory != "allied") {
            ++days_out_[id];
            real_out_men_days_ += men;
        }
        c.men_days += men;
        ++c.army_days;
        if (a.fatigue.level >= kFatigueMax / 2) c.tired_men_days += men;
        if (a.exposure.cold > 0) c.cold_men_days += men;
        if (a.exposure.heat > 0) c.heat_men_days += men;
    }
}

void LogisticsStats::note_supply(const GameState& s, const MilitaryRules& r, const Army& a, std::int64_t need, std::int64_t local, std::int64_t regional, std::int64_t carried, int supply) {
    const std::string key = logistics_territory(s, r, a) + "|" + logistics_activity(s, a);
    Cell& c = cells_[key];
    ++c.army_months;
    c.men_at_close += a.men();
    c.need += need;
    c.local += local;
    c.regional += regional;
    c.carried += carried;
    c.supply_men += static_cast<std::int64_t>(supply) * a.men();
    {
        const int out = days_out_.count(a.id) ? days_out_[a.id] : 0;
        const bool in_lines = key.rfind("national|", 0) == 0 || key.rfind("allied|", 0) == 0;
        if (!in_lines) {
            paid_out_men_days_ += static_cast<std::int64_t>(a.men()) * 30;
            ++months_out_at_close_;
            if (out < 15) ++months_out_short_stay_;
        } else if (out >= 15) {
            ++months_home_at_close_after_days_out_;
        }
        days_out_[a.id] = 0;
    }
    if (supply >= 1000) return;
    ++c.army_months_short;
    ShortMonth row;
    row.day = s.today;
    row.owner = a.owner;
    row.province = a.province;
    row.cell = key;
    row.men = a.men();
    row.supply = supply;
    row.fatigue = a.fatigue.level;
    row.regiments = static_cast<int>(a.regiments.size());
    row.need = need;
    row.local = local;
    row.regional = regional;
    row.carried = carried;
    row.provisions_left = a.campaign.provisions;
    if (const auto pg = s.province_goods.find(a.province); pg != s.province_goods.end())
        if (const auto f = pg->second.goods.find("grain"); f != pg->second.goods.end()) {
            row.stock = f->second.stock;
            row.produced = f->second.produced;
        }
    open_rows_[a.id] = short_.size();
    short_.push_back(std::move(row));
}

void LogisticsStats::note_hunger(const GameState& s, const MilitaryRules& r, const Army& a, int loss) {
    Cell& c = cells_[logistics_territory(s, r, a) + "|" + logistics_activity(s, a)];
    c.lost_hunger += loss;
    if (const auto row = open_rows_.find(a.id); row != open_rows_.end() && row->second < short_.size() && short_[row->second].day == s.today) short_[row->second].loss = loss;
}

std::int64_t LogisticsStats::hunger_total() const {
    std::int64_t all = 0;
    for (const auto& [key, c] : cells_) all += c.lost_hunger;
    return all;
}

void LogisticsStats::snapshot(const GameState& s) {
    json provinces = json::array();
    for (const auto& [id, p] : s.campaign.provinces) {
        std::int64_t stock = 0, produced = 0, people = 0;
        std::string market;
        if (const auto pg = s.province_goods.find(id); pg != s.province_goods.end()) {
            market = pg->second.market;
            if (const auto f = pg->second.goods.find("grain"); f != pg->second.goods.end()) {
                stock = f->second.stock;
                produced = f->second.produced;
                people = std::max<std::int64_t>(0, f->second.demand - f->second.troops);
            }
        }
        const auto pe = s.provinces.find(id);
        provinces.push_back({id, p.owner, p.controller, pe == s.provinces.end() ? 0 : pe->second.development, stock, produced, people, market});
    }
    json armies = json::array();
    for (const auto& [id, a] : s.armies) armies.push_back({id, a.owner, a.province, a.men(), a.supply_permille, a.campaign.provisions, a.order.destination});
    json wars = json::array();
    json bonds = json::array();
    for (const world::Relation& x : s.campaign.relations) {
        if (x.type == "war") wars.push_back({x.a, x.b});
        else if (x.type == "alliance" || x.type == "vassal" || x.type == "tributary" || x.type == "personal_union") bonds.push_back({x.type, x.a, x.b});
    }
    snapshots_.push_back(json{{"day", s.today}, {"provinces_columns", {"id", "owner", "controller", "development", "grain_stock", "grain_produced", "grain_people", "market"}}, {"provinces", std::move(provinces)}, {"armies_columns", {"id", "owner", "province", "men", "supply", "provisions", "destination"}}, {"armies", std::move(armies)}, {"wars", std::move(wars)}, {"bonds", std::move(bonds)}}.dump());
}

std::string LogisticsStats::to_json(const GameState& s) const {
    json cells = json::object();
    for (const auto& [key, c] : cells_)
        cells[key] = {{"men_days", c.men_days}, {"army_days", c.army_days}, {"tired_men_days", c.tired_men_days}, {"cold_men_days", c.cold_men_days}, {"heat_men_days", c.heat_men_days}, {"army_months", c.army_months}, {"men_at_close", c.men_at_close}, {"army_months_short", c.army_months_short}, {"lost_hunger", c.lost_hunger}, {"need", c.need}, {"local", c.local}, {"regional", c.regional}, {"carried", c.carried}, {"supply_men", c.supply_men}};
    json rows = json::array();
    for (const ShortMonth& m : short_) rows.push_back({m.day, m.owner, m.province, m.cell, m.men, m.supply, m.loss, m.fatigue, m.regiments, m.need, m.local, m.regional, m.carried, m.stock, m.produced, m.provisions_left});
    json sieges = json::array();
    for (const SiegeNote& n : sieges_)
        sieges.push_back({{"day", n.day}, {"tag", n.tag}, {"province", n.province}, {"holder", n.holder}, {"kind", n.kind}, {"why", n.why}, {"men", n.men}, {"men_with_reinforcements", n.men_with_reinforcements}, {"garrison", n.garrison}, {"fatigue", n.fatigue}, {"progress", n.progress}, {"carried", n.carried}, {"grain", n.grain}, {"grown", n.grown}, {"days", n.days}, {"men_left", n.men_left}, {"collapse_day", n.collapse_day}, {"famine_day", n.famine_day}, {"hunger_day", n.hunger_day}, {"pace", n.pace}, {"lost_climate", n.lost_climate}, {"lost_hunger", n.lost_hunger}, {"value", n.value}, {"acceptable", n.acceptable}, {"loss_share", n.loss_share}});
    json snaps = json::array();
    for (const std::string& t : snapshots_) snaps.push_back(json::parse(t));
    std::int64_t recorded = 0;
    for (const auto& [tag, l] : s.losses_by_cause) recorded += l.supply;
    return json{{"seed", s.seed}, {"first_day", s.start_day}, {"last_day", s.today}, {"cells", std::move(cells)}, {"short_columns", {"day", "owner", "province", "cell", "men", "supply", "loss", "fatigue", "regiments", "need", "local", "regional", "carried", "stock", "produced", "provisions_left"}}, {"short", std::move(rows)}, {"sieges", std::move(sieges)}, {"snapshots", std::move(snaps)}, {"hunger_in_cells", hunger_total()}, {"hunger_in_ledger", recorded}, {"ai", s.ai_diagnostics}, {"close_bias", {{"paid_out_men_days", paid_out_men_days_}, {"real_out_men_days", real_out_men_days_}, {"months_out_at_close", months_out_at_close_}, {"months_out_short_stay", months_out_short_stay_}, {"months_home_at_close_after_days_out", months_home_at_close_after_days_out_}}}}.dump();
}

std::string logistics_graph_json(const GameState& s, const MovementGraph& g, const MilitaryRules& r) {
    (void)r;
    json nodes = json::array();
    json edges = json::array();
    const int count = static_cast<int>(g.vertex_count());
    constexpr double kKmPerDay = 20;  // the infantry's march of the rules
    for (int v = 0; v < count; ++v) {
        nodes.push_back({g.id(v), g.point(v).lon, g.point(v).lat});
        for (const int w : g.neighbours(v))
            if (v < w) edges.push_back({g.id(v), g.id(w), g.leg_days(v, w, kKmPerDay), g.link_km(v, w)});
    }
    // The engine's own shortest paths, by plain distance, for a sample spread over the graph.
    json paths = json::array();
    const MovementGraph::Passable everywhere = [](int) { return true; };
    for (int i = 0; i + 1 < count && paths.size() < 200; i += std::max(1, count / 200)) {
        const int j = (i * 7 + 13) % count;
        if (i == j) continue;
        const PathResult way = g.find_path(g.id(i), g.id(j), kKmPerDay, everywhere, PathAlgorithm::Dijkstra);
        paths.push_back({g.id(i), g.id(j), way.found, way.found ? way.days : -1});
    }
    return json{{"seed", s.seed}, {"km_per_day", kKmPerDay}, {"nodes", std::move(nodes)}, {"edges", std::move(edges)}, {"engine_paths", std::move(paths)}}.dump();
}

}  // namespace aeternum::sim

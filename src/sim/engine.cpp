#include "sim/engine.hpp"

#include "sim/ai.hpp"
#include "sim/movement_environment.hpp"
#include "sim/war_city.hpp"
#include "sim/war_crown.hpp"
#include "sim/war_peace.hpp"
#include "world/world_map_io.hpp"

namespace aeternum::sim {

namespace {

void note(EngineRules& out, const std::string& component, const std::string& file, geo::IssueLog& log, const std::string& fallback) {
    std::string text;
    for (const geo::Issue& i : log.items()) text += (text.empty() ? "" : "; ") + i.message;
    if (text.empty()) text = fallback;
    out.issues.push_back({component, file, text, true});
}

// A rule file: its value, and a line in `issues` when it could not be read.
template <class Load>
auto read_rules(EngineRules& out, const std::string& component, const std::filesystem::path& file, Load load) {
    geo::IssueLog log;
    auto value = load(log);
    if (!value) note(out, component, file.generic_string(), log, "not read");
    return value;
}

}  // namespace

EngineRules load_engine_rules(const std::filesystem::path& root, const std::function<void(MilitaryRules&)>& adjust) {
    EngineRules out;
    const std::filesystem::path rules = root / "data/rules";
    const auto file = [&](const char* name) { return rules / name; };
    out.time = read_rules(out, "time", file("time.json"), [&](geo::IssueLog& l) { return load_time_config(file("time.json"), l); });
    out.economy = read_rules(out, "economy", file("economy.json"), [&](geo::IssueLog& l) { return load_economy_rules(file("economy.json"), l); });
    out.currencies = read_rules(out, "currencies", file("currencies.json"), [&](geo::IssueLog& l) { return load_currency_rules(file("currencies.json"), l); });
    out.goods = read_rules(out, "goods", file("goods.json"), [&](geo::IssueLog& l) { return load_goods_rules(file("goods.json"), l); });
    out.trade = read_rules(out, "trade", file("trade.json"), [&](geo::IssueLog& l) { return load_trade_rules(file("trade.json"), l); });
    out.merchants = read_rules(out, "merchants", file("merchants.json"), [&](geo::IssueLog& l) { return load_merchant_rules(file("merchants.json"), l); });
    out.policy = read_rules(out, "trade_policy", file("trade_policy.json"), [&](geo::IssueLog& l) { return load_policy_rules(file("trade_policy.json"), l); });
    out.crises = read_rules(out, "crises", file("crises.json"), [&](geo::IssueLog& l) { return load_crisis_rules(file("crises.json"), l); });
    out.military = read_rules(out, "military", file("military.json"), [&](geo::IssueLog& l) { return load_military_rules(file("military.json"), l, out.economy ? &*out.economy : nullptr); });
    if (out.military && adjust) adjust(*out.military);
    out.diplomacy = read_rules(out, "diplomacy", file("diplomacy.json"), [&](geo::IssueLog& l) { return load_diplomacy_rules(file("diplomacy.json"), l); });
    auto dynasty = read_rules(out, "dynasty", file("dynasty.json"), [&](geo::IssueLog& l) { return load_dynasty_rules(file("dynasty.json"), file("names.json"), l); });
    if (dynasty) {
        if (out.military && !out.military->war.active()) dynasty->succession.enabled = false;  // E4.5.1: the comparison reaches the courts too
        out.dynasty = std::make_shared<const DynastyRules>(std::move(*dynasty));
        if (out.diplomacy) out.diplomacy->dynasty = out.dynasty;
        out.politics = read_rules(out, "politics", file("politics.json"), [&](geo::IssueLog& l) { return load_politics_rules(file("politics.json"), file("political_names.json"), l); });
    }
    std::string script_error;
    const std::filesystem::path script = root / "data/scripts/court.lua";
    if (auto events = CourtEvents::load(script, script_error)) out.court_events = std::make_shared<CourtEvents>(std::move(*events));
    else out.issues.push_back({"court_events", script.generic_string(), script_error, true});
    return out;
}

std::shared_ptr<MovementGraph> build_engine_graph(const world::WorldMap& map, const std::filesystem::path& root, EngineRules& rules, bool distance_only) {
    auto graph = std::make_shared<MovementGraph>(MovementGraph::from_world(map));
    if (distance_only || !rules.military) return graph;
    geo::IssueLog log;
    attach_movement_environment(*graph, root, rules.military->movement_environment, log);
    for (const geo::Issue& i : log.items()) {
        // sim/movement_environment.cpp: the code of the warning says which of the two it is.
        const bool history = i.code == "movement.history";
        rules.issues.push_back({history ? "climate_history" : "environment", (root / "data/geo/build").generic_string(), i.message, !history});
    }
    return graph;
}

std::vector<EngineIssue> missing_for_simulation(const EngineRules& rules, const world::WorldMap* map, const MovementGraph* graph) {
    std::vector<EngineIssue> out;
    for (const EngineIssue& i : rules.issues)
        if (i.required) out.push_back(i);
    if (!map) out.push_back({"map", "data/geo/build/world.aegeo", "world map not imported: no coasts, no markets from the map, no armies", true});
    if (map && map->provinces.empty()) out.push_back({"map", "data/geo/build/world.aegeo", "the world map has no provinces", true});
    if (!graph) out.push_back({"movement_graph", "data/geo/build/world.aegeo", "no land graph: no armies", true});
    return out;
}

EngineInstalled install_engine_systems(Simulation& s, EngineRules& r, const world::WorldMap* map, std::shared_ptr<const MovementGraph> graph) {
    EngineInstalled out;
    if (r.economy) {
        install_economy(s, *r.economy, map);
        if (r.currencies) install_currencies(s, *r.currencies);  // after the economy: converts its treasuries
        const bool actors = r.goods && r.trade && r.merchants;
        if (r.goods) {  // after the accounts of the month
            install_goods(s, *r.goods, map, r.trade ? &*r.trade : nullptr, actors ? &*r.merchants : nullptr, actors && r.policy ? &*r.policy : nullptr);
            if (actors) install_merchants(s, *r.merchants, *r.goods, *r.trade);
            if (actors && r.policy) install_policy(s, *r.policy, *r.goods);
            if (r.crises) install_crises(s, *r.crises, *r.goods);
        }
        AiEconomyPolicy economic_ai;
        economic_ai.max_payback_months = r.investment_payback_months;  // 240 unless the laboratory says otherwise (phase 1.7)
        economic_ai.fiscal_relief = r.economic_policy == "experimental";  // off unless the laboratory says otherwise (phase 1.8)
        install_economic_ai(s, *r.economy, economic_ai);
    }
    if (!r.military || !graph) return out;
    install_military(s, *r.military, graph);
    if (r.economy) {
        out.regiments_raised = raise_starting_armies(s.state(), *r.economy, *r.military);  // P1.1: once; a loaded campaign has them
        install_military_ai(s, *r.economy, *r.military, graph);
    }
    if (r.dynasty) {
        install_dynasties(s, *r.dynasty);
        if (r.politics) install_politics(s, *r.politics, *r.dynasty);
    }
    if (!r.diplomacy) return out;
    r.diplomacy->structured_peace = r.military->war.enabled;
    install_diplomacy(s, *r.diplomacy);
    install_diplomatic_ai(s, *r.diplomacy, *r.military, graph);
    if (r.economy) install_war_peace(s, *r.economy, *r.military, *r.diplomacy, graph);  // E4.5
    install_war_city(s, *r.military, graph);
    if (r.economy) install_war_crown(s, *r.economy, *r.military, graph, r.dynasty);
    if (r.court_events) install_court_events(s, r.court_events, std::make_shared<const DiplomacyRules>(*r.diplomacy), r.dynasty);
    return out;
}

const std::vector<std::string>& canonical_system_names() {
    static const std::vector<std::string> names{
        // Daily.
        "military_training", "military_movement", "military_battles", "military_exposure", "military_campaign", "military_occupation", "ai_march_pace", "war_crown_fall",
        // Monthly.
        "economy", "markets", "finance", "trade_policy", "crises", "ai_economy", "military_morale", "military_supply", "military_campaign_close", "ai_military", "succession", "politics", "diplomacy", "ai_diplomacy", "war_peace", "war_city", "war_crown", "court_events",
        // Yearly.
        "currencies", "dynasty_life", "politics_life"};
    return names;
}

}  // namespace aeternum::sim

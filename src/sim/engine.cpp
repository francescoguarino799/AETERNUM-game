#include "sim/engine.hpp"
#include "sim/invariants.hpp"

#include "sim/ai.hpp"
#include "sim/strategy.hpp"
#include "sim/movement_environment.hpp"
#include "sim/war_city.hpp"
#include "sim/war_crown.hpp"
#include "sim/territory.hpp"
#include "sim/treaties.hpp"
#include "sim/war_peace.hpp"
#include "world/scenario.hpp"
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
        // Phase 3.1: the state apart from its government; every regime of politics.json must be classified there.
        if (out.politics)
            if (auto st = read_rules(out, "statehood", file("statehood.json"), [&](geo::IssueLog& l) { return load_statehood_rules(file("statehood.json"), &*out.politics, l); }))
                out.statehood = std::make_shared<const StatehoodRules>(std::move(*st));
    }
    // ED-3.2: rebellions and civil wars.
    out.rebellion = read_rules(out, "rebellion", file("rebellion.json"), [&](geo::IssueLog& l) { return load_rebellion_rules(file("rebellion.json"), l); });
    // ED-3.3: birth and end of states.
    out.states = read_rules(out, "states", file("states.json"), [&](geo::IssueLog& l) { return load_state_rules(file("states.json"), l); });
    // ED-3.4: the heraldic identity of states (rules, catalogue, what the registry says of the scenario's symbols).
    if (auto h = read_rules(out, "heraldry", file("heraldry.json"), [&](geo::IssueLog& l) {
            return load_heraldry_rules(file("heraldry.json"), root / "data/heraldry/catalog.json", root / "data/heraldry/heraldry.json", l);
        }))
        out.heraldry = std::make_shared<const HeraldryRules>(std::move(*h));
    // ED-3.7: what the chronicle keeps and how it weighs it (optional: defaults when missing).
    {
        geo::IssueLog log;
        out.chronicle = std::make_shared<const ChronicleRules>(load_chronicle_rules(file("chronicle.json"), log));
        for (const geo::Issue& i : log.items()) out.issues.push_back({"chronicle", file("chronicle.json").generic_string(), i.message, false});
    }
    // ED-3.8: the strategy of the states (optional: defaults when missing).
    {
        geo::IssueLog log;
        out.strategy = std::make_shared<const StrategyRules>(load_strategy_rules(file("strategy.json"), log));
        for (const geo::Issue& i : log.items()) out.issues.push_back({"strategy", file("strategy.json").generic_string(), i.message, false});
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

namespace {
EngineInstalled install_domain_systems(Simulation& s, EngineRules& r, const world::WorldMap* map, std::shared_ptr<const MovementGraph> graph) {
    EngineInstalled out;
    s.state().geography = map;  // ED-3.6: territorial continuity in the diplomatic AI (not saved)
    install_territory(s);  // ED-3.5: needs no rules; first of the month, before the economy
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
        if (r.politics && r.statehood) install_statehood(s, r.statehood);  // phase 3.1
        if (r.politics && r.statehood && r.rebellion)  // ED-3.2: after the politics of the month, before diplomacy
            install_rebellion(s, *r.rebellion, &*r.military, graph, r.economy ? &*r.economy : nullptr, &*r.politics, r.dynasty, r.statehood, r.states ? &*r.states : nullptr);
        if (r.politics && r.statehood && r.states)  // ED-3.3: after the revolts of the month, before diplomacy
            install_states(s, *r.states, r.statehood, &*r.politics, r.dynasty, r.economy ? &*r.economy : nullptr, &*r.military, graph,
                           r.rebellion ? &*r.rebellion : nullptr, r.diplomacy ? &*r.diplomacy : nullptr);
        if (r.politics && r.statehood && r.heraldry) install_heraldry(s, r.heraldry, r.statehood);  // ED-3.4: reads the events of the systems above
    }
    if (!r.diplomacy) return out;
    r.diplomacy->structured_peace = r.military->war.enabled;
    // ED-3.8: the plans of the month before the diplomacy that reads them (it needs the diplomatic rules, set by install_treaties).
    install_strategy(s, r.strategy ? r.strategy : std::make_shared<const StrategyRules>(), graph);
    install_diplomacy(s, *r.diplomacy);
    const auto diplomacy = std::make_shared<const DiplomacyRules>(*r.diplomacy);
    install_treaties(s, diplomacy);  // ED-3.6: right after the diplomacy of the month
    install_diplomatic_ai(s, *r.diplomacy, *r.military, graph);
    install_treaty_ai(s, diplomacy, *r.military, r.policy ? &*r.policy : nullptr, graph);
    if (r.economy) install_war_peace(s, *r.economy, *r.military, *r.diplomacy, graph);  // E4.5
    install_war_city(s, *r.military, graph);
    if (r.economy) install_war_crown(s, *r.economy, *r.military, graph, r.dynasty);
    if (r.court_events) install_court_events(s, r.court_events, std::make_shared<const DiplomacyRules>(*r.diplomacy), r.dynasty);
    return out;
}
}  // namespace

EngineInstalled install_engine_systems(Simulation& s, EngineRules& r, const world::WorldMap* map, std::shared_ptr<const MovementGraph> graph) {
    if (map) {  // ED-3.9: the names of the places, before any system can found a state or move a capital
        auto names = std::make_shared<std::unordered_map<std::string, std::string>>();
        for (const world::ProvinceRecord& p : map->provinces)
            if (!p.id.empty() && !p.name.empty()) names->emplace(p.id, p.name);
        s.state().place_names = std::move(names);
    }
    const EngineInstalled out = install_domain_systems(s, r, map, graph);
    // ED-3.7: last, so that it reads what every system recorded (the wars of the day included) and builds over their registries.
    install_chronicle(s, r.chronicle ? r.chronicle : std::make_shared<const ChronicleRules>());
    return out;
}

bool complete_load(Simulation& loaded, EngineRules& rules, const world::WorldMap* map, std::shared_ptr<const MovementGraph> graph, std::string& error) {
    try {
        install_core_rules(loaded);
        (void)install_engine_systems(loaded, rules, map, std::move(graph));
    } catch (const std::exception& e) {
        error = std::string("i sistemi della partita caricata non si installano: ") + e.what();
        return false;
    }
    // The derived data (registries built for older formats, indices, heraldry) are now rebuilt: checked as a whole again.
    if (const std::vector<std::string> broken = check_invariants(loaded.state(), 5); !broken.empty()) {
        error = "salvataggio non valido dopo la ricostruzione: " + broken.front() +
                (broken.size() > 1 ? " (e altri " + std::to_string(broken.size() - 1) + ")" : "");
        return false;
    }
    return true;
}

std::optional<Simulation> start_scenario(const world::Scenario& scenario, Setup setup, EngineRules& rules, const world::WorldMap* map,
                                         std::shared_ptr<const MovementGraph> graph, std::string& error, ScenarioStart* report) {
    if (!parse_date(scenario.manifest.start_date) || scenario.world.start_date != scenario.manifest.start_date) {
        error = "data iniziale dello scenario non valida: " + scenario.manifest.start_date;
        return std::nullopt;  // the Simulation would otherwise fall back to a date nobody gave
    }
    setup.scenario = scenario.manifest.id;
    std::optional<Simulation> s;
    try {
        s.emplace(world::Campaign(scenario.world), setup);
        if (!scenario.armies.empty()) s->state().starting_armies_raised = true;  // the scenario's armies, not the rules'
        install_core_rules(*s);
        ScenarioStart done;
        done.events = schedule_documented_events(*s);
        done.installed = install_engine_systems(*s, rules, map, std::move(graph));
        for (const auto& [tag, treasury] : scenario.treasuries) {
            const auto c = s->state().countries.find(tag);
            if (c == s->state().countries.end()) {
                error = "tesoro dello scenario per " + tag + ", che non ha conti (economia non installata?)";
                return std::nullopt;
            }
            c->second.treasury = treasury;
        }
        for (const world::ScenarioArmy& a : scenario.armies) {
            if (!rules.military) {
                error = "lo scenario ha eserciti ma le regole militari non ci sono";
                return std::nullopt;
            }
            std::vector<std::string> types;
            for (const auto& [type, n] : a.regiments) {
                if (!rules.military->unit(type)) {
                    error = "esercito di " + a.owner + ": reparto '" + type + "' sconosciuto";
                    return std::nullopt;
                }
                types.insert(types.end(), static_cast<std::size_t>(n), type);
            }
            (void)place_army_for_tests(s->state(), *rules.military, a.owner, a.province, types);  // the same placement, from data instead of a test
        }
        if (report) *report = done;
    } catch (const std::exception& e) {
        error = std::string("lo scenario non si costruisce: ") + e.what();
        return std::nullopt;
    }
    if (const std::vector<std::string> broken = check_invariants(s->state(), 5); !broken.empty()) {
        error = "stato iniziale non valido: " + broken.front() + (broken.size() > 1 ? " (e altri " + std::to_string(broken.size() - 1) + ")" : "");
        return std::nullopt;
    }
    return s;
}

std::vector<std::string> unit_type_ids(const EngineRules& rules) {
    std::vector<std::string> out;
    if (rules.military)
        for (const UnitType& u : rules.military->units) out.push_back(u.id);
    return out;
}

const std::vector<std::string>& canonical_system_names() {
    static const std::vector<std::string> names{
        // Daily.
        "military_training", "military_movement", "military_battles", "military_exposure", "military_campaign", "military_occupation", "ai_march_pace", "rebel_orders", "heraldry", "war_crown_fall", "chronicle",
        // Monthly.
        "territory", "economy", "markets", "finance", "trade_policy", "crises", "ai_economy", "military_morale", "military_supply", "military_campaign_close", "ai_military", "succession", "politics", "rebellion", "states", "strategy", "diplomacy", "treaties", "ai_diplomacy", "treaty_ai", "war_peace", "war_city", "war_crown", "court_events",
        // Yearly.
        "currencies", "dynasty_life", "politics_life"};
    return names;
}

}  // namespace aeternum::sim

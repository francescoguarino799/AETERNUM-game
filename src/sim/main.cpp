// aeternum_sim: runs a campaign without the interface (docs/simulation.md).
//
//   aeternum_sim run [--root DIR] [--campaign world_1444] [--seed N] [--days N | --until YYYY-MM-DD] [--log]
//   aeternum_sim economy [--root DIR] [--campaign world_1444] [--months 60] [--tags VEN,OTT,...] [--out DIR] [--label NAME]
//   aeternum_sim paths [--root DIR] [--pairs 1000] [--armies 300] [--days 60]
//
// paths: performance of army movement (docs/military.md): building the land
// graph, A* and Dijkstra on a deterministic sample of province pairs, and a
// campaign where every state with land marches an army at once.
//
// run: the campaign as the game runs it (economy, armies, both AIs); prints the
// final date, the checksum of the state (same seed + same
// orders = same checksum), what happened and the speed of the simulation.
// economy: the economic study of docs/economy.md (sim/economy_study.hpp),
// written to <out>/<label>.md and .json (default build/reports/economy/study).
// Exit codes: 0 ok, 1 the campaign does not load, 2 usage, 3 accounting anomalies found.

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "sim/ai.hpp"
#include "sim/court_events.hpp"
#include "sim/diplomacy.hpp"
#include "sim/dynasty.hpp"
#include "sim/clock.hpp"
#include "sim/currency.hpp"
#include "sim/economy.hpp"
#include "sim/goods.hpp"
#include "sim/merchants.hpp"
#include "sim/policy.hpp"
#include "sim/crises.hpp"
#include "sim/trade.hpp"
#include "sim/economy_study.hpp"
#include "sim/military.hpp"
#include "sim/politics.hpp"
#include "sim/movement_graph.hpp"
#include "sim/simulation.hpp"
#include "world/world_map_io.hpp"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#endif

namespace {
namespace fs = std::filesystem;

// Private memory of the process in bytes (observed, Windows); 0 elsewhere.
std::size_t private_bytes() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS_EX counters{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters), sizeof counters)) return counters.PrivateUsage;
#endif
    return 0;
}

double ms_since(std::chrono::steady_clock::time_point t0) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

fs::path find_root(fs::path start) {
    for (fs::path dir = fs::absolute(start); !dir.empty(); dir = dir.parent_path()) {
        if (fs::exists(dir / "data/campaigns")) return dir;
        if (dir == dir.parent_path()) break;
    }
    return {};
}

int paths_command(const std::vector<std::string>& args) {
    namespace sim = aeternum::sim;
    using clock = std::chrono::steady_clock;
    fs::path root = find_root(fs::current_path());
    int pairs = 1000, armies = 300, days = 60;
    for (std::size_t i = 1; i < args.size(); ++i) {
        auto value = [&]() -> std::string { return i + 1 < args.size() ? args[++i] : std::string{}; };
        if (args[i] == "--root") root = value();
        else if (args[i] == "--pairs") pairs = std::stoi(value());
        else if (args[i] == "--armies") armies = std::stoi(value());
        else if (args[i] == "--days") days = std::stoi(value());
        else {
            std::cerr << "unknown argument " << args[i] << "\n";
            return 2;
        }
    }
    std::string error;
    auto t0 = clock::now();
    const auto map = aeternum::world::read_world_map(root / "data/geo/build/world.aegeo", error);
    if (!map) {
        std::cerr << "world map not imported: " << error << "\n";
        return 1;
    }
    std::printf("world map read in %.0f ms: %zu land provinces, %zu sea zones\n", ms_since(t0), map->provinces.size(), map->sea_zones.size());
    const std::size_t mem0 = private_bytes();
    t0 = clock::now();
    auto graph = std::make_shared<sim::MovementGraph>(sim::MovementGraph::from_world(*map));
    const double build_ms = ms_since(t0);
    const std::size_t mem1 = private_bytes();
    std::printf("graph: %zu vertices, %zu edges, built in %.2f ms; process private memory +%.2f MB (observed)\n", graph->vertex_count(), graph->edge_count(),
                build_ms, static_cast<double>(mem1 - std::min(mem0, mem1)) / 1048576.0);

    aeternum::geo::IssueLog issues;
    const auto mrules = sim::load_military_rules(root / "data/rules/military.json", issues);
    const auto erules = sim::load_economy_rules(root / "data/rules/economy.json", issues);
    if (!mrules || !erules) {
        for (const auto& i : issues.items()) std::cerr << i.message << "\n";
        return 1;
    }
    // Deterministic sample of pairs over the whole land graph (no access rule: geography only).
    const int n = static_cast<int>(graph->vertex_count());
    for (const auto alg : {sim::PathAlgorithm::AStar, sim::PathAlgorithm::Dijkstra}) {
        double total = 0, worst = 0;
        int found = 0, tried = 0;
        std::size_t examined = 0;
        std::string worst_pair;
        for (int i = 0; i < pairs; ++i) {
            const int s = static_cast<int>((static_cast<long long>(i) * 7919) % n), t = static_cast<int>((static_cast<long long>(i) * 104729 + 13) % n);
            if (s == t) continue;
            ++tried;
            const auto q0 = clock::now();
            const sim::PathResult r = graph->find_path(graph->id(s), graph->id(t), mrules->km_per_day, {}, alg);
            const double ms = ms_since(q0);
            total += ms;
            if (ms > worst) {
                worst = ms;
                worst_pair = graph->id(s) + " -> " + graph->id(t) + (r.found ? " (" + std::to_string(r.days) + " giorni)" : " (irraggiungibile)");
            }
            found += r.found ? 1 : 0;
            examined += r.examined;
        }
        std::printf("%s: %d pairs, %d with a land route; mean %.3f ms, worst %.3f ms (%s); %.0f provinces examined on average\n",
                    alg == sim::PathAlgorithm::AStar ? "A*      " : "Dijkstra", tried, found, total / tried, worst, worst_pair.c_str(),
                    static_cast<double>(examined) / tried);
    }
    // Many orders: an army for each state with land, marching to its farthest own province.
    aeternum::geo::IssueLog clog;
    auto campaign = aeternum::world::load_campaign(root / "data/campaigns/world_1444/campaign.json", clog);
    if (!campaign) return 1;
    auto run = [&](bool with_armies, int& orders) {
        sim::Setup setup;
        setup.scenario = "world_1444";
        sim::Simulation s(aeternum::world::Campaign(*campaign), setup);
        sim::install_economy(s, *erules, &*map);
        sim::install_military(s, *mrules, graph);
        orders = 0;
        if (with_armies) {
            for (const aeternum::world::Nation& nation : s.state().campaign.nations) {
                if (orders >= armies || nation.capital.empty() || sim::provinces_held(s.state(), nation.tag) == 0) continue;
                // A benchmark scenario, not gameplay: a ready regiment, no cost, no training.
                const std::uint64_t id = sim::place_army_for_tests(s.state(), *mrules, nation.tag, nation.capital, {"infantry"});
                std::string goal;
                int best = 0;
                for (const auto& [pid, p] : s.state().campaign.provinces) {
                    if (p.owner != nation.tag) continue;
                    const sim::PathResult r = sim::plan_route(s.state(), *mrules, *graph, id, pid);
                    if (r.found && r.days > best) {
                        best = r.days;
                        goal = pid;
                    }
                }
                if (!goal.empty() && sim::order_move(s.state(), *mrules, *graph, id, goal, false).ok) ++orders;
            }
        }
        const auto r0 = clock::now();
        s.advance(days);
        return ms_since(r0);
    };
    int none = 0, orders = 0;
    const double without = run(false, none);
    const double with = run(true, orders);
    std::printf("campaign %d days: %.1f ms without armies, %.1f ms with %d armies marching (%.3f ms per day for the movement)\n", days, without, with, orders,
                (with - without) / days);
    return 0;
}

int economy_command(const std::vector<std::string>& args) {
    namespace sim = aeternum::sim;
    fs::path root = find_root(fs::current_path());
    std::string campaign_id = "world_1444", label = "study";
    fs::path out;
    sim::StudyOptions options;
    std::vector<std::string> policy_tags;
    int policy_months = 120;
    for (std::size_t i = 1; i < args.size(); ++i) {
        auto value = [&]() -> std::string { return i + 1 < args.size() ? args[++i] : std::string{}; };
        if (args[i] == "--root") root = value();
        else if (args[i] == "--campaign") campaign_id = value();
        else if (args[i] == "--months") options.months = std::stoi(value());
        else if (args[i] == "--out") out = value();
        else if (args[i] == "--label") label = value();
        else if (args[i] == "--policy-months") policy_months = std::stoi(value());
        else if (args[i] == "--tags" || args[i] == "--policy-tags") {
            auto& list = args[i] == "--tags" ? options.tags : policy_tags;
            std::string text = value(), tag;
            for (char ch : text + ",") {
                if (ch != ',') tag += ch;
                else if (!tag.empty()) list.push_back(std::exchange(tag, {}));
            }
        } else {
            std::cerr << "unknown argument " << args[i] << "\n";
            return 2;
        }
    }
    if (out.empty()) out = root / "build/reports/economy";
    aeternum::geo::IssueLog issues;
    auto campaign = aeternum::world::load_campaign(root / "data/campaigns" / campaign_id / "campaign.json", issues);
    const auto rules = sim::load_economy_rules(root / "data/rules/economy.json", issues);
    if (!campaign || !rules || issues.has_errors()) {
        for (const auto& i : issues.items()) std::cerr << i.message << "\n";
        return 1;
    }
    std::string map_error;
    const auto map = aeternum::world::read_world_map(root / "data/geo/build/world.aegeo", map_error);
    if (!map) std::cerr << "world map not imported (" << map_error << "): no province counts as coastal\n";
    const sim::EconomyStudy study = sim::run_economy_study(*campaign, campaign_id, *rules, map ? &*map : nullptr, options);
    // Player policies: by default a large, a middle and a small state of the sample.
    if (policy_tags.empty()) policy_tags = {"VEN", "OTT", "TRL"};
    std::vector<int> checkpoints;
    for (int m : {12, 36, 60, 120, 240})
        if (m <= policy_months) checkpoints.push_back(m);
    std::vector<sim::PolicyResult> policies;
    for (const std::string& tag : policy_tags)
        for (const sim::PlayerPolicy& p : sim::standard_policies(*rules))
            policies.push_back(sim::run_player_policy(*campaign, campaign_id, *rules, map ? &*map : nullptr, tag, p, policy_months, checkpoints));
    fs::create_directories(out);
    std::ofstream(out / (label + ".md"), std::ios::binary) << sim::study_markdown(study, policies, "Studio economico: " + label);
    std::ofstream(out / (label + ".json"), std::ios::binary) << sim::study_json(study, policies);
    std::printf("economy study %s: %d months to %s, %d states, %d bought development points, %d in debt, %d bankrupt, %d anomalies\n", label.c_str(),
                study.months, study.end_date.c_str(), study.states, study.investments, study.states_in_debt, study.states_bankrupt, study.anomalies);
    std::printf("median payback of the cheapest investment %.0f months, median wait to afford it %.0f months\n", study.median_payback_months,
                study.median_months_to_afford);
    std::printf("sample:");
    for (const sim::StateStudy& s : study.sample) std::printf(" %s", s.tag.c_str());
    std::printf("\nwrote %s and .json\n", (out / (label + ".md")).generic_string().c_str());
    return study.anomalies > 0 ? 3 : 0;
}
}  // namespace

int main(int argc, char** argv) {
    namespace sim = aeternum::sim;
    std::vector<std::string> args(argv + 1, argv + argc);
    if (!args.empty() && args[0] == "economy") return economy_command(args);
    if (!args.empty() && args[0] == "paths") return paths_command(args);
    if (args.empty() || args[0] != "run") {
        std::cout << "usage: aeternum_sim run [--root DIR] [--campaign ID] [--seed N] [--days N | --until YYYY-MM-DD] [--log]\n"
                     "       aeternum_sim economy [--root DIR] [--campaign ID] [--months N] [--tags A,B] [--out DIR] [--label NAME]\n";
        return args.size() == 1 && args[0] == "--help" ? 0 : 2;
    }
    fs::path root = find_root(fs::current_path());
    std::string campaign_id = "world_1444";
    std::uint64_t seed = 1444;
    int days = 365;
    std::optional<sim::Date> until;
    bool log = false;
    for (std::size_t i = 1; i < args.size(); ++i) {
        auto value = [&]() -> std::string { return i + 1 < args.size() ? args[++i] : std::string{}; };
        if (args[i] == "--root") root = value();
        else if (args[i] == "--campaign") campaign_id = value();
        else if (args[i] == "--seed") seed = std::stoull(value());
        else if (args[i] == "--days") days = std::stoi(value());
        else if (args[i] == "--until") {
            until = sim::parse_date(value());
            if (!until) {
                std::cerr << "--until needs YYYY-MM-DD\n";
                return 2;
            }
        } else if (args[i] == "--log") log = true;
        else {
            std::cerr << "unknown argument " << args[i] << "\n";
            return 2;
        }
    }
    aeternum::geo::IssueLog issues;
    auto campaign = aeternum::world::load_campaign(root / "data/campaigns" / campaign_id / "campaign.json", issues);
    if (!campaign || issues.has_errors()) {
        for (const auto& i : issues.items()) std::cerr << i.message << "\n";
        return 1;
    }
    sim::Setup setup;
    setup.scenario = campaign_id;
    setup.seed = seed;
    aeternum::geo::IssueLog time_log;
    if (const auto time = sim::load_time_config(root / "data/rules/time.json", time_log)) setup.end = time->end_date;
    sim::Simulation s(std::move(*campaign), setup);
    sim::install_core_rules(s);
    const sim::DataEvents events = sim::schedule_documented_events(s);
    // Economy: the rules of the game, and the coasts from the imported map when it exists.
    aeternum::geo::IssueLog rules_log;
    const auto rules = sim::load_economy_rules(root / "data/rules/economy.json", rules_log);
    std::string map_error;
    const auto map = aeternum::world::read_world_map(root / "data/geo/build/world.aegeo", map_error);
    if (rules) {
        sim::install_economy(s, *rules, map ? &*map : nullptr);
        if (const auto currencies = sim::load_currency_rules(root / "data/rules/currencies.json", rules_log)) sim::install_currencies(s, *currencies);
        const auto trade = sim::load_trade_rules(root / "data/rules/trade.json", rules_log);
        const auto merchants = sim::load_merchant_rules(root / "data/rules/merchants.json", rules_log);
        if (const auto goods = sim::load_goods_rules(root / "data/rules/goods.json", rules_log)) {
            const bool actors = trade && merchants;
            const auto policy = sim::load_policy_rules(root / "data/rules/trade_policy.json", rules_log);
            sim::install_goods(s, *goods, map ? &*map : nullptr, trade ? &*trade : nullptr, actors ? &*merchants : nullptr, actors && policy ? &*policy : nullptr);
            if (actors) sim::install_merchants(s, *merchants, *goods, *trade);
            if (actors && policy) sim::install_policy(s, *policy, *goods);
            if (const auto crises = sim::load_crisis_rules(root / "data/rules/crises.json", rules_log)) sim::install_crises(s, *crises, *goods);
        }
        sim::install_economic_ai(s, *rules);
    }
    else std::cerr << "economy rules not loaded: the economy does not run\n";
    if (!map) std::cerr << "world map not imported (" << map_error << "): no province counts as coastal\n";
    // Land forces as in the game (docs/military.md): they need the land graph of the map.
    const auto mrules = rules ? sim::load_military_rules(root / "data/rules/military.json", rules_log, &*rules) : std::nullopt;
    if (mrules && map) {
        auto graph = std::make_shared<sim::MovementGraph>(sim::MovementGraph::from_world(*map));
        sim::install_military(s, *mrules, graph);
        sim::install_military_ai(s, *rules, *mrules, graph);
        // Diplomacy as in the game (docs/diplomacy.md): opinions, truces, the states' choices.
        if (auto drules = sim::load_diplomacy_rules(root / "data/rules/diplomacy.json", rules_log)) {
            // Courts (docs/dynasties.md): rulers, heirs, successions; their traits push the AI.
            if (auto dyn = sim::load_dynasty_rules(root / "data/rules/dynasty.json", root / "data/rules/names.json", rules_log)) {
                drules->dynasty = std::make_shared<const sim::DynastyRules>(std::move(*dyn));
                sim::install_dynasties(s, *drules->dynasty);
                // Internal politics (docs/politics/README.md): institutions, factions, families.
                if (auto prules = sim::load_politics_rules(root / "data/rules/politics.json", root / "data/rules/political_names.json", rules_log))
                    sim::install_politics(s, *prules, *drules->dynasty);
                else
                    std::cerr << "politics rules not loaded: no internal politics\n";
            } else {
                std::cerr << "dynasty rules not loaded: no courts\n";
            }
            sim::install_diplomacy(s, *drules);
            sim::install_diplomatic_ai(s, *drules, *mrules, graph);
            // Court events in Lua (docs/scripting.md).
            std::string script_error;
            if (auto court_script = sim::CourtEvents::load(root / "data/scripts/court.lua", script_error))
                sim::install_court_events(s, std::make_shared<sim::CourtEvents>(std::move(*court_script)), std::make_shared<const sim::DiplomacyRules>(*drules),
                                          drules->dynasty);
            else
                std::cerr << "court events not loaded: " << script_error << "\n";
        } else {
            std::cerr << "diplomacy rules not loaded: no diplomacy\n";
        }
    } else {
        std::cerr << "military rules or world map missing: no armies\n";
    }
    if (until) days = sim::to_serial(*until) - s.state().today;
    const auto t0 = std::chrono::steady_clock::now();
    const int done = s.advance(days);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    if (log)
        for (const sim::LogEntry& e : s.state().log) std::cout << sim::format_iso(sim::from_serial(e.day)) << "  " << e.kind << "  " << e.text << "\n";
    std::printf("campaign %s, seed %llu: %d days to %s (%s), %zu log entries, %zu events pending (%d from the data)\n", campaign_id.c_str(),
                static_cast<unsigned long long>(seed), done, sim::format_iso(s.state().date()).c_str(), s.finished() ? "end of the campaign" : "running",
                s.state().log.size(), s.state().schedule.size(), events.scheduled);
    if (rules) {
        // Balancing view: the richest and the poorest states, debts and bankruptcies,
        // in ducati di conto (each treasury is held in its own currency).
        struct Row { std::string tag; sim::Money treasury, debt; int bankruptcies, provinces; };
        std::vector<Row> rows;
        int bankrupt = 0, indebted = 0, deficit = 0;
        sim::Money military = 0, reinforcement = 0;
        for (const auto& [tag, c] : s.state().countries) {
            const int held = sim::provinces_held(s.state(), tag);
            if (held == 0) continue;
            rows.push_back({tag, sim::treasury_account(s.state(), tag), sim::to_account(s.state(), tag, c.debt()), c.bankruptcies, held});
            bankrupt += c.bankruptcies > 0 ? 1 : 0;
            indebted += c.loans.empty() ? 0 : 1;
            deficit += c.last_month.balance() < 0 ? 1 : 0;
            military += c.last_month.military;
            reinforcement += c.last_month.reinforcement;
        }
        std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.treasury > b.treasury; });
        std::printf("economy: %zu states with land, %d in debt, %d went bankrupt at least once, %d with a deficit last month; last month all states spent %s on armies and %s on reinforcements\n",
                    rows.size(), indebted, bankrupt, deficit, sim::format_money(military).c_str(), sim::format_money(reinforcement).c_str());
        for (std::size_t i = 0; i < rows.size(); ++i) {
            if (i >= 5 && i + 3 < rows.size()) {
                if (i == 5) std::printf("  ...\n");
                continue;
            }
            std::printf("  %-4s %4d provinces  treasury %14s d.c.  debt %10s d.c.\n", rows[i].tag.c_str(), rows[i].provinces, sim::format_money(rows[i].treasury).c_str(),
                        sim::format_money(rows[i].debt).c_str());
        }
    }
    if (mrules && map) {
        std::map<std::string, int> regiments_of;
        for (const auto& [id, a] : s.state().armies) regiments_of[a.owner] += static_cast<int>(a.regiments.size());
        int regiments = 0, battles = 0, destroyed = 0, occupied = 0;
        for (const auto& [tag, n] : regiments_of) regiments += n;
        for (const sim::LogEntry& e : s.state().log) {
            battles += e.kind == "battle_won" ? 1 : 0;
            destroyed += e.kind == "army_destroyed" ? 1 : 0;
        }
        for (const auto& [id, p] : s.state().campaign.provinces) occupied += p.controller.empty() || p.controller == p.owner ? 0 : 1;
        std::printf("military: %d regiments in %zu armies of %zu states, %zu in training, %zu commanders; %d battles fought, %d armies destroyed, %zu battles going on, "
                    "%d provinces occupied\n",
                    regiments, s.state().armies.size(), regiments_of.size(), s.state().recruitments.size(), s.state().commanders.size(), battles, destroyed,
                    s.state().battles.size(), occupied);
        // The world without the player: wars begun and ended, alliances, truces.
        int declared = 0, peaces = 0, alliances_made = 0, broken = 0, joined = 0, wars = 0, alliances = 0;
        for (const sim::LogEntry& e : s.state().log) {
            declared += e.kind == "war_declared" ? 1 : 0;
            peaces += e.kind == "peace" ? 1 : 0;
            alliances_made += e.kind == "alliance" ? 1 : 0;
            broken += e.kind == "alliance_broken" ? 1 : 0;
            joined += e.kind == "ally_joins" ? 1 : 0;
        }
        for (const auto& r : s.state().campaign.relations) {
            wars += r.type == "war" ? 1 : 0;
            alliances += r.type == "alliance" ? 1 : 0;
        }
        int successions = 0, crises = 0, elections = 0, births = 0, court = 0, pacts = 0, marriages = 0, offers = 0;
        for (const sim::LogEntry& e : s.state().log) {
            successions += e.kind == "succession" ? 1 : 0;
            crises += e.kind == "succession_crisis" ? 1 : 0;
            elections += e.kind == "election" ? 1 : 0;
            births += e.kind == "heir_born" ? 1 : 0;
            court += e.kind == "court_event" ? 1 : 0;
            pacts += e.kind == "pact" ? 1 : 0;
            marriages += e.kind == "marriage" ? 1 : 0;
            offers += e.kind == "proposal_received" ? 1 : 0;
        }
        std::printf("courts: %zu courts, %zu characters; %d successions (%d crises, %d elections), %d heirs born, %d court events; %d pacts, %d royal marriages, %d proposals to the player\n",
                    s.state().courts.size(), s.state().characters.size(), successions, crises, elections, births, court, pacts, marriages, offers);
        // Internal politics: crises by level, uprisings and their outcomes, changes of regime, families.
        if (!s.state().polities.empty()) {
            std::map<std::string, int> outcomes, regimes;
            int govt = 0, control = 0, revolutionary = 0, uprisings = 0, coups = 0, changes = 0, extinct = 0, risen = 0, in_crisis = 0;
            for (const sim::LogEntry& e : s.state().log) {
                if (e.kind == "political_crisis") {
                    govt += e.text.find("crisi di governo") != std::string::npos || e.text.find("crisi a corte") != std::string::npos ? 1 : 0;
                    control += e.text.find("perdita del controllo") != std::string::npos ? 1 : 0;
                    revolutionary += e.text.find("crisi rivoluzionaria") != std::string::npos ? 1 : 0;
                }
                uprisings += e.kind == "revolution" && e.text.find("fine della crisi") == std::string::npos && e.text.find("guerra civile") == std::string::npos ? 1 : 0;
                if (e.kind == "revolution" && e.text.find("fine della crisi") != std::string::npos) ++outcomes[e.text.substr(e.text.find("— ") + 4)];
                coups += e.kind == "coup" ? 1 : 0;
                changes += e.kind == "regime_change" ? 1 : 0;
                extinct += e.text.find("si estingue la famiglia") != std::string::npos ? 1 : 0;
                risen += e.text.find("emerge la famiglia") != std::string::npos ? 1 : 0;
            }
            for (const auto& [tag, p] : s.state().polities) {
                ++regimes[p.regime];
                in_crisis += p.crisis.level > 0 ? 1 : 0;
            }
            extinct = risen = 0;
            for (const auto& [id, f] : s.state().families) {
                extinct += f.extinct ? 1 : 0;
                risen += f.founded != 0 ? 1 : 0;
            }
            std::printf("politics: %zu states, %zu political people, %zu families; crises opened: %d of government, %d of control, %d revolutionary; %d uprisings, %d coups, %d changes of regime; %d families extinct, %d risen; %d states in crisis now\n",
                        s.state().polities.size(), s.state().political.size(), s.state().families.size(), govt, control, revolutionary, uprisings, coups, changes, extinct,
                        risen, in_crisis);
            std::string o, g;
            for (const auto& [k, v] : outcomes) o += (o.empty() ? "" : ", ") + k + " " + std::to_string(v);
            for (const auto& [k, v] : regimes) g += (g.empty() ? "" : ", ") + k + " " + std::to_string(v);
            std::printf("  outcomes: %s\n  regimes now: %s\n", o.empty() ? "none" : o.c_str(), g.c_str());
        }
        std::printf("diplomacy: %d wars declared (%d allies joined in defence), %d peaces, %d alliances made, %d broken; now %d wars, %d alliances, %zu truces\n",
                    declared, joined, peaces, alliances_made, broken, wars, alliances, s.state().truces.size());
    }
    std::printf("checksum %016llx, %.1f ms (%.3f ms per day)\n", static_cast<unsigned long long>(s.checksum()), ms, done > 0 ? ms / done : 0.0);
    return 0;
}

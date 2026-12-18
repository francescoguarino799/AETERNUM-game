// aeternum_sim: runs a campaign without the interface (docs/simulation.md).
//
//   aeternum_sim run [--root DIR] [--campaign world_1444] [--seed N] [--days N | --until YYYY-MM-DD] [--log]
//                    [--report FILE [--report-every MONTHS] [--report-tags A,B]] [--check] [--roundtrip-at DAYS FILE]
//                    [--military-report FILE]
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
// --report: where the states' money came from and went (sim/money_report.hpp), every
// change of every treasury by cause, in periods of --report-every months (default 12),
// with a row every month for the --report-tags states; written to FILE (.json) and
// FILE with .md. It only observes: the checksum is the same with and without it.
// --check: the invariants of the state (sim/invariants.hpp) every month, goods included;
// violations on stderr, a count at the end. --roundtrip-at DAYS FILE: after DAYS days the
// campaign is saved to FILE, loaded and resumed with its systems installed again, as the game
// does: the final checksum must be the one of a run without it (not with --report).
// --military-report FILE: what the land forces did (sim/military_report.hpp, P1.2): losses by cause,
// sieges, occupations, supply, wars, the world year by year and the states every ten years, in
// FILE (.json). It only observes, as --report does; it goes with --roundtrip-at.
// economy: the economic study of docs/economy.md (sim/economy_study.hpp),
// written to <out>/<label>.md and .json (default build/reports/economy/study).
// Exit codes: 0 ok, 1 the campaign does not load, 2 usage, 3 accounting anomalies found,
// 4 the roundtrip could not save or load, 5 invariants broken (--check).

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
#include "sim/invariants.hpp"
#include "sim/merchants.hpp"
#include "sim/policy.hpp"
#include "sim/crises.hpp"
#include "sim/trade.hpp"
#include "sim/economy_study.hpp"
#include "sim/military.hpp"
#include "sim/engine.hpp"
#include "world/scenario.hpp"
#include "sim/lab.hpp"
#include "sim/military_report.hpp"
#include "sim/war_city.hpp"
#include "sim/war_crown.hpp"
#include "sim/war_peace.hpp"
#include "sim/money_report.hpp"
#include "sim/politics.hpp"
#include "sim/movement_graph.hpp"
#include "sim/save.hpp"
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

// E4.1: what geography and season do to a march on the real data. Reads, prints, changes nothing.
int movement_command(const std::vector<std::string>& args) {
    namespace sim = aeternum::sim;
    namespace world = aeternum::world;
    using clock = std::chrono::steady_clock;
    fs::path root = find_root(fs::current_path());
    for (std::size_t i = 1; i < args.size(); ++i)
        if (args[i] == "--root" && i + 1 < args.size()) root = args[++i];
    std::string error;
    const auto map = world::read_world_map(root / "data/geo/build/world.aegeo", error);
    const auto env = map ? world::read_environment(root / "data/geo/build/environment.aeenv", error) : std::nullopt;
    const auto climate = env ? world::read_climate(root / "data/geo/build/climate.aeclim", error) : std::nullopt;
    aeternum::geo::IssueLog log;
    const auto rules = sim::load_military_rules(root / "data/rules/military.json", log);
    if (!climate || !rules) {
        std::cerr << "not available: " << error << "\n";
        return 1;
    }
    auto graph = std::make_shared<sim::MovementGraph>(sim::MovementGraph::from_world(*map));
    auto t0 = clock::now();
    const std::size_t mem0 = private_bytes();
    sim::attach_movement_environment(*graph, root, rules->movement_environment, log);
    for (const auto& issue : log.items()) std::cerr << issue.message << "\n";
    if (!graph->time_model()) return 1;
    const auto& model = *static_cast<const sim::MovementEnvironment*>(graph->time_model());
    std::printf("environment read in %.0f ms, process private memory +%.0f MB; history %s\n", ms_since(t0), static_cast<double>(private_bytes() - std::min(mem0, private_bytes())) / 1048576.0,
                model.has_history() ? "yes (Constrained)" : "no");
    const auto day = [](int year, int month) { return sim::to_serial({year, month, 15}); };
    constexpr double kSpeed = 20.0;
    const auto row = [&](int a, int b, int year) {
        const double base = graph->link_km(a, b) / kSpeed;
        const sim::LegCost j = model.cost(a, b, base, day(year, 1)), v = model.cost(a, b, base, day(year, 7));
        const sim::LegCost ap = model.cost(a, b, base, day(year, 4));
        std::printf("  %-26s %-26s km %5.0f geo %.2f alt %.2f | clim jan %.2f apr %.2f jul %.2f | river jan %.2f jul %.2f | days jul %3d jan %3d\n", graph->id(a).c_str(), graph->id(b).c_str(), graph->link_km(a, b), j.geography, j.altitude,
                    j.climate, ap.climate, v.climate, j.crossing_days, v.crossing_days, graph->leg_days_from(a, b, kSpeed, day(year, 7)), graph->leg_days_from(a, b, kSpeed, day(year, 1)));
    };
    std::printf("\nDocumented passes, 20 km a day, reference climate (year 1400, before the reconstruction):\n");
    for (const world::MountainPass& p : climate->passes) {
        if (p.link < 0) continue;
        std::printf(" %s, %d m%s\n", p.name.c_str(), p.height_m, p.prevails ? "" : " (route recorded, automatic height kept)");
        row(p.a, p.b, 1400);
    }
    std::printf("\nWidest rivers on a link:\n");
    std::vector<std::pair<int, std::size_t>> rivers;
    for (std::size_t l = 0; l < env->links.size(); ++l)
        if (env->links[l].crossing.width_status == world::DataStatus::Measured) rivers.emplace_back(env->links[l].crossing.width_m, l);
    std::sort(rivers.rbegin(), rivers.rend());
    for (std::size_t i = 0; i < rivers.size() && i < 8; i += 1) {
        const world::LinkEnvironment& l = env->links[rivers[i].second];
        std::printf(" %s, %d m\n", l.crossing.river < env->rivers.size() ? env->rivers[l.crossing.river].name.c_str() : "?", rivers[i].first);
        row(l.a, l.b, 1400);
    }
    const auto best_by = [&](auto score, const char* title) {
        std::vector<std::pair<double, std::size_t>> v;
        for (std::size_t l = 0; l < env->links.size(); ++l) v.emplace_back(score(env->links[l]), l);
        std::sort(v.rbegin(), v.rend());
        std::printf("\n%s:\n", title);
        for (std::size_t i = 0; i < v.size() && i < 6; ++i) row(env->links[v[i].second].a, env->links[v[i].second].b, 1400);
    };
    const auto share = [&](std::uint16_t p, int terrain) { return env->provinces[p].terrain.share[static_cast<std::size_t>(terrain)]; };
    best_by([&](const world::LinkEnvironment& l) { return static_cast<double>(env->provinces[l.a].surface.wetland + env->provinces[l.b].surface.wetland); }, "Most wetland on both sides");
    best_by([&](const world::LinkEnvironment& l) {
        if (share(l.a, world::kPlain) < 900 || share(l.b, world::kPlain) < 900) return 0.0;
        return model.cost(l.a, l.b, 1, day(1400, 1)).climate;
    }, "Plains, hardest January");
    best_by([&](const world::LinkEnvironment& l) {
        if (share(l.a, world::kPlain) < 900 || share(l.b, world::kPlain) < 900) return 0.0;
        return model.cost(l.a, l.b, 1, day(1400, 4)).climate;
    }, "Plains, hardest April");
    best_by([&](const world::LinkEnvironment& l) {
        if (share(l.a, world::kMountain) < 700 || share(l.b, world::kMountain) < 700) return 0.0;
        return model.cost(l.a, l.b, 1, day(1400, 1)).climate;
    }, "Mountains, hardest January");
    std::printf("\nTotal over base, all links in both directions (median, 90th percentile, 99th, largest):\n");
    for (const int month : {1, 4, 7, 10}) {
        std::vector<double> total, weather;
        for (int v = 0; v < static_cast<int>(graph->vertex_count()); ++v)
            for (const int w : graph->neighbours(v)) {
                const sim::LegCost c = model.cost(v, w, 10, day(1400, month));
                total.push_back(c.total_days / 10);
                weather.push_back(c.climate);
            }
        std::sort(total.begin(), total.end());
        std::sort(weather.begin(), weather.end());
        const auto at = [](const std::vector<double>& x, double q) { return x[static_cast<std::size_t>(q * static_cast<double>(x.size() - 1))]; };
        std::printf("  month %2d: total %.2f %.2f %.2f %.2f; climate alone %.2f %.2f %.2f %.2f\n", month, at(total, .5), at(total, .9), at(total, .99), total.back(), at(weather, .5), at(weather, .9), at(weather, .99), weather.back());
    }
    if (model.has_history()) {
        std::printf("\nLinks with a historical anomaly in the day's value, and mean climate factor, January and July (Constrained):\n");
        for (const int year : {1400, 1444, 1500, 1684, 1709, 1800, 1900}) {
            for (const int month : {1, 7}) {
                int links = 0, with = 0;
                double sum = 0;
                for (int v = 0; v < static_cast<int>(graph->vertex_count()); v += 7)
                    for (const int w : graph->neighbours(v)) {
                        const sim::LegCost c = model.cost(v, w, 1, day(year, month));
                        ++links;
                        with += c.anomaly ? 1 : 0;
                        sum += c.climate;
                    }
                std::printf("  %d-%02d: %5.1f %% of links, mean climate %.3f\n", year, month, 100.0 * with / links, sum / links);
            }
        }
    }
    std::printf("\nRoutes, leaving on the 15th (days, provinces):\n");
    const std::pair<const char*, const char*> routes[] = {{"torino", "fra_hautes_alpes"}, {"aosta", "che_valais"}, {"como", "che_uri"}, {"verona", "aut_tirol"}, {"torino", "che_valais"}, {"esp_huesca", "fra_pyrenees_atlantiques"}, {"nizza", "torino"}};
    for (const auto& [from, to] : routes) {
        const sim::PathResult plain = graph->find_path(from, to, kSpeed, {});
        std::printf("  %s -> %s, distance only: %d:", from, to, plain.days);
        for (const std::string& id : plain.provinces) std::printf(" %s", id.c_str());
        std::printf("\n");
        for (const int month : {7, 1}) {
            const sim::PathResult r = graph->find_path(from, to, kSpeed, {}, sim::PathAlgorithm::AStar, day(1400, month));
            std::printf("    month %d: %d:", month, r.days);
            for (const std::string& id : r.provinces) std::printf(" %s", id.c_str());
            std::printf("\n");
        }
    }
    // E4.2: what the rules of fatigue give, on easy ground and on the real difficulty of two legs.
    const sim::FatigueRules& fr = rules->fatigue;
    const auto march_for = [&](sim::ArmyFatigue& f, int days, sim::MarchPace pace, int difficulty) {
        double covered = 0;
        for (int i = 0; i < days; ++i) {
            const int speed = sim::fatigue_speed_permille(fr, f.level, pace);
            covered += speed / 1000.0 * kSpeed * 1000.0 / difficulty;
            sim::add_march_day(fr, f, pace, difficulty, speed * 1000 / difficulty);
        }
        return covered;
    };
    std::printf("\nFatigue on easy ground, 20 km a day: days, ordinary (points, km, speed %%), forced (points, km, speed %%):\n");
    for (const int days : {1, 3, 6, 10, 20, 30, 60}) {
        sim::ArmyFatigue o, f;
        const double ko = march_for(o, days, sim::MarchPace::Ordinary, 1000), kf = march_for(f, days, sim::MarchPace::Forced, 1000);
        std::printf("  %2d: %5.1f %6.0f %3d | %5.1f %6.0f %3d\n", days, o.level / 1000.0, ko, sim::fatigue_speed_permille(fr, o.level, sim::MarchPace::Ordinary) / 10, f.level / 1000.0, kf, sim::fatigue_speed_permille(fr, f.level, sim::MarchPace::Forced) / 10);
    }
    std::printf("\nCycles over 60 days on easy ground (march days + rest days): final points, km, km a day:\n");
    for (const auto& [on, off] : std::vector<std::pair<int, int>>{{60, 0}, {6, 1}, {3, 1}, {2, 1}, {4, 2}}) {
        sim::ArmyFatigue f;
        double km = 0;
        int done = 0;
        while (done < 60) {
            const int m = std::min(on, 60 - done);
            km += march_for(f, m, sim::MarchPace::Ordinary, 1000);
            done += m;
            for (int i = 0; i < off && done < 60; ++i, ++done) sim::add_rest_day(fr, f, 1000, 1000, false);
        }
        std::printf("  %2d+%d: %5.1f points, %5.0f km, %4.1f km/day; speed %d %%, morale recovery %d %%\n", on, off, f.level / 1000.0, km, km / 60, sim::fatigue_speed_permille(fr, f.level, sim::MarchPace::Ordinary) / 10, sim::fatigue_morale_permille(fr, f.level) / 10);
    }
    std::printf("\nRecovery from 60 points on easy ground, full supply: days, points left:\n ");
    {
        sim::ArmyFatigue f;
        f.level = 60000;
        for (int rest = 1; rest <= 14; ++rest) {
            sim::add_rest_day(fr, f, 1000, 1000, false);
            std::printf(" %d:%.1f", rest, f.level / 1000.0);
        }
        std::printf("\n");
    }
    std::printf("\nSix ordinary days on real legs (difficulty in january and july -> points):\n");
    for (const world::MountainPass& p : climate->passes) {
        if (p.link < 0 || !p.prevails) continue;
        for (const int month : {7, 1}) {
            sim::ArmyFatigue f;
            const int d = model.difficulty_permille(p.a, p.b, day(1400, month));
            march_for(f, 6, sim::MarchPace::Ordinary, d);
            std::printf("  %-24s month %d: difficulty %.2f -> %.1f points, speed %d %%\n", p.name.c_str(), month, d / 1000.0, f.level / 1000.0, sim::fatigue_speed_permille(fr, f.level, sim::MarchPace::Ordinary) / 10);
        }
    }
    std::printf("\nSearch speed, 1000 pairs over the land graph (the second dated pass finds the months already computed):\n");
    const int n = static_cast<int>(graph->vertex_count());
    for (const int first_day : {sim::kNoDay, day(1444, 1), day(1444, 1)}) {
        t0 = clock::now();
        std::size_t examined = 0;
        for (int i = 0; i < 1000; ++i) {
            const int s = static_cast<int>((static_cast<long long>(i) * 7919) % n), t = static_cast<int>((static_cast<long long>(i) * 104729 + 13) % n);
            if (s != t) examined += graph->find_path(graph->id(s), graph->id(t), kSpeed, {}, sim::PathAlgorithm::AStar, first_day).examined;
        }
        std::printf("  %s: %.3f ms a search, %.0f provinces examined\n", first_day == sim::kNoDay ? "distance only" : "with season  ", ms_since(t0) / 1000.0, static_cast<double>(examined) / 1000.0);
    }
    return 0;
}

// E4.3: fixed scenarios on the real climate: what exposure alone costs. Cold and heat only: no hunger,
// no battle, no disease. A comparison for balance, not a reconstruction of any campaign.
int exposure_command(const std::vector<std::string>& args) {
    namespace sim = aeternum::sim;
    namespace world = aeternum::world;
    fs::path root = find_root(fs::current_path());
    for (std::size_t i = 1; i < args.size(); ++i)
        if (args[i] == "--root" && i + 1 < args.size()) root = args[++i];
    std::string error;
    const auto map = world::read_world_map(root / "data/geo/build/world.aegeo", error);
    aeternum::geo::IssueLog log;
    const auto rules = sim::load_military_rules(root / "data/rules/military.json", log);
    if (!map || !rules) {
        std::cerr << "not available: " << error << "\n";
        return 1;
    }
    auto graph = std::make_shared<sim::MovementGraph>(sim::MovementGraph::from_world(*map));
    sim::attach_movement_environment(*graph, root, rules->movement_environment, log);
    if (!graph->time_model()) return 1;
    struct Scenario {
        const char* name;
        sim::Date start;
        std::vector<const char*> route;  // marched at 20 km a day, legs by the rules of the march
        int hold_days;                   // then standing in the last province
        bool sheltered;                  // standing in lands with supply lines
        int supply;                      // thousandths, constant
        int fatigue;                     // thousandths of a point, constant
    };
    const std::vector<Scenario> scenarios{
        {"1812, retreat Moscow-Vilnius, poor supply, tired", {1812, 10, 19}, {"rus_moskva", "rus_kaluga", "rus_smolensk", "blr_vitebsk", "blr_minsk", "ltu_vilniaus"}, 0, false, 200, 60000},
        {"same route and dates, reference climate (year 1400)", {1400, 10, 19}, {"rus_moskva", "rus_kaluga", "rus_smolensk", "blr_vitebsk", "blr_minsk", "ltu_vilniaus"}, 0, false, 200, 60000},
        {"same route and year, fed and fresh", {1812, 10, 19}, {"rus_moskva", "rus_kaluga", "rus_smolensk", "blr_vitebsk", "blr_minsk", "ltu_vilniaus"}, 0, false, 1000, 0},
        {"1708-09, Great Frost, standing abroad in Poltava", {1708, 11, 1}, {"ukr_poltava"}, 150, false, 500, 20000},
        {"1707-08, the winter before, Poltava", {1707, 11, 1}, {"ukr_poltava"}, 150, false, 500, 20000},
        {"central Europe, winter abroad, Bavaria", {1632, 11, 1}, {"deu_bayern"}, 120, false, 500, 10000},
        {"central Europe, winter at home, Bavaria", {1632, 11, 1}, {"deu_bayern"}, 120, true, 1000, 10000},
        {"Alps in January, Torino to Valais by Aosta", {1800, 1, 10}, {"torino", "aosta", "che_valais"}, 0, false, 700, 20000},
        {"Alps in July, the same", {1800, 7, 10}, {"torino", "aosta", "che_valais"}, 0, false, 700, 20000},
        {"Mediterranean summer, Sevilla to Cordoba, then standing", {1500, 6, 15}, {"esp_sevilla", "esp_cordoba"}, 75, false, 1000, 10000},
        {"Lower Iraq, summer abroad, Basra", {1500, 6, 1}, {"irq_al_basrah"}, 90, false, 1000, 0},
        {"Upper Egypt, summer abroad, Aswan", {1500, 6, 1}, {"egy_aswan"}, 90, false, 1000, 0},
        {"Upper Egypt, summer at home, Aswan", {1500, 6, 1}, {"egy_aswan"}, 90, true, 1000, 0},
        {"quick crossing in January, Novgorod to Leningrad", {1500, 1, 5}, {"rus_novgorod", "rus_leningrad"}, 0, false, 1000, 0},
        {"long stay abroad, same region, November to March", {1500, 11, 1}, {"rus_novgorod"}, 150, false, 1000, 0},
        {"long stay at home, same region, November to March", {1500, 11, 1}, {"rus_novgorod"}, 150, true, 1000, 0},
        {"far north, abroad, Sakha, December to February", {1500, 12, 1}, {"rus_sakha_yakutia"}, 90, false, 1000, 0},
    };
    std::printf("Exposure alone, of 100000 men: days, coldest mean minimum, hottest mean maximum, peak cold and heat exposure, %% lost to cold and to heat.\n");
    const sim::LegTimeModel& model = *graph->time_model();
    for (const Scenario& sc : scenarios) {
        sim::ArmyExposure x;
        int men = 100000, cold = 0, heat = 0, low = 1000, high = -1000, peak_cold = 0, peak_heat = 0, days = 0;
        int day = sim::to_serial(sc.start);
        bool missing = false;
        const auto step = [&](int from, int to, bool sheltered) {
            if (sim::from_serial(day).day == 1) x.month_ppm = 0;
            const sim::ThermalDay t = model.thermal_day(from, to, day);
            low = std::min(low, t.low);
            high = std::max(high, t.high);
            const sim::ExposureLoss l = sim::exposure_day(rules->exposure, x, t, sheltered, sc.fatigue, sc.supply, men, true);
            men -= l.cold_men + l.heat_men;
            cold += l.cold_men;
            heat += l.heat_men;
            peak_cold = std::max(peak_cold, x.cold);
            peak_heat = std::max(peak_heat, x.heat);
            ++day;
            ++days;
        };
        for (std::size_t i = 0; i + 1 < sc.route.size(); ++i) {
            int from = graph->index(sc.route[i]);
            const int goal = graph->index(sc.route[i + 1]);
            if (from < 0 || goal < 0) {
                missing = true;
                break;
            }
            // Adjacent or not, by the way the search would take on that day.
            const sim::PathResult way = graph->find_path(sc.route[i], sc.route[i + 1], 20.0, {}, sim::PathAlgorithm::AStar, day);
            for (std::size_t k = 0; way.found && k + 1 < way.provinces.size(); ++k) {
                const int a = graph->index(way.provinces[k]), b = graph->index(way.provinces[k + 1]);
                const int legs = graph->leg_days_from(a, b, 20.0, day);
                for (int d = 0; d < legs; ++d) step(a, b, false);
                from = b;
            }
        }
        const int last = graph->index(sc.route.back());
        if (last < 0) missing = true;
        if (missing) {
            std::printf("  %-55s province not found\n", sc.name);
            continue;
        }
        for (int d = 0; d < sc.hold_days; ++d) step(last, -1, sc.sheltered);
        std::printf("  %-55s %3d days, low %6.1f, high %5.1f, peak %3d / %3d, lost %5.2f %% cold, %5.2f %% heat\n", sc.name, days, low / 10.0, high / 10.0, peak_cold / 1000, peak_heat / 1000, cold / 1000.0, heat / 1000.0);
    }
    return 0;
}

// E4.4: what a regiment costs by place and month, on the real climate at the base prices.
int campaign_command(const std::vector<std::string>& args) {
    namespace sim = aeternum::sim;
    namespace world = aeternum::world;
    fs::path root = find_root(fs::current_path());
    for (std::size_t i = 1; i < args.size(); ++i)
        if (args[i] == "--root" && i + 1 < args.size()) root = args[++i];
    std::string error;
    const auto map = world::read_world_map(root / "data/geo/build/world.aegeo", error);
    aeternum::geo::IssueLog log;
    const auto rules = sim::load_military_rules(root / "data/rules/military.json", log);
    if (!map || !rules) return 1;
    auto graph = std::make_shared<sim::MovementGraph>(sim::MovementGraph::from_world(*map));
    sim::attach_movement_environment(*graph, root, rules->movement_environment, log);
    if (!graph->time_model()) return 1;
    const sim::CampaignPrices prices{rules->campaign.price_grain, rules->campaign.price_wood, rules->campaign.price_cloth};
    std::printf("10000 men, of whom 2000 cavalry (pay 6.4 a month without commanders), standing in the field, reference climate. Campaign cost in d.c. a month: total (fuel clothing fodder water logistics)\n");
    for (const char* id : {"swe_vastmanland", "rus_novgorod", "rus_moskva", "deu_bayern", "torino", "aosta", "esp_sevilla", "egy_aswan", "irq_al_basrah", "ind_assam", "bra_para", "rus_sakha_yakutia"}) {
        const int v = graph->index(id);
        if (v < 0) continue;
        std::printf("  %-20s", id);
        for (const int month : {1, 4, 7, 10}) {
            const int day = sim::to_serial({1400, month, 15});
            const sim::ThermalDay t = graph->time_model()->thermal_day(v, -1, day);
            const sim::CampaignNeeds n = sim::campaign_needs(rules->campaign, rules->exposure, t, graph->time_model()->harshness_permille(v, day), 10000, 2000 * rules->campaign.fodder_per_1000.at("cavalry") / 1000, false, 1000);
            const sim::CampaignCosts c = sim::campaign_costs(rules->campaign, n, prices);
            std::printf(" | m%-2d %5.2f (%.2f %.2f %.2f %.2f %.2f)", month, static_cast<double>(c.total()) / 1000, static_cast<double>(c.fuel) / 1000, static_cast<double>(c.clothing) / 1000, static_cast<double>(c.fodder) / 1000, static_cast<double>(c.water) / 1000, static_cast<double>(c.logistics) / 1000);
        }
        std::printf("\n");
    }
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

// Phase 4.5: checks a scenario before any game starts from it: manifest, modules, references, provenance.
// Exit 0 valid (warnings allowed), 1 blocked, 2 usage.
int scenario_command(const std::vector<std::string>& args) {
    namespace sim = aeternum::sim;
    namespace w = aeternum::world;
    if (args.size() < 2) {
        std::cerr << "usage: aeternum_sim scenario ID [--all]\n";
        return 2;
    }
    const fs::path root = find_root(fs::current_path());
    const bool all = std::find(args.begin(), args.end(), "--all") != args.end();
    w::ScenarioReport report;
    const auto t0 = std::chrono::steady_clock::now();
    auto scenario = w::load_scenario(root, args[1], report);
    std::string map_error;
    const auto map = w::read_world_map(root / "data/geo/build/world.aegeo", map_error);
    const sim::EngineRules rules = sim::load_engine_rules(root);
    if (scenario && map) {
        const std::vector<std::string> units = sim::unit_type_ids(rules);
        w::validate_scenario(*scenario, *map, report, units.empty() ? nullptr : &units);
    }
    if (!map) report.error("scenario.map", "mappa non letta: " + map_error);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    static constexpr const char* kSeverity[] = {"ERRORE", "avviso", "info"};
    for (const w::ScenarioFinding& f : report.findings)
        if (all || f.severity != w::ScenarioSeverity::Info || f.code == "scenario.provenance") std::cout << kSeverity[static_cast<int>(f.severity)] << " " << f.code << ": " << f.message << "\n";
    if (scenario)
        std::cout << "scenario " << scenario->manifest.id << " (schema " << scenario->manifest.schema << ", dati v" << scenario->manifest.data_version << ", " << scenario->manifest.start_date
                  << "): " << scenario->world.nations.size() << " Stati, " << scenario->world.provinces.size() << " province, " << scenario->world.relations.size() << " relazioni; contenuto "
                  << scenario->content_sha256.substr(0, 12) << "\n";
    std::cout << report.count(w::ScenarioSeverity::Error) << " errori, " << report.count(w::ScenarioSeverity::Warning) << " avvisi, " << report.count(w::ScenarioSeverity::Info)
              << " informazioni (" << static_cast<int>(ms) << " ms)\n";
    return report.blocked() ? 1 : 0;
}

int main(int argc, char** argv) {
    namespace sim = aeternum::sim;
    std::vector<std::string> args(argv + 1, argv + argc);
    if (!args.empty() && args[0] == "economy") return economy_command(args);
    if (!args.empty() && args[0] == "paths") return paths_command(args);
    if (!args.empty() && args[0] == "movement") return movement_command(args);
    if (!args.empty() && args[0] == "exposure") return exposure_command(args);
    if (!args.empty() && args[0] == "campaign") return campaign_command(args);
    if (!args.empty() && args[0] == "scenario") return scenario_command(args);
    if (!args.empty() && args[0] == "lab") return sim::lab_command(args, find_root(fs::current_path()));
    bool distance_only = false, without_fatigue = false, without_exposure = false, without_campaign = false;
    if (args.empty() || args[0] != "run") {
        std::cout << "usage: aeternum_sim run [--root DIR] [--campaign ID] [--seed N] [--days N | --until YYYY-MM-DD] [--log]\n"
                     "                        [--report FILE.json [--report-every MONTHS] [--report-tags A,B]] [--check] [--roundtrip-at DAYS FILE]\n"
                     "                        [--military-report FILE.json]\n"
                     "       aeternum_sim lab --out DIR [--seed N] [--until YYYY-MM-DD] [--label NAME] [--checkpoint-years N] [--resume]\n"
                     "       aeternum_sim scenario ID [--all]\n"
                     "       aeternum_sim economy [--root DIR] [--campaign ID] [--months N] [--tags A,B] [--out DIR] [--label NAME]\n";
        return args.size() == 1 && args[0] == "--help" ? 0 : 2;
    }
    fs::path root = find_root(fs::current_path());
    std::string campaign_id = "world_1444";
    std::uint64_t seed = 1444;
    int days = 365;
    std::optional<sim::Date> until;
    bool log = false;
    fs::path report_file;
    sim::MoneyReportOptions report_options;
    bool check = false;
    int roundtrip_at = -1;
    fs::path roundtrip_file;
    fs::path military_file;
    fs::path campaign_report_file;  // E4.4.1
    fs::path war_report_file;       // E4.5.1
    fs::path logistics_report_file, logistics_graph_file;  // E4.5.2
    bool logistics_snapshots = false;
    bool campaign_no_bills = false, campaign_no_season_ai = false, without_war = false, without_e451 = false, without_e452 = false;
    for (std::size_t i = 1; i < args.size(); ++i) {
        auto value = [&]() -> std::string { return i + 1 < args.size() ? args[++i] : std::string{}; };
        if (args[i] == "--root") root = value();
        else if (args[i] == "--check") check = true;
        else if (args[i] == "--distance-only") distance_only = true;  // E4.1: to compare a campaign with the march before the environment
        else if (args[i] == "--without-fatigue") without_fatigue = true;  // to compare the stages of E4 on the same seed
        else if (args[i] == "--without-exposure") without_exposure = true;
        else if (args[i] == "--without-campaign") without_campaign = true;
        else if (args[i] == "--campaign-no-bills") campaign_no_bills = true;  // E4.4.1: to separate the causes of a difference
        else if (args[i] == "--campaign-no-season-ai") campaign_no_season_ai = true;
        else if (args[i] == "--campaign-report") campaign_report_file = value();
        else if (args[i] == "--war-report") war_report_file = value();
        else if (args[i] == "--logistics-report") logistics_report_file = value();  // E4.5.2
        else if (args[i] == "--logistics-snapshots") logistics_snapshots = true;
        else if (args[i] == "--logistics-graph") logistics_graph_file = value();
        else if (args[i] == "--without-war") without_war = true;  // E4.5: the wars of E4.4.1, to compare on the same seed
        else if (args[i] == "--without-e451") without_e451 = true;  // E4.5.1: the wars of E4.5, likewise
        else if (args[i] == "--without-e452") without_e452 = true;  // E4.5.2: the logistics of E4.5.1, likewise
        else if (args[i] == "--roundtrip-at") {
            roundtrip_at = std::stoi(value());
            roundtrip_file = value();
        }
        else if (args[i] == "--campaign") campaign_id = value();
        else if (args[i] == "--military-report") military_file = value();
        else if (args[i] == "--report") report_file = value();
        else if (args[i] == "--report-every") report_options.every_months = std::stoi(value());
        else if (args[i] == "--report-tags") {
            std::string text = value(), tag;
            for (char ch : text + ",") {
                if (ch != ',') tag += ch;
                else if (!tag.empty()) report_options.monthly_tags.push_back(std::exchange(tag, {}));
            }
        }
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
    if (roundtrip_at >= 0 && (!report_file.empty() || roundtrip_file.empty())) {
        // The money report's traces are not saved: across a reload it could not reconcile.
        std::cerr << "--roundtrip-at DAYS FILE needs a file and does not go with --report\n";
        return 2;
    }
    // Phase 4.5: the scenario as the game reads it (world/scenario.hpp): manifest, modules, then its references below.
    aeternum::world::ScenarioReport scenario_report;
    auto scenario = aeternum::world::load_scenario(root, campaign_id, scenario_report);
    if (!scenario) {
        for (const auto& f : scenario_report.findings) std::cerr << f.message << "\n";
        return 1;
    }
    // The engine as the game builds it (sim/engine.hpp), with the comparisons asked for. Nothing essential may be missing:
    // a campaign without a map or without rules would run and mean nothing.
    sim::EngineRules engine = sim::load_engine_rules(root, [&](sim::MilitaryRules& m) {
        if (without_fatigue) m.fatigue.enabled = false;
        if (without_exposure) m.exposure.enabled = false;
        if (without_campaign) m.campaign.enabled = false;
        if (campaign_no_bills) m.campaign.charge_accounts = false;
        if (campaign_no_season_ai) m.campaign.season_ai = false;
        // The comparisons with the earlier stages reach back past E4.5.
        if (without_war || without_campaign || without_fatigue || without_exposure || distance_only) m.war.enabled = false;
        if (without_e451) m.war.consolidated = false;
        if (without_e452) m.war.refined = false;
    });
    std::string map_error;
    const auto map = aeternum::world::read_world_map(root / "data/geo/build/world.aegeo", map_error);
    std::shared_ptr<sim::MovementGraph> graph;
    if (map) graph = sim::build_engine_graph(*map, root, engine, distance_only);
    std::vector<sim::EngineIssue> missing = sim::missing_for_simulation(engine, map ? &*map : nullptr, graph.get());
    if (map) {
        const std::vector<std::string> units = sim::unit_type_ids(engine);
        aeternum::world::validate_scenario(*scenario, *map, scenario_report, units.empty() ? nullptr : &units);
    }
    for (const auto& f : scenario_report.findings)
        if (f.severity == aeternum::world::ScenarioSeverity::Error) missing.push_back({"scenario", "data/campaigns/" + campaign_id + "/scenario.json", f.message, true});
    for (const sim::EngineIssue& i : engine.issues)
        if (!i.required) std::cerr << "warning: " << i.component << ": " << i.message << "\n";
    if (!missing.empty()) {
        for (const sim::EngineIssue& i : missing) std::cerr << "error: " << i.component << " (" << i.file << "): " << i.message << "\n";
        return 3;
    }
    if (graph) std::cerr << "movement: " << (graph->time_model() ? "geography and season" : "distance only") << "\n";
    auto& rules = engine.economy;
    auto& mrules = engine.military;
    sim::Setup setup;
    setup.scenario = campaign_id;
    setup.seed = seed;
    if (engine.time) setup.end = engine.time->end_date;
    sim::ScenarioStart started;
    std::string start_error;
    auto built = sim::start_scenario(*scenario, setup, engine, &*map, graph, start_error, &started);
    if (!built) {
        std::cerr << "error: scenario: " << start_error << "\n";
        return 1;
    }
    sim::Simulation& s = *built;
    const sim::DataEvents events = started.events;
    if (started.installed.regiments_raised > 0) std::cerr << "starting armies: " << started.installed.regiments_raised << " regiments raised\n";
    if (until) days = sim::to_serial(*until) - s.state().today;
    const auto t0 = std::chrono::steady_clock::now();
    std::optional<sim::MoneyReport> report;
    if (!report_file.empty()) report.emplace(s.state(), report_options);
    std::optional<sim::InvariantMonitor> monitor;
    if (check) monitor.emplace(s.state());
    if (!campaign_report_file.empty()) s.state().campaign_diagnostics = std::make_shared<sim::CampaignDiagnostics>();
    if (!war_report_file.empty()) s.state().war_stats = std::make_shared<sim::WarStats>();
    if (!logistics_report_file.empty()) s.state().logistics_stats = std::make_shared<sim::LogisticsStats>();
    if (!logistics_graph_file.empty() && mrules && map) {
        const sim::MovementGraph plain = sim::MovementGraph::from_world(*map);
        if (!logistics_graph_file.parent_path().empty()) fs::create_directories(logistics_graph_file.parent_path());
        std::ofstream(logistics_graph_file, std::ios::binary) << sim::logistics_graph_json(s.state(), plain, *mrules);
    }
    std::optional<sim::MilitaryReport> military_report;
    std::optional<sim::MovementGraph> report_graph;  // P1.2.8: to describe the armies with no way home
    if (!military_file.empty() && mrules && map) {
        report_graph.emplace(sim::MovementGraph::from_world(*map));
        military_report.emplace(s, *mrules, rules ? &*rules : nullptr, &*report_graph);
    }
    int done = 0;
    if (!report && !monitor && !military_report && !s.state().war_stats && !s.state().logistics_stats && roundtrip_at < 0) {
        done = s.advance(days);
    } else {
        // One day at a time, so the report and the checks see every first of the month after its systems.
        while (done < days && !s.finished()) {
            done += s.advance(1);
            if (s.state().war_stats) s.state().war_stats->observe(s.state());
            if (s.state().logistics_stats && mrules) {
                s.state().logistics_stats->observe(s.state(), *mrules);
                if (logistics_snapshots && s.state().date().month == 2 && s.state().date().day == 1) s.state().logistics_stats->snapshot(s.state());
            }
            if (report) report->observe(s.state());
            if (military_report) military_report->observe(s);
            if (monitor)
                for (const std::string& v : monitor->observe(s.state()))
                    std::cerr << "invariant " << sim::format_iso(s.state().date()) << ": " << v << "\n";
            if (done == roundtrip_at) {
                // P0.3.5: the campaign saved, loaded and resumed as the game does it.
                std::string error;
                if (!roundtrip_file.parent_path().empty()) fs::create_directories(roundtrip_file.parent_path());
                if (!sim::write_save(s, {}, roundtrip_file, error)) {
                    std::cerr << "roundtrip: save failed: " << error << "\n";
                    return 4;
                }
                std::vector<std::string> warnings;
                auto loaded = sim::load_save(roundtrip_file, root, error, warnings);
                if (!loaded || !sim::complete_load(*loaded, engine, &*map, graph, error)) {  // phase 4.1: as the game loads
                    std::cerr << "roundtrip: load failed: " << error << "\n";
                    return 4;
                }
                for (const std::string& w : warnings) std::cerr << "roundtrip warning: " << w << "\n";
                const std::uint64_t before = s.checksum();
                s = std::move(*loaded);
                std::printf("roundtrip at day %d (%s): saved and reloaded, checksum %016llx before, %016llx after\n", done, sim::format_iso(s.state().date()).c_str(),
                            static_cast<unsigned long long>(before), static_cast<unsigned long long>(s.checksum()));
            }
        }
        if (report) report->finish(s.state());
        if (military_report) military_report->finish(s);
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    if (monitor)
        std::printf("invariants: %d months checked, %d violations\n", monitor->months_checked(), monitor->violations());
    if (report) {
        if (!report_file.parent_path().empty()) fs::create_directories(report_file.parent_path());
        std::ofstream(report_file, std::ios::binary) << report->json();
        fs::path md = report_file;
        md.replace_extension(".md");
        std::ofstream(md, std::ios::binary) << report->markdown("Flussi di denaro: " + campaign_id + ", seed " + std::to_string(seed));
        std::printf("money report: %zu rows, %s; wrote %s and .md\n", report->rows().size() + report->monthly().size(),
                    report->reconciled() ? "every treasury reconciled with its causes" : "SOME TREASURIES NOT RECONCILED", report_file.generic_string().c_str());
    }
    if (!campaign_report_file.empty()) {
        sim::finish_campaign_diagnostics(s.state());
        if (!campaign_report_file.parent_path().empty()) fs::create_directories(campaign_report_file.parent_path());
        std::ofstream(campaign_report_file, std::ios::binary) << s.state().campaign_diagnostics->to_json();
    }
    if (!logistics_report_file.empty() && s.state().logistics_stats) {
        if (!logistics_report_file.parent_path().empty()) fs::create_directories(logistics_report_file.parent_path());
        std::ofstream(logistics_report_file, std::ios::binary) << s.state().logistics_stats->to_json(s.state());
    }
    if (!war_report_file.empty() && s.state().war_stats) {
        if (!war_report_file.parent_path().empty()) fs::create_directories(war_report_file.parent_path());
        std::ofstream(war_report_file, std::ios::binary) << s.state().war_stats->to_json(s.state());
    }
    if (military_report) {
        if (!military_file.parent_path().empty()) fs::create_directories(military_file.parent_path());
        std::ofstream(military_file, std::ios::binary) << military_report->json();
        std::printf("%swrote %s\n", military_report->summary().c_str(), military_file.generic_string().c_str());
    }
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
    {
        // E4.2: the fatigue of the armies at the end of the run, and how often the AI halted for it.
        std::vector<int> levels;
        for (const auto& [id, a] : s.state().armies) levels.push_back(a.fatigue.level);
        std::sort(levels.begin(), levels.end());
        long long sum = 0;
        for (const int l : levels) sum += l;
        const auto diagnostic = [&](const char* key) {
            const auto it = s.state().ai_diagnostics.find(key);
            return it == s.state().ai_diagnostics.end() ? 0LL : static_cast<long long>(it->second);
        };
        if (!levels.empty())
            std::printf("fatigue: %zu armies, mean %.1f, median %.1f, largest %.1f points; AI halts %lld, army-months held back %lld\n", levels.size(), static_cast<double>(sum) / static_cast<double>(levels.size()) / 1000.0, levels[levels.size() / 2] / 1000.0, levels.back() / 1000.0,
                        diagnostic("army_halts_for_fatigue"), diagnostic("war_army_months:fatigue_high"));
        // E4.3: men lost in the whole run, by cause.
        std::int64_t battle = 0, supply = 0, cold = 0, heat = 0;
        for (const auto& [tag, l] : s.state().losses_by_cause) {
            battle += l.battle;
            supply += l.supply;
            cold += l.cold;
            heat += l.heat;
        }
        int men = 0;
        for (const auto& [id, a] : s.state().armies) men += a.men();
        std::printf("losses by cause: battle %lld, supply %lld, cold %lld, heat %lld; men under arms at the end %d\n", static_cast<long long>(battle), static_cast<long long>(supply), static_cast<long long>(cold), static_cast<long long>(heat), men);
        // E4.4: what the campaigns cost at the last close, what the AI chose, and who is in trouble.
        sim::Money pay = 0, campaign_bill = 0, income_all = 0;
        int in_debt = 0, bankrupt = 0, quarters = 0, states = 0;
        for (const auto& [tag, c] : s.state().countries) {
            ++states;
            pay += c.last_month.military;
            campaign_bill += c.last_month.campaign;
            income_all += c.last_month.income();
            in_debt += c.loans.empty() ? 0 : 1;
            bankrupt += c.bankruptcies > 0 ? 1 : 0;
        }
        for (const auto& [id, a] : s.state().armies) quarters += a.campaign.quarters ? 1 : 0;
        std::printf("campaign: last month pay %.1f, campaign %.1f, income %.1f (d.c.); states %d, with loans %d, ever bankrupt %d; armies in quarters %d\n", static_cast<double>(pay) / 1000, static_cast<double>(campaign_bill) / 1000, static_cast<double>(income_all) / 1000, states, in_debt, bankrupt, quarters);
        sim::CampaignCosts paid;
        for (const auto& [tag, c] : s.state().campaign_paid) paid.add(c);
        std::printf("campaign paid: fodder %.1f, fuel %.1f, clothing %.1f, water %.1f, logistics %.1f, lodging %.1f, preparation %.1f\n", static_cast<double>(paid.fodder) / 1000, static_cast<double>(paid.fuel) / 1000, static_cast<double>(paid.clothing) / 1000, static_cast<double>(paid.water) / 1000, static_cast<double>(paid.logistics) / 1000, static_cast<double>(paid.lodging) / 1000, static_cast<double>(paid.preparation) / 1000);
        std::string war_choices;
        for (const auto& [key, value] : s.state().ai_diagnostics)
            if (key.rfind("war:", 0) == 0 || key.rfind("crown:", 0) == 0 || key.rfind("throne:", 0) == 0 || key.rfind("siege_ai:", 0) == 0 || key.rfind("independence:", 0) == 0) war_choices += " " + key + "=" + std::to_string(value);
        int devastated = 0, ceded = static_cast<int>(s.state().ceded_from.size());
        for (const auto& [id, c] : s.state().cities) devastated += c.integrity < 1000 ? 1 : 0;
        std::printf("war:%s; provinces ceded %d, cities hurt %d, prisoners %zu, reparations under way %zu\n", war_choices.c_str(), ceded, devastated, s.state().prisoners.size(), s.state().reparations.size());
        std::string choices;
        for (const auto& [key, value] : s.state().ai_diagnostics)
            if (key.rfind("season:", 0) == 0) choices += " " + key.substr(7) + "=" + std::to_string(value);
        std::printf("season choices:%s\n", choices.c_str());
        // ED-3.8: the goals of the states now, how often they changed, and the decisions they motivated.
        std::map<std::string, int> goals;
        int changes = 0;
        for (const auto& [tag, p] : s.state().strategies) {
            ++goals[p.goal];
            changes += p.changes;
        }
        std::string goal_text, motivated;
        for (const auto& [g, n] : goals) goal_text += " " + g + "=" + std::to_string(n);
        for (const auto& [key, value] : s.state().ai_diagnostics)
            if (key.rfind("strategy:", 0) == 0 || key.rfind("war_gate:goal", 0) == 0 || key.rfind("war_gate:remembered", 0) == 0 || key.rfind("war_gate:declared_for", 0) == 0 ||
                key.rfind("treaty_ai:alliance_broken", 0) == 0 || key.rfind("rebellion:ai_", 0) == 0)
                motivated += " " + key + "=" + std::to_string(value);
        std::printf("strategy: plans %zu, goals now%s; goal changes %d;%s\n", s.state().strategies.size(), goal_text.c_str(), changes, motivated.c_str());
        // ED-3.8: what the chronicle recorded, by kind (the phenomena of the campaign; all organic in a run).
        std::map<std::string, int> kinds;
        for (const sim::ChronicleEvent& e : s.state().chronicle.events)
            if (e.provenance != "scenario") ++kinds[e.kind];
        std::string kind_text;
        for (const char* k : {"war_declared", "war_joined", "war_ended", "peace_signed", "alliance_signed", "alliance_terminated", "alliance_annulled", "guarantee_signed", "military_access_signed",
                              "non_aggression_signed", "trade_exemption_signed", "violation", "recognition_refused", "recognition_revoked", "cession", "annexation", "independence", "secession",
                              "state_founded", "state_dissolved", "restoration", "unification", "regime", "succession", "dynasty_extinct", "insurrection", "civil_war", "government_victory",
                              "rebel_victory", "compromise"})
            if (const auto it = kinds.find(k); it != kinds.end()) kind_text += " " + std::string(k) + "=" + std::to_string(it->second);
        std::printf("chronicle: %zu events;%s\n", s.state().chronicle.events.size(), kind_text.c_str());
    }
    std::printf("checksum %016llx, %.1f ms (%.3f ms per day)\n", static_cast<unsigned long long>(s.checksum()), ms, done > 0 ? ms / done : 0.0);
    return monitor && monitor->violations() > 0 ? 5 : 0;
}

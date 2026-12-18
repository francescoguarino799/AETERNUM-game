// Armies and their movement (docs/military.md): the land graph built from the
// real adjacencies, shortest paths with Boost Graph (A* and Dijkstra) checked
// against an independent brute force, access rules, orders that take time,
// pause and stepping, invalidation, saves, and the cost of the regiments.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <set>

#include "geo/geometry.hpp"
#include "sim/clock.hpp"
#include "sim/economy.hpp"
#include "sim/military.hpp"
#include "sim/movement_graph.hpp"
#include "sim/save.hpp"
#include "test_support.hpp"
#include "world/world_map_io.hpp"

using namespace aeternum;

namespace {

// One degree of a great circle in km: with this speed a link costs ceil(its degrees) days.
const double kDegreeKm = geo::kEarthRadiusKm * std::numbers::pi / 180.0;

sim::EconomyRules economy_rules() {
    geo::IssueLog log;
    auto r = sim::load_economy_rules(test::source_dir() / "data/rules/economy.json", log);
    EXPECT_TRUE(r.has_value());
    return r ? *r : sim::EconomyRules{};
}

sim::MilitaryRules military_rules() {
    geo::IssueLog log;
    auto r = sim::load_military_rules(test::source_dir() / "data/rules/military.json", log);
    EXPECT_TRUE(r.has_value());
    return r ? *r : sim::MilitaryRules{};
}

// Minimum cost of every vertex from `from` by Bellman-Ford, written here
// independently of Boost, over the same days-per-link rule.
std::vector<int> brute_force_days(const sim::MovementGraph& g, int from, double speed, const std::set<int>& blocked = {}) {
    const int n = static_cast<int>(g.vertex_count());
    std::vector<int> d(static_cast<std::size_t>(n), std::numeric_limits<int>::max());
    d[static_cast<std::size_t>(from)] = 0;
    for (int round = 0; round < n; ++round) {
        bool changed = false;
        for (int u = 0; u < n; ++u) {
            if (d[static_cast<std::size_t>(u)] == std::numeric_limits<int>::max()) continue;
            for (const int v : g.neighbours(u)) {
                if (blocked.count(v)) continue;
                const int nd = d[static_cast<std::size_t>(u)] + g.leg_days(u, v, speed);
                if (nd < d[static_cast<std::size_t>(v)]) {
                    d[static_cast<std::size_t>(v)] = nd;
                    changed = true;
                }
            }
        }
        if (!changed) break;
    }
    return d;
}

// A path is valid when it starts and ends right, every step is a link and its
// cost is the sum of its legs.
void expect_valid(const sim::MovementGraph& g, const sim::PathResult& r, const std::string& from, const std::string& to, double speed) {
    ASSERT_TRUE(r.found) << r.reason;
    ASSERT_FALSE(r.provinces.empty());
    EXPECT_EQ(r.provinces.front(), from);
    EXPECT_EQ(r.provinces.back(), to);
    int days = 0;
    for (std::size_t i = 1; i < r.provinces.size(); ++i) {
        const int leg = g.leg_days(g.index(r.provinces[i - 1]), g.index(r.provinces[i]), speed);
        ASSERT_GT(leg, 0) << r.provinces[i - 1] << " -> " << r.provinces[i] << " is not a land link";
        days += leg;
    }
    EXPECT_EQ(days, r.days);
}

// A 4x4 grid on the equator, 0.6 degrees apart (1 day per link at 1 degree a
// day), with a few diagonals and a gap.
sim::MovementGraph grid() {
    std::vector<std::string> ids;
    std::vector<geo::LonLat> points;
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x) {
            ids.push_back("g" + std::to_string(x) + std::to_string(y));
            points.push_back({x * 0.6, y * 0.6});
        }
    std::vector<std::pair<std::uint32_t, std::uint32_t>> links;
    auto at = [](int x, int y) { return static_cast<std::uint32_t>(y * 4 + x); };
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x) {
            if (x + 1 < 4 && !(y == 1 && x == 1)) links.emplace_back(at(x, y), at(x + 1, y));
            if (y + 1 < 4) links.emplace_back(at(x, y), at(x, y + 1));
            if (x + 1 < 4 && y + 1 < 4 && (x + y) % 2 == 0) links.emplace_back(at(x, y), at(x + 1, y + 1));
        }
    return sim::MovementGraph::from_parts(ids, points, links);
}

// A small campaign whose province ids match a line graph a-b-c-d-e, with a
// side road b-x-d and an island i.
struct Line {
    sim::MovementGraph graph;
    world::Campaign campaign;
};
Line line() {
    Line l;
    l.graph = sim::MovementGraph::from_parts({"a", "b", "c", "d", "e", "x", "i"},
                                             {{0, 0}, {0.5, 0}, {1.0, 0}, {1.5, 0}, {2.0, 0}, {1.0, 0.9}, {5, 5}},
                                             {{0, 1}, {1, 2}, {2, 3}, {3, 4}, {1, 5}, {5, 3}});
    l.campaign.start_date = "1444-01-01";
    world::Nation a;
    a.tag = "AAA";
    a.name = "Alfa";
    a.capital = "a";
    world::Nation b;
    b.tag = "BBB";
    b.name = "Beta";
    l.campaign.nations = {a, b};
    for (const char* id : {"a", "b", "c", "d", "e", "x", "i"}) l.campaign.provinces[id].owner = "AAA";
    return l;
}

sim::Simulation line_sim(const Line& l, double& speed_out) {
    sim::Setup setup;
    setup.scenario = "test";
    setup.player = "AAA";
    sim::Simulation s(world::Campaign(l.campaign), setup);
    speed_out = kDegreeKm;
    return s;
}

std::optional<world::WorldMap> real_map(std::string& error) {
    return world::read_world_map(test::source_dir() / "data/geo/build/world.aegeo", error);
}

}  // namespace

TEST(MovementGraph, BuiltFromTheRealLandAdjacencies) {
    std::string error;
    const auto map = real_map(error);
    if (!map) GTEST_SKIP() << "real data not imported: " << error;
    const sim::MovementGraph g = sim::MovementGraph::from_world(*map);
    EXPECT_EQ(g.vertex_count(), map->provinces.size()) << "every land province is a vertex";
    std::set<std::pair<std::uint32_t, std::uint32_t>> pairs;
    std::size_t isolated = 0;
    for (std::uint32_t i = 0; i < map->provinces.size(); ++i) {
        isolated += map->provinces[i].neighbors.empty() ? 1 : 0;
        for (const std::uint32_t n : map->provinces[i].neighbors) pairs.insert({std::min(i, n), std::max(i, n)});
    }
    EXPECT_EQ(g.edge_count(), pairs.size()) << "one link per pair of provinces sharing a land border, from the map";
    for (const auto& [a, b] : pairs) ASSERT_GT(g.link_km(static_cast<int>(a), static_cast<int>(b)), 0);
    for (const world::SeaZoneRecord& z : map->sea_zones) EXPECT_EQ(g.index(z.id), -1) << "sea zones are not land vertices";
    EXPECT_GT(isolated, 0u) << "islands without a land border exist and stay unlinked";
}

TEST(MovementGraph, ShortestPathsOnAnArtificialGraphMatchBruteForce) {
    const sim::MovementGraph g = grid();
    const double speed = kDegreeKm;
    for (int s = 0; s < static_cast<int>(g.vertex_count()); ++s) {
        const auto truth = brute_force_days(g, s, speed);
        for (int t = 0; t < static_cast<int>(g.vertex_count()); ++t) {
            for (const auto alg : {sim::PathAlgorithm::AStar, sim::PathAlgorithm::Dijkstra}) {
                const sim::PathResult r = g.find_path(g.id(s), g.id(t), speed, {}, alg);
                expect_valid(g, r, g.id(s), g.id(t), speed);
                EXPECT_EQ(r.days, truth[static_cast<std::size_t>(t)]) << g.id(s) << " -> " << g.id(t) << ": not the minimum";
            }
        }
    }
}

TEST(MovementGraph, TimeNotDistanceIsMinimised) {
    // S-X-G is straight (2.02 degrees, two legs of 1.01 = 2 + 2 days); S-a-b-G is
    // a detour of three legs of 0.99 (2.97 degrees, 1 + 1 + 1 days).
    const double y = std::sqrt(0.99 * 0.99 - 0.515 * 0.515);
    const sim::MovementGraph g =
        sim::MovementGraph::from_parts({"S", "X", "G", "a", "b"}, {{0, 0}, {1.01, 0}, {2.02, 0}, {0.515, y}, {1.505, y}}, {{0, 1}, {1, 2}, {0, 3}, {3, 4}, {4, 2}});
    ASSERT_EQ(g.leg_days(0, 1, kDegreeKm), 2);
    ASSERT_EQ(g.leg_days(0, 3, kDegreeKm), 1);
    const sim::PathResult r = g.find_path("S", "G", kDegreeKm, {});
    expect_valid(g, r, "S", "G", kDegreeKm);
    EXPECT_EQ(r.days, 3);
    EXPECT_EQ(r.provinces, (std::vector<std::string>{"S", "a", "b", "G"})) << "the longer road is faster";
}

TEST(MovementGraph, EdgeCasesAndReasons) {
    const Line l = line();
    const sim::MovementGraph& g = l.graph;
    const double speed = kDegreeKm;
    const sim::PathResult same = g.find_path("c", "c", speed, {});
    EXPECT_TRUE(same.found);
    EXPECT_EQ(same.provinces, std::vector<std::string>{"c"});
    EXPECT_EQ(same.days, 0);
    EXPECT_FALSE(g.find_path("c", "nowhere", speed, {}).found);
    EXPECT_NE(g.find_path("c", "nowhere", speed, {}).reason.find("non è una provincia di terra"), std::string::npos);
    EXPECT_NE(g.find_path("nowhere", "c", speed, {}).reason.find("partenza"), std::string::npos);
    // An island: no land link at all.
    const sim::PathResult island = g.find_path("a", "i", speed, {});
    EXPECT_FALSE(island.found);
    EXPECT_NE(island.reason.find("solo per mare"), std::string::npos);
    // A forbidden destination, and a blocked passage (c and x closed: no way to d).
    const int c = g.index("c"), x = g.index("x"), e = g.index("e");
    EXPECT_NE(g.find_path("a", "e", speed, [&](int v) { return v != e; }).reason.find("non è accessibile"), std::string::npos);
    const sim::PathResult blocked = g.find_path("a", "e", speed, [&](int v) { return v != c && v != x; });
    std::string shown;
    for (const std::string& p : blocked.provinces) shown += p + " ";
    EXPECT_FALSE(blocked.found) << "path found: " << shown;
    EXPECT_NE(blocked.reason.find("territori non accessibili"), std::string::npos);
    // With only c closed, the side road through x is taken.
    const sim::PathResult detour = g.find_path("a", "e", speed, [&](int v) { return v != c; });
    expect_valid(g, detour, "a", "e", speed);
    EXPECT_NE(std::find(detour.provinces.begin(), detour.provinces.end(), "x"), detour.provinces.end());
    EXPECT_EQ(detour.days, brute_force_days(g, g.index("a"), speed, {c})[static_cast<std::size_t>(e)]);
}

TEST(MovementGraph, DuplicateLinksCountOnceAndResultsAreDeterministic) {
    const sim::MovementGraph g = sim::MovementGraph::from_parts({"a", "b", "c"}, {{0, 0}, {1, 0}, {2, 0}}, {{0, 1}, {1, 0}, {0, 1}, {1, 2}, {2, 2}});
    EXPECT_EQ(g.edge_count(), 2u) << "a pair sharing several borders is one link; no self loop";
    const sim::MovementGraph g2 = grid();
    const sim::PathResult first = g2.find_path("g00", "g33", kDegreeKm, {});
    for (int i = 0; i < 5; ++i) EXPECT_EQ(g2.find_path("g00", "g33", kDegreeKm, {}).provinces, first.provinces);
    EXPECT_EQ(grid().find_path("g00", "g33", kDegreeKm, {}).provinces, first.provinces) << "the same graph built again gives the same path";
}

TEST(MovementGraph, RealProvincesAStarAgreesWithDijkstraAndBruteForce) {
    std::string error;
    const auto map = real_map(error);
    if (!map) GTEST_SKIP() << "real data not imported: " << error;
    const sim::MovementGraph g = sim::MovementGraph::from_world(*map);
    const double speed = military_rules().km_per_day;
    // Deterministic sample of pairs: every 97th province against every 131st.
    const int n = static_cast<int>(g.vertex_count());
    int checked = 0, found = 0;
    std::size_t astar_examined = 0, dijkstra_examined = 0;
    for (int s = 0; s < n; s += 97) {
        const auto truth = brute_force_days(g, s, speed);
        for (int t = 5; t < n; t += 131) {
            const sim::PathResult a = g.find_path(g.id(s), g.id(t), speed, {}, sim::PathAlgorithm::AStar);
            const sim::PathResult d = g.find_path(g.id(s), g.id(t), speed, {}, sim::PathAlgorithm::Dijkstra);
            ++checked;
            ASSERT_EQ(a.found, d.found) << g.id(s) << " -> " << g.id(t);
            ASSERT_EQ(a.found, truth[static_cast<std::size_t>(t)] != std::numeric_limits<int>::max());
            if (!a.found) continue;
            ++found;
            expect_valid(g, a, g.id(s), g.id(t), speed);
            EXPECT_EQ(a.days, truth[static_cast<std::size_t>(t)]) << g.id(s) << " -> " << g.id(t);
            EXPECT_EQ(d.days, a.days);
            astar_examined += a.examined;
            dijkstra_examined += d.examined;
        }
    }
    EXPECT_GT(checked, 400);
    EXPECT_GT(found, 100);
    EXPECT_LT(astar_examined, dijkstra_examined) << "the heuristic saves work on the real map";
}

TEST(Military, AnOrderTakesTimeAndPauseStopsTheMarch) {
    const auto er = economy_rules();
    auto mr = military_rules();
    const Line l = line();
    double speed = 0;
    auto s = line_sim(l, speed);
    for (sim::UnitType& u : mr.units) u.km_per_day = speed;  // 1 degree a day: every link here is one day
    auto graph = std::make_shared<sim::MovementGraph>(sim::MovementGraph::from_parts(
        {"a", "b", "c", "d", "e", "x", "i"}, {{0, 0}, {0.5, 0}, {1.0, 0}, {1.5, 0}, {2.0, 0}, {1.0, 0.9}, {5, 5}}, {{0, 1}, {1, 2}, {2, 3}, {3, 4}, {1, 5}, {5, 3}}));
    sim::install_economy(s, er, nullptr);
    sim::install_military(s, mr, graph);
    auto& st = s.state();
    st.countries["AAA"].treasury = 100 * sim::kDucat;
    std::uint64_t id = 0;
    id = sim::place_army_for_tests(st, mr, "AAA", "a", {"infantry"});
    EXPECT_FALSE(sim::order_move(st, mr, *graph, id, "a").ok) << "already there";
    EXPECT_FALSE(sim::order_move(st, mr, *graph, id, "i").ok) << "an island needs ships";
    const sim::PathResult plan = sim::plan_route(st, mr, *graph, id, "e");
    ASSERT_TRUE(plan.found);
    EXPECT_EQ(plan.provinces, (std::vector<std::string>{"a", "b", "c", "d", "e"}));
    ASSERT_TRUE(sim::order_move(st, mr, *graph, id, "e").ok);
    EXPECT_EQ(st.armies.at(id).province, "a") << "an order does not teleport the army";
    EXPECT_EQ(sim::days_to_arrival(st, mr, *graph, st.armies.at(id)), 4);
    // A paused clock runs no days: nothing moves.
    sim::SimulationClock clock;
    for (int f = 0; f < 100; ++f) s.run(clock.due(1.0 / 60.0));
    EXPECT_EQ(s.state().armies.at(id).province, "a");
    s.advance(1);
    EXPECT_EQ(s.state().armies.at(id).province, "b");
    s.advance(2);
    EXPECT_EQ(s.state().armies.at(id).province, "d");
    EXPECT_EQ(sim::days_to_arrival(s.state(), mr, *graph, s.state().armies.at(id)), 1);
    s.advance(5);
    EXPECT_EQ(s.state().armies.at(id).province, "e");
    EXPECT_FALSE(s.state().armies.at(id).moving()) << "the order is complete";
    EXPECT_TRUE(std::any_of(s.state().log.begin(), s.state().log.end(), [](const sim::LogEntry& e) { return e.kind == "army_arrived"; }));
    // A new order, then cancelled: the army stops where it is.
    ASSERT_TRUE(sim::order_move(s.state(), mr, *graph, id, "a").ok);
    s.advance(1);
    ASSERT_TRUE(sim::cancel_order(s.state(), id).ok);
    const std::string stopped = s.state().armies.at(id).province;
    s.advance(10);
    EXPECT_EQ(s.state().armies.at(id).province, stopped);
}

TEST(Military, MarchDoesNotDependOnTheStepping) {
    const auto er = economy_rules();
    auto mr = military_rules();
    std::string error;
    const auto map = real_map(error);
    if (!map) GTEST_SKIP() << "real data not imported: " << error;
    auto graph = std::make_shared<sim::MovementGraph>(sim::MovementGraph::from_world(*map));
    auto run = [&](int step) {
        geo::IssueLog log;
        auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
        sim::Setup setup;
        setup.scenario = "world_1444";
        setup.player = "VEN";
        sim::Simulation s(std::move(*c), setup);
        sim::install_economy(s, er, &*map);
        sim::install_military(s, mr, graph);
        std::uint64_t id = 0;
        const world::Nation* ven = s.state().campaign.nation("VEN");
        id = sim::place_army_for_tests(s.state(), mr, "VEN", ven->capital, {"infantry"});
        // The farthest province of Venice reachable by land.
        std::string goal;
        int best = -1;
        for (const auto& [pid, p] : s.state().campaign.provinces) {
            if (p.owner != "VEN") continue;
            const sim::PathResult r = sim::plan_route(s.state(), mr, *graph, id, pid);
            if (r.found && r.days > best) {
                best = r.days;
                goal = pid;
            }
        }
        EXPECT_GT(best, 5);
        EXPECT_TRUE(sim::order_move(s.state(), mr, *graph, id, goal).ok);
        for (int done = 0; done < 120; done += step) s.advance(std::min(step, 120 - done));  // the same 120 days in any steps
        EXPECT_EQ(s.state().armies.at(id).province, goal);
        return s.checksum();
    };
    const std::uint64_t daily = run(1);
    EXPECT_EQ(run(7), daily);
    EXPECT_EQ(run(30), daily) << "fast speeds run the same days: no province is skipped, no event doubled";
}

TEST(Military, ChangesOfTheWorldReroutOrCancelTheOrder) {
    const auto er = economy_rules();
    auto mr = military_rules();
    const Line l = line();
    double speed = 0;
    auto s = line_sim(l, speed);
    for (sim::UnitType& u : mr.units) u.km_per_day = speed;
    auto graph = std::make_shared<sim::MovementGraph>(sim::MovementGraph::from_parts(
        {"a", "b", "c", "d", "e", "x", "i"}, {{0, 0}, {0.5, 0}, {1.0, 0}, {1.5, 0}, {2.0, 0}, {1.0, 0.9}, {5, 5}}, {{0, 1}, {1, 2}, {2, 3}, {3, 4}, {1, 5}, {5, 3}}));
    sim::install_economy(s, er, nullptr);
    sim::install_military(s, mr, graph);
    s.state().countries["AAA"].treasury = 100 * sim::kDucat;
    std::uint64_t id = 0;
    id = sim::place_army_for_tests(s.state(), mr, "AAA", "a", {"infantry"});
    ASSERT_TRUE(sim::order_move(s.state(), mr, *graph, id, "e").ok);
    s.advance(1);
    ASSERT_EQ(s.state().armies.at(id).province, "b");
    // c passes to a foreign state: the army goes round through x (b-x is ~1.03 degrees: 2 days).
    s.state().campaign.provinces["c"].owner = "BBB";
    EXPECT_FALSE(sim::can_enter(s.state(), mr, "AAA", "c"));
    s.advance(1);
    EXPECT_EQ(s.state().armies.at(id).order.next, "x") << "rerouted on the day the world changed";
    s.advance(1);
    EXPECT_EQ(s.state().armies.at(id).province, "x");
    // An alliance opens the lands of BBB again (access relations of military.json).
    s.state().campaign.relations.push_back({"alliance", "AAA", "BBB", "1444", "draft", "low", "test"});
    EXPECT_TRUE(sim::can_enter(s.state(), mr, "AAA", "c"));
    // d and e pass to BBB, the alliance ends: no way left, the order is cancelled, the army stays coherent.
    s.state().campaign.relations.clear();
    s.state().campaign.provinces["e"].owner = "BBB";
    s.advance(1);
    const sim::Army& a = s.state().armies.at(id);
    EXPECT_FALSE(a.moving());
    EXPECT_TRUE(a.order.path.empty());
    EXPECT_TRUE(a.province == "x" || a.province == "d");
    EXPECT_TRUE(std::any_of(s.state().log.begin(), s.state().log.end(), [](const sim::LogEntry& e) {
        return e.kind == "order_cancelled" && e.text.find("non è accessibile") != std::string::npos;
    }));
}

TEST(Military, SavedArmiesResumeTheirMarch) {
    const auto er = economy_rules();
    const auto mr = military_rules();
    std::string error;
    const auto map = real_map(error);
    if (!map) GTEST_SKIP() << "real data not imported: " << error;
    auto graph = std::make_shared<sim::MovementGraph>(sim::MovementGraph::from_world(*map));
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    ASSERT_TRUE(c.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = "VEN";
    sim::Simulation s(std::move(*c), setup);
    sim::install_core_rules(s);
    sim::install_economy(s, er, &*map);
    sim::install_military(s, mr, graph);
    std::uint64_t id = 0;
    id = sim::place_army_for_tests(s.state(), mr, "VEN", s.state().campaign.nation("VEN")->capital, {"infantry"});
    std::string goal;
    for (const auto& [pid, p] : s.state().campaign.provinces) {
        if (p.owner != "VEN") continue;
        const sim::PathResult r = sim::plan_route(s.state(), mr, *graph, id, pid);
        if (r.found && r.provinces.size() >= 4) {
            goal = pid;
            break;
        }
    }
    ASSERT_FALSE(goal.empty());
    ASSERT_TRUE(sim::order_move(s.state(), mr, *graph, id, goal).ok);
    s.advance(3);  // mid-march
    const auto dir = test::temp_dir("military_save");
    ASSERT_TRUE(sim::write_save(s, {}, dir / "marcia.json", error)) << error;
    std::vector<std::string> warnings;
    auto back = sim::load_save(dir / "marcia.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    EXPECT_TRUE(warnings.empty()) << (warnings.empty() ? "" : warnings.front());
    const sim::Army& saved = back->state().armies.at(id);
    EXPECT_EQ(saved.province, s.state().armies.at(id).province);
    EXPECT_EQ(saved.order.destination, goal);
    EXPECT_EQ(saved.order.days_marched, s.state().armies.at(id).order.days_marched);
    // ED-3.7B (format 35): the route taken is saved; found again on another day it could go another way.
    EXPECT_EQ(saved.order.path, s.state().armies.at(id).order.path) << "the route is saved as it was taken";
    EXPECT_EQ(back->checksum(), s.checksum());
    sim::install_core_rules(*back);
    sim::install_economy(*back, er, &*map);
    sim::install_military(*back, mr, graph);
    s.advance(90);
    back->advance(90);
    EXPECT_EQ(back->checksum(), s.checksum()) << "the saved route continues the same march";
    EXPECT_EQ(back->state().armies.at(id).province, goal);
}

TEST(Military, ArmiesDoNotDisturbTheEconomyWithoutThem) {
    // No army: the accounts have no military item and the economy of phase 3.1 is unchanged.
    const auto er = economy_rules();
    const Line l = line();
    double speed = 0;
    auto s = line_sim(l, speed);
    sim::install_economy(s, er, nullptr);
    EXPECT_EQ(sim::forecast(s.state(), er, "AAA").military, 0);
    const sim::Money before = s.state().countries.at("AAA").treasury;
    const sim::Ledger expected = sim::forecast(s.state(), er, "AAA");
    s.advance(31);
    EXPECT_EQ(s.state().countries.at("AAA").treasury, before + expected.balance());
}

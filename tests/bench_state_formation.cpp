// ED-3.3 long runs and benchmarks (docs/reports/phase-ed-3.3/ED_3_3_REPORT.md). Not part of the normal suite: they run
// only with AETERNUM_ED33_BENCH set to a file the JSON results are written to. AETERNUM_ED33_YEARS (default 20) is the
// length of the ordinary campaigns. Memory: "estimated_bytes" counts the ED-3.3 data by its containers (an estimate);
// "process_*" are the real figures of the process (Windows: working set and private bytes), which include everything.
#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <functional>
#include <map>
#include <set>

#include <nlohmann/json.hpp>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#endif

#include "game/map_query.hpp"
#include "sim/engine.hpp"
#include "sim/invariants.hpp"
#include "sim/rebellion.hpp"
#include "sim/state_formation.hpp"
#include "test_support.hpp"
#include "world/campaign.hpp"
#include "world/world_map_io.hpp"

using namespace aeternum;
namespace fs = std::filesystem;
using nlohmann::json;
using clk = std::chrono::steady_clock;

namespace {

const fs::path kRepo = test::source_dir();

double ms(clk::time_point a, clk::time_point b) { return std::chrono::duration<double, std::milli>(b - a).count(); }

json process_memory() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS_EX pmc{};
    pmc.cb = sizeof(pmc);
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc)))
        return {{"working_set_mb", static_cast<double>(pmc.WorkingSetSize) / 1048576.0}, {"private_mb", static_cast<double>(pmc.PrivateUsage) / 1048576.0},
                {"peak_working_set_mb", static_cast<double>(pmc.PeakWorkingSetSize) / 1048576.0}};
#endif
    return {{"unavailable", true}};
}

struct Bench {
    sim::EngineRules rules;
    std::optional<world::WorldMap> map;
    std::shared_ptr<sim::MovementGraph> graph;
};

sim::StateContext sctx(Bench& b) {
    return {&*b.rules.states, b.rules.statehood.get(), &*b.rules.politics, b.rules.dynasty.get(), &*b.rules.economy, &*b.rules.military, b.graph.get(),
            &*b.rules.rebellion, &*b.rules.diplomacy};
}
sim::RebellionContext rctx(Bench& b) {
    return {&*b.rules.rebellion, &*b.rules.military, b.graph.get(), &*b.rules.economy, &*b.rules.politics, b.rules.dynasty.get(), b.rules.statehood.get(), &*b.rules.states};
}

std::unique_ptr<sim::Simulation> start(Bench& b, std::uint64_t seed, bool states) {
    geo::IssueLog log;
    auto c = world::load_campaign(kRepo / "data/campaigns/world_1444/campaign.json", log);
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = "VEN";
    setup.seed = seed;
    auto s = std::make_unique<sim::Simulation>(std::move(*c), setup);
    sim::install_core_rules(*s);
    sim::schedule_documented_events(*s);
    sim::EngineRules rules = b.rules;
    if (!states) rules.states.reset();
    (void)sim::install_engine_systems(*s, rules, &*b.map, b.graph);
    return s;
}

std::vector<std::string> neighbours(const Bench& b, const std::string& p) {
    std::vector<std::string> out;
    const int v = b.graph->index(p);
    if (v < 0) return out;
    for (const int n : b.graph->neighbours(v)) out.push_back(b.graph->id(n));
    return out;
}

std::vector<std::string> cluster(const Bench& b, const sim::GameState& s, const std::string& tag, std::size_t n, const std::set<std::string>& avoid) {
    const world::Nation* nation = s.campaign.nation(tag);
    if (!nation) return {};
    const std::string capital = nation->capital;
    auto usable = [&](const std::string& x) {
        const world::ProvinceState* ps = s.campaign.state(x);
        if (!ps || ps->owner != tag || x == capital || avoid.count(x) || b.graph->index(x) < 0 || !ps->controller.empty()) return false;
        for (const std::string& y : neighbours(b, x))
            if (avoid.count(y)) return false;
        return true;
    };
    for (const auto& [start, p] : s.campaign.provinces) {
        if (!usable(start)) continue;
        std::vector<std::string> out;
        std::set<std::string> seen{start};
        std::deque<std::string> q{start};
        while (!q.empty() && out.size() < n) {
            const std::string x = q.front();
            q.pop_front();
            out.push_back(x);
            for (const std::string& y : neighbours(b, x))
                if (!seen.count(y) && usable(y)) {
                    seen.insert(y);
                    q.push_back(y);
                }
        }
        if (out.size() == n) return out;
    }
    return {};
}

sim::ChangeResult secede(sim::GameState& s, const sim::StateContext& c, const std::string& from, const std::vector<std::string>& ps, bool war = false) {
    sim::FoundingRequest q;
    q.from = from;
    q.provinces = ps;
    q.origin = "secession";
    q.source = war ? "war" : "agreement";
    q.cause = "banco di prova";
    q.recognized_by_predecessor = !war;
    q.war_with_predecessor = war;
    return sim::found_state(s, c, q);
}

// The ED-3.3 data, by its containers: the nations and identities of the states born in play, the ED-3.3 fields of
// every identity, the ED-3.3 events. An estimate (allocator overhead and small strings approximated).
std::size_t estimated_bytes(const sim::GameState& s) {
    auto str = [](const std::string& x) { return x.capacity() > 15 ? x.capacity() : 0; };
    auto vec = [&](const std::vector<std::string>& v) {
        std::size_t n = v.capacity() * sizeof(std::string);
        for (const std::string& x : v) n += str(x);
        return n;
    };
    std::size_t n = 0;
    for (const auto& [tag, id] : s.identities) {
        n += vec(id.predecessors) + vec(id.successors) + vec(id.recognized_by) + vec(id.refused_by) + str(id.origin_note) + str(id.emblem_note) + str(id.dissolution_cause);
        if (id.dynamic) {
            n += sizeof(sim::StateIdentity) + 64;
            if (const world::Nation* nn = s.campaign.nation(tag)) n += sizeof(world::Nation) + str(nn->name) + str(nn->notes);
        }
    }
    static const std::set<std::string> kinds{"state_founded", "independence", "secession", "successor", "territory_lost", "territory_regained", "exile", "state_dissolved",
                                             "absorbed", "unification", "annexation", "restoration", "capital_moved", "recognition", "recognition_refused", "independence_war"};
    for (const sim::PoliticalEvent& e : s.political_events)
        if (kinds.count(e.kind)) n += sizeof(sim::PoliticalEvent) + vec(e.provinces) + vec(e.successors) + vec(e.consequences) + str(e.cause);
    return n;
}

json census(const sim::GameState& s) {
    std::map<std::string, int> origin, status;
    int recognised = 0, refused = 0;
    for (const std::string& t : sim::dynamic_states(s)) {
        const sim::StateIdentity& id = s.identities.at(t);
        ++origin[id.origin];
        ++status[sim::state_status(s, t)];
        recognised += static_cast<int>(id.recognized_by.size());
        refused += static_cast<int>(id.refused_by.size());
    }
    int dissolved_scenario = 0;
    for (const std::string& t : sim::dissolved_states(s)) dissolved_scenario += s.identities.at(t).dynamic ? 0 : 1;
    std::map<std::string, int> events;
    for (const sim::PoliticalEvent& e : s.political_events)
        for (const char* k : {"state_founded", "state_dissolved", "absorbed", "exile", "annexation", "unification", "restoration", "capital_moved", "independence_war"})
            if (e.kind == k) ++events[k];
    return {{"dynamic", sim::dynamic_states(s).size()}, {"by_origin", origin}, {"by_status", status}, {"dissolved_total", sim::dissolved_states(s).size()},
            {"dissolved_scenario_states", dissolved_scenario}, {"recognitions", recognised}, {"refusals", refused}, {"events", events},
            {"nations", s.campaign.nations.size()}, {"estimated_bytes", estimated_bytes(s)}};
}

}  // namespace

TEST(StateFormationBench, LongRunsAndCosts) {
    const char* out = std::getenv("AETERNUM_ED33_BENCH");
    if (!out) GTEST_SKIP() << "set AETERNUM_ED33_BENCH=<file.json> to run";
    const int years = std::getenv("AETERNUM_ED33_YEARS") ? std::atoi(std::getenv("AETERNUM_ED33_YEARS")) : 20;
    Bench b;
    b.rules = sim::load_engine_rules(kRepo);
    std::string error;
    b.map = world::read_world_map(kRepo / "data/geo/build/world.aegeo", error);
    ASSERT_TRUE(b.map) << error;
    b.graph = sim::build_engine_graph(*b.map, kRepo, b.rules);
    ASSERT_TRUE(b.rules.states);
    const sim::StateContext c = sctx(b);
    json result;
    result["years"] = years;
    result["memory_start"] = process_memory();

    // 1. A year of the whole engine without the system "states" and with it (same seed), alternated, twice.
    {
        json year = json::array();
        for (int round = 0; round < 2; ++round)
            for (const bool with : {false, true}) {
                auto sim = start(b, 1444, with);
                const auto t0 = clk::now();
                sim->advance(365);
                year.push_back({{"states", with}, {"round", round}, {"ms", ms(t0, clk::now())}, {"checksum", sim->checksum()}});
            }
        result["year"] = year;
    }

    // 2. Ordinary campaigns: nothing forced, three seeds, `years` years. How many states are born and end by themselves.
    {
        json runs = json::array();
        for (const std::uint64_t seed : {std::uint64_t{1444}, std::uint64_t{1515}, std::uint64_t{2024}}) {
            auto sim = start(b, seed, true);
            const auto t0 = clk::now();
            std::size_t max_bytes = 0;
            for (int m = 0; m < years * 12; ++m) {
                sim->advance(30);
                max_bytes = std::max(max_bytes, estimated_bytes(sim->state()));
            }
            const double run_ms = ms(t0, clk::now());
            const sim::GameState& s = sim->state();
            const auto broken = sim::check_invariants(s);
            int candidates = static_cast<int>(sim::autonomous_regions(s).size()), independence_movements = 0;
            for (const auto& [id, mv] : s.movements) independence_movements += mv.kind == "independence" ? 1 : 0;
            runs.push_back({{"seed", seed}, {"ms", run_ms}, {"ms_per_year", run_ms / years}, {"census", census(s)}, {"max_estimated_bytes", max_bytes},
                            {"independence_movements", independence_movements}, {"autonomous_regions_left", candidates},
                            {"invariants_broken", broken.size()}, {"memory", process_memory()}});
            EXPECT_TRUE(broken.empty()) << broken.front();
        }
        result["ordinary"] = runs;
    }

    // 3. An independence movement in civil war, through the whole engine (rebellion -> states), month by month for up to
    //    ten years: how it ends, and the life of the state if one is born. Two variants: the state keeps its armies (a real
    //    war), and the state has none left (the movement should win).
    {
        json variants = json::array();
        for (const bool disarmed : {false, true}) {
            auto sim = start(b, 1444, true);
            sim::GameState& s = sim->state();
            const sim::RebellionContext rc = rctx(b);
            const auto ps = cluster(b, s, "CAS", 3, {});
            for (const std::string& p : ps) s.discontent[p].value = 700;
            const std::uint64_t id = sim::found_movement(s, rc, "CAS", "independence", ps, {"taxes"});
            s.movements.at(id).organization = 700;
            s.movements.at(id).stage = "movement";
            (void)sim::start_insurrection(s, rc, id);
            sim::start_civil_war(s, rc, id, "banco di prova");
            for (const std::string& p : ps) s.campaign.provinces.at(p).controller = s.movements.at(id).side();
            if (disarmed)
                for (auto it = s.armies.begin(); it != s.armies.end();) it = it->second.owner == "CAS" ? s.armies.erase(it) : std::next(it);
            int month = 0;
            for (; month < 120 && s.movements.at(id).active(); ++month) sim->advance(30);
            std::string tag;
            for (const std::string& t : sim::dynamic_states(s))
                if (s.identities.at(t).origin_movement == id) tag = t;
            json trace = json::array();
            for (int m = month; m < 120 && !tag.empty(); m += 12) {
                sim->advance(360);
                const sim::StateIdentity& nid = s.identities.at(tag);
                int prov = 0;
                for (const auto& [pid, p] : s.campaign.provinces) prov += p.owner == tag ? 1 : 0;
                trace.push_back({{"year", s.date().year}, {"status", sim::state_status(s, tag)}, {"provinces", prov}, {"recognised_by", nid.recognized_by.size()},
                                 {"refused_by", nid.refused_by.size()}, {"armies", std::count_if(s.armies.begin(), s.armies.end(), [&](const auto& a) { return a.second.owner == tag; })},
                                 {"treasury", s.countries.count(tag) ? s.countries.at(tag).treasury : 0}});
            }
            const auto broken = sim::check_invariants(s);
            variants.push_back({{"state_disarmed", disarmed}, {"months_to_end", month}, {"movement_stage", s.movements.at(id).stage}, {"outcome", s.movements.at(id).outcome},
                                {"founded", !tag.empty()}, {"tag", tag}, {"trace", trace}, {"census", census(s)}, {"invariants_broken", broken.size()}});
            EXPECT_TRUE(broken.empty()) << broken.front();
        }
        result["victorious_movement"] = variants;
    }

    // 4. Several states, fragmentation, dissolution, successors, unification, restoration; then ten years.
    {
        auto sim = start(b, 1444, true);
        sim::GameState& s = sim->state();
        json steps = json::array();
        std::set<std::string> used;
        auto take = [&](const std::string& from, std::size_t n) {
            auto ps = cluster(b, s, from, n, used);
            used.insert(ps.begin(), ps.end());
            return ps;
        };
        auto step = [&](const std::string& what, const sim::ChangeResult& r, double t) {
            steps.push_back({{"step", what}, {"ok", r.ok}, {"reason", r.reason}, {"tags", r.tags.empty() ? std::vector<std::string>{r.tag} : r.tags}, {"ms", t},
                             {"invariants_broken", sim::check_invariants(s).size()}});
        };
        auto timed = [&](const std::string& what, const std::function<sim::ChangeResult()>& f) {
            const auto t0 = clk::now();
            const sim::ChangeResult r = f();
            step(what, r, ms(t0, clk::now()));
            return r;
        };
        const auto p1 = take("CAS", 6);
        const auto big = timed("secessione (6 province)", [&] { return secede(s, c, "CAS", p1); });
        sim->advance(90);
        const auto frag = timed("frammentazione in 3", [&] { return sim::fragment_state(s, c, big.tag, {{p1[0], p1[1]}, {p1[2], p1[3]}, {p1[4], p1[5]}}, -1, "crollo"); });
        sim->advance(90);
        if (frag.tags.size() == 3) {
            s.campaign.relations.push_back({"personal_union", frag.tags[1], frag.tags[0], "", "game", "", "banco di prova"});
            (void)timed("unificazione (nuovo Stato)", [&] { return sim::unify_states(s, c, frag.tags[0], frag.tags[1], "new", "riunificazione"); });
        }
        const auto p2 = take("FRA", 3);
        const auto war = timed("secessione con guerra d'indipendenza", [&] { return secede(s, c, "FRA", p2, true); });
        sim->advance(180);
        const auto p3 = take("ING", 2);
        const auto doomed = timed("secessione poi annessione", [&] { return secede(s, c, "ING", p3); });
        if (doomed.ok)
            for (const std::string& p : p3) {
                sim::record_province_change(s, p, {s.today, "owner", 0, 0, doomed.tag, "ING"});
                s.campaign.provinces.at(p).owner = "ING";
            }
        sim->advance(60);
        if (doomed.ok) {
            const auto t0 = clk::now();
            sim::DissolutionSpec d;
            d.cause = "annesso";
            d.successors = {"ING"};
            step("dissoluzione", sim::dissolve_state(s, doomed.tag, d), ms(t0, clk::now()));
            (void)timed("restaurazione", [&] { return sim::restore_state(s, c, doomed.tag, "ING", p3, "restaurazione", "agreement"); });
        }
        const auto t0 = clk::now();
        sim->advance(3650);
        const double ten = ms(t0, clk::now());
        const auto broken = sim::check_invariants(s);
        result["sequence"] = {{"steps", steps}, {"ten_years_ms", ten}, {"census", census(s)}, {"invariants_broken", broken.size()},
                              {"war_state_status", war.ok ? sim::state_status(s, war.tag) : std::string("-")}};
        EXPECT_TRUE(broken.empty()) << broken.front();
    }

    // 5. Many dynamic states: as many secessions of two provinces as the large AI states allow (up to 60), five years.
    {
        auto sim = start(b, 1444, true);
        sim::GameState& s = sim->state();
        const json before = process_memory();
        std::map<std::string, int> size;
        for (const auto& [id, p] : s.campaign.provinces)
            if (!p.owner.empty()) ++size[p.owner];
        std::vector<std::pair<int, std::string>> large;
        for (const auto& [t, n] : size)
            if (n >= 8 && t != s.player) large.push_back({-n, t});
        std::sort(large.begin(), large.end());
        std::set<std::string> used;
        std::vector<double> found_ms;
        int made = 0;
        for (int pass = 0; pass < 6 && made < 60; ++pass)
            for (const auto& [n, t] : large) {
                if (made >= 60) break;
                auto ps = cluster(b, s, t, 2, used);
                if (ps.size() != 2) continue;
                used.insert(ps.begin(), ps.end());
                const auto t0 = clk::now();
                const sim::ChangeResult r = secede(s, c, t, ps);
                found_ms.push_back(ms(t0, clk::now()));
                made += r.ok ? 1 : 0;
            }
        // Single steps on this crowded world, on copies (the game is not touched).
        double month_ms = 0, colours_ms = 0, dissolve_ms = 0;
        for (int i = 0; i < 5; ++i) {
            sim::GameState x = s;
            auto t0 = clk::now();
            sim::states_month(x, c);
            month_ms += ms(t0, clk::now());
            t0 = clk::now();
            (void)game::political_colors(*b.map, &x.campaign);
            colours_ms += ms(t0, clk::now());
            const std::string victim = sim::dynamic_states(x).front();
            for (auto& [pid, p] : x.campaign.provinces)
                if (p.owner == victim) {
                    sim::record_province_change(x, pid, {x.today, "owner", 0, 0, victim, x.identities.at(victim).predecessors.front()});
                    p.owner = x.identities.at(victim).predecessors.front();
                }
            t0 = clk::now();
            (void)sim::dissolve_state(x, victim, {"banco", "dissolution", {}, {}, {}});
            dissolve_ms += ms(t0, clk::now());
        }
        const double mean_found = found_ms.empty() ? 0 : [&] {
            double t = 0;
            for (const double v : found_ms) t += v;
            return t / static_cast<double>(found_ms.size());
        }();
        json yearly = json::array();
        for (int y = 0; y < 5; ++y) {
            const auto t0 = clk::now();
            sim->advance(365);
            const double t = ms(t0, clk::now());
            const auto dyn = sim::dynamic_states(s);
            yearly.push_back({{"year", s.date().year}, {"ms", t}, {"dynamic_alive", std::count_if(dyn.begin(), dyn.end(), [&](const std::string& x) { return !sim::is_dissolved(s, x); })}});
        }
        const auto broken = sim::check_invariants(s);
        result["many"] = {{"founded", made},
                          {"found_ms_mean", mean_found},
                          {"found_ms_max", found_ms.empty() ? 0.0 : *std::max_element(found_ms.begin(), found_ms.end())},
                          {"states_month_ms", month_ms / 5},
                          {"political_colors_ms", colours_ms / 5},
                          {"dissolve_ms", dissolve_ms / 5},
                          {"yearly", yearly},
                          {"census", census(s)},
                          {"memory_before", before},
                          {"memory_after", process_memory()},
                          {"invariants_broken", broken.size()}};
        EXPECT_GE(made, 40);
        EXPECT_TRUE(broken.empty()) << broken.front();
    }
    result["memory_end"] = process_memory();
    std::ofstream(out) << result.dump(2);
}

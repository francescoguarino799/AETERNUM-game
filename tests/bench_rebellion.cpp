// ED-3.2 benchmarks and balance runs (docs/reports/phase-ed-3.2/ED_3_2_REPORT.md). Not part of the normal suite: they
// run only with AETERNUM_ED32_BENCH set to a file the JSON results are written to. AETERNUM_ED32_YEARS (default 20)
// is the length of the balance runs.
#include <gtest/gtest.h>

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <map>
#include <algorithm>
#include <set>

#include <nlohmann/json.hpp>

#include "sim/engine.hpp"
#include "sim/invariants.hpp"
#include "sim/rebellion.hpp"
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

struct Bench {
    sim::EngineRules rules;
    std::optional<world::WorldMap> map;
    std::shared_ptr<sim::MovementGraph> graph;
};

sim::RebellionContext context(Bench& b) {
    return {&*b.rules.rebellion, &*b.rules.military, b.graph.get(), &*b.rules.economy, &*b.rules.politics, b.rules.dynasty.get(), b.rules.statehood.get()};
}

std::unique_ptr<sim::Simulation> start(Bench& b, std::uint64_t seed, bool rebellion, bool idle = false) {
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
    if (!rebellion) rules.rebellion.reset();
    if (rebellion && idle) rules.rebellion->update_months = 1000000;  // installed, the month a no-op: the cost of being there
    (void)sim::install_engine_systems(*s, rules, &*b.map, b.graph);
    return s;
}

// Bytes held by the rebellion's data (containers' own storage, strings beyond their small buffer counted by size).
std::size_t bytes_of(const sim::GameState& s) {
    std::size_t n = 0;
    for (const auto& [id, d] : s.discontent) {
        n += sizeof(d) + id.capacity() + 48;  // the map node
        n += d.causes.capacity() * sizeof(d.causes[0]);
    }
    for (const auto& [id, m] : s.movements) {
        n += sizeof(m) + 48 + m.name.capacity() + m.provinces.capacity() * sizeof(std::string) + m.causes.capacity() * sizeof(std::string) +
             m.goals.capacity() * sizeof(std::string) + m.linked.capacity() * 8;
        for (const std::string& p : m.provinces) n += p.capacity();
    }
    for (const auto& [id, w] : s.civil_wars) n += sizeof(w) + 48 + w.movements.capacity() * 8 + w.goals.capacity() * sizeof(std::string);
    return n;
}

// The cost of each step of a month on a copy of this state (the copy is thrown away: the game is not touched).
json time_steps(const sim::GameState& s, const sim::RebellionContext& c, int repeat = 5) {
    double disc = 0, mov = 0, ai = 0, orders = 0;
    for (int i = 0; i < repeat; ++i) {
        sim::GameState x = s;
        const auto t0 = clk::now();
        sim::update_discontent(x, c);
        const auto t1 = clk::now();
        sim::update_movements(x, c);
        const auto t2 = clk::now();
        sim::government_ai(x, c);
        const auto t3 = clk::now();
        sim::rebel_orders(x, c);
        const auto t4 = clk::now();
        disc += ms(t0, t1), mov += ms(t1, t2), ai += ms(t2, t3), orders += ms(t3, t4);
    }
    return {{"discontent_ms", disc / repeat}, {"movements_ms", mov / repeat}, {"government_ai_ms", ai / repeat}, {"rebel_orders_ms", orders / repeat}};
}

}  // namespace

TEST(RebellionBench, CostsAndBalance) {
    const char* out = std::getenv("AETERNUM_ED32_BENCH");
    if (!out) GTEST_SKIP() << "set AETERNUM_ED32_BENCH=<file.json> to run";
    const int years = std::getenv("AETERNUM_ED32_YEARS") ? std::atoi(std::getenv("AETERNUM_ED32_YEARS")) : 20;
    Bench b;
    b.rules = sim::load_engine_rules(kRepo);
    std::string error;
    b.map = world::read_world_map(kRepo / "data/geo/build/world.aegeo", error);
    ASSERT_TRUE(b.map) << error;
    b.graph = sim::build_engine_graph(*b.map, kRepo, b.rules);
    const sim::RebellionContext c = context(b);
    json result;
    result["years"] = years;

    // 1. The whole engine, a year, without the system, with it, with it installed but idle (the same seed); twice,
    //    alternated, so that the order does not decide.
    {
        json year = json::array();
        for (int round = 0; round < 2; ++round)
            for (const char* variant : {"without", "with", "idle"}) {
                const std::string v = variant;
                auto sim = start(b, 1444, v != "without", v == "idle");
                const auto t0 = clk::now();
                sim->advance(365);
                year.push_back({{"variant", v}, {"ms", ms(t0, clk::now())}, {"checksum", sim->checksum()}});
            }
        result["year"] = year;
    }

    // 2. Balance: several seeds over `years`, sampled each month; the steps timed on the state of each year.
    json runs = json::array();
    for (const std::uint64_t seed : {std::uint64_t{1444}, std::uint64_t{1515}, std::uint64_t{2024}}) {
        auto sim = start(b, seed, true);
        sim::GameState& s = sim->state();
        int max_civil_wars = 0, max_armed = 0, months_with_civil_war = 0, months = 0;
        std::size_t max_bytes = 0;
        std::set<std::string> states_with_civil_war;
        json yearly = json::array();
        json snapshots = json::array();
        const auto t0 = clk::now();
        for (int m = 0; m < years * 12; ++m) {
            sim->advance(30);
            ++months;
            int cw = 0, armed = 0;
            for (const auto& [id, w] : s.civil_wars)
                if (w.status != "ended") {
                    ++cw;
                    states_with_civil_war.insert(w.state);
                }
            for (const auto& [id, mv] : s.movements) armed += mv.armed() ? 1 : 0;
            max_civil_wars = std::max(max_civil_wars, cw);
            max_armed = std::max(max_armed, armed);
            months_with_civil_war += cw > 0 ? 1 : 0;
            max_bytes = std::max(max_bytes, bytes_of(s));
            if (m % 60 == 59) {  // the conditions the causes read, every five years
                json snap;
                int d350 = 0, d450 = 0, top = 0, neg_stab = 0, crisis2 = 0, low_leg = 0, contests = 0, contests_war = 0, high_tax = 0, revolutions = 0;
                std::map<std::string, int> cause_weight;
                for (const auto& [pid, d] : s.discontent) {
                    d350 += d.value >= 350, d450 += d.value >= 450, top = std::max(top, d.value);
                    for (const auto& [cid, v] : d.causes) if (v > 0) cause_weight[cid] += v;
                }
                for (const auto& [t, ce] : s.countries) neg_stab += ce.stability < 0, high_tax += ce.tax_level >= 2;
                for (const auto& [t, po] : s.polities) crisis2 += po.crisis.level >= 2, low_leg += po.legitimacy < 400, revolutions += po.revolution.active;
                for (const auto& [t, k] : s.contests) ++contests, contests_war += k.civil_war;
                for (auto& [cid, v] : cause_weight) v /= std::max<int>(1, static_cast<int>(s.discontent.size()));
                snap = {{"year", s.date().year}, {"d350", d350}, {"d450", d450}, {"max", top}, {"neg_stability", neg_stab}, {"high_tax", high_tax},
                        {"crisis2", crisis2}, {"low_legitimacy", low_leg}, {"revolutions", revolutions}, {"contests", contests}, {"contests_war", contests_war},
                        {"mean_cause", cause_weight}};
                snapshots.push_back(snap);
            }
            if (m % 12 == 11 && seed == 1444) {
                json y = time_steps(s, c);
                y["year"] = s.date().year;
                y["active_movements"] = static_cast<int>(std::count_if(s.movements.begin(), s.movements.end(), [](const auto& x) { return x.second.active(); }));
                y["discontent_entries"] = s.discontent.size();
                yearly.push_back(y);
            }
        }
        const double run_ms = ms(t0, clk::now());
        std::map<std::string, int> founded, outcomes, stages_reached;
        for (const auto& [id, mv] : s.movements) {
            ++founded[mv.kind];
            if (!mv.outcome.empty()) ++outcomes[mv.outcome];
        }
        for (const sim::PoliticalEvent& e : s.political_events)
            if (e.movement != 0) ++stages_reached[e.kind];
        std::set<std::string> with_movement;
        for (const auto& [id, mv] : s.movements) with_movement.insert(mv.state);
        const auto broken = sim::check_invariants(s);
        runs.push_back({{"seed", seed}, {"ms", run_ms}, {"ms_per_day", run_ms / (years * 360.0)}, {"movements", s.movements.size()}, {"by_kind", founded},
                        {"outcomes", outcomes}, {"events", stages_reached}, {"civil_wars", s.civil_wars.size()}, {"states_with_civil_war", states_with_civil_war.size()},
                        {"states_with_a_movement", with_movement.size()}, {"states", s.campaign.nations.size()}, {"max_simultaneous_civil_wars", max_civil_wars},
                        {"max_simultaneous_armed", max_armed}, {"months_with_a_civil_war", months_with_civil_war}, {"months", months},
                        {"max_bytes", max_bytes}, {"invariants_broken", broken.size()}, {"yearly", yearly}, {"snapshots", snapshots}, {"diagnostics_recruit", s.ai_diagnostics["rebellion:ai_recruit"]}});
        EXPECT_TRUE(broken.empty()) << broken.front();
    }
    result["runs"] = runs;

    // 2b. States in grave crisis: three states of the AI pushed into it at the start, the engine left to run. A state in
    //     grave crisis should go through instability; the others not (measured on the same run).
    {
        auto sim = start(b, 1444, true);
        sim::GameState& s = sim->state();
        const std::vector<std::string> crisis{"CAS", "ING", "UNG"};
        for (const std::string& t : crisis) {
            if (!s.countries.count(t) || !s.polities.count(t)) continue;
            s.countries.at(t).stability = -3000;
            s.countries.at(t).tax_level = 2;
            s.polities.at(t).legitimacy = 200;
            s.polities.at(t).crisis.level = 3;
        }
        json months_armed = json::object();
        json trace = json::array();
        for (int m = 0; m < 120; ++m) {
            // A crisis that lasts: for five years the state is held at the bottom of stability and legitimacy (the AI
            // still cuts taxes and the politics recomputes its crisis level), then it is let go.
            if (m < 60)
                for (const std::string& t : crisis)
                    if (s.countries.count(t) && s.polities.count(t)) {
                        s.countries.at(t).stability = -3000;
                        s.polities.at(t).legitimacy = 200;
                    }
            sim->advance(30);
            if (m < 30) {
                int top = 0, n450 = 0;
                for (const auto& [pid, p] : s.campaign.provinces)
                    if (p.owner == "CAS") top = std::max(top, sim::discontent_of(s, pid)), n450 += sim::discontent_of(s, pid) >= 450;
                const auto ce = s.countries.find("CAS");
                const auto po = s.polities.find("CAS");
                trace.push_back({m + 1, ce == s.countries.end() ? 0 : ce->second.stability, ce == s.countries.end() ? -1 : ce->second.tax_level,
                                 po == s.polities.end() ? -1 : po->second.crisis.level, po == s.polities.end() ? -1 : po->second.legitimacy, top, n450,
                                 static_cast<int>(sim::movements_of(s, "CAS").size())});
            }
            for (const std::string& t : crisis)
                if (sim::has_armed_movement(s, t)) months_armed[t] = months_armed.value(t, 0) + 1;
        }
        json per = json::object();
        for (const std::string& t : crisis) {
            json list = json::array();
            for (const sim::RebelMovement* mv : sim::movements_of(s, t, false))
                list.push_back({{"kind", mv->kind}, {"stage", mv->stage}, {"provinces", mv->provinces.size()}, {"founded", sim::format_iso(sim::from_serial(mv->founded))},
                                {"ended", mv->ended ? sim::format_iso(sim::from_serial(mv->ended)) : std::string()}, {"outcome", mv->outcome},
                                {"raised", mv->raised}});
            const auto ce = s.countries.find(t);
            const auto po = s.polities.find(t);
            per[t] = {{"movements", list}, {"months_in_arms", months_armed.value(t, 0)}, {"exists", s.campaign.nation(t) != nullptr},
                      {"stability_end", ce == s.countries.end() ? 0 : ce->second.stability}, {"tax_end", ce == s.countries.end() ? -1 : ce->second.tax_level},
                      {"crisis_end", po == s.polities.end() ? -1 : po->second.crisis.level}};
        }
        int others = 0, others_armed = 0;
        for (const auto& [id, mv] : s.movements)
            if (std::find(crisis.begin(), crisis.end(), mv.state) == crisis.end()) others += 1, others_armed += mv.raised > 0;
        std::size_t wars = 0;
        for (const auto& [id, w] : s.civil_wars) wars += std::find(crisis.begin(), crisis.end(), w.state) != crisis.end();
        json chronicle = json::array();  // what the movements of the crisis states did, in order
        for (const sim::PoliticalEvent& e : s.political_events)
            if (e.movement != 0 && std::find(crisis.begin(), crisis.end(), e.state) != crisis.end())
                chronicle.push_back(sim::format_iso(sim::from_serial(e.day)) + " " + e.state + " #" + std::to_string(e.movement) + " " + e.kind + ": " + e.cause);
        result["crisis_chronicle"] = chronicle;
        result["crisis"] = {{"trace_CAS_month_stability_tax_crisis_legitimacy_maxdiscontent_n450_movements", trace}, {"states", per}, {"civil_wars_in_crisis_states", wars}, {"movements_elsewhere", others}, {"armed_elsewhere", others_armed},
                            {"invariants_broken", sim::check_invariants(s).size()}};
    }

    // 3. Stress: 40 movements in arms at once, their armies on the map; the steps timed and a month run.
    {
        auto sim = start(b, 1444, true);
        sim::GameState& s = sim->state();
        int armed = 0;
        for (const world::Nation& n : s.campaign.nations) {
            if (armed >= 40) break;
            std::vector<std::string> ps;
            for (const auto& [id, p] : s.campaign.provinces)
                if (p.owner == n.tag && id != n.capital && b.graph->index(id) >= 0 && ps.size() < 3) ps.push_back(id);
            if (ps.size() < 2) continue;
            for (const std::string& p : ps) s.discontent[p].value = 700;
            const std::uint64_t id = sim::found_movement(s, c, n.tag, "popular", ps, {"taxes"});
            s.movements.at(id).organization = 800;
            s.movements.at(id).stage = "movement";
            armed += sim::start_insurrection(s, c, id).ok ? 1 : 0;
        }
        std::size_t rebel_armies = 0;
        for (const auto& [id, a] : s.armies) rebel_armies += sim::is_rebel_side(a.owner) ? 1 : 0;
        json stress = time_steps(s, c);
        const auto t0 = clk::now();
        sim->advance(90);
        stress["three_months_ms"] = ms(t0, clk::now());
        stress["armed_movements"] = armed;
        stress["rebel_armies"] = rebel_armies;
        stress["armies"] = s.armies.size();
        stress["bytes"] = bytes_of(s);
        const auto broken = sim::check_invariants(s);
        stress["invariants_broken"] = broken.size();
        EXPECT_TRUE(broken.empty()) << broken.front();
        result["stress"] = stress;
    }
    std::ofstream(out) << result.dump(2);
}

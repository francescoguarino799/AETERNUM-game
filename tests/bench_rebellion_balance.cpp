// ED-3.2B (docs/reports/phase-ed-3.2b/ED_3_2B_REPORT.md): calibration runs of the chain discontent -> movement ->
// insurrection -> civil war -> autonomy -> independence -> new state. Not part of the normal suite: it runs only with
// AETERNUM_ED32B_BENCH set to the JSON file to write. The telemetry is read from what the simulation already records
// (political events, the log, the AI's counters): nothing is added to the game's month.
//   AETERNUM_ED32B_MODE   ordinary (default) | crisis | war
//   AETERNUM_ED32B_SEEDS  comma-separated seeds (default 1444)
//   AETERNUM_ED32B_YEARS  years per run (default 50 ordinary, 30 crisis, 20 war)
//   AETERNUM_ED32B_VARIANT one variant of crisis/war (default: all)
#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

#include <nlohmann/json.hpp>

#include "sim/diplomacy.hpp"
#include "sim/engine.hpp"
#include "sim/military.hpp"
#include "sim/invariants.hpp"
#include "sim/rebellion.hpp"
#include "sim/state_formation.hpp"
#include "sim/succession.hpp"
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

sim::RebellionContext rctx(Bench& b) {
    return {&*b.rules.rebellion, &*b.rules.military, b.graph.get(), &*b.rules.economy, &*b.rules.politics, b.rules.dynasty.get(), b.rules.statehood.get(), &*b.rules.states};
}
sim::StateContext sctx(Bench& b) {
    return {&*b.rules.states, b.rules.statehood.get(), &*b.rules.politics, b.rules.dynasty.get(), &*b.rules.economy, &*b.rules.military, b.graph.get(),
            &*b.rules.rebellion, &*b.rules.diplomacy};
}

std::unique_ptr<sim::Simulation> start(Bench& b, std::uint64_t seed) {
    geo::IssueLog log;
    auto c = world::load_campaign(kRepo / "data/campaigns/world_1444/campaign.json", log);
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = "VEN";
    setup.seed = seed;
    auto s = std::make_unique<sim::Simulation>(std::move(*c), setup);
    sim::install_core_rules(*s);
    sim::schedule_documented_events(*s);
    (void)sim::install_engine_systems(*s, b.rules, &*b.map, b.graph);
    return s;
}

std::vector<std::string> neighbours(const Bench& b, const std::string& p) {
    std::vector<std::string> out;
    const int v = b.graph->index(p);
    if (v < 0) return out;
    for (const int n : b.graph->neighbours(v)) out.push_back(b.graph->id(n));
    return out;
}

std::vector<std::string> cluster(const Bench& b, const sim::GameState& s, const std::string& tag, std::size_t n, const std::set<std::string>& avoid = {}) {
    const world::Nation* nation = s.campaign.nation(tag);
    if (!nation) return {};
    const std::string capital = nation->capital;
    auto usable = [&](const std::string& x) {
        const world::ProvinceState* ps = s.campaign.state(x);
        return ps && ps->owner == tag && x != capital && !avoid.count(x) && b.graph->index(x) >= 0;
    };
    for (const auto& [first, p] : s.campaign.provinces) {
        if (!usable(first)) continue;
        std::vector<std::string> out;
        std::set<std::string> seen{first};
        std::deque<std::string> q{first};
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

int months_of(int from, int to) { return (to - from) / 30; }

// The dominant kind of a province's discontent, as sim/rebellion computes it (the rules' kinds of its positive causes).
std::string dominant(const sim::RebellionRules& r, const sim::Discontent& d) {
    std::map<std::string, int> w;
    for (const auto& [cid, v] : d.causes)
        if (v > 0)
            if (const sim::RebelCause* x = r.cause(cid))
                for (const std::string& k : x->kinds) w[k] += v;
    std::string best;
    int top = 0;
    for (const auto& [k, v] : w)
        if (v > top) top = v, best = k;
    return best;
}

// What the month shows (sampled every month).
struct Samples {
    long months = 0;
    long province_months_330 = 0, province_months_420 = 0;
    std::map<std::string, long> dominant_420;  // kind -> province-months with discontent >= 420 and that dominant kind
    std::map<std::string, long> cause_420;     // cause -> province-months it was the largest cause at >= 420
    long autonomous_province_months = 0, region_months = 0;
    std::map<std::string, long> declaration_blocked;  // reason -> region-months
    struct Peak {
        std::string kind;
        int organization = 0, support = 0, months = 0, garrisoned_months = 0;
    };
    std::map<std::uint64_t, Peak> peaks;  // the highest organisation and support every movement reached
    void take(const sim::GameState& s, const sim::RebellionRules& r, const sim::StateContext& c) {
        ++months;
        for (const auto& [id, d] : s.discontent) {
            if (d.autonomy != 0) ++autonomous_province_months;
            if (d.value >= 330) ++province_months_330;
            if (d.value < 420) continue;
            ++province_months_420;
            ++dominant_420[dominant(r, d)];
            if (!d.causes.empty() && d.causes.front().second > 0) ++cause_420[d.causes.front().first];
        }
        for (const auto& [id, m] : s.movements) {
            if (!m.active()) continue;
            Peak& p = peaks[id];
            p.kind = m.kind;
            p.organization = std::max(p.organization, m.organization);
            p.support = std::max(p.support, m.support);
            ++p.months;
            bool garrison = false;
            for (const auto& [aid, a] : s.armies)
                if (a.owner == m.state && std::binary_search(m.provinces.begin(), m.provinces.end(), a.province)) garrison = true;
            p.garrisoned_months += garrison ? 1 : 0;
        }
        for (const sim::RebelMovement* m : sim::autonomous_regions(s)) {
            ++region_months;
            const sim::ActionResult why = sim::can_declare_independence(s, c, m->id);
            ++declaration_blocked[why.ok ? std::string("pronta") : why.reason];
        }
    }
    [[nodiscard]] json to_json() const {
        return {{"months", months}, {"province_months_330", province_months_330}, {"province_months_420", province_months_420}, {"dominant_kind_420", dominant_420},
                {"largest_cause_420", cause_420}, {"autonomous_province_months", autonomous_province_months}, {"region_months", region_months},
                {"declaration_blocked", declaration_blocked}, {"peaks", peaks_json()}};
    }
    [[nodiscard]] json peaks_json() const {
        // kind -> bucket of the highest organisation / support reached -> movements; and the share of months with a garrison.
        std::map<std::string, std::map<std::string, long>> org, sup;
        std::map<std::string, long> active, garrisoned;
        const auto bucket = [](int v) { return v >= 600 ? std::string("600+") : v >= 500 ? std::string("500-599") : v >= 400 ? std::string("400-499") : v >= 300 ? std::string("300-399") : std::string("<300"); };
        for (const auto& [id, p] : peaks) {
            ++org[p.kind][bucket(p.organization)];
            ++sup[p.kind][bucket(p.support)];
            active[p.kind] += p.months;
            garrisoned[p.kind] += p.garrisoned_months;
        }
        return {{"max_organization", org}, {"max_support", sup}, {"active_months", active}, {"garrisoned_months", garrisoned}};
    }
};

// The funnel, from the events of the movements and the state of the world at the end.
json funnel(const sim::GameState& s) {
    struct Path {
        std::string kind;
        int founded_events = 0;
        bool organised = false, insurrection = false, civil_war = false;
        std::vector<std::string> events;
    };
    std::map<std::uint64_t, Path> paths;
    for (const sim::PoliticalEvent& e : s.political_events) {
        if (e.movement == 0) continue;
        const auto m = s.movements.find(e.movement);
        if (m == s.movements.end()) continue;
        Path& p = paths[e.movement];
        p.kind = m->second.kind;
        if (e.kind == "movement_founded" && ++p.founded_events >= 2) p.organised = true;  // the birth, then the step to "movement"
        if (e.kind == "insurrection") p.insurrection = true;
        if (e.kind == "civil_war") p.civil_war = true;
        p.events.push_back(e.kind);
    }
    std::map<std::string, std::map<std::string, long>> by_kind;  // kind -> counter
    std::map<std::string, std::map<std::string, long>> ends;     // kind -> how it ended (with what preceded a dissolution)
    std::map<std::string, std::vector<int>> durations;
    for (const auto& [id, m] : s.movements) {
        const Path& p = paths[id];
        auto& k = by_kind[m.kind];
        ++k["born"];
        if (p.organised || (m.active() && m.stage != "opposition")) ++k["organised"];
        if (p.insurrection) ++k["insurrection"];
        if (p.civil_war) ++k["civil_war"];
        for (const std::string& e : p.events)
            if (e == "autonomy" || e == "compromise" || e == "repression" || e == "arrest" || e == "concession" || e == "amnesty" || e == "negotiation" ||
                e == "rebel_victory" || e == "government_victory" || e == "stalemate" || e == "movement_reactivated")
                ++k["event_" + e];
        if (m.active()) {
            ++ends[m.kind]["attivo a fine corsa: " + m.stage];
            continue;
        }
        durations[m.kind].push_back(months_of(m.founded, m.ended));
        std::string how = m.outcome.empty() ? std::string("(senza esito)") : m.outcome;
        if (how.rfind("sciolto", 0) == 0) {
            std::string before = "nessun intervento";
            for (const std::string& e : p.events)
                if (e == "autonomy" || e == "compromise" || e == "repression" || e == "arrest" || e == "concession" || e == "amnesty") before = e;
            how += " | ultimo intervento: " + before;
        }
        ++ends[m.kind][how];
    }
    json dur = json::object();
    for (auto& [k, v] : durations) {
        std::sort(v.begin(), v.end());
        long sum = 0;
        for (const int x : v) sum += x;
        dur[k] = {{"n", v.size()}, {"mean_months", v.empty() ? 0.0 : static_cast<double>(sum) / static_cast<double>(v.size())}, {"median_months", v.empty() ? 0 : v[v.size() / 2]}};
    }
    std::vector<int> wars;
    int wars_open = 0;
    for (const auto& [id, w] : s.civil_wars) {
        if (w.status == "ended") wars.push_back(months_of(w.started, w.ended));
        else ++wars_open;
    }
    long war_sum = 0;
    for (const int x : wars) war_sum += x;
    std::map<std::string, long> ai;
    for (const auto& [key, v] : s.ai_diagnostics)
        if (key.rfind("rebellion:", 0) == 0 || key.rfind("states:", 0) == 0 || key.rfind("throne:", 0) == 0) ai[key] = static_cast<long>(v);
    std::map<std::string, int> origins;
    const int dissolved = static_cast<int>(sim::dissolved_states(s).size());
    for (const std::string& t : sim::dynamic_states(s)) ++origins[s.identities.at(t).origin];
    int failed = 0;
    std::map<std::string, int> failed_why;
    for (const sim::LogEntry& l : s.log)
        if (l.kind == "rebellion" && l.text.find("vittoria senza fondazione") != std::string::npos) {
            ++failed;
            const auto at = l.text.find('(');
            ++failed_why[at == std::string::npos ? l.text : l.text.substr(at)];
        }
    int autonomous = 0;
    for (const auto& [id, d] : s.discontent) autonomous += d.autonomy != 0 ? 1 : 0;
    return {{"movements", by_kind},
            {"ends", ends},
            {"durations", dur},
            {"civil_wars", {{"ended", wars.size()}, {"open_at_end", wars_open}, {"mean_months", wars.empty() ? 0.0 : static_cast<double>(war_sum) / static_cast<double>(wars.size())}}},
            {"ai", ai},
            {"autonomous_provinces_at_end", autonomous},
            {"autonomous_regions_at_end", sim::autonomous_regions(s).size()},
            {"new_states", sim::dynamic_states(s).size()},
            {"new_states_by_origin", origins},
            {"dissolved_states", dissolved},
            {"failed_foundings", failed},
            {"failed_foundings_why", failed_why},
            {"invariants_broken", sim::check_invariants(s).size()}};
}

std::vector<std::uint64_t> seeds_from_env() {
    std::vector<std::uint64_t> out;
    if (const char* v = std::getenv("AETERNUM_ED32B_SEEDS")) {
        std::stringstream ss(v);
        std::string item;
        while (std::getline(ss, item, ','))
            if (!item.empty()) out.push_back(std::stoull(item));
    }
    if (out.empty()) out.push_back(1444);
    return out;
}

// A run: `years` years of the engine after `setup`, sampled every month; `hold` is applied before every month.
json run(Bench& b, std::uint64_t seed, int years, const std::function<void(sim::Simulation&)>& setup, const std::function<void(sim::GameState&, int)>& hold) {
    auto sim = start(b, seed);
    if (setup) setup(*sim);
    const sim::StateContext c = sctx(b);
    Samples samples;
    const auto t0 = clk::now();
    for (int m = 0; m < years * 12; ++m) {
        if (hold) hold(sim->state(), m);
        sim->advance(30);
        samples.take(sim->state(), *b.rules.rebellion, c);
    }
    json out = funnel(sim->state());
    out["seed"] = seed;
    out["years"] = years;
    out["ms"] = ms(t0, clk::now());
    out["samples"] = samples.to_json();
    out["checksum"] = sim->checksum();
    return out;
}

const std::vector<std::string> kCrisisStates{"CAS", "ING", "UNG", "BOH"};

}  // namespace

TEST(RebellionBalanceBench, Calibration) {
    const char* out = std::getenv("AETERNUM_ED32B_BENCH");
    if (!out) GTEST_SKIP() << "set AETERNUM_ED32B_BENCH=<file.json> to run";
    const std::string mode = std::getenv("AETERNUM_ED32B_MODE") ? std::getenv("AETERNUM_ED32B_MODE") : "ordinary";
    const std::string only = std::getenv("AETERNUM_ED32B_VARIANT") ? std::getenv("AETERNUM_ED32B_VARIANT") : "";
    const int default_years = mode == "ordinary" ? 50 : mode == "crisis" ? 30 : 20;
    const int years = std::getenv("AETERNUM_ED32B_YEARS") ? std::atoi(std::getenv("AETERNUM_ED32B_YEARS")) : default_years;
    Bench b;
    b.rules = sim::load_engine_rules(kRepo);
    std::string error;
    b.map = world::read_world_map(kRepo / "data/geo/build/world.aegeo", error);
    ASSERT_TRUE(b.map) << error;
    b.graph = sim::build_engine_graph(*b.map, kRepo, b.rules);
    json result{{"mode", mode}, {"years", years}};
    json runs = json::array();
    const auto seeds = seeds_from_env();

    if (mode == "ordinary") {
        for (const std::uint64_t seed : seeds) runs.push_back(run(b, seed, years, {}, {}));
    } else if (mode == "crisis") {
        // Conditions held on four AI states for the first five years (never the scenario's file), then let go.
        using Hold = std::function<void(sim::GameState&, int)>;
        using Setup = std::function<void(sim::Simulation&)>;
        auto each = [](sim::GameState& s, const std::function<void(const std::string&)>& f) {
            for (const std::string& t : kCrisisStates)
                if (s.countries.count(t) && s.polities.count(t)) f(t);
        };
        std::map<std::string, std::pair<Setup, Hold>> variants;
        variants["stability"] = {{}, [&](sim::GameState& s, int m) { if (m < 60) each(s, [&](const std::string& t) { s.countries.at(t).stability = -3000; }); }};
        variants["legitimacy"] = {{}, [&](sim::GameState& s, int m) { if (m < 60) each(s, [&](const std::string& t) { s.polities.at(t).legitimacy = 150; }); }};
        variants["crisis"] = {{}, [&](sim::GameState& s, int m) {
                                  if (m < 60) each(s, [&](const std::string& t) { s.polities.at(t).crisis.level = 3; s.polities.at(t).legitimacy = std::min(s.polities.at(t).legitimacy, 300); });
                              }};
        variants["taxes"] = {{}, [&](sim::GameState& s, int m) { if (m < 60) each(s, [&](const std::string& t) { s.countries.at(t).tax_level = 2; }); }};
        variants["contested"] = {[&](sim::Simulation& g) {
                                     sim::GameState& s = g.state();
                                     each(s, [&](const std::string& t) {
                                         s.polities.at(t).legitimacy = 150;
                                         const bool opened = sim::assess_contest(s, *b.rules.dynasty, t, true);
                                         ++s.ai_diagnostics[std::string("bench:contest_") + (opened ? "opened" : "not_opened")];
                                     });
                                 },
                                 {}};
        variants["external_war"] = {[&](sim::Simulation& g) {
                                        sim::GameState& s = g.state();
                                        for (const auto& [a, z] : std::vector<std::pair<std::string, std::string>>{{"CAS", "POR"}, {"ING", "FRA"}, {"UNG", "POL"}, {"BOH", "AUS"}})
                                            (void)sim::declare_war_on(s, *b.rules.diplomacy, *b.rules.military, a, z);
                                    },
                                    {}};
        variants["multiple"] = {{}, [&](sim::GameState& s, int m) {
                                    if (m < 60) each(s, [&](const std::string& t) {
                                        s.countries.at(t).stability = -2500;
                                        s.countries.at(t).tax_level = 2;
                                        s.polities.at(t).legitimacy = std::min(s.polities.at(t).legitimacy, 250);
                                    });
                                }};
        // Territorial: four provinces of each state taken by a neighbour's treaty at the start (the "ceded" cause the
        // simulation already has), then a stability crisis on the new owner.
        variants["ceded"] = {[&](sim::Simulation& g) {
                                 sim::GameState& s = g.state();
                                 for (const auto& [from, to] : std::vector<std::pair<std::string, std::string>>{{"FRA", "ING"}, {"POL", "UNG"}, {"AUS", "BOH"}, {"ARA", "CAS"}}) {
                                     const auto ps = cluster(b, s, from, 4);
                                     for (const std::string& p : ps) {
                                         sim::record_province_change(s, p, {s.today, "owner", 0, 0, from, to});
                                         s.ceded_from[p] = from;
                                         s.campaign.provinces.at(p).owner = to;
                                         s.campaign.provinces.at(p).controller.clear();
                                     }
                                 }
                             },
                             [&](sim::GameState& s, int m) { if (m < 60) each(s, [&](const std::string& t) { s.countries.at(t).stability = -2000; }); }};
        variants["autonomy"] = {[&](sim::Simulation& g) {
                                    sim::GameState& s = g.state();
                                    const sim::RebellionContext rc = rctx(b);
                                    each(s, [&](const std::string& t) {
                                        const auto ps = cluster(b, s, t, 3);
                                        if (ps.size() != 3) return;
                                        for (const std::string& p : ps) s.discontent[p].value = 450;
                                        const std::uint64_t id = sim::found_movement(s, rc, t, "independence", ps, {"ceded"});
                                        for (const std::string& p : ps) s.discontent[p].autonomy = s.today;
                                        s.movements.at(id).outcome = "richieste accolte: autonomia ottenuta";
                                        s.movements.at(id).stage = "ended";
                                        s.movements.at(id).ended = s.today;
                                    });
                                },
                                [&](sim::GameState& s, int m) { if (m >= 24 && m < 84) each(s, [&](const std::string& t) { s.countries.at(t).stability = -2500; }); }};
        for (const auto& [name, v] : variants) {
            if (!only.empty() && name != only) continue;
            for (const std::uint64_t seed : seeds) {
                json r = run(b, seed, years, v.first, v.second);
                r["variant"] = name;
                runs.push_back(r);
            }
        }
    } else {
        // Independence wars through the engine: an independence movement of CAS in civil war, with these conditions.
        struct War {
            std::size_t provinces = 3;
            int discontent = 700;
            std::function<void(sim::GameState&, const std::string& side)> after;
        };
        std::map<std::string, War> variants;
        variants["superior_state"] = {3, 700, {}};
        variants["equivalent_state"] = {3, 700, [&](sim::GameState& s, const std::string& side) {
                                            int rebels = 0;
                                            for (const auto& [id, a] : s.armies) rebels += a.owner == side ? a.men() : 0;
                                            int kept = 0;
                                            for (auto& [id, a] : s.armies) {
                                                if (a.owner != "CAS") continue;
                                                while (!a.regiments.empty() && kept + a.men() > rebels) a.regiments.pop_back();
                                                kept += a.men();
                                            }
                                            for (auto it = s.armies.begin(); it != s.armies.end();) it = it->second.owner == "CAS" && it->second.regiments.empty() ? s.armies.erase(it) : std::next(it);
                                        }};
        variants["weak_state"] = {3, 700, [&](sim::GameState& s, const std::string&) {
                                      for (auto it = s.armies.begin(); it != s.armies.end();) it = it->second.owner == "CAS" ? s.armies.erase(it) : std::next(it);
                                  }};
        variants["state_at_war_abroad"] = {3, 700, [&](sim::GameState& s, const std::string&) { (void)sim::declare_war_on(s, *b.rules.diplomacy, *b.rules.military, "CAS", "POR"); }};
        variants["rebels_hold_capital"] = {3, 700, [&](sim::GameState& s, const std::string& side) { s.campaign.provinces.at(s.campaign.nation("CAS")->capital).controller = side; }};
        // A state with a free army at home, four times the rebels: a copy of its first army stands in its capital.
        variants["superior_at_home"] = {3, 700, [&](sim::GameState& s, const std::string& side) {
                                          int rebels = 0;
                                          for (const auto& [aid, a] : s.armies) rebels += a.owner == side ? a.men() : 0;
                                          for (const auto& [aid, a] : s.armies)
                                              if (a.owner == "CAS") {
                                                  sim::Army copy = a;
                                                  copy.id = s.next_army_id++;
                                                  copy.province = s.campaign.nation("CAS")->capital;
                                                  copy.order = {};
                                                  copy.battle = 0;
                                                  while (copy.men() > 4 * std::max(rebels, 1) && copy.regiments.size() > 1) copy.regiments.pop_back();
                                                  s.armies[copy.id] = copy;
                                                  break;
                                              }
                                      }};
        variants["strong_support"] = {6, 850, {}};
        variants["limited_support"] = {2, 450, {}};
        for (const auto& [name, v] : variants) {
            if (!only.empty() && name != only) continue;
            for (const std::uint64_t seed : seeds) {
                auto sim = start(b, seed);
                sim::GameState& s = sim->state();
                const sim::RebellionContext rc = rctx(b);
                const auto ps = cluster(b, s, "CAS", v.provinces);
                for (const std::string& p : ps) s.discontent[p].value = v.discontent;
                const std::uint64_t id = sim::found_movement(s, rc, "CAS", "independence", ps, {"ceded"});
                s.movements.at(id).organization = 700;
                s.movements.at(id).stage = "movement";
                (void)sim::start_insurrection(s, rc, id);
                sim::start_civil_war(s, rc, id, "banco ED-3.2B");
                const std::string side = s.movements.at(id).side();
                for (const std::string& p : ps) s.campaign.provinces.at(p).controller = side;
                if (v.after) v.after(s, side);
                int month = 0;
                json stages = json::array();
                std::string last;
                for (; month < years * 12; ++month) {
                    const sim::RebelMovement& m = s.movements.at(id);
                    const std::string now = m.stage + (m.civil_war && s.civil_wars.count(m.civil_war) ? "/" + s.civil_wars.at(m.civil_war).status : "");
                    if (now != last) stages.push_back({{"month", month}, {"stage", now}});
                    last = now;
                    sim->advance(30);
                }
                std::string tag;
                for (const std::string& t : sim::dynamic_states(s))
                    if (s.identities.at(t).origin_movement == id) tag = t;
                const sim::RebelMovement& m = s.movements.at(id);
                std::vector<std::string> kinds;
                for (const sim::PoliticalEvent& e : s.political_events)
                    if (e.movement == id && e.kind != "rebel_army" && e.kind != "movement_spread" && e.kind != "movement_lost_support") kinds.push_back(e.kind);
                json armies = json::array();  // the forces at the end: where, how many, doing what
                for (const auto& [aid, a] : s.armies)
                    if (a.owner == "CAS" || a.owner == side) {
                        const world::ProvinceState* at = s.campaign.state(a.province);
                        armies.push_back({{"owner", a.owner == side ? std::string("rebels") : a.owner}, {"province", a.province}, {"men", a.men()},
                                          {"at_home", at && at->owner == "CAS"}, {"moving", a.moving()}, {"battle", a.battle != 0}});
                    }
                json r{{"variant", name},
                       {"seed", seed},
                       {"provinces", ps},
                       {"armies_end", armies},
                       {"external_wars_end", std::count_if(s.war_records.begin(), s.war_records.end(), [&](const sim::WarRecord& x) { return (x.a == "CAS" || x.b == "CAS") && sim::at_war(s, x.a, x.b); })},
                       {"years", years},
                       {"stages", stages},
                       {"movement_events", kinds},
                       {"stage_end", m.stage},
                       {"outcome", m.outcome},
                       {"months_active", m.active() ? years * 12 : months_of(m.founded, m.ended)},
                       {"founded", tag},
                       {"state_status_end", tag.empty() ? std::string() : sim::state_status(s, tag)},
                       {"autonomous_region_end", std::find_if(sim::autonomous_regions(s).begin(), sim::autonomous_regions(s).end(), [&](const sim::RebelMovement* x) { return x->id == id; }) !=
                                                     sim::autonomous_regions(s).end()},
                       {"funnel", funnel(s)},
                       {"checksum", sim->checksum()}};
                runs.push_back(r);
            }
        }
    }
    result["runs"] = runs;
    std::ofstream(out) << result.dump(1);
}

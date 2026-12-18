// ED-3.6 benchmarks and long campaigns (docs/reports/ED_3_6_DIPLOMATIC_REPORT.md). Not part of the normal suite: they
// run only with AETERNUM_ED36_BENCH set to a file the JSON results are written to. AETERNUM_ED36_YEARS (default 10) is
// the length of each campaign; AETERNUM_ED36_SEEDS (default "1444,7,2026") the seeds; the first seed runs twice (its
// checksums must be equal).
#include <gtest/gtest.h>

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>

#include <nlohmann/json.hpp>

#include "sim/diplomacy.hpp"
#include "sim/engine.hpp"
#include "sim/invariants.hpp"
#include "sim/state_formation.hpp"
#include "sim/territory.hpp"
#include "sim/treaties.hpp"
#include "test_support.hpp"
#include "world/campaign.hpp"
#include "world/world_map_io.hpp"

using namespace aeternum;
namespace fs = std::filesystem;
using nlohmann::json;
using clk = std::chrono::steady_clock;

namespace {

const fs::path kRepo = test::source_dir();

double ms_since(clk::time_point t0) { return std::chrono::duration<double, std::milli>(clk::now() - t0).count(); }

std::unique_ptr<sim::Simulation> engine_game(sim::EngineRules& rules, const world::WorldMap& map, std::shared_ptr<sim::MovementGraph> graph, std::uint64_t seed) {
    geo::IssueLog log;
    auto camp = world::load_campaign(kRepo / "data/campaigns/world_1444/campaign.json", log);
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = "VEN";
    setup.seed = seed;
    auto s = std::make_unique<sim::Simulation>(std::move(*camp), setup);
    sim::install_core_rules(*s);
    sim::schedule_documented_events(*s);
    (void)sim::install_engine_systems(*s, rules, &map, std::move(graph));
    return s;
}

std::vector<std::string> owned(const sim::GameState& s, const std::string& tag) {
    std::vector<std::string> out;
    for (const auto& [id, p] : s.campaign.provinces)
        if (p.owner == tag) out.push_back(id);
    return out;
}

// What the diplomacy of a campaign did, from its records.
json diplomatic_summary(const sim::GameState& s) {
    json r;
    std::map<std::string, int> in_force, archived, statuses, violations, recognitions, claims_by_origin, sources;
    for (const sim::Treaty& t : s.treaties) {
        ++in_force[t.type];
        ++sources[t.source];
    }
    for (const sim::Treaty& t : s.diplomacy.archive) {
        ++archived[t.type];
        ++statuses[t.status];
    }
    for (const sim::TreatyViolation& v : s.diplomacy.violations) ++violations[v.treaty_type + ":" + v.clause];
    for (const sim::RecognitionRecord& x : s.diplomacy.recognitions) ++recognitions[x.kind];
    for (const sim::ClaimRecord& c : s.territory.claims) ++claims_by_origin[c.origin + ":" + c.status];
    // Alliances made more than once between the same two states (oscillation), and the shortest life of one made in play.
    std::map<std::string, int> formed;
    int shortest = -1;
    for (const auto* list : {&s.treaties, &s.diplomacy.archive})
        for (const sim::Treaty& t : *list) {
            if (t.type != "alliance" || t.source != "game") continue;
            ++formed[std::min(t.a, t.b) + "|" + std::max(t.a, t.b)];
            if (t.ended != 0 && (shortest < 0 || t.ended - t.since < shortest)) shortest = t.ended - t.since;
        }
    int repeated = 0;
    for (const auto& [pair, n] : formed) repeated += n > 1 ? 1 : 0;
    int wars = 0;
    for (const world::Relation& x : s.campaign.relations) wars += x.type == "war" ? 1 : 0;
    r["treaties_in_force"] = in_force;
    r["treaty_sources_in_force"] = sources;
    r["archive_by_type"] = archived;
    r["archive_by_status"] = statuses;
    r["violations"] = violations;
    r["recognitions"] = recognitions;
    r["claims"] = claims_by_origin;
    r["trust_entries"] = s.diplomacy.trust.size();
    r["cooldowns"] = s.diplomacy.cooldowns.size();
    r["proposals_pending"] = s.proposals.size();
    r["alliance_pairs_made_twice"] = repeated;
    r["shortest_alliance_days"] = shortest;
    r["wars_open"] = wars;
    r["truces"] = s.truces.size();
    return r;
}

std::vector<std::uint64_t> seeds() {
    std::vector<std::uint64_t> out;
    const char* env = std::getenv("AETERNUM_ED36_SEEDS");
    std::stringstream in(env ? env : "1444,7,2026");
    for (std::string x; std::getline(in, x, ',');)
        if (!x.empty()) out.push_back(std::stoull(x));
    return out;
}

}  // namespace

TEST(DiplomacyBench, CostsCampaignsAndCrises) {
    const char* out_file = std::getenv("AETERNUM_ED36_BENCH");
    if (!out_file) GTEST_SKIP() << "set AETERNUM_ED36_BENCH=<file.json> to run";
    const int years = std::getenv("AETERNUM_ED36_YEARS") ? std::atoi(std::getenv("AETERNUM_ED36_YEARS")) : 10;
    sim::EngineRules rules = sim::load_engine_rules(kRepo);
    std::string error;
    auto map = world::read_world_map(kRepo / "data/geo/build/world.aegeo", error);
    ASSERT_TRUE(map) << error;
    auto graph = sim::build_engine_graph(*map, kRepo, rules);
    ASSERT_TRUE(graph && rules.diplomacy && rules.military);
    const sim::DiplomacyRules& dr = *rules.diplomacy;
    json out;

    // Costs of the single operations, and the archive full to its limit.
    {
        auto g = engine_game(rules, *map, graph, 1444);
        sim::GameState& s = g->state();
        constexpr int kSign = 5000;
        auto t0 = clk::now();
        for (int i = 0; i < kSign; ++i) {
            sim::Treaty t;
            t.type = "non_aggression";
            t.a = "CAS";
            t.b = "POR";
            t.until = s.today + 1000;
            const std::uint64_t id = sim::sign_treaty(s, std::move(t));
            (void)sim::end_treaty(s, id, "terminated", "prova di carico");
        }
        out["sign_and_end_us_each"] = ms_since(t0) * 1000.0 / kSign;
        out["archive_after"] = s.diplomacy.archive.size();
        constexpr int kOpinion = 20000;
        sim::change_trust(s, dr.treaties, "CAS", "POR", 30);
        t0 = clk::now();
        int sum = 0;
        for (int i = 0; i < kOpinion; ++i) sum += sim::opinion(s, dr, graph.get(), "CAS", "POR").total;
        out["opinion_us_each"] = ms_since(t0) * 1000.0 / kOpinion;
        (void)sum;
        constexpr int kWeights = 2000;
        const std::vector<std::string> cas = owned(s, "CAS");
        t0 = clk::now();
        int w = 0;
        for (int i = 0; i < kWeights; ++i) w += sim::cession_weight(s, dr.treaties, cas[static_cast<std::size_t>(i) % cas.size()], "CAS", "POR");
        out["cession_weight_us_each"] = ms_since(t0) * 1000.0 / kWeights;
        t0 = clk::now();
        for (int i = 0; i < 200; ++i) w += sim::guards_exclave(s, "CAS", "POR") ? 1 : 0;
        out["guards_exclave_us_each"] = ms_since(t0) * 1000.0 / 200;
        (void)w;
        while (s.diplomacy.violations.size() < sim::DiplomacyState::kRecordsMax) {
            sim::Treaty t;
            t.type = "military_access";
            t.a = "POR";
            t.b = "CAS";
            t.until = s.today + 1000;
            const std::uint64_t id = sim::sign_treaty(s, std::move(t));
            (void)sim::record_violation(s, dr, id, "passage", "POR", "CAS", "prova di carico");
        }
        t0 = clk::now();
        std::vector<std::string> lines;
        sim::check_diplomacy(s, lines);
        out["check_diplomacy_full_ms"] = ms_since(t0);
        out["check_diplomacy_lines"] = lines.size();
        t0 = clk::now();
        const auto v = sim::check_invariants(s);
        out["invariants_full_records_ms"] = ms_since(t0);
        out["invariants_full_records_violations"] = v.size();
        if (!v.empty()) out["invariants_full_records_first"] = v.front();
    }

    // A crisis: many states born in play across Europe, recognitions to be judged, then two years of the engine.
    {
        auto g = engine_game(rules, *map, graph, 1444);
        sim::GameState& s = g->state();
        const sim::StateContext c{&*rules.states, rules.statehood.get(), &*rules.politics, rules.dynasty.get(), rules.economy ? &*rules.economy : nullptr,
                                  &*rules.military, graph.get(), &*rules.rebellion, &*rules.diplomacy};
        std::map<std::string, std::size_t> index;
        for (std::size_t i = 0; i < map->provinces.size(); ++i) index[map->provinces[i].id] = i;
        int founded = 0;
        for (const std::string tag : {"CAS", "FRA", "POL", "TUR", "MOS", "COR", "DAN", "NAP", "MIL", "POR", "NOR"}) {
            if (!s.campaign.nation(tag)) continue;
            const std::string capital = s.campaign.nation(tag)->capital;
            int here = 0;
            for (const std::string& p : owned(s, tag)) {
                if (p == capital || here >= 3 || s.campaign.state(p)->owner != tag) continue;
                const auto at = index.find(p);
                if (at == index.end()) continue;
                std::string mate;
                for (const std::uint32_t nb : map->provinces[at->second].neighbors) {
                    if (nb >= map->provinces.size()) continue;
                    const std::string& id = map->provinces[nb].id;
                    const world::ProvinceState* o = s.campaign.state(id);
                    if (id != capital && o && o->owner == tag) {
                        mate = id;
                        break;
                    }
                }
                if (mate.empty()) continue;
                sim::FoundingRequest q;
                q.from = tag;
                q.provinces = {p, mate};
                q.origin = "secession";
                q.source = here % 2 == 0 ? "agreement" : "war";
                q.cause = "crisi di prova (ED-3.6)";
                q.continuity = "new";
                q.recognized_by_predecessor = here % 2 == 0;
                q.war_with_predecessor = here % 2 != 0;
                if (sim::found_state(s, c, q).ok) {
                    ++founded;
                    ++here;
                }
            }
        }
        out["crisis_states_founded"] = founded;
        const auto t0 = clk::now();
        g->advance(365 * 2);
        out["crisis_two_years_ms"] = ms_since(t0);
        const auto v = sim::check_invariants(s);
        out["crisis_violations"] = v.size();
        if (!v.empty()) out["crisis_first_violation"] = v.front();
        out["crisis_diplomacy"] = diplomatic_summary(s);
    }

    // Campaigns: each seed for `years`, the first seed twice.
    const std::vector<std::uint64_t> list = seeds();
    for (std::size_t i = 0; i <= list.size(); ++i) {
        const std::uint64_t seed = i == list.size() ? list.front() : list[i];
        auto g = engine_game(rules, *map, graph, seed);
        const auto t0 = clk::now();
        int worst = 0;
        std::size_t first_violation_year = 0;
        for (int y = 1; y <= years; ++y) {
            g->advance(365);
            const auto v = sim::check_invariants(g->state());
            if (!v.empty() && first_violation_year == 0) {
                first_violation_year = static_cast<std::size_t>(y);
                out["campaign_" + std::to_string(seed) + "_first_violation"] = v.front();
            }
            worst = std::max(worst, static_cast<int>(v.size()));
        }
        const double ms = ms_since(t0);
        json r;
        r["seed"] = seed;
        r["years"] = years;
        r["campaign_ms"] = ms;
        r["ms_per_year"] = ms / years;
        r["checksum"] = std::to_string(g->checksum());
        r["worst_year_violations"] = worst;
        r["first_violation_year"] = first_violation_year;
        r["diplomacy"] = diplomatic_summary(g->state());
        out[i == list.size() ? "campaign_repeat_" + std::to_string(seed) : "campaign_" + std::to_string(seed)] = r;
    }
    EXPECT_EQ(out["campaign_" + std::to_string(list.front())]["checksum"], out["campaign_repeat_" + std::to_string(list.front())]["checksum"]);
    std::ofstream(out_file) << out.dump(1) << "\n";
}

// ED-3.5 benchmarks (docs/reports/ED_3_5_TERRITORIAL_REPORT.md). Not part of the normal suite: they run only with
// AETERNUM_ED35_BENCH set to a file the JSON results are written to. AETERNUM_ED35_YEARS (default 10) is the length of
// the two campaigns run with the same seed (their checksums must be equal).
#include <gtest/gtest.h>

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <map>

#include <nlohmann/json.hpp>

#include "game/cartography.hpp"
#include "game/political_map.hpp"
#include "sim/engine.hpp"
#include "sim/invariants.hpp"
#include "sim/state_formation.hpp"
#include "sim/territory.hpp"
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

std::unique_ptr<sim::Simulation> engine_game(sim::EngineRules& rules, const world::WorldMap& map, std::shared_ptr<sim::MovementGraph> graph) {
    geo::IssueLog log;
    auto camp = world::load_campaign(kRepo / "data/campaigns/world_1444/campaign.json", log);
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = "VEN";
    setup.seed = 1444;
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

}  // namespace

TEST(TerritoryBench, CostsAndCampaigns) {
    const char* out_file = std::getenv("AETERNUM_ED35_BENCH");
    if (!out_file) GTEST_SKIP() << "set AETERNUM_ED35_BENCH=<file.json> to run";
    const int years = std::getenv("AETERNUM_ED35_YEARS") ? std::atoi(std::getenv("AETERNUM_ED35_YEARS")) : 10;
    sim::EngineRules rules = sim::load_engine_rules(kRepo);
    std::string error;
    auto map = world::read_world_map(kRepo / "data/geo/build/world.aegeo", error);
    ASSERT_TRUE(map) << error;
    auto graph = sim::build_engine_graph(*map, kRepo, rules);
    ASSERT_TRUE(graph);
    json out;

    {
        auto g = engine_game(rules, *map, graph);
        sim::GameState& s = g->state();
        const std::vector<std::string> cas = owned(s, "CAS");
        const std::string capital = s.campaign.nation("CAS")->capital;
        std::vector<std::string> ps;
        for (const std::string& id : cas)
            if (id != capital) ps.push_back(id);
        ASSERT_GE(ps.size(), 20u);

        // Occupation and liberation, as sim/military records them.
        constexpr int kOcc = 4000;
        auto t0 = clk::now();
        for (int i = 0; i < kOcc; ++i) {
            const std::string& p = ps[static_cast<std::size_t>(i) % ps.size()];
            world::ProvinceState& st = s.campaign.provinces.at(p);
            const std::string before = st.controller, after = before.empty() ? "POR" : std::string();
            st.controller = after;
            sim::record_province_change(s, p, {s.today, "controller", 0, 0, before, after});
        }
        out["occupation_us_each"] = ms_since(t0) * 1000.0 / kOcc;
        for (const std::string& p : ps) s.campaign.provinces.at(p).controller.clear();

        // Single cessions, back and forth.
        constexpr int kCede = 1000;
        t0 = clk::now();
        for (int i = 0; i < kCede; ++i) {
            const std::string& p = ps[static_cast<std::size_t>(i) % ps.size()];
            sim::TransferRequest q;
            q.provinces = {p};
            q.to = s.campaign.state(p)->owner == "CAS" ? "POR" : "CAS";
            q.kind = "cession";
            q.category = "diplomatic";
            q.cession = sim::CessionMark::Record;
            ASSERT_TRUE(sim::transfer_provinces(s, q).ok) << sim::validate_transfer(s, q);
        }
        out["cession_us_each"] = ms_since(t0) * 1000.0 / kCede;

        // Transfers of 20 provinces at once.
        constexpr int kMulti = 100;
        const std::vector<std::string> twenty(ps.begin(), ps.begin() + 20);
        t0 = clk::now();
        for (int i = 0; i < kMulti; ++i) {
            sim::TransferRequest q;
            q.provinces = twenty;
            q.to = i % 2 == 0 ? "COR" : "CAS";  // COR = Aragon in the 1444 data
            q.kind = "cession";
            ASSERT_TRUE(sim::transfer_provinces(s, q).ok) << sim::validate_transfer(s, q);
        }
        out["transfer_20_us_each"] = ms_since(t0) * 1000.0 / kMulti;

        // Continuity: one state, every state.
        constexpr int kShape = 200;
        t0 = clk::now();
        std::size_t parts = 0;
        for (int i = 0; i < kShape; ++i) parts += sim::territory_shape(s, *map, "CAS").parts.size();
        out["shape_one_state_us_each"] = ms_since(t0) * 1000.0 / kShape;
        t0 = clk::now();
        const auto shapes = sim::territory_shapes(s, *map);
        out["shapes_all_states_ms"] = ms_since(t0);
        out["shapes_states"] = shapes.size();
        int exclaves = 0, enclaves = 0;
        for (const auto& [tag, sh] : shapes) {
            exclaves += sh.exclaves;
            enclaves += sh.enclaves;
        }
        out["scenario_exclaves"] = exclaves;
        out["scenario_enclaves"] = enclaves;
        (void)parts;

        // The chronology, full to its limit: reading a state's and a province's events.
        while (s.territory.events.size() < sim::kTerritoryEventsMax) {
            const std::string& p = ps[s.territory.events.size() % ps.size()];
            world::ProvinceState& st = s.campaign.provinces.at(p);
            const std::string before = st.controller, after = before.empty() ? "POR" : std::string();
            st.controller = after;
            sim::record_province_change(s, p, {s.today, "controller", 0, 0, before, after});
        }
        for (const std::string& p : ps) s.campaign.provinces.at(p).controller.clear();
        constexpr int kRead = 200;
        t0 = clk::now();
        std::size_t n = 0;
        for (int i = 0; i < kRead; ++i) n += sim::territorial_events_of_state(s, "CAS", 12).size() + sim::territorial_events_of_province(s, ps[0], 8).size();
        out["chronology_read_us_each"] = ms_since(t0) * 1000.0 / kRead;
        out["chronology_events"] = s.territory.events.size();
        t0 = clk::now();
        const auto v = sim::check_invariants(s);
        out["invariants_full_chronology_ms"] = ms_since(t0);
        out["invariants_violations"] = v.size();
        (void)n;
    }

    // The border of the map after one change (game::PoliticalMap, as F3 + Shift+click and the political mode use it).
    {
        geo::IssueLog log;
        auto camp = world::load_campaign(kRepo / "data/campaigns/world_1444/campaign.json", log);
        ASSERT_TRUE(camp);
        const game::ProvinceEdges edges = game::shared_province_edges(*map);
        game::PoliticalMap pm(*map, edges);
        pm.rebuild(&*camp);
        std::vector<std::string> cas;
        for (const auto& [id, p] : camp->provinces)
            if (p.owner == "CAS") cas.push_back(id);
        constexpr int kBorder = 200;
        auto t0 = clk::now();
        for (int i = 0; i < kBorder; ++i) {
            const std::string& p = cas[static_cast<std::size_t>(i) % cas.size()];
            (void)pm.set_owner(*camp, p, i % 2 == 0 ? "POR" : "CAS");
        }
        out["border_update_us_each"] = ms_since(t0) * 1000.0 / kBorder;
    }

    // Many states born in play: secessions of single provinces across Europe, then a year of the engine.
    {
        auto g = engine_game(rules, *map, graph);
        sim::GameState& s = g->state();
        const sim::StateContext c{&*rules.states, rules.statehood.get(), &*rules.politics, rules.dynasty.get(), rules.economy ? &*rules.economy : nullptr,
                                  &*rules.military, graph.get(), &*rules.rebellion, &*rules.diplomacy};
        int founded = 0;
        auto t0 = clk::now();
        // ED-3.3 asks at least 2 provinces: pairs of land neighbours (the map's adjacencies) of the same owner.
        std::map<std::string, std::size_t> index;
        for (std::size_t i = 0; i < map->provinces.size(); ++i) index[map->provinces[i].id] = i;
        for (const std::string tag : {"CAS", "FRA", "POL", "TUR", "MOS", "COR", "DAN", "NAP", "VEN", "MIL", "POR", "NOR"}) {
            if (!s.campaign.nation(tag)) continue;
            const std::string capital = s.campaign.nation(tag)->capital;
            int here = 0;
            for (const std::string& p : owned(s, tag)) {
                if (p == capital || here >= 5 || s.campaign.state(p)->owner != tag) continue;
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
                q.source = "agreement";
                q.cause = "prova di carico (ED-3.5)";
                q.continuity = "new";
                q.recognized_by_predecessor = true;
                const sim::ChangeResult r = sim::found_state(s, c, q);
                if (r.ok) {
                    ++founded;
                    ++here;
                } else if (!out.contains("dynamic_first_refusal")) {
                    out["dynamic_first_refusal"] = tag + " " + p + ": " + r.reason;
                }
            }
        }
        out["dynamic_states_founded"] = founded;
        out["dynamic_states_found_ms"] = ms_since(t0);
        t0 = clk::now();
        const auto shapes = sim::territory_shapes(s, *map);
        out["dynamic_shapes_all_ms"] = ms_since(t0);
        t0 = clk::now();
        g->advance(365);
        out["dynamic_year_ms"] = ms_since(t0);
        out["dynamic_year_violations"] = sim::check_invariants(s).size();
        out["dynamic_year_events"] = s.territory.events.size();
    }

    // Campaigns: the yearly cost with the territory as the game runs it, twice with the same seed.
    for (int round = 1; round <= 2; ++round) {
        auto g = engine_game(rules, *map, graph);
        const auto t0 = clk::now();
        g->advance(365 * years);
        const double ms = ms_since(t0);
        json r;
        r["years"] = years;
        r["campaign_ms"] = ms;
        r["ms_per_year"] = ms / years;
        r["events"] = g->state().territory.events.size();
        std::map<std::string, int> kinds;
        int owner_changes = 0;
        for (const sim::TerritorialEvent& e : g->state().territory.events) {
            ++kinds[e.kind];
            for (const sim::TerritorialChange& ch : e.changes) owner_changes += ch.owner_before != ch.owner_after ? 1 : 0;
        }
        r["events_by_kind"] = kinds;
        r["owner_changes"] = owner_changes;
        r["claims_records"] = g->state().territory.claims.size();
        r["checksum"] = std::to_string(g->checksum());
        r["violations"] = sim::check_invariants(g->state()).size();
        out["campaign_round_" + std::to_string(round)] = r;
    }
    EXPECT_EQ(out["campaign_round_1"]["checksum"], out["campaign_round_2"]["checksum"]);
    std::ofstream(out_file) << out.dump(1) << "\n";
}

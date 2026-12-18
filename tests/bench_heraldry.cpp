// ED-3.4 benchmarks (docs/reports/phase-ed-3.4/ED_3_4_REPORT.md). Not part of the normal suite: they run only with
// AETERNUM_ED34_BENCH set to a file the JSON results are written to. AETERNUM_ED34_YEARS (default 10) is the length of
// the campaigns run with and without the heraldry (same seed: the checksums must be equal).
#include <gtest/gtest.h>

#include <chrono>
#include <cstdlib>
#include <fstream>

#include <nlohmann/json.hpp>

#include "game/emblems.hpp"
#include "heraldry/composition.hpp"
#include "sim/engine.hpp"
#include "sim/heraldry_evolution.hpp"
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

double ms_since(clk::time_point t0) { return std::chrono::duration<double, std::milli>(clk::now() - t0).count(); }

std::unique_ptr<sim::Simulation> engine_game(sim::EngineRules rules, const world::WorldMap& map, std::shared_ptr<sim::MovementGraph> graph) {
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

}  // namespace

TEST(HeraldryBench, CostsAndCampaigns) {
    const char* out_file = std::getenv("AETERNUM_ED34_BENCH");
    if (!out_file) GTEST_SKIP() << "set AETERNUM_ED34_BENCH=<file.json> to run";
    const int years = std::getenv("AETERNUM_ED34_YEARS") ? std::atoi(std::getenv("AETERNUM_ED34_YEARS")) : 10;
    json out;
    geo::IssueLog log;
    const auto catalog = heraldry::load_catalog(kRepo / "data/heraldry/catalog.json", log);
    ASSERT_TRUE(catalog);

    // Generation and drawing.
    constexpr int kN = 2000;
    auto t0 = clk::now();
    std::vector<heraldry::Composition> made;
    int fallbacks = 0;
    for (int i = 0; i < kN; ++i) {
        heraldry::GenerateInput in;
        in.tradition = i % 3 == 0 ? "banner" : "shield";
        in.colour = {static_cast<std::uint8_t>(i * 37), static_cast<std::uint8_t>(i * 91), static_cast<std::uint8_t>(i * 53)};
        in.seed = heraldry::hash_text("bench:" + std::to_string(i));
        const heraldry::Generated g = heraldry::generate(*catalog, in);
        fallbacks += g.fallback ? 1 : 0;
        made.push_back(g.composition);
    }
    out["generate_us_each"] = ms_since(t0) * 1000.0 / kN;
    out["generate_fallbacks"] = fallbacks;
    t0 = clk::now();
    for (int i = 0; i < 200; ++i) (void)heraldry::render(*catalog, made[static_cast<std::size_t>(i)], heraldry::Variant::Principal, game::kCompositionHeight);
    out["render_128px_ms_each"] = ms_since(t0) / 200.0;
    t0 = clk::now();
    for (int i = 0; i < 200; ++i) (void)heraldry::render(*catalog, made[static_cast<std::size_t>(i)], heraldry::Variant::Principal, 20);
    out["render_20px_ms_each"] = ms_since(t0) / 200.0;
    t0 = clk::now();
    for (int i = 0; i < 200; ++i) (void)heraldry::render_flag(*catalog, made[static_cast<std::size_t>(i)], 64);
    out["render_flag_64px_ms_each"] = ms_since(t0) / 200.0;
    t0 = clk::now();
    double sum = 0;
    for (std::size_t i = 0; i < 300; ++i)
        for (std::size_t j = 0; j < 300; ++j) sum += heraldry::similarity(made[i], made[j]);
    out["similarity_ns_each"] = ms_since(t0) * 1e6 / 90000.0;
    EXPECT_GT(sum, 0);

    // Campaigns with and without the heraldry: the same checksum, the cost of the daily system, the history lookups.
    sim::EngineRules rules = sim::load_engine_rules(kRepo);
    std::string error;
    const auto map = world::read_world_map(kRepo / "data/geo/build/world.aegeo", error);
    ASSERT_TRUE(map) << error;
    const auto graph = sim::build_engine_graph(*map, kRepo, rules);
    sim::EngineRules without = rules;
    without.heraldry.reset();
    for (int round = 0; round < 2; ++round) {  // the second round is the one compared (warm caches)
        auto a = engine_game(rules, *map, graph);
        auto b = engine_game(without, *map, graph);
        t0 = clk::now();
        a->advance(365 * years);
        const double with_ms = ms_since(t0);
        t0 = clk::now();
        b->advance(365 * years);
        const double without_ms = ms_since(t0);
        json r;
        r["years"] = years;
        r["with_heraldry_ms"] = with_ms;
        r["without_heraldry_ms"] = without_ms;
        r["checksum_equal"] = a->checksum() == b->checksum();
        EXPECT_EQ(a->checksum(), b->checksum());
        const sim::GameState& s = a->state();
        r["identities"] = s.heraldry.identities.size();
        r["versions"] = s.heraldry.versions.size();
        r["tenures"] = s.heraldry.tenures.size();
        r["movement_symbols"] = s.heraldry.movements.size();
        int changed = 0;
        std::map<std::string, int> by_change;
        for (const auto& [id, v] : s.heraldry.versions) {
            ++by_change[v.change];
            changed += v.initial ? 0 : 1;
        }
        r["versions_adopted_in_play"] = changed;
        r["versions_by_change"] = by_change;
        r["similar_pairs_over_0_85"] = sim::similar_identities(s, 0.85).size();
        t0 = clk::now();
        std::size_t seen = 0;
        for (int k = 0; k < 20; ++k)
            for (const world::Nation& n : s.campaign.nations) seen += sim::heraldic_history(s, n.tag).size();
        r["history_lookup_us_each"] = ms_since(t0) * 1000.0 / (20.0 * static_cast<double>(s.campaign.nations.size()));
        EXPECT_GT(seen, 0u);
        t0 = clk::now();
        const std::uint64_t d = sim::heraldry_digest(s);
        r["digest_ms"] = ms_since(t0);
        EXPECT_NE(d, 0u);
        out["campaign_round_" + std::to_string(round + 1)] = r;
    }
    std::ofstream(out_file) << out.dump(1) << "\n";
}

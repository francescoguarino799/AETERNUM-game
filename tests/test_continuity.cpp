// ED-3.7B: continuity of a campaign across saves. A game saved, loaded and continued must be the same game as the one
// that was never saved: the same checksum and the same saved state, day after day.
//
// AETERNUM_CONTINUITY_PROBE=1 runs a diagnostic that reports the first day and the first fields where the two diverge.

#include <gtest/gtest.h>

#include <cstdlib>
#include <set>
#include <fstream>
#include <nlohmann/json.hpp>

#include "save_test_support.hpp"
#include "sim/chronicle.hpp"
#include "sim/diplomacy.hpp"
#include "sim/engine.hpp"
#include "sim/save.hpp"
#include "test_support.hpp"
#include "world/campaign.hpp"
#include "world/world_map_io.hpp"

using namespace aeternum;
namespace fs = std::filesystem;
using nlohmann::json;

namespace {

const fs::path kRepo = test::source_dir();

struct World {
    sim::EngineRules rules;
    std::optional<world::WorldMap> map;
    std::shared_ptr<sim::MovementGraph> graph;
};
const World* world_or_null() {
    static const std::unique_ptr<World> w = []() -> std::unique_ptr<World> {
        if (!fs::exists(kRepo / "data/geo/build/world.aegeo")) return nullptr;
        auto x = std::make_unique<World>();
        x->rules = sim::load_engine_rules(kRepo);
        std::string error;
        x->map = world::read_world_map(kRepo / "data/geo/build/world.aegeo", error);
        if (!x->map || !x->rules.military || !x->rules.politics || !x->rules.statehood || !x->rules.states || !x->rules.diplomacy) return nullptr;
        x->graph = sim::build_engine_graph(*x->map, kRepo, x->rules);
        return x->graph ? std::move(x) : nullptr;
    }();
    return w.get();
}
#define NEED_WORLD()                                                   \
    const World* W = world_or_null();                                  \
    if (!W) GTEST_SKIP() << "world map not imported or rules missing"; \
    const World& w = *W

std::unique_ptr<sim::Simulation> make_game(const World& w, std::uint64_t seed) {
    geo::IssueLog log;
    auto camp = world::load_campaign(kRepo / "data/campaigns/world_1444/campaign.json", log);
    EXPECT_TRUE(camp.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = "VEN";
    setup.seed = seed;
    auto s = std::make_unique<sim::Simulation>(std::move(*camp), setup);
    sim::install_core_rules(*s);
    sim::schedule_documented_events(*s);
    (void)sim::install_engine_systems(*s, const_cast<World&>(w).rules, &*w.map, w.graph);
    return s;
}

// The game as the application loads it: load_save, the core rules, the engine systems.
std::unique_ptr<sim::Simulation> reload(const World& w, const sim::Simulation& g, const fs::path& file) {
    std::string error;
    EXPECT_TRUE(sim::write_save(g, {}, file, error)) << error;
    std::vector<std::string> warnings;
    auto b = sim::load_save(file, kRepo, error, warnings);
    EXPECT_TRUE(b.has_value()) << error;
    if (!b) return nullptr;
    auto out = std::make_unique<sim::Simulation>(std::move(*b));
    sim::install_core_rules(*out);
    (void)sim::install_engine_systems(*out, const_cast<World&>(w).rules, &*w.map, w.graph);
    return out;
}

// The saved state without its meta (time of writing, integrity): what must be equal in two equal games.
json state_of(const sim::Simulation& g) {
    std::string error;
    auto text = sim::save_text(g, {}, error);
    EXPECT_TRUE(text.has_value()) << error;
    json j = json::parse(*text);
    j.erase("meta");
    return j;
}

std::string first_ops(const json& patch, std::size_t n) {
    std::string out;
    for (std::size_t i = 0; i < patch.size() && i < n; ++i) out += "  " + patch[i].dump().substr(0, 400) + "\n";
    return out;
}

// "" when the two games are the same game: the same checksum and the same saved state; else the first differences.
std::string difference(const sim::Simulation& a, const sim::Simulation& b) {
    const json patch = json::diff(state_of(a), state_of(b));
    if (a.checksum() == b.checksum() && patch.empty()) return {};
    return "checksum " + std::string(a.checksum() == b.checksum() ? "equal" : "different") + ", " + std::to_string(patch.size()) + " differences\n" + first_ops(patch, 10);
}

// What happened today in the never saved game, among the moments a save must survive.
std::string moment_of_today(const sim::GameState& s) {
    static const std::set<std::string> rebellion{"insurrection", "rebel_army", "civil_war", "independence_war"};
    for (auto it = s.chronicle.events.rbegin(); it != s.chronicle.events.rend() && it->day == s.today; ++it) {
        if (it->kind == "war_declared") return "war";
        if (it->kind == "succession") return "succession";
        if (rebellion.count(it->kind)) return "rebellion";
        if (it->category == "territory" && (it->kind == "cession" || it->kind == "annexation")) return "transfer";
    }
    return {};
}

}  // namespace

TEST(Continuity37B, ProbeFirstDivergenceAfterLoading) {
    if (!std::getenv("AETERNUM_CONTINUITY_PROBE")) GTEST_SKIP() << "diagnostic: set AETERNUM_CONTINUITY_PROBE=1";
    NEED_WORLD();
    const int at = std::getenv("AETERNUM_PROBE_AT") ? std::atoi(std::getenv("AETERNUM_PROBE_AT")) : 200;
    const int days = std::getenv("AETERNUM_PROBE_DAYS") ? std::atoi(std::getenv("AETERNUM_PROBE_DAYS")) : 120;
    const std::uint64_t seed = std::getenv("AETERNUM_PROBE_SEED") ? std::strtoull(std::getenv("AETERNUM_PROBE_SEED"), nullptr, 10) : 1444;
    const auto dir = test::temp_dir("continuity_probe");
    fs::remove_all(dir);
    fs::create_directories(dir);
    auto a = make_game(w, seed);
    a->advance(at);
    auto b = reload(w, *a, dir / "b.json");
    ASSERT_TRUE(b);
    {
        const json patch = json::diff(state_of(*a), state_of(*b));
        std::printf("after loading (day %d): checksum %016llx / %016llx, %zu differences\n%s", at, static_cast<unsigned long long>(a->checksum()),
                    static_cast<unsigned long long>(b->checksum()), patch.size(), first_ops(patch, 30).c_str());
    }
    for (int d = 1; d <= days; ++d) {
        a->advance(1);
        b->advance(1);
        const bool same_sum = a->checksum() == b->checksum();
        const json sa = state_of(*a), sb = state_of(*b);
        const json patch = json::diff(sa, sb);
        if (!same_sum || !patch.empty()) {
            std::printf("first divergence: day %d after loading (%s), checksum %s, %zu differences in the saved state\n%s", d,
                        sim::format_iso(a->state().date()).c_str(), same_sum ? "equal" : "different", patch.size(), first_ops(patch, 60).c_str());
            std::ofstream(dir / "a.json") << sa.dump(1);
            std::ofstream(dir / "b.json") << sb.dump(1);
            std::printf("states written in %s\n", dir.generic_string().c_str());
            return;
        }
    }
    std::printf("no divergence in %d days after loading on day %d\n", days, at);
}

// The cause found by the probe: the route of a march was derived and found again after loading, on another day and so
// under another season, and could go another way (seed 1444, day 200: an army of VIJ went through Andhra Pradesh
// instead of entering Telangana). Since format 35 the route taken is saved.
TEST(Continuity37B, ARouteAfterLoadingIsTheRouteTaken) {
    NEED_WORLD();
    const auto dir = test::temp_dir("continuity_route");
    fs::remove_all(dir);
    fs::create_directories(dir);
    auto a = make_game(w, 1444);
    a->advance(200);
    auto b = reload(w, *a, dir / "b.json");
    ASSERT_TRUE(b);
    int moving = 0;
    for (const auto& [id, army] : a->state().armies) {
        if (!army.moving()) continue;
        ++moving;
        const auto it = b->state().armies.find(id);
        ASSERT_NE(it, b->state().armies.end());
        EXPECT_EQ(it->second.order.path, army.order.path) << "army " << id;
    }
    EXPECT_GT(moving, 0);
    a->advance(30);
    b->advance(30);
    EXPECT_EQ(difference(*a, *b), "");
    fs::remove_all(dir);
}

// ED-3.7B.2: three seeds, the game saved and loaded again and again (each load from the previous load), at the boundaries
// of the calendar and on the day of the first war, succession, revolt and transfer of provinces; compared every day with
// the game never saved (checksum) and at the end (the whole state). AETERNUM_CONTINUITY_LONG=1: two years, a load every
// 120 days too and the whole state compared at every load (about 4 minutes; the normal run takes about 1).
TEST(Continuity37B, ASeedSavedAndLoadedAgainAndAgainIsTheGameNeverSaved) {
    NEED_WORLD();
    const auto dir = test::temp_dir("continuity_cycles");
    fs::remove_all(dir);
    fs::create_directories(dir);
    const std::set<int> boundaries{0, 30, 31, 364, 365};  // start; before and after the first monthly and yearly update
    const bool long_run = std::getenv("AETERNUM_CONTINUITY_LONG") != nullptr;
    const int horizon = long_run ? 730 : 400;
    for (const std::uint64_t seed : {1444ULL, 7ULL, 2026ULL}) {
        auto a = make_game(w, seed);
        auto b = make_game(w, seed);
        std::set<std::string> seen;
        int loads = 0;
        for (int d = 0; d <= horizon; ++d) {
            std::string why;
            if (boundaries.count(d)) why = "boundary";
            else if (const std::string m = moment_of_today(a->state()); !m.empty() && seen.insert(m).second) why = m;
            else if (long_run && d % 120 == 0) why = "every 120 days";
            if (!why.empty()) {
                b = reload(w, *b, dir / ("b" + std::to_string(loads % 2) + ".json"));
                ASSERT_TRUE(b);
                ++loads;
                ASSERT_EQ(a->checksum(), b->checksum()) << "seed " << seed << ", loaded on day " << d << " (" << why << ")";
                if (long_run) ASSERT_EQ(difference(*a, *b), "") << "seed " << seed << ", loaded on day " << d << " (" << why << ")";
            }
            if (d == horizon) break;
            a->advance(1);
            b->advance(1);
            ASSERT_EQ(a->checksum(), b->checksum()) << "seed " << seed << ", day " << d + 1;
        }
        EXPECT_EQ(difference(*a, *b), "") << "seed " << seed;
        std::string moments;
        for (const std::string& m : seen) moments += " " + m;
        std::printf("seed %llu: %d loads, moments:%s\n", static_cast<unsigned long long>(seed), loads, moments.c_str());
        EXPECT_GE(loads, 5) << "seed " << seed;
    }
    fs::remove_all(dir);
}

// A war declared by the player the day before the save: the war, its chronicle and what follows are the same.
TEST(Continuity37B, AWarDeclaredBeforeTheSaveGoesOnTheSame) {
    NEED_WORLD();
    const auto dir = test::temp_dir("continuity_war");
    fs::remove_all(dir);
    fs::create_directories(dir);
    auto a = make_game(w, 1444);
    a->advance(200);
    ASSERT_TRUE(sim::declare_war_on(a->state(), *w.rules.diplomacy, *w.rules.military, "CAS", "POR").ok);
    a->advance(1);
    auto b = reload(w, *a, dir / "b.json");
    ASSERT_TRUE(b);
    a->advance(90);
    b->advance(90);
    EXPECT_EQ(difference(*a, *b), "");
    fs::remove_all(dir);
}

// The chronicle after loading: the same events (count, ids, days, categories, provenance, links, order), none twice, and
// indexing it again changes neither the register nor what the queries return.
TEST(Continuity37B, TheChronicleComesBackWholeAndIndexingAgainChangesNothing) {
    NEED_WORLD();
    const auto dir = test::temp_dir("continuity_chronicle");
    fs::remove_all(dir);
    fs::create_directories(dir);
    auto a = make_game(w, 7);
    a->advance(365);
    auto b = reload(w, *a, dir / "b.json");
    ASSERT_TRUE(b);
    const auto& ea = a->state().chronicle.events;
    const auto& eb = b->state().chronicle.events;
    ASSERT_EQ(ea.size(), eb.size());
    std::set<std::string> keys;
    for (std::size_t i = 0; i < ea.size(); ++i) {
        EXPECT_EQ(eb[i].id, i + 1);
        EXPECT_EQ(eb[i].id, ea[i].id);
        EXPECT_EQ(eb[i].day, ea[i].day);
        EXPECT_EQ(eb[i].category, ea[i].category);
        EXPECT_EQ(eb[i].kind, ea[i].kind);
        EXPECT_EQ(eb[i].importance, ea[i].importance);
        EXPECT_EQ(eb[i].provenance, ea[i].provenance);
        EXPECT_EQ(eb[i].related, ea[i].related);
        EXPECT_EQ(eb[i].episode, ea[i].episode);
        EXPECT_EQ(eb[i].war, ea[i].war);
        if (i > 0) EXPECT_LE(eb[i - 1].day, eb[i].day);
        if (eb[i].source_id) EXPECT_TRUE(keys.insert(eb[i].source + ":" + std::to_string(eb[i].source_id)).second) << "twice: " << eb[i].id;
    }
    const auto page = [](const sim::GameState& s) {
        sim::ChronicleQuery q;
        q.min_importance = 2;
        q.newest_first = true;
        std::vector<std::uint64_t> ids;
        const sim::ChroniclePage p = sim::query_chronicle(s, q, 0, 200);
        for (const sim::ChronicleEvent* e : p.events) ids.push_back(e->id);
        ids.push_back(p.total);
        return ids;
    };
    const json before = state_of(*b)["state"]["chronicle"];
    const auto pa = page(a->state()), pb = page(b->state());
    EXPECT_EQ(pa, pb);
    sim::index_chronicle(b->state());
    sim::index_chronicle(b->state());
    EXPECT_EQ(state_of(*b)["state"]["chronicle"], before);
    EXPECT_EQ(page(b->state()), pb);
    EXPECT_EQ(state_of(*a)["state"]["chronicle"], before);
    fs::remove_all(dir);
}

// Format 34 had no routes: such a save loads as before (each route found again on the first day), and a route that does
// not go on from the province being entered is ignored, never followed.
TEST(Continuity37B, AFormat34SaveLoadsAndARouteThatDoesNotFitIsFoundAgain) {
    NEED_WORLD();
    const auto dir = test::temp_dir("continuity_format34");
    fs::remove_all(dir);
    fs::create_directories(dir);
    auto a = make_game(w, 1444);
    a->advance(200);
    std::string error;
    ASSERT_TRUE(sim::write_save(*a, {}, dir / "a.json", error)) << error;
    json save;
    std::ifstream(dir / "a.json") >> save;
    int with_route = 0;
    for (const json& army : save["state"]["armies"]) with_route += army.contains("path") ? 1 : 0;
    ASSERT_GT(with_route, 1);
    json old = save;
    for (json& army : old["state"]["armies"]) army.erase("path");
    old["meta"]["format"] = 34;
    test::reseal_save(old);
    std::ofstream(dir / "old.json") << old.dump(1);
    json odd = save;
    std::uint64_t odd_army = 0;
    for (json& army : odd["state"]["armies"])
        if (army.contains("path")) {
            army["path"] = json::array({"no_such_province", army["destination"]});
            odd_army = army["id"].get<std::uint64_t>();
            break;
        }
    test::reseal_save(odd);
    std::ofstream(dir / "odd.json") << odd.dump(1);
    std::vector<std::string> warnings;
    sim::SaveMeta meta;
    auto from_old = sim::load_save(dir / "old.json", kRepo, error, warnings, &meta);
    ASSERT_TRUE(from_old.has_value()) << error;
    EXPECT_EQ(meta.migrated_from, 34);
    // ED-3.8: the player is told, without being stopped, that some armies may find their route again.
    EXPECT_TRUE(std::any_of(warnings.begin(), warnings.end(), [](const std::string& x) { return x.find("percorsi degli eserciti") != std::string::npos; }));
    EXPECT_EQ(from_old->checksum(), a->checksum());
    for (const auto& [id, army] : from_old->state().armies) EXPECT_TRUE(army.order.path.empty()) << id;
    auto from_odd = sim::load_save(dir / "odd.json", kRepo, error, warnings);
    ASSERT_TRUE(from_odd.has_value()) << error;
    EXPECT_TRUE(from_odd->state().armies.at(odd_army).order.path.empty());
    sim::install_core_rules(*from_old);
    (void)sim::install_engine_systems(*from_old, const_cast<World&>(w).rules, &*w.map, w.graph);
    from_old->advance(5);  // the routes are found again, as before format 35
    int found = 0;
    for (const auto& [id, army] : from_old->state().armies) found += army.moving() && !army.order.path.empty() ? 1 : 0;
    EXPECT_GT(found, 0);
    fs::remove_all(dir);
}

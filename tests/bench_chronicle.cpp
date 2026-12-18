// ED-3.7 benchmarks, long campaigns and the stress of the chronicle (docs/reports/ED_3_7_CHRONICLE_REPORT.md). Not part of
// the normal suite: they run only with AETERNUM_ED37_BENCH set to a file the JSON results are written to.
// AETERNUM_ED37_YEARS (default 30) is the length of each campaign, AETERNUM_ED37_SEEDS (default "1444,7,2026") the seeds,
// AETERNUM_ED37_LONG (default 0) the years of one more campaign of the first seed (100 for the century), and
// AETERNUM_ED37_STRESS (default 50000) the synthetic events of the stress test. Every measure is repeated 5 times.
#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

#include <nlohmann/json.hpp>

#include "sim/chronicle.hpp"
#include "sim/engine.hpp"
#include "sim/invariants.hpp"
#include "sim/save.hpp"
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
constexpr int kRuns = 5;

double ms_since(clk::time_point t0) { return std::chrono::duration<double, std::milli>(clk::now() - t0).count(); }

int env_int(const char* name, int fallback) {
    const char* v = std::getenv(name);
    return v && *v ? std::atoi(v) : fallback;
}

// Median, min, max and the coefficient of variation of repeated measures.
json stats(std::vector<double> v) {
    std::sort(v.begin(), v.end());
    double mean = 0;
    for (double x : v) mean += x;
    mean /= static_cast<double>(v.size());
    double var = 0;
    for (double x : v) var += (x - mean) * (x - mean);
    const double sd = std::sqrt(var / static_cast<double>(v.size()));
    const double median = v.size() % 2 ? v[v.size() / 2] : (v[v.size() / 2 - 1] + v[v.size() / 2]) / 2;
    return {{"runs", v.size()}, {"median", median}, {"min", v.front()}, {"max", v.back()}, {"cv_percent", mean > 0 ? 100.0 * sd / mean : 0.0}};
}
template <class F>
json measure(F&& f, int runs = kRuns) {
    std::vector<double> t;
    for (int i = 0; i < runs; ++i) {
        const auto t0 = clk::now();
        f();
        t.push_back(ms_since(t0));
    }
    return stats(t);
}

struct World {
    sim::EngineRules rules;
    std::optional<world::WorldMap> map;
    std::shared_ptr<sim::MovementGraph> graph;
};
World* world_or_null() {
    static const std::unique_ptr<World> w = []() -> std::unique_ptr<World> {
        if (!fs::exists(kRepo / "data/geo/build/world.aegeo")) return nullptr;
        auto x = std::make_unique<World>();
        x->rules = sim::load_engine_rules(kRepo);
        std::string error;
        x->map = world::read_world_map(kRepo / "data/geo/build/world.aegeo", error);
        if (!x->map || !x->rules.military || !x->rules.diplomacy) return nullptr;
        x->graph = sim::build_engine_graph(*x->map, kRepo, x->rules);
        return x->graph ? std::move(x) : nullptr;
    }();
    return w.get();
}

std::unique_ptr<sim::Simulation> make_game(World& w, std::uint64_t seed) {
    geo::IssueLog log;
    auto camp = world::load_campaign(kRepo / "data/campaigns/world_1444/campaign.json", log);
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = "VEN";
    setup.seed = seed;
    auto s = std::make_unique<sim::Simulation>(std::move(*camp), setup);
    sim::install_core_rules(*s);
    sim::schedule_documented_events(*s);
    (void)sim::install_engine_systems(*s, w.rules, &*w.map, w.graph);
    return s;
}

// The approximate memory of the chronicle: events with their strings and vectors, and the derived indices.
std::size_t chronicle_bytes(const sim::ChronicleState& c) {
    std::size_t b = c.events.capacity() * sizeof(sim::ChronicleEvent);
    const auto str = [](const std::string& s) { return s.capacity() > 15 ? s.capacity() + 1 : 0; };
    for (const sim::ChronicleEvent& e : c.events) {
        b += str(e.category) + str(e.kind) + str(e.subject) + str(e.dynasty) + str(e.source) + str(e.provenance) + str(e.reliability) + str(e.cause) + str(e.detail) + str(e.reference);
        b += e.others.capacity() * sizeof(std::string) + e.provinces.capacity() * sizeof(std::string) + e.related.capacity() * 8 + e.values.capacity() * sizeof(std::string);
        for (const auto& x : e.others) b += str(x);
        for (const auto& x : e.provinces) b += str(x);
        for (const auto& x : e.values) b += str(x);
        b += e.names.capacity() * sizeof(std::pair<std::string, std::string>);
        for (const auto& [t, n] : e.names) b += str(t) + str(n);
    }
    std::size_t idx = 0;
    for (const auto* m : {&c.by_state, &c.by_province, &c.by_dynasty})
        for (const auto& [k, v] : *m) idx += 48 + k.capacity() + v.capacity() * 4;
    for (const auto* m : {&c.by_war, &c.by_treaty, &c.by_episode, &c.by_related})
        for (const auto& [k, v] : *m) idx += 40 + v.capacity() * 4;
    for (const auto& [k, v] : c.by_key) idx += 56 + k.capacity();
    for (const std::string& s : c.search) idx += sizeof(std::string) + str(s);
    return b + idx;
}

// Every record of the domain registries that the chronicle must hold, and whether it does (its source key).
json completeness(const sim::GameState& s) {
    const auto& keys = s.chronicle.by_key;
    json r;
    std::map<std::string, std::pair<int, int>> count;  // registry -> (records, found)
    std::vector<std::string> missing;
    const auto check = [&](const std::string& source, std::uint64_t id, int day, const std::string& what) {
        if (day > s.today || day < s.start_day) return;
        auto& c = count[source];
        ++c.first;
        if (keys.count(source + ":" + std::to_string(id))) ++c.second;
        else if (missing.size() < 20) missing.push_back(source + ":" + std::to_string(id) + " " + what);
    };
    for (const sim::PoliticalEvent& p : s.political_events) check("political", p.id, p.day, p.kind);
    for (const sim::TerritorialEvent& t : s.territory.events) check("territorial", t.id, t.day, t.kind);
    for (const sim::Treaty& t : s.treaties) check("treaty", t.id, t.since, t.type);
    for (const sim::Treaty& t : s.diplomacy.archive) {
        check("treaty", t.id, t.since, t.type);
        check("treaty_end", t.id, t.ended, t.type + ":" + t.status);
    }
    for (const sim::RecognitionRecord& x : s.diplomacy.recognitions) check("recognition", x.id, x.day, x.kind);
    for (const sim::TreatyViolation& v : s.diplomacy.violations) check("violation", v.id, v.day, v.clause);
    for (const auto& [id, v] : s.heraldry.versions) check("heraldry", v.id, v.adopted, "version");
    for (const auto& [id, cr] : s.crises) {
        check("crisis", cr.id, cr.started, cr.kind);
        if (cr.status == "recovered") check("crisis_end", cr.id, cr.ended, cr.kind);
    }
    for (const auto& [k, c] : count) r["registries"][k] = {{"records", c.first}, {"in_chronicle", c.second}};
    r["missing_examples"] = missing;
    // Wars: the open ones in the relations each have their declaration open in the chronicle.
    int wars = 0, open = 0;
    for (const world::Relation& rel : s.campaign.relations)
        if (rel.type == "war") {
            ++wars;
            open += s.chronicle.open_wars.count(std::min(rel.a, rel.b) + "|" + std::max(rel.a, rel.b)) ? 1 : 0;
        }
    r["wars_in_relations"] = wars;
    r["wars_open_in_chronicle"] = open;
    return r;
}

json weights_of(const sim::GameState& s) {  // ED-3.7B: the weight of the states (thousandths of the world's development, as the chronicle weighs them)
    json r;
    long long world = 0;
    std::map<std::string, long long> by;
    for (const auto& [id, p] : s.campaign.provinces) {
        const auto e = s.provinces.find(id);
        const long long dev = e != s.provinces.end() ? e->second.development : 1;
        world += dev;
        if (!p.owner.empty()) by[p.owner] += dev;
    }
    std::vector<std::pair<long long, std::string>> top;
    for (const auto& [t, d] : by) top.push_back({d * 1000 / std::max(1LL, world), t});
    std::sort(top.rbegin(), top.rend());
    json weights = json::object();
    for (std::size_t i = 0; i < top.size() && i < 20; ++i) weights[top[i].second] = top[i].first;
    r["weights_permille_top20"] = weights;
    int at10 = 0, at25 = 0, at5 = 0;
    for (const auto& [w, t] : top) at5 += w >= 5, at10 += w >= 10, at25 += w >= 25;
    r["states_at_5_10_25_permille"] = json::array({at5, at10, at25});
    r["world_development"] = world;
    r["provinces"] = s.campaign.provinces.size();
    return r;
}

json summary(const sim::GameState& s) {
    json r;
    std::map<std::string, int> cats, kinds, prov, rel, imp;
    std::map<std::string, std::map<std::string, int>> kind_imp;  // ED-3.7B: the calibration of importance, kind by kind
    for (const sim::ChronicleEvent& e : s.chronicle.events) {
        ++kind_imp[e.category + ":" + e.kind][std::to_string(e.importance)];
        ++cats[e.category];
        ++kinds[e.kind];
        ++prov[e.provenance];
        ++rel[e.reliability];
        ++imp[sim::chronicle_importance_name(e.importance)];
    }
    r["events"] = s.chronicle.events.size();
    r["by_category"] = cats;
    r["by_kind"] = kinds;
    r["by_provenance"] = prov;
    r["by_reliability"] = rel;
    r["by_importance"] = imp;
    r["by_kind_importance"] = kind_imp;
    r["weights"] = weights_of(s);
    r["gaps"] = s.chronicle.gaps.size();
    r["bytes_estimate"] = chronicle_bytes(s.chronicle);
    // A few titles, the most important, to read the history it tells.
    json top = json::array();
    for (auto it = s.chronicle.events.rbegin(); it != s.chronicle.events.rend() && top.size() < 15; ++it)
        if (it->importance >= sim::kMajor && it->kind != "campaign_start")
            top.push_back(sim::format_iso(sim::from_serial(it->day)) + " " + sim::chronicle_title(s, *it));
    r["latest_major"] = top;
    return r;
}

json campaign(World& w, std::uint64_t seed, int years) {
    json r;
    auto g = make_game(w, seed);
    r["weights_at_start"] = weights_of(g->state());
    const auto t0 = clk::now();
    int violations = 0;
    for (int y = 0; y < years; ++y) {
        g->advance(365);
        if ((y + 1) % 10 == 0 || y + 1 == years) {
            const auto v = sim::check_invariants(g->state());
            violations += static_cast<int>(v.size());
            if (!v.empty()) r["invariant_examples"].push_back(v.front());
        }
    }
    const double ms = ms_since(t0);
    const sim::GameState& s = g->state();
    r["seed"] = seed;
    r["years"] = years;
    r["days"] = 365 * years;
    r["ms_per_day"] = ms / (365.0 * years);
    r["checksum"] = g->checksum();
    r["invariant_violations"] = violations;
    r["summary"] = summary(s);
    r["completeness"] = completeness(s);
    // The chronicle's own cost, measured apart from the simulation: the whole import of the registries (the publishing
    // of every fact, as a migration does), the rebuild of the indices, a day of the war observer.
    sim::GameState copy = s;
    r["rebuild_from_registries_ms"] = measure([&] {
        copy.chronicle = sim::ChronicleState{};
        copy.chronicle.rules = s.chronicle.rules;
        sim::build_chronicle(copy, 33);
    });
    r["rebuilt_events"] = copy.chronicle.events.size();
    sim::GameState idx = s;
    r["index_ms"] = measure([&] { sim::index_chronicle(idx); });
    sim::GameState obs = s;
    r["observe_wars_1000_days_ms"] = measure([&] {
        for (int i = 0; i < 1000; ++i) sim::observe_wars(obs);
    });
    // Save and load (format 34) in a temporary folder: the history comes back whole.
    const fs::path dir = test::temp_dir("ed37_bench");
    fs::create_directories(dir);
    std::string error;
    std::vector<std::string> warnings;
    r["save_ms"] = measure([&] { EXPECT_TRUE(sim::write_save(*g, {}, dir / "c.json", error)) << error; });
    r["save_bytes"] = fs::file_size(dir / "c.json");
    std::size_t loaded = 0;
    r["load_ms"] = measure([&] {
        auto b = sim::load_save(dir / "c.json", kRepo, error, warnings);
        ASSERT_TRUE(b.has_value()) << error;
        sim::install_core_rules(*b);
        (void)sim::install_engine_systems(*b, w.rules, &*w.map, w.graph);
        loaded = b->state().chronicle.events.size();
    });
    r["loaded_events_equal"] = loaded == s.chronicle.events.size();
    EXPECT_EQ(loaded, s.chronicle.events.size());
    fs::remove_all(dir);
    EXPECT_EQ(violations, 0) << "seed " << seed;
    return r;
}

// Tens of thousands of synthetic events (provenance "developer", source "stress") over a century, on the real campaign:
// the volume a long game reaches, for the queries, the search, the indices, the past map and the save.
json stress(World& w, int count) {
    json r;
    auto g = make_game(w, 1444);
    sim::GameState& s = g->state();
    std::vector<std::string> tags, provinces;
    for (const world::Nation& n : s.campaign.nations) tags.push_back(n.tag);
    for (const auto& [id, p] : s.campaign.provinces)
        if (!p.owner.empty()) provinces.push_back(id);
    const int days = 100 * 365;
    s.end_day = std::max(s.end_day, s.start_day + days + 1);
    s.today = s.start_day + days;  // the volume of a century (the simulation is not advanced: only the chronicle is read)
    const sim::ChronicleState base = s.chronicle;
    const auto& cats = sim::chronicle_categories();
    std::uint64_t lcg = 12345;
    const auto rnd = [&](std::size_t n) {
        lcg = lcg * 6364136223846793005ULL + 1442695040888963407ULL;
        return static_cast<std::size_t>((lcg >> 33) % n);
    };
    const auto fill = [&] {
        s.chronicle = base;
        lcg = 12345;
        const int first = s.chronicle.events.empty() ? s.start_day : s.chronicle.events.back().day;
        for (int i = 0; i < count; ++i) {
            sim::ChronicleEvent e;
            e.day = first + static_cast<int>(static_cast<long long>(s.today - first) * i / count);
            e.category = cats[rnd(cats.size())];
            e.kind = "stress";
            e.importance = 1 + static_cast<int>(rnd(5));
            e.subject = tags[rnd(tags.size())];
            if (rnd(2)) e.others.push_back(tags[rnd(tags.size())]);
            for (std::size_t k = rnd(4); k > 0; --k) e.provinces.push_back(provinces[rnd(provinces.size())]);
            std::sort(e.provinces.begin(), e.provinces.end());
            e.provinces.erase(std::unique(e.provinces.begin(), e.provinces.end()), e.provinces.end());
            e.source = "stress";
            e.source_id = static_cast<std::uint64_t>(i + 1);
            e.provenance = "developer";
            e.reliability = "simulated";
            e.cause = "evento sintetico di carico " + std::to_string(i);
            const world::Nation* n = s.campaign.nation(e.subject);
            e.names.push_back({e.subject, n ? n->name : e.subject});
            for (const std::string& o : e.others)
                if (o != e.subject) e.names.push_back({o, s.campaign.nation(o) ? s.campaign.nation(o)->name : o});
            (void)sim::publish(s, std::move(e));
        }
    };
    r["events"] = count;
    r["publish_ms"] = measure(fill);
    r["publish_us_per_event"] = r["publish_ms"]["median"].get<double>() * 1000.0 / count;
    r["total_events"] = s.chronicle.events.size();
    std::vector<std::string> issues;
    sim::check_chronicle(s, issues);
    r["check_issues"] = issues.size();
    if (!issues.empty()) r["check_example"] = issues.front();
    r["check_ms"] = measure([&] {
        std::vector<std::string> out;
        sim::check_chronicle(s, out);
    });
    r["index_ms"] = measure([&] { sim::index_chronicle(s); });
    r["bytes_estimate"] = chronicle_bytes(s.chronicle);
    // The queries the panel makes: a page of the world, a deep page, a state, a province, a category with an importance,
    // a decade, a text search, the past map.
    const auto q_ms = [&](const sim::ChronicleQuery& q, std::size_t offset) {
        std::size_t total = 0;
        json m = measure([&] {
            for (int i = 0; i < 100; ++i) total = sim::query_chronicle(s, q, offset, 40).total;
        });
        for (const char* k : {"median", "min", "max"}) m[k] = m[k].get<double>() / 100.0;  // one query
        m["matches"] = total;
        return m;
    };
    sim::ChronicleQuery world;
    world.newest_first = true;
    r["query_world_page_ms"] = q_ms(world, 0);
    r["query_world_deep_page_ms"] = q_ms(world, static_cast<std::size_t>(count / 2));
    sim::ChronicleQuery st = world;
    st.state = "CAS";
    r["query_state_ms"] = q_ms(st, 0);
    sim::ChronicleQuery pr = world;
    pr.province = provinces[provinces.size() / 2];
    r["query_province_ms"] = q_ms(pr, 0);
    sim::ChronicleQuery ci = world;
    ci.categories = {"war"};
    ci.min_importance = 3;
    r["query_category_importance_ms"] = q_ms(ci, 0);
    sim::ChronicleQuery dec = world;
    dec.from = s.start_day + 40 * 365;
    dec.to = dec.from + 10 * 365;
    r["query_decade_ms"] = q_ms(dec, 0);
    sim::ChronicleQuery tx = world;
    tx.text = "castiglia";
    r["query_text_ms"] = q_ms(tx, 0);
    sim::ChronicleQuery none = world;
    none.text = "zzzz-nessuno";
    r["query_text_nothing_ms"] = q_ms(none, 0);
    r["past_map_ms"] = measure([&] { (void)sim::past_map(s, s.start_day + 50 * 365); });
    // Save and load with the whole chronicle.
    const fs::path dir = test::temp_dir("ed37_stress");
    fs::create_directories(dir);
    std::string error;
    std::vector<std::string> warnings;
    r["save_ms"] = measure([&] { EXPECT_TRUE(sim::write_save(*g, {}, dir / "s.json", error)) << error; });
    r["save_bytes"] = fs::file_size(dir / "s.json");
    std::size_t loaded = 0;
    r["load_ms"] = measure([&] {
        auto b = sim::load_save(dir / "s.json", kRepo, error, warnings);
        ASSERT_TRUE(b.has_value()) << error;
        sim::install_core_rules(*b);
        (void)sim::install_engine_systems(*b, w.rules, &*w.map, w.graph);
        loaded = b->state().chronicle.events.size();
    });
    r["loaded_events_equal"] = loaded == s.chronicle.events.size();
    EXPECT_EQ(loaded, s.chronicle.events.size());
    EXPECT_TRUE(issues.empty()) << (issues.empty() ? "" : issues.front());
    fs::remove_all(dir);
    return r;
}

}  // namespace

TEST(ChronicleBench37, CampaignsStressAndMeasures) {
    const char* out = std::getenv("AETERNUM_ED37_BENCH");
    if (!out || !*out) GTEST_SKIP() << "set AETERNUM_ED37_BENCH=FILE to run";
    World* w = world_or_null();
    if (!w) GTEST_SKIP() << "world map not imported";
    json r;
    const int years = env_int("AETERNUM_ED37_YEARS", 30), long_years = env_int("AETERNUM_ED37_LONG", 0), count = env_int("AETERNUM_ED37_STRESS", 50000);
    std::vector<std::uint64_t> seeds;
    {
        const char* v = std::getenv("AETERNUM_ED37_SEEDS");
        std::stringstream ss(v && *v ? v : "1444,7,2026");
        for (std::string x; std::getline(ss, x, ',');) seeds.push_back(std::strtoull(x.c_str(), nullptr, 10));
    }
    if (count > 0) {
        r["stress"] = stress(*w, count);
        std::cout << "stress done: " << r["stress"]["total_events"] << " events\n";
    }
    for (const std::uint64_t seed : seeds) {
        if (years <= 0) break;
        r["campaigns"].push_back(campaign(*w, seed, years));
        std::cout << "campaign " << seed << " done\n";
    }
    if (long_years > 0 && !seeds.empty()) {
        r["long_campaign"] = campaign(*w, seeds.front(), long_years);
        std::cout << "long campaign done\n";
    }
    std::ofstream(out) << r.dump(2);
}

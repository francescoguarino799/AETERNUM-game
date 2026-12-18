// Phase 4.2 (docs/reports/PHASE_4_2_SAVE_COMPATIBILITY_REPORT.md): versions and compatibility of the saves.
//
// The matrix of formats 1-36. Only one file written by an older version is kept (tests/fixtures/saves, format 26, itself
// a controlled fixture). The others are SYNTHETIC: a real save of the current game, taken back one format at a time by
// the inverse of each step of the chain (`down` below: what the step adds is taken away, what it changes is changed
// back), then loaded as the game loads it. They are faithful to what each step reads, not to every byte an old version
// wrote (fields added later inside blocks that the older formats already had are left where the step does not name
// them: the readers take them as they take any field). None of them is presented as a save of an old version.
//
// Plus: the registry of the steps, a step that fails in the middle of the chain, newer, invalid and damaged formats,
// a round trip through the current format, the game in progress left as it was, and the benchmark of the phase
// (AETERNUM_P42_BENCH=<file.json>).

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <sstream>

#include <nlohmann/json.hpp>

#include "save_test_support.hpp"
#include "sim/engine.hpp"
#include "sim/save.hpp"
#include "test_support.hpp"
#include "world/world_map_io.hpp"

using namespace aeternum;
namespace fs = std::filesystem;
using nlohmann::json;
using clk = std::chrono::steady_clock;

namespace {

const fs::path kRepo = test::source_dir();

struct Engine {
    sim::EngineRules rules;
    std::optional<world::WorldMap> map;
    std::shared_ptr<sim::MovementGraph> graph;
};
Engine* engine_or_null() {
    static const std::unique_ptr<Engine> e = []() -> std::unique_ptr<Engine> {
        if (!fs::exists(kRepo / "data/geo/build/world.aegeo") || !fs::exists(kRepo / "data/geo/build/environment.aeenv")) return nullptr;
        auto x = std::make_unique<Engine>();
        x->rules = sim::load_engine_rules(kRepo);
        std::string error;
        x->map = world::read_world_map(kRepo / "data/geo/build/world.aegeo", error);
        if (!x->map) return nullptr;
        x->graph = sim::build_engine_graph(*x->map, kRepo, x->rules);
        return x->graph ? std::move(x) : nullptr;
    }();
    return e.get();
}
#define NEED_ENGINE()                                                 \
    Engine* E = engine_or_null();                                     \
    if (!E) GTEST_SKIP() << "world map or environment not imported"; \
    Engine& e = *E

sim::Simulation new_game(Engine& e, std::uint64_t seed) {
    geo::IssueLog log;
    auto c = world::load_campaign(kRepo / "data/campaigns/world_1444/campaign.json", log);
    EXPECT_TRUE(c.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = "VEN";
    setup.seed = seed;
    sim::Simulation s(std::move(*c), setup);
    sim::install_core_rules(s);
    sim::schedule_documented_events(s);
    (void)sim::install_engine_systems(s, e.rules, &*e.map, e.graph);
    return s;
}

fs::path fresh_dir(const std::string& name) {
    const auto dir = test::temp_dir("save4_2_" + name);
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir);
    return dir;
}

std::string read_all(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::ostringstream b;
    b << in.rdbuf();
    return b.str();
}

void write_all(const fs::path& p, const std::string& text) { std::ofstream(p, std::ios::binary) << text; }

void erase_in(json& o, std::initializer_list<const char*> keys) {
    if (!o.is_object()) return;
    for (const char* k : keys) o.erase(k);
}
void for_armies(json& st, const std::function<void(json&)>& f) {
    if (st.contains("armies"))
        for (json& a : st["armies"]) f(a);
}
void for_countries(json& st, const std::function<void(json&)>& f) {
    if (st.contains("economy") && st["economy"].contains("countries"))
        for (auto& [tag, c] : st["economy"]["countries"].items()) f(c);
}
void truncate_ledgers(json& st, std::size_t n) {
    for_countries(st, [n](json& c) {
        if (c.contains("last_month") && c["last_month"].size() > n) {
            json l = json::array();
            for (std::size_t i = 0; i < n; ++i) l.push_back(c["last_month"][i]);
            c["last_month"] = l;
        }
    });
}
std::int64_t to_account(std::int64_t v, std::int64_t rate_micro) {  // rounded half away from zero, as muldiv
    const long double x = static_cast<long double>(v) * rate_micro / 1'000'000.0L;
    return static_cast<std::int64_t>(x < 0 ? x - 0.5L : x + 0.5L);
}

// The inverse of the step that reads format `n` (save.cpp, migration_code): a file of format n + 1 becomes one of
// format n. Each is documented in the report (section D, «come è prodotta la fixture»).
void down(json& root, int n) {
    json& st = root["state"];
    switch (n) {
        case 35: st.erase("strategies"); break;
        case 34: for_armies(st, [](json& a) { a.erase("path"); }); break;
        case 33: st.erase("chronicle"); break;
        case 32:
            st.erase("diplomacy");
            for (json& t : st["treaties"]) erase_in(t, {"proposed", "status", "ended", "end_reason", "cause", "source", "political_event", "clauses"});
            break;
        case 31: st.erase("territory"); break;
        case 30: st.erase("heraldry"); break;
        case 29:
            for (auto& [id, p] : st["provinces"].items()) p.erase("claims");
            break;
        case 28: st.erase("rebellion"); break;
        case 27:
            st.erase("statehood");
            for (auto& [tag, x] : st["nations"].items()) x.erase("name");
            break;
        case 26: {
            json& m = root["meta"];
            erase_in(m, {"kind", "name", "play_seconds", "integrity"});
            m["label"] = "manuale";
            break;
        }
        case 25: erase_in(st["war"], {"unions", "contests"}); break;
        case 24:
            st.erase("war");
            truncate_ledgers(st, 11);
            break;
        case 23: for_armies(st, [](json& a) { if (a.contains("campaign")) a["campaign"].erase("prepared_on"); }); break;
        case 22:
            for_armies(st, [](json& a) { a.erase("campaign"); });
            erase_in(st, {"campaign_due", "campaign_paid"});
            truncate_ledgers(st, 10);
            break;
        case 21:
            for_armies(st, [](json& a) { a.erase("exposure"); });
            st.erase("losses_by_cause");
            break;
        case 20: for_armies(st, [](json& a) { erase_in(a, {"fatigue", "pace"}); }); break;
        case 19: for_armies(st, [](json& a) { a.erase("leg_progress"); }); break;
        case 18: break;  // a liberation was a siege of one's own capital: none to turn back in this game (checked below)
        case 17: st.erase("taken_from"); break;
        case 16:
            st.erase("starting_armies_raised");
            for_armies(st, [](json& a) { a.erase("supply"); });
            break;
        case 15:
            st["economy"].erase("private_economy");
            for_countries(st, [](json& c) { erase_in(c, {"private_money", "private_start"}); });
            truncate_ledgers(st, 7);
            break;
        case 14: {
            json& g = st["goods"];
            if (g.contains("markets"))
                for (auto& [id, m] : g["markets"].items())
                    if (m.contains("goods"))
                        for (auto& [k, a] : m["goods"].items())
                            if (a.is_array() && !a.empty()) a[0] = a[0].get<std::int64_t>() / 20;
            if (g.contains("links"))
                for (auto& [id, l] : g["links"].items())
                    if (l.contains("cost")) l["cost"] = l["cost"].get<std::int64_t>() / 20;
            if (g.contains("contracts"))
                for (auto& [id, k] : g["contracts"].items())
                    if (k.contains("price")) k["price"] = k["price"].get<std::int64_t>() / 20;
            g.erase("crises");
            for_countries(st, [](json& c) { erase_in(c, {"imports_year", "exports_year"}); });
            break;
        }
        case 13:
            erase_in(st["goods"], {"policies", "concessions", "next_concession_id"});
            for_countries(st, [](json& c) { erase_in(c, {"customs", "customs_base"}); });
            break;
        case 12: erase_in(st["goods"], {"merchants", "loans", "contracts", "next_merchant_id", "next_loan_id", "next_contract_id"}); break;
        case 11:
            erase_in(st["goods"], {"links", "blockades"});
            for_countries(st, [](json& c) { c.erase("trade_balance"); });
            break;
        case 10: st.erase("goods"); break;
        case 9: {  // money back to ducati di conto: install_currencies converts it once again
            json& econ = st["economy"];
            const json currencies = econ.value("currencies", json::object());
            for_countries(st, [&](json& c) {
                const std::string id = c.value("currency", "");
                const std::int64_t rate = currencies.contains(id) ? currencies[id].value("rate_micro", std::int64_t{1'000'000}) : 1'000'000;
                c["treasury"] = to_account(c.value("treasury", std::int64_t{0}), rate);
                if (c.contains("loans"))
                    for (json& l : c["loans"]) l = to_account(l.get<std::int64_t>(), rate);
                c.erase("currency");
            });
            econ.erase("currencies");
            break;
        }
        case 8: {  // the political people are characters made by the politics (8 -> 9): they go with it
            if (st.contains("politics") && st["politics"].contains("people")) {
                const json& people = st["politics"]["people"];
                json kept = json::array();
                for (json& c : st["characters"])
                    if (!people.contains(std::to_string(c.value("id", std::uint64_t{0})))) kept.push_back(std::move(c));
                st["characters"] = std::move(kept);
            }
            st.erase("politics");
            break;
        }
        case 7:
            for (json& c : st["characters"]) c["portrait"] = "";
            break;
        case 6: st.erase("province_history"); break;
        case 5:
            erase_in(st, {"courts", "characters", "dynasties", "treaties", "proposals", "diplomatic_history", "next_character_id", "next_treaty_id",
                          "next_proposal_id"});
            break;
        case 4: erase_in(st, {"truces", "opinion_events"}); break;
        case 3:
            for_armies(st, [](json& a) {
                a["regiments"] = static_cast<int>(a["regiments"].size());
            });
            st.erase("next_regiment_id");
            truncate_ledgers(st, 6);
            break;
        case 2:
            erase_in(st, {"armies", "next_army_id", "recruitments", "next_recruitment_id", "commanders", "next_commander_id", "battles", "next_battle_id",
                          "occupations"});
            truncate_ledgers(st, 5);
            break;
        case 1:
            for (json& ev : st["schedule"]) {
                ev["seq"] = ev["id"].get<std::uint64_t>() - 1;
                erase_in(ev, {"id", "priority", "key"});
            }
            st["next_seq"] = st["next_event_id"].get<std::uint64_t>() - 1;
            erase_in(st, {"next_event_id", "cancelled", "fired_keys"});
            break;
        default: FAIL() << "no inverse for step " << n;
    }
    root["meta"]["format"] = n;
}

// A file of `format` from a save of the current format, written to `file` as a writer of that format would (sealed
// from 27 on; JSON compact).
void write_as(json root, int format, const fs::path& file) {
    for (int n = sim::kSaveFormat - 1; n >= format; --n) down(root, n);
    if (format >= 27) test::reseal_save(root);
    write_all(file, root.dump());
}

// load_save + complete_load, as the game and the simulator load.
std::optional<sim::Simulation> load_whole(Engine& e, const fs::path& file, std::string& error, std::vector<std::string>& warnings, sim::SaveMeta* meta = nullptr) {
    auto loaded = sim::load_save(file, kRepo, error, warnings, meta);
    if (!loaded) return std::nullopt;
    if (!sim::complete_load(*loaded, e.rules, &*e.map, e.graph, error)) return std::nullopt;
    return loaded;
}

std::string state_text(const sim::Simulation& s) {
    std::string error;
    auto text = sim::save_text(s, {}, error);
    if (!text) return "";
    json j = json::parse(*text);
    j.erase("meta");  // saved_at and the like
    return j.dump();
}

// The base of the matrix: a game of the current format with armies, courts, treaties, a chronicle and plans.
const std::string& base_save() {
    static const std::string text = [] {
        Engine* E = engine_or_null();
        if (!E) return std::string();
        auto g = new_game(*E, 1444);
        g.advance(45);
        std::string error;
        auto t = sim::save_text(g, {}, error);
        return t ? *t : std::string();
    }();
    return text;
}

}  // namespace

// The registry: one step per format, in order, from the oldest format to the current one; each says what it does.
TEST(SaveCompatibility, TheRegistryHasOneStepPerFormatInOrder) {
    const auto& steps = sim::save_migrations();
    ASSERT_EQ(steps.size(), static_cast<std::size_t>(sim::kSaveFormat - sim::kOldestSaveFormat));
    for (std::size_t i = 0; i < steps.size(); ++i) {
        EXPECT_EQ(steps[i].from, sim::kOldestSaveFormat + static_cast<int>(i));
        EXPECT_GT(std::string(steps[i].what).size(), 10u) << steps[i].from;
    }
    EXPECT_TRUE(steps[33].may_warn) << "34 -> 35: the routes of the marches are found again";
    EXPECT_EQ(sim::kSaveFormat, 36) << "the format changes only with a step of the chain and this test";
}

// The matrix: every format from 1 to 36 is read, migrated in memory step by step, installed, checked (invariants), and
// keeps what that format holds; the file is the same byte for byte afterwards; two loads give the same state; the game
// goes on the same from both.
TEST(SaveCompatibility, EveryFormatFromOneTo36LoadsKeepsItsDataAndGoesOn) {
    NEED_ENGINE();
    const std::string& base_text = base_save();
    ASSERT_FALSE(base_text.empty());
    const json base = json::parse(base_text);
    const auto dir = fresh_dir("matrix");
    const fs::path original = dir / "base.json";
    write_all(original, base_text);
    std::string error;
    std::vector<std::string> w0;
    auto reference = load_whole(e, original, error, w0);
    ASSERT_TRUE(reference) << error;
    const sim::GameState& ref = reference->state();
    // the inverse of 18 -> 19 changes nothing: there must be no siege of one's own capital to turn back
    for (const auto& [id, o] : base["state"]["occupations"].items())
        ASSERT_FALSE(o.value("fortified", false) && base["state"]["provinces"][id].value("owner", "") == o.value("tag", ""));

    for (int format = sim::kSaveFormat; format >= sim::kOldestSaveFormat; --format) {
        SCOPED_TRACE("formato " + std::to_string(format));
        const fs::path file = dir / ("formato_" + std::to_string(format) + ".json");
        write_as(base, format, file);
        const std::string bytes = read_all(file);
        std::vector<std::string> warnings;
        sim::SaveMeta meta;
        auto a = load_whole(e, file, error, warnings, &meta);
        ASSERT_TRUE(a) << error;
        EXPECT_EQ(read_all(file), bytes) << "the file is only read";
        // what the chain did
        EXPECT_EQ(meta.migration.from, format);
        EXPECT_EQ(meta.migration.to, sim::kSaveFormat);
        EXPECT_EQ(meta.migration.steps.size(), static_cast<std::size_t>(sim::kSaveFormat - format));
        EXPECT_EQ(meta.migration.failed_at, 0);
        EXPECT_EQ(meta.migrated_from, format == sim::kSaveFormat ? 0 : format);
        // Phase 4.8: no file of the matrix has a campaign: each is legacy, with an id of its own, the same at every read,
        // and nothing invented (no initial name, version, fingerprint or time of creation).
        EXPECT_EQ(meta.campaign.status, sim::CampaignStatus::Legacy);
        EXPECT_TRUE(sim::valid_campaign_id(meta.campaign.id));
        EXPECT_EQ(sim::read_save_info(file, kRepo).meta.campaign.id, meta.campaign.id);
        EXPECT_TRUE(meta.campaign.origin.nation_name.empty() && meta.campaign.origin.scenario_sha256.empty() && meta.campaign.created_at.empty());
        EXPECT_EQ(meta.campaign.origin.scenario_version, 0);
        const bool converted = std::any_of(warnings.begin(), warnings.end(), [](const std::string& x) { return x.find("convertito") != std::string::npos; });
        EXPECT_EQ(converted, format != sim::kSaveFormat);
        // what every format holds
        const sim::GameState& s = a->state();
        EXPECT_EQ(s.today, ref.today);
        EXPECT_EQ(s.seed, ref.seed);
        EXPECT_EQ(s.player, ref.player);
        EXPECT_EQ(s.next_event_id, ref.next_event_id);
        ASSERT_EQ(s.schedule.size(), ref.schedule.size());
        for (auto x = s.schedule.begin(), y = ref.schedule.begin(); x != s.schedule.end(); ++x, ++y) EXPECT_EQ(x->id, y->id);
        EXPECT_EQ(s.log.size(), ref.log.size());
        for (const auto& [id, p] : ref.campaign.provinces) {
            const world::ProvinceState* q = s.campaign.state(id);
            ASSERT_NE(q, nullptr) << id;
            EXPECT_EQ(q->owner, p.owner) << id;
            if (format >= 18) EXPECT_EQ(q->controller, p.controller) << id;
        }
        EXPECT_EQ(s.campaign.nations.size(), ref.campaign.nations.size());
        // what the format held, by the step that brought it
        if (format >= 3) {
            ASSERT_EQ(s.armies.size(), ref.armies.size());
            for (const auto& [id, x] : ref.armies) {
                const auto y = s.armies.find(id);
                ASSERT_NE(y, s.armies.end()) << id;
                EXPECT_EQ(y->second.owner, x.owner);
                EXPECT_EQ(y->second.province, x.province);
                EXPECT_EQ(y->second.regiments.size(), x.regiments.size());
            }
            EXPECT_EQ(s.next_army_id, ref.next_army_id);
        }
        if (format >= 9) {
            EXPECT_EQ(s.characters.size(), ref.characters.size());
            EXPECT_EQ(s.next_character_id, ref.next_character_id);
        }
        if (format >= 6) {  // 6-8: the political people are made again at install (8 -> 9); every other character stays
            for (const auto& [id, c] : ref.characters)
                if (!ref.political.count(id)) EXPECT_TRUE(s.characters.count(id)) << id;
            for (const auto& [tag, c] : ref.courts) {
                const auto d = s.courts.find(tag);
                ASSERT_NE(d, s.courts.end()) << tag;
                EXPECT_EQ(d->second.ruler, c.ruler) << tag;
            }
            EXPECT_EQ(s.treaties.size(), ref.treaties.size());
        }
        for (const auto& [tag, c] : ref.countries) {
            const auto d = s.countries.find(tag);
            ASSERT_NE(d, s.countries.end()) << tag;
            // 15 -> 16: install_goods starts the private economies from the treasuries (a transfer: the sum stays)
            const sim::Money kept = format >= 16 ? d->second.treasury : d->second.treasury + d->second.private_money;
            if (format >= 10) {
                EXPECT_EQ(kept, c.treasury) << tag;
            } else {  // through the ducato di conto and back: the rounding of two conversions
                EXPECT_LE(std::llabs(kept - c.treasury), std::max<long long>(2, std::llabs(c.treasury) / 1000)) << tag;
            }
        }
        if (format >= 30) EXPECT_EQ(s.identities.size(), ref.identities.size());
        if (format >= 34) EXPECT_EQ(s.chronicle.events.size(), ref.chronicle.events.size());
        if (format >= 36) EXPECT_EQ(s.strategies.size(), ref.strategies.size());
        if (format == sim::kSaveFormat) EXPECT_EQ(a->checksum(), reference->checksum());
        // the same file read again: the same state (deterministic migration), and the same game afterwards
        std::vector<std::string> warnings2;
        auto b = load_whole(e, file, error, warnings2);
        ASSERT_TRUE(b) << error;
        EXPECT_EQ(b->checksum(), a->checksum());
        EXPECT_EQ(state_text(*b), state_text(*a));
        EXPECT_EQ(warnings2, warnings);
        a->advance(30);
        b->advance(30);
        EXPECT_EQ(b->checksum(), a->checksum());
        EXPECT_EQ(b->state().chronicle.events.size(), a->state().chronicle.events.size());
        EXPECT_EQ(read_all(file), bytes);
    }
}

// The controlled fixture of format 26 in the repository goes through the chain and on, and a save of it in the current
// format loads again without any step and the same state (round trip of an older format).
TEST(SaveCompatibility, AnOlderSaveSavedAgainIsOfTheCurrentFormatAndLoadsTheSame) {
    NEED_ENGINE();
    const fs::path fixture = kRepo / "tests/fixtures/saves/format26_demo_1444_VEN.json";
    ASSERT_TRUE(fs::exists(fixture));
    const std::string bytes = read_all(fixture);
    const auto dir = fresh_dir("roundtrip");
    for (const fs::path& source : {fixture, dir / "formato_5.json"}) {
        SCOPED_TRACE(source.filename().string());
        if (source != fixture) write_as(json::parse(base_save()), 5, source);
        std::string error;
        std::vector<std::string> warnings;
        sim::SaveMeta meta;
        auto old = load_whole(e, source, error, warnings, &meta);
        ASSERT_TRUE(old) << error;
        EXPECT_FALSE(meta.migration.steps.empty());
        const fs::path again = dir / ("di_nuovo_" + source.filename().string());
        ASSERT_TRUE(sim::write_save(*old, meta, again, error)) << error;
        EXPECT_EQ(json::parse(read_all(again))["meta"]["format"], sim::kSaveFormat);
        std::vector<std::string> w2;
        sim::SaveMeta meta2;
        auto back = load_whole(e, again, error, w2, &meta2);
        ASSERT_TRUE(back) << error;
        EXPECT_TRUE(meta2.migration.steps.empty());
        EXPECT_EQ(meta2.migrated_from, 0);
        EXPECT_EQ(back->checksum(), old->checksum());
        EXPECT_EQ(state_text(*back), state_text(*old));
        old->advance(30);
        back->advance(30);
        EXPECT_EQ(back->checksum(), old->checksum());
    }
    EXPECT_EQ(read_all(fixture), bytes) << "the fixture of the repository is only read";
}

// A step that fails in the middle of the chain: the load is refused with the step and the cause, nothing is installed,
// the game in progress and the file are as they were. Once simulated (the test hook), once real: data of the wrong type
// met by the step 14 -> 15.
TEST(SaveCompatibility, AStepThatFailsInTheMiddleOfTheChainLeavesTheGameAndTheFileAsTheyWere) {
    NEED_ENGINE();
    auto playing = new_game(e, 7);
    playing.advance(10);
    const auto before = playing.checksum();
    const auto dir = fresh_dir("failed");
    const fs::path file = dir / "formato_10.json";
    write_as(json::parse(base_save()), 10, file);
    const std::string bytes = read_all(file);

    sim::save_testing::fail_migration_at(20);
    sim::SaveInfo info = sim::read_save_info(file, kRepo);
    EXPECT_FALSE(info.loadable);
    EXPECT_EQ(info.kind, sim::SaveProblem::MigrationFailed);
    EXPECT_NE(info.problem.find("dal formato 20 al 21"), std::string::npos) << info.problem;
    EXPECT_NE(info.problem.find("resta com'era"), std::string::npos) << info.problem;

    sim::save_testing::fail_migration_at(20);
    std::string error;
    std::vector<std::string> warnings;
    EXPECT_FALSE(sim::load_save(file, kRepo, error, warnings));
    EXPECT_NE(error.find("dal formato 20 al 21"), std::string::npos) << error;
    sim::save_testing::fail_migration_at(0);

    // real: a price that is not a number, in a file of format 14
    json broken = json::parse(base_save());
    for (int n = sim::kSaveFormat - 1; n >= 14; --n) down(broken, n);
    auto& markets = broken["state"]["goods"]["markets"];
    for (auto& [id, m] : markets.items())
        for (auto& [k, a] : m["goods"].items())
            if (a.is_array() && !a.empty()) a[0] = "trenta";
    const fs::path bad = dir / "formato_14_prezzo_non_numerico.json";
    write_all(bad, broken.dump());
    const std::string bad_bytes = read_all(bad);
    EXPECT_FALSE(sim::load_save(bad, kRepo, error, warnings));
    EXPECT_NE(error.find("dal formato 14 al 15"), std::string::npos) << error;
    EXPECT_EQ(sim::read_save_info(bad, kRepo).kind, sim::SaveProblem::MigrationFailed);

    EXPECT_EQ(read_all(file), bytes);
    EXPECT_EQ(read_all(bad), bad_bytes);
    EXPECT_EQ(playing.checksum(), before);
    playing.advance(1);  // the game in progress goes on
    // and once the hook is spent the same file loads
    auto fine = load_whole(e, file, error, warnings);
    EXPECT_TRUE(fine) << error;
}

// A newer format, a version that is no number, a version too large for an int, zero, negative, a missing version, a
// header that is not of a save: each its problem and its words, the file untouched, never read as the current format.
TEST(SaveCompatibility, NewerInvalidAndMissingFormatsAreRefusedWithTheirOwnWords) {
    if (!engine_or_null()) GTEST_SKIP() << "world map or environment not imported";
    const auto dir = fresh_dir("refused");
    const json base = json::parse(base_save());
    struct Case {
        const char* name;
        std::function<void(json&)> change;
        sim::SaveProblem kind;
        const char* words;
    };
    const std::vector<Case> cases = {
        {"futuro_37", [](json& j) { j["meta"]["format"] = 37; }, sim::SaveProblem::NewerFormat, "versione più recente"},
        {"futuro_enorme", [](json& j) { j["meta"]["format"] = std::uint64_t{1} << 40; }, sim::SaveProblem::NewerFormat, "versione più recente"},
        {"futuro_oltre_int64", [](json& j) { j["meta"]["format"] = std::uint64_t{18'000'000'000'000'000'000u}; }, sim::SaveProblem::NewerFormat, "versione più recente"},
        {"testo", [](json& j) { j["meta"]["format"] = "36"; }, sim::SaveProblem::UnknownFormat, "non valida"},
        {"decimale", [](json& j) { j["meta"]["format"] = 35.5; }, sim::SaveProblem::UnknownFormat, "non valida"},
        {"nullo", [](json& j) { j["meta"]["format"] = nullptr; }, sim::SaveProblem::UnknownFormat, "non valida"},
        {"zero", [](json& j) { j["meta"]["format"] = 0; }, sim::SaveProblem::UnknownFormat, "mai scritto"},
        {"negativo", [](json& j) { j["meta"]["format"] = -3; }, sim::SaveProblem::UnknownFormat, "mai scritto"},
        {"int_negativo_avvolto", [](json& j) { j["meta"]["format"] = -4294967260LL; }, sim::SaveProblem::UnknownFormat, "mai scritto"},
        {"assente", [](json& j) { j["meta"].erase("format"); }, sim::SaveProblem::MissingFields, "manca la versione"},
        {"intestazione", [](json& j) { j["$format"] = "altro-gioco"; }, sim::SaveProblem::NotASave, ""},
        {"senza_stato", [](json& j) { j.erase("state"); }, sim::SaveProblem::NotASave, ""},
        {"contenuto_alterato", [](json& j) { j["state"]["today"] = "1450-01-01"; }, sim::SaveProblem::IntegrityFailed, ""},
    };
    for (const Case& c : cases) {
        SCOPED_TRACE(c.name);
        json j = base;
        c.change(j);
        if (c.kind != sim::SaveProblem::IntegrityFailed) test::reseal_save(j);
        const fs::path file = dir / (std::string(c.name) + ".json");
        write_all(file, j.dump());
        const std::string bytes = read_all(file);
        const sim::SaveInfo info = sim::read_save_info(file, kRepo);
        EXPECT_FALSE(info.loadable);
        EXPECT_EQ(info.kind, c.kind) << info.problem;
        EXPECT_NE(info.problem.find(c.words), std::string::npos) << info.problem;
        std::string error;
        std::vector<std::string> warnings;
        EXPECT_FALSE(sim::load_save(file, kRepo, error, warnings));
        EXPECT_EQ(read_all(file), bytes);
    }
    // a file cut short and an empty one: damaged, not a format
    const fs::path cut = dir / "troncato.json";
    write_all(cut, base_save().substr(0, base_save().size() / 2));
    EXPECT_EQ(sim::read_save_info(cut, kRepo).kind, sim::SaveProblem::Damaged);
}

// Optional and required values: a block a format did not have is read as its rule says (the matrix); a value every
// save has is required at any format.
TEST(SaveCompatibility, RequiredValuesAreRequiredAtEveryFormat) {
    if (!engine_or_null()) GTEST_SKIP() << "world map or environment not imported";
    const auto dir = fresh_dir("required");
    for (const int format : {1, 26, 36}) {
        for (const char* missing : {"scenario", "game_date"}) {
            SCOPED_TRACE(std::to_string(format) + " " + missing);
            json j = json::parse(base_save());
            for (int n = sim::kSaveFormat - 1; n >= format; --n) down(j, n);
            j["meta"].erase(missing);
            if (format >= 27) test::reseal_save(j);
            const fs::path file = dir / (std::to_string(format) + missing + ".json");
            write_all(file, j.dump());
            const sim::SaveInfo info = sim::read_save_info(file, kRepo);
            EXPECT_EQ(info.kind, sim::SaveProblem::MissingFields) << info.problem;
        }
    }
}

// The benchmark of the phase: a load of the current format (no step), of 35 and 34 (one and two steps), of the fixture
// of format 26 and of formats 10 and 1 (synthetic, from the same game: their files are smaller because they hold less).
// The chain alone (meta.migration.ms), the whole load_save, complete_load; median, min, max of AETERNUM_P42_RUNS.
TEST(SaveCompatibilityBench, LoadsByFormat) {
    const char* out_file = std::getenv("AETERNUM_P42_BENCH");
    if (!out_file || !*out_file) GTEST_SKIP() << "benchmark: set AETERNUM_P42_BENCH=<file.json>";
    NEED_ENGINE();
    const int runs = std::getenv("AETERNUM_P42_RUNS") ? std::max(1, std::atoi(std::getenv("AETERNUM_P42_RUNS"))) : 5;
    const auto dir = fresh_dir("bench");
    const auto since = [](clk::time_point t) { return std::chrono::duration<double, std::milli>(clk::now() - t).count(); };
    const auto stats = [](std::vector<double> v) {
        std::sort(v.begin(), v.end());
        return json{{"median", v[v.size() / 2]}, {"min", v.front()}, {"max", v.back()}};
    };
    json report = {{"runs", runs}, {"base_days", 45}};
    const json base = json::parse(base_save());
    std::vector<std::pair<std::string, fs::path>> files;
    for (const int f : {36, 35, 34, 10, 1}) {
        const fs::path p = dir / ("formato_" + std::to_string(f) + ".json");
        write_as(base, f, p);
        files.emplace_back("sintetico_" + std::to_string(f), p);
    }
    files.emplace_back("fixture_26_demo", kRepo / "tests/fixtures/saves/format26_demo_1444_VEN.json");
    for (const auto& [name, file] : files) {
        std::vector<double> chain, load, complete;
        int from = 0;
        std::size_t steps = 0;
        for (int r = 0; r < runs; ++r) {
            std::string error;
            std::vector<std::string> warnings;
            sim::SaveMeta meta;
            auto t = clk::now();
            auto loaded = sim::load_save(file, kRepo, error, warnings, &meta);
            load.push_back(since(t));
            ASSERT_TRUE(loaded) << name << ": " << error;
            chain.push_back(meta.migration.ms);
            from = meta.migration.from;
            steps = meta.migration.steps.size();
            t = clk::now();
            ASSERT_TRUE(sim::complete_load(*loaded, e.rules, &*e.map, e.graph, error)) << error;
            complete.push_back(since(t));
        }
        report[name] = {{"format", from},
                        {"steps", steps},
                        {"file_mb", static_cast<double>(fs::file_size(file)) / 1048576.0},
                        {"chain_ms", stats(chain)},
                        {"load_save_ms", stats(load)},
                        {"complete_load_ms", stats(complete)}};
        std::cout << name << ": " << report[name].dump() << "\n";
    }
    std::ofstream(out_file, std::ios::binary) << report.dump(1);
}

// Phase 4.8 (docs/reports/PHASE_4_8_CAMPAIGN_IDENTITY_REPORT.md): the identity of a campaign. Tests 1-35 of the brief,
// by name (P48_NN_...), plus the checks the audit added (P48_36...). Temporary folders only; never a player's save.
// The record is sim::CampaignIdentity in `meta.campaign`; the application fills it as these tests do (save_meta copies
// the campaign in progress into every save, finish_load takes the file's back). The windows are checked by the scripts
// of the phase on the real game (artifacts/phase-4.8). Benchmark: AETERNUM_P48_BENCH=<file.json>.

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <map>
#include <set>
#include <sstream>

#include <nlohmann/json.hpp>

#include "game/autosave.hpp"
#include "game/campaign_identity.hpp"
#include "game/save_catalog.hpp"
#include "save_test_support.hpp"
#include "sim/save.hpp"
#include "test_support.hpp"

using namespace aeternum;
namespace fs = std::filesystem;
using nlohmann::json;
using sim::CampaignStatus;

namespace {

const fs::path kRepo = test::source_dir();

sim::Simulation world_sim(std::uint64_t seed = 48, const std::string& player = "VEN") {
    geo::IssueLog log;
    auto c = world::load_campaign(kRepo / "data/campaigns/world_1444/campaign.json", log);
    EXPECT_TRUE(c.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = player;
    setup.seed = seed;
    sim::Simulation s(std::move(*c), setup);
    sim::install_core_rules(s);
    sim::schedule_documented_events(s);
    return s;
}

fs::path fresh_dir(const std::string& name) {
    const auto dir = test::temp_dir("campaign4_8_" + name);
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

// What the application does at a new game (application.cpp, load_campaign_data).
sim::CampaignIdentity start_campaign(const sim::Simulation& s, const std::string& created_at = "2026-12-15T10:00:00Z") {
    game::CampaignStart start;
    start.scenario = s.state().scenario;
    start.scenario_name = "Mondo, 1444";
    start.scenario_version = 3;
    start.scenario_sha256 = "abc123";
    start.start_date = sim::format_iso(s.state().date());
    start.nation = s.state().player;
    if (const world::Nation* n = s.state().campaign.nation(start.nation)) start.nation_name = n->name;
    start.seed = s.state().seed;
    start.created_at = created_at;
    return game::new_campaign(start);
}

// What save_meta does: the campaign in progress in every save.
sim::SaveMeta meta_of(const sim::CampaignIdentity& c, game::SaveKind kind = game::SaveKind::Manual) {
    sim::SaveMeta m;
    m.game_version = "test";
    m.kind = game::save_kind_id(kind);
    m.campaign = c;
    return m;
}

sim::SaveMeta write_and_read(const sim::Simulation& s, const sim::CampaignIdentity& c, const fs::path& file) {
    std::string error;
    EXPECT_TRUE(sim::write_save(s, meta_of(c), file, error)) << error;
    const sim::SaveInfo info = sim::read_save_info(file, kRepo);
    EXPECT_TRUE(info.loadable) << info.problem;
    return info.meta;
}

std::optional<sim::Simulation> load(const fs::path& file, sim::SaveMeta& meta) {
    std::string error;
    std::vector<std::string> warnings;
    auto s = sim::load_save(file, kRepo, error, warnings, &meta);
    EXPECT_TRUE(s.has_value()) << error;
    return s;
}

// The same origin, field by field.
void expect_same_origin(const sim::CampaignIdentity& a, const sim::CampaignIdentity& b) {
    EXPECT_EQ(a.id, b.id);
    EXPECT_EQ(a.name, b.name);
    EXPECT_EQ(a.created_at, b.created_at);
    EXPECT_EQ(a.origin.scenario, b.origin.scenario);
    EXPECT_EQ(a.origin.scenario_version, b.origin.scenario_version);
    EXPECT_EQ(a.origin.scenario_sha256, b.origin.scenario_sha256);
    EXPECT_EQ(a.origin.start_date, b.origin.start_date);
    EXPECT_EQ(a.origin.nation, b.origin.nation);
    EXPECT_EQ(a.origin.nation_name, b.origin.nation_name);
    EXPECT_EQ(a.origin.seed, b.origin.seed);
}

world::Nation* nation_mut(sim::Simulation& s, const std::string& tag) {
    for (world::Nation& n : s.state().campaign.nations)
        if (n.tag == tag) return &n;
    return nullptr;
}

std::vector<std::string> provinces_of(const sim::Simulation& s, const std::string& tag) {
    std::vector<std::string> out;
    for (const auto& [id, p] : s.state().campaign.provinces)
        if (p.owner == tag) out.push_back(id);
    return out;
}
void give(sim::Simulation& s, const std::vector<std::string>& ids, const std::string& to) {
    for (const std::string& id : ids) {
        auto& p = s.state().campaign.provinces.at(id);
        p.owner = to;
        p.controller = to;
    }
}

// A political change, saved, loaded, saved again: the campaign is the same and its origin unchanged.
void survives(const std::string& name, const std::function<void(sim::Simulation&)>& change) {
    SCOPED_TRACE(name);
    auto s = world_sim();
    const sim::CampaignIdentity c = start_campaign(s);
    const auto dir = fresh_dir("politics_" + name);
    s.advance(20);
    change(s);
    const sim::SaveMeta first = write_and_read(s, c, dir / "a.json");
    expect_same_origin(first.campaign, c);
    EXPECT_EQ(first.campaign.status, CampaignStatus::Complete);
    sim::SaveMeta read;
    auto back = load(dir / "a.json", read);
    ASSERT_TRUE(back);
    EXPECT_EQ(back->checksum(), s.checksum());
    change(*back);  // the change goes on in the loaded game (idempotent changes)
    back->advance(10);
    const sim::SaveMeta second = write_and_read(*back, read.campaign, dir / "b.json");
    expect_same_origin(second.campaign, c);
    EXPECT_EQ(second.campaign.origin.nation_name, "Repubblica di Venezia") << "the initial nation is a picture of the start";
}

}  // namespace

// --- identity ---------------------------------------------------------------------------------------------------

TEST(Campaign48, P48_01_ANewCampaign) {
    auto s = world_sim();
    const sim::CampaignIdentity c = start_campaign(s);
    EXPECT_TRUE(sim::valid_campaign_id(c.id));
    EXPECT_EQ(c.status, CampaignStatus::Complete);
    EXPECT_EQ(c.name, "Repubblica di Venezia — Campagna del 1444");
    EXPECT_EQ(c.origin.scenario, "world_1444");
    EXPECT_EQ(c.origin.nation, "VEN");
    EXPECT_EQ(c.origin.start_date, "1444-01-01");
    EXPECT_EQ(c.origin.seed, std::optional<std::uint64_t>(48));
    EXPECT_TRUE(c.origin_complete);
    EXPECT_EQ(c.version, sim::kCampaignMetaVersion);
}

TEST(Campaign48, P48_02_TwoIdenticalStartsAreTwoCampaigns) {
    auto a = world_sim(7), b = world_sim(7);
    const sim::CampaignIdentity x = start_campaign(a), y = start_campaign(b);
    EXPECT_NE(x.id, y.id) << "same scenario, state and seed: still two campaigns";
    EXPECT_EQ(a.checksum(), b.checksum()) << "and the two games are the same game";
    std::set<std::string> ids;
    for (int i = 0; i < 2000; ++i) ids.insert(game::new_campaign_id());
    EXPECT_EQ(ids.size(), 2000u);
    for (const std::string& id : ids) ASSERT_TRUE(sim::valid_campaign_id(id)) << id;
}

TEST(Campaign48, P48_03_TheIdSurvivesASave) {
    auto s = world_sim();
    const sim::CampaignIdentity c = start_campaign(s);
    const auto dir = fresh_dir("p03");
    const sim::SaveMeta m = write_and_read(s, c, dir / "a.json");
    expect_same_origin(m.campaign, c);
    const json j = json::parse(read_all(dir / "a.json"));
    EXPECT_EQ(j["meta"]["campaign"]["id"], c.id);
    EXPECT_EQ(j["meta"]["format"], 36) << "the format stays 36";
    EXPECT_FALSE(j["meta"]["campaign"].contains("status")) << "what a read decides is never written";
}

TEST(Campaign48, P48_04_TheIdSurvivesALoad) {
    auto s = world_sim();
    const sim::CampaignIdentity c = start_campaign(s);
    const auto dir = fresh_dir("p04");
    (void)write_and_read(s, c, dir / "a.json");
    sim::SaveMeta read;
    auto back = load(dir / "a.json", read);
    ASSERT_TRUE(back);
    expect_same_origin(read.campaign, c);
    EXPECT_EQ(read.campaign.status, CampaignStatus::Complete);
}

TEST(Campaign48, P48_05_CampaignIdAndSaveIdAreDifferent) {
    auto s = world_sim();
    const sim::CampaignIdentity c = start_campaign(s);
    const auto dir = fresh_dir("p05");
    const sim::SaveMeta a = write_and_read(s, c, dir / "a.json");
    s.advance(5);
    const sim::SaveMeta b = write_and_read(s, c, dir / "b.json");
    EXPECT_EQ(a.campaign.id, b.campaign.id);
    EXPECT_NE(a.integrity, b.integrity) << "each save has its own identity (its content's SHA-256)";
    EXPECT_NE(a.campaign.id, a.integrity.substr(0, 32));
}

TEST(Campaign48, P48_06_RenamingKeepsTheId) {
    auto s = world_sim();
    sim::CampaignIdentity c = start_campaign(s);
    const sim::CampaignIdentity before = c;
    std::string why;
    ASSERT_TRUE(game::rename_campaign(c, "  La Serenissima  ", why)) << why;
    EXPECT_EQ(c.name, "La Serenissima");
    EXPECT_EQ(c.id, before.id);
    EXPECT_EQ(c.origin.nation_name, before.origin.nation_name);
    const auto dir = fresh_dir("p06");
    const std::uint64_t sum = s.checksum();
    const sim::SaveMeta m = write_and_read(s, c, dir / "a.json");
    EXPECT_EQ(m.campaign.name, "La Serenissima");
    EXPECT_EQ(m.campaign.id, before.id);
    EXPECT_EQ(m.checksum, sum) << "the name is not the game";
}

TEST(Campaign48, P48_07_EmptyLongAndUnicodeNames) {
    EXPECT_FALSE(game::check_campaign_name("").ok);
    EXPECT_FALSE(game::check_campaign_name("   \t ").ok);
    EXPECT_TRUE(game::check_campaign_name("Città di Ragusa — Δούκας 🏰").ok);
    EXPECT_TRUE(game::check_campaign_name(std::string(80, 'a')).ok);
    EXPECT_FALSE(game::check_campaign_name(std::string(81, 'a')).ok);
    std::string accents;
    for (int i = 0; i < 80; ++i) accents += "à";  // 160 bytes, 80 letters
    EXPECT_TRUE(game::check_campaign_name(accents).ok) << "letters are counted, not bytes";
    EXPECT_FALSE(game::check_campaign_name("\xC3").ok) << "not UTF-8";
    EXPECT_FALSE(game::check_campaign_name("a\nb").ok);
    sim::CampaignIdentity c;
    c.name = "prima";
    std::string why;
    EXPECT_FALSE(game::rename_campaign(c, "", why));
    EXPECT_EQ(c.name, "prima") << "a refused name changes nothing";
    EXPECT_FALSE(why.empty());
    // Unicode through a save and a read
    auto s = world_sim();
    sim::CampaignIdentity d = start_campaign(s);
    ASSERT_TRUE(game::rename_campaign(d, "Città di Ragusa — Δούκας 🏰", why));
    EXPECT_EQ(write_and_read(s, d, fresh_dir("p07") / "a.json").campaign.name, "Città di Ragusa — Δούκας 🏰");
}

// --- scenario and initial nation --------------------------------------------------------------------------------

TEST(Campaign48, P48_08_to_12_TheOriginIsKept) {
    auto s = world_sim();
    const sim::CampaignIdentity c = start_campaign(s);
    const auto dir = fresh_dir("p08");
    s.advance(40);
    const sim::SaveMeta m = write_and_read(s, c, dir / "a.json");
    EXPECT_EQ(m.campaign.origin.scenario, "world_1444");     // 8
    EXPECT_EQ(m.campaign.origin.scenario_version, 3);        // 9
    EXPECT_EQ(m.campaign.origin.scenario_sha256, "abc123");  // 10
    EXPECT_EQ(m.campaign.origin.start_date, "1444-01-01");   // 11
    EXPECT_NE(m.game_date, "1444-01-01");
    EXPECT_EQ(m.campaign.origin.nation, "VEN");              // 12
    EXPECT_EQ(m.campaign.origin.nation_name, "Repubblica di Venezia");
}
TEST(Campaign48, P48_09_ScenarioVersion) { SUCCEED() << "in P48_08_to_12_TheOriginIsKept"; }
TEST(Campaign48, P48_10_InitialFingerprint) { SUCCEED() << "in P48_08_to_12_TheOriginIsKept"; }
TEST(Campaign48, P48_11_InitialDate) { SUCCEED() << "in P48_08_to_12_TheOriginIsKept"; }
TEST(Campaign48, P48_12_InitialNation) { SUCCEED() << "in P48_08_to_12_TheOriginIsKept"; }

TEST(Campaign48, P48_13_InitialNationAndCurrentStateAreApart) {
    auto s = world_sim();
    const sim::CampaignIdentity c = start_campaign(s);
    nation_mut(s, "VEN")->name = "Dominio Veneto";
    const sim::SaveMeta m = write_and_read(s, c, fresh_dir("p13") / "a.json");
    EXPECT_EQ(m.player_name, "Dominio Veneto") << "the current state";
    EXPECT_EQ(m.campaign.origin.nation_name, "Repubblica di Venezia") << "the state at the start";
    EXPECT_EQ(game::campaign_display_name(m, "Mondo"), c.name) << "the campaign is not renamed by the state";
}

// --- saves and autosaves ----------------------------------------------------------------------------------------

TEST(Campaign48, P48_14_TwoManualSavesOfOneCampaign) {
    auto s = world_sim();
    const sim::CampaignIdentity c = start_campaign(s);
    const auto dir = fresh_dir("p14");
    (void)write_and_read(s, c, dir / "uno.json");
    s.advance(30);
    (void)write_and_read(s, c, dir / "due.json");
    const auto saves = sim::list_saves(dir, kRepo);
    ASSERT_EQ(saves.size(), 2u);
    const auto groups = game::group_by_campaign(saves);
    ASSERT_EQ(groups.size(), 1u);
    EXPECT_EQ(groups[0].saves.size(), 2u);
    EXPECT_FALSE(groups[0].conflict);
    EXPECT_EQ(game::saves_of_campaign(saves, c.id), 2u);
}

TEST(Campaign48, P48_15_16_AutosavesBelongToTheCampaignAndLoadBackToIt) {
    auto s = world_sim();
    const sim::CampaignIdentity c = start_campaign(s);
    const auto saves = fresh_dir("p15");
    const fs::path dir = game::autosave_dir(saves);
    fs::create_directories(dir);
    const std::string stream = game::new_stream_id();
    for (std::uint32_t k = 1; k <= 3; ++k) {
        s.advance(31);
        const fs::path file = dir / game::autosave_file_name(stream, k, sim::format_iso(s.state().date()));
        const game::SaveWriteResult r = game::write_autosave(s, meta_of(c, game::SaveKind::Auto), file, stream, 2, kRepo);
        ASSERT_TRUE(r.ok) << r.error;
    }
    const auto files = game::stream_files(dir, stream);
    ASSERT_EQ(files.size(), 2u) << "rotation kept two";
    for (const fs::path& f : files) EXPECT_EQ(sim::read_save_info(f, kRepo).meta.campaign.id, c.id);
    // 16: the newest autosave, loaded, is the same campaign; a new stream after it would not make a new campaign
    sim::SaveMeta read;
    auto back = load(files.back(), read);
    ASSERT_TRUE(back);
    expect_same_origin(read.campaign, c);
}
TEST(Campaign48, P48_16_LoadingAnAutosave) { SUCCEED() << "in P48_15_16_AutosavesBelongToTheCampaignAndLoadBackToIt"; }

TEST(Campaign48, P48_17_OverwritingASave) {
    auto s = world_sim();
    const sim::CampaignIdentity c = start_campaign(s);
    const auto dir = fresh_dir("p17");
    (void)write_and_read(s, c, dir / "slot.json");
    s.advance(15);
    EXPECT_EQ(write_and_read(s, c, dir / "slot.json").campaign.id, c.id) << "the same campaign over its own file";
    // another campaign over the same file: the file now belongs to the campaign that wrote it
    auto other = world_sim(9, "MIL");
    const sim::CampaignIdentity d = start_campaign(other);
    const sim::SaveMeta m = write_and_read(other, d, dir / "slot.json");
    EXPECT_EQ(m.campaign.id, d.id);
    EXPECT_EQ(m.campaign.origin.nation, "MIL");
}

TEST(Campaign48, P48_18_ManyCyclesOfLoadAndSave) {
    auto s = world_sim();
    const sim::CampaignIdentity c = start_campaign(s);
    const auto dir = fresh_dir("p18");
    (void)write_and_read(s, c, dir / "0.json");
    sim::CampaignIdentity carried = c;
    for (int k = 1; k <= 5; ++k) {
        sim::SaveMeta read;
        auto back = load(dir / (std::to_string(k - 1) + ".json"), read);
        ASSERT_TRUE(back);
        carried = read.campaign;  // finish_load
        back->advance(10);
        (void)write_and_read(*back, carried, dir / (std::to_string(k) + ".json"));
    }
    expect_same_origin(carried, c);
    EXPECT_EQ(game::saves_of_campaign(sim::list_saves(dir, kRepo), c.id), 6u);
}

// --- political evolution ----------------------------------------------------------------------------------------

TEST(Campaign48, P48_19_TheNationIsRenamed) {
    survives("rename", [](sim::Simulation& s) { nation_mut(s, "VEN")->name = "Dominio di Terraferma"; });
}
TEST(Campaign48, P48_20_TheRegimeChanges) {
    survives("regime", [](sim::Simulation& s) {
        world::Nation* n = nation_mut(s, "VEN");
        n->government = "monarchia";
        n->government_kind = "monarchy";
    });
}
TEST(Campaign48, P48_21_TheDynastyChanges) {
    survives("dynasty", [](sim::Simulation& s) { nation_mut(s, "VEN")->ruler = "Un sovrano di un'altra casa"; });
}
TEST(Campaign48, P48_22_TerritoryIsLostAndWon) {
    survives("territory", [](sim::Simulation& s) {
        auto own = provinces_of(s, "VEN");
        if (own.size() > 1) give(s, {own.begin(), own.begin() + static_cast<std::ptrdiff_t>(own.size() / 2)}, "MIL");
        give(s, provinces_of(s, "FER"), "VEN");
    });
}
TEST(Campaign48, P48_23_TheNationIsAnnexed) {
    survives("annexed", [](sim::Simulation& s) { give(s, provinces_of(s, "VEN"), "MIL"); });
}
TEST(Campaign48, P48_24_TheNationDissolvesAndFragments) {
    survives("dissolved", [](sim::Simulation& s) {
        const auto own = provinces_of(s, "VEN");
        for (std::size_t i = 0; i < own.size(); ++i) give(s, {own[i]}, i % 2 == 0 ? "MIL" : "AUS");
    });
}
TEST(Campaign48, P48_25_TheNationIsRestored) {
    auto s = world_sim();
    const sim::CampaignIdentity c = start_campaign(s);
    const auto dir = fresh_dir("p25");
    const auto own = provinces_of(s, "VEN");
    give(s, own, "MIL");  // annexed
    (void)write_and_read(s, c, dir / "a.json");
    sim::SaveMeta read;
    auto back = load(dir / "a.json", read);
    ASSERT_TRUE(back);
    EXPECT_TRUE(provinces_of(*back, "VEN").empty());
    give(*back, own, "VEN");  // restored
    back->state().campaign.relations.push_back({"union", "VEN", "MIL", "1450", "draft", "low", "test"});  // and in a union
    const sim::SaveMeta m = write_and_read(*back, read.campaign, dir / "b.json");
    expect_same_origin(m.campaign, c);
    EXPECT_EQ(provinces_of(*back, "VEN").size(), own.size());
}

// --- compatibility ----------------------------------------------------------------------------------------------

TEST(Campaign48, P48_26_AFormat36SaveOfBefore48) {
    auto s = world_sim();
    const auto dir = fresh_dir("p26");
    std::string error;
    sim::SaveMeta plain;
    plain.game_version = "4.7";
    ASSERT_TRUE(sim::write_save(s, plain, dir / "old.json", error)) << error;  // as 4.7 wrote it: no campaign
    EXPECT_FALSE(json::parse(read_all(dir / "old.json"))["meta"].contains("campaign"));
    const sim::SaveInfo a = sim::read_save_info(dir / "old.json", kRepo), b = sim::read_save_info(dir / "old.json", kRepo);
    ASSERT_TRUE(a.loadable);
    EXPECT_EQ(a.meta.campaign.status, CampaignStatus::Legacy);
    EXPECT_TRUE(sim::valid_campaign_id(a.meta.campaign.id));
    EXPECT_EQ(a.meta.campaign.id, b.meta.campaign.id) << "the same file, the same id, at every read";
    EXPECT_EQ(a.meta.campaign.origin.scenario, "world_1444");
    EXPECT_EQ(a.meta.campaign.origin.start_date, "1444-01-01");
    EXPECT_EQ(a.meta.campaign.origin.nation, "VEN");
    EXPECT_TRUE(a.meta.campaign.origin.nation_name.empty()) << "never invented";
    EXPECT_TRUE(a.meta.campaign.created_at.empty());
    EXPECT_EQ(a.meta.campaign.origin.scenario_version, 0);
    EXPECT_FALSE(a.meta.campaign.note.empty());
}

TEST(Campaign48, P48_27_to_29_AnOlderFormatMigratesSavesAndReloads) {
    const fs::path fixture = kRepo / "tests/fixtures/saves/format26_demo_1444_VEN.json";
    ASSERT_TRUE(fs::exists(fixture));
    const std::string bytes = read_all(fixture);
    sim::SaveMeta read;
    auto back = load(fixture, read);  // 27: format 26 through the chain
    ASSERT_TRUE(back);
    EXPECT_EQ(read.migrated_from, 26);
    EXPECT_EQ(read.campaign.status, CampaignStatus::Legacy);
    EXPECT_EQ(read.campaign.origin.scenario, "demo_1444");
    EXPECT_TRUE(read.campaign.origin.nation_name.empty());
    EXPECT_EQ(read_all(fixture), bytes) << "the old file is only read";
    sim::SaveMeta again;
    (void)load(fixture, again);
    EXPECT_EQ(again.campaign.id, read.campaign.id);
    // 28: saved again with the campaign the load gave it
    const auto dir = fresh_dir("p27");
    const sim::SaveMeta m = write_and_read(*back, read.campaign, dir / "migrated.json");
    EXPECT_EQ(m.format, sim::kSaveFormat);
    EXPECT_EQ(m.campaign.id, read.campaign.id) << "the identity given at the migration stays";
    EXPECT_EQ(m.campaign.status, CampaignStatus::Legacy) << "and it is still said to be incomplete";
    EXPECT_FALSE(m.campaign.origin_complete);
    // 29: reloaded
    sim::SaveMeta third;
    auto reloaded = load(dir / "migrated.json", third);
    ASSERT_TRUE(reloaded);
    EXPECT_EQ(third.campaign.id, read.campaign.id);
    EXPECT_EQ(reloaded->checksum(), back->checksum());
}
TEST(Campaign48, P48_28_MigrationAndANewSave) { SUCCEED() << "in P48_27_to_29_AnOlderFormatMigratesSavesAndReloads"; }
TEST(Campaign48, P48_29_TheMigratedSaveReloads) { SUCCEED() << "in P48_27_to_29_AnOlderFormatMigratesSavesAndReloads"; }

// A campaign block changed by hand and sealed again (as only an editor or a bug could): the save still loads.
sim::SaveInfo with_block(const fs::path& file, const std::function<void(json&)>& edit) {
    json j = json::parse(read_all(file));
    edit(j["meta"]);
    test::reseal_save(j);
    write_all(file, j.dump());
    return sim::read_save_info(file, kRepo);
}

TEST(Campaign48, P48_30_MissingOrDamagedCampaignData) {
    auto s = world_sim();
    const sim::CampaignIdentity c = start_campaign(s);
    const auto dir = fresh_dir("p30");
    (void)write_and_read(s, c, dir / "a.json");
    const sim::SaveInfo shape = with_block(dir / "a.json", [](json& m) { m["campaign"] = 5; });
    ASSERT_TRUE(shape.loadable) << "a damaged campaign never makes the game unloadable";
    EXPECT_EQ(shape.meta.campaign.status, CampaignStatus::Damaged);
    EXPECT_TRUE(sim::valid_campaign_id(shape.meta.campaign.id));
    EXPECT_NE(shape.meta.campaign.id, c.id);
    EXPECT_EQ(sim::read_save_info(dir / "a.json", kRepo).meta.campaign.id, shape.meta.campaign.id);
    const sim::SaveInfo no_origin = with_block(dir / "a.json", [&](json& m) { m["campaign"] = {{"version", 1}, {"id", c.id}}; });
    EXPECT_EQ(no_origin.meta.campaign.status, CampaignStatus::Damaged);
    // and the integrity still protects the block: changed without sealing, the whole file is refused
    json j = json::parse(read_all(dir / "a.json"));
    j["meta"]["campaign"] = {{"version", 1}, {"id", c.id}, {"origin", json::object()}};
    write_all(dir / "a.json", j.dump());
    EXPECT_EQ(sim::read_save_info(dir / "a.json", kRepo).kind, sim::SaveProblem::IntegrityFailed);
}

// --- safety and integrity ---------------------------------------------------------------------------------------

TEST(Campaign48, P48_31_MalformedAndDuplicatedIds) {
    auto s = world_sim();
    const sim::CampaignIdentity c = start_campaign(s);
    const auto dir = fresh_dir("p31");
    (void)write_and_read(s, c, dir / "a.json");
    for (const char* bad : {"", "XYZ", "0123456789abcdef0123456789ABCDEF", "../../../../etc/passwd0000000000", "0123456789abcdef0123456789abcde"}) {
        SCOPED_TRACE(bad);
        const sim::SaveInfo info = with_block(dir / "a.json", [&](json& m) { m["campaign"]["id"] = bad; });
        ASSERT_TRUE(info.loadable);
        EXPECT_EQ(info.meta.campaign.status, CampaignStatus::Damaged);
        EXPECT_TRUE(sim::valid_campaign_id(info.meta.campaign.id));
    }
    // the same id in two saves of different origins (a copied or edited file): the list says so
    (void)write_and_read(s, c, dir / "a.json");
    auto other = world_sim(3, "MIL");
    sim::CampaignIdentity d = start_campaign(other, "2026-12-15T11:00:00Z");
    d.id = c.id;
    (void)write_and_read(other, d, dir / "b.json");
    const auto groups = game::group_by_campaign(sim::list_saves(dir, kRepo));
    ASSERT_EQ(groups.size(), 1u);
    EXPECT_TRUE(groups[0].conflict);
}

TEST(Campaign48, P48_32_AProblematicNameIsOnlyText) {
    auto s = world_sim();
    sim::CampaignIdentity c = start_campaign(s);
    std::string why;
    ASSERT_TRUE(game::rename_campaign(c, "../../fuori <con> \"virgolette\" | e * ? : \\ /", why)) << why;
    const auto dir = fresh_dir("p32");
    const sim::SaveMeta m = write_and_read(s, c, dir / "slot.json");
    EXPECT_EQ(m.campaign.name, c.name);
    std::size_t files = 0;
    for (const auto& e : fs::directory_iterator(dir)) files += e.is_regular_file() ? 1 : 0;
    EXPECT_EQ(files, 1u) << "the name never becomes a path";
    EXPECT_FALSE(fs::exists(dir.parent_path().parent_path() / "fuori <con>"));
    EXPECT_FALSE(game::check_campaign_name("a\x1b[31mb").ok) << "no control characters";
    EXPECT_FALSE(game::check_campaign_name("a\xE2\x80\xA8" "b").ok) << "no line separator";
}

TEST(Campaign48, P48_33_CampaignDataInconsistentWithTheSave) {
    auto s = world_sim();
    const sim::CampaignIdentity c = start_campaign(s);
    const auto dir = fresh_dir("p33");
    (void)write_and_read(s, c, dir / "a.json");
    const sim::SaveInfo scen = with_block(dir / "a.json", [](json& m) { m["campaign"]["origin"]["scenario"] = "demo_1444"; });
    EXPECT_EQ(scen.meta.campaign.status, CampaignStatus::Inconsistent);
    EXPECT_EQ(scen.meta.campaign.id, c.id) << "the identity is kept, the origin doubted";
    EXPECT_FALSE(scen.meta.campaign.note.empty());
    const sim::SaveInfo date = with_block(dir / "a.json", [](json& m) {
        m["campaign"]["origin"]["scenario"] = "world_1444";
        m["campaign"]["origin"]["start_date"] = "1500-01-01";
    });
    EXPECT_EQ(date.meta.campaign.status, CampaignStatus::Inconsistent);
}

TEST(Campaign48, P48_34_35_AFailedWriteKeepsThePreviousSaveAndItsCampaign) {
    auto s = world_sim();
    const sim::CampaignIdentity c = start_campaign(s);
    const auto dir = fresh_dir("p34");
    (void)write_and_read(s, c, dir / "slot.json");
    const std::string bytes = read_all(dir / "slot.json");
    auto other = world_sim(5, "MIL");
    const sim::CampaignIdentity d = start_campaign(other);
    for (const auto fault : {sim::save_testing::Fault::DiskFull, sim::save_testing::Fault::Denied, sim::save_testing::Fault::Interrupted,
                             sim::save_testing::Fault::Rename}) {
        sim::save_testing::inject_write_fault(fault);
        std::string error;
        EXPECT_FALSE(sim::write_save(other, meta_of(d), dir / "slot.json", error));
        EXPECT_FALSE(error.empty());
        EXPECT_EQ(read_all(dir / "slot.json"), bytes) << "the previous save is untouched";
        EXPECT_EQ(sim::read_save_info(dir / "slot.json", kRepo).meta.campaign.id, c.id);
    }
    sim::save_testing::inject_write_fault(sim::save_testing::Fault::None);
    // 35: a load that fails returns nothing, so the caller's campaign stays (application.cpp: finish_load is not reached)
    write_all(dir / "broken.json", bytes.substr(0, bytes.size() / 2));
    std::string error;
    std::vector<std::string> warnings;
    sim::SaveMeta meta;
    EXPECT_FALSE(sim::load_save(dir / "broken.json", kRepo, error, warnings, &meta).has_value());
    EXPECT_TRUE(meta.campaign.id.empty());
}
TEST(Campaign48, P48_35_AtomicityAndTheGameInProgress) { SUCCEED() << "in P48_34_35_AFailedWriteKeepsThePreviousSaveAndItsCampaign"; }

// --- added by the audit -----------------------------------------------------------------------------------------

// The identity is never in the simulation: same checksums with and without it, and making ids draws nothing from the
// game's random numbers.
TEST(Campaign48, P48_36_DeterminismAndChecksums) {
    auto a = world_sim(11), b = world_sim(11);
    for (int i = 0; i < 100; ++i) (void)game::new_campaign_id();
    const sim::CampaignIdentity c = start_campaign(a);
    a.advance(60);
    b.advance(60);
    EXPECT_EQ(a.checksum(), b.checksum());
    const auto dir = fresh_dir("p36");
    std::string error;
    sim::SaveMeta plain;
    ASSERT_TRUE(sim::write_save(b, plain, dir / "plain.json", error));
    const sim::SaveMeta with = write_and_read(a, c, dir / "with.json");
    EXPECT_EQ(with.checksum, sim::read_save_info(dir / "plain.json", kRepo).meta.checksum);
    sim::SaveMeta r1, r2;
    auto x = load(dir / "with.json", r1);
    auto y = load(dir / "plain.json", r2);
    ASSERT_TRUE(x && y);
    x->advance(30);
    y->advance(30);
    EXPECT_EQ(x->checksum(), y->checksum()) << "the loaded games go on the same";
}

// A legacy campaign's name: the current state names it (as a name, said so in the card), never the origin.
TEST(Campaign48, P48_37_LegacyDisplayName) {
    sim::SaveMeta m;
    m.player_name = "Ducato di Milano";
    m.campaign.origin.start_date = "1444-01-01";
    EXPECT_EQ(game::campaign_display_name(m, "Mondo, 1444"), "Ducato di Milano — Campagna del 1444");
    m.player_name.clear();
    EXPECT_EQ(game::campaign_display_name(m, "Mondo, 1444"), "Mondo, 1444 — Campagna del 1444");
    m.campaign.name = "Data";
    EXPECT_EQ(game::campaign_display_name(m, "x"), "Data");
    EXPECT_EQ(game::default_campaign_name("", "", ""), "Partita — Campagna");
    // a row of a list: the state is added only when the name does not say it
    sim::SaveMeta row;
    row.player_name = "Repubblica di Venezia";
    row.campaign.name = "Repubblica di Venezia — Campagna del 1492";
    EXPECT_EQ(game::campaign_line(row, "x"), "Repubblica di Venezia — Campagna del 1492");
    row.campaign.name = "Serenissima";
    EXPECT_EQ(game::campaign_line(row, "x"), "Serenissima · Repubblica di Venezia");
    // two campaigns started the same way: the second default name is numbered
    std::vector<sim::SaveInfo> saves(2);
    for (sim::SaveInfo& s : saves) s.loadable = true;
    saves[0].meta.campaign.id = std::string(32, 'a');
    saves[0].meta.campaign.name = "Venezia — Campagna del 1492";
    saves[1].meta.campaign.id = std::string(32, 'b');
    saves[1].meta.campaign.name = "Venezia — Campagna del 1492 (2)";
    EXPECT_EQ(game::unique_campaign_name("Venezia — Campagna del 1492", std::string(32, 'c'), saves), "Venezia — Campagna del 1492 (3)");
    EXPECT_EQ(game::unique_campaign_name("Venezia — Campagna del 1492", std::string(32, 'a'), saves), "Venezia — Campagna del 1492") << "its own name is not taken";
    EXPECT_EQ(game::unique_campaign_name("Altro", std::string(32, 'c'), saves), "Altro");
    // the latest name of a campaign names all its saves in the lists
    saves[1].meta.campaign.id = saves[0].meta.campaign.id;
    saves[0].meta.saved_at = "2026-12-15T10:00:00Z";
    saves[1].meta.saved_at = "2026-12-15T11:00:00Z";
    saves[1].meta.campaign.name = "Rinominata";
    const auto latest = game::latest_campaign_names(saves);
    EXPECT_EQ(game::with_latest_name(saves[0].meta, latest).campaign.name, "Rinominata");
    EXPECT_EQ(saves[0].meta.campaign.name, "Venezia — Campagna del 1492") << "the file's own name is not changed";
}

// The benchmark: identity made, metadata read (a world save with and without the block), write and load with it, the
// grouping of a long list. AETERNUM_P48_BENCH=<file.json>; 5 runs, median.
TEST(Campaign48, Benchmark) {
    const char* out = std::getenv("AETERNUM_P48_BENCH");
    if (!out) GTEST_SKIP() << "AETERNUM_P48_BENCH not set";
    using clock = std::chrono::steady_clock;
    auto us = [](clock::time_point a, clock::time_point b) { return std::chrono::duration<double, std::micro>(b - a).count(); };
    auto s = world_sim();
    s.advance(365);
    const sim::CampaignIdentity c = start_campaign(s);
    const auto dir = fresh_dir("bench");
    std::string error;
    sim::SaveMeta plain;
    json result;
    std::map<std::string, std::vector<double>> runs;
    for (int r = 0; r < 5; ++r) {
        auto t0 = clock::now();
        for (int i = 0; i < 1000; ++i) (void)start_campaign(s);
        runs["create_identity_us"].push_back(us(t0, clock::now()) / 1000.0);
        t0 = clock::now();
        (void)sim::write_save(s, plain, dir / "plain.json", error);
        runs["write_without_ms"].push_back(us(t0, clock::now()) / 1000.0);
        t0 = clock::now();
        (void)sim::write_save(s, meta_of(c), dir / "with.json", error);
        runs["write_with_ms"].push_back(us(t0, clock::now()) / 1000.0);
        t0 = clock::now();
        (void)sim::read_save_info(dir / "plain.json", kRepo);
        runs["read_meta_without_ms"].push_back(us(t0, clock::now()) / 1000.0);
        t0 = clock::now();
        (void)sim::read_save_info(dir / "with.json", kRepo);
        runs["read_meta_with_ms"].push_back(us(t0, clock::now()) / 1000.0);
        sim::SaveMeta m;
        std::vector<std::string> w;
        t0 = clock::now();
        (void)sim::load_save(dir / "plain.json", kRepo, error, w, &m);
        runs["load_without_ms"].push_back(us(t0, clock::now()) / 1000.0);
        t0 = clock::now();
        (void)sim::load_save(dir / "with.json", kRepo, error, w, &m);
        runs["load_with_ms"].push_back(us(t0, clock::now()) / 1000.0);
        std::vector<sim::SaveInfo> list(500, sim::read_save_info(dir / "with.json", kRepo));
        for (std::size_t i = 0; i < list.size(); ++i) list[i].meta.campaign.id = game::new_campaign_id().substr(0, 30) + (i % 7 == 0 ? "00" : "11");
        t0 = clock::now();
        const auto groups = game::group_by_campaign(list);
        runs["group_500_us"].push_back(us(t0, clock::now()));
        EXPECT_FALSE(groups.empty());
    }
    for (auto& [k, v] : runs) {
        std::vector<double> sorted = v;
        std::sort(sorted.begin(), sorted.end());
        result[k] = {{"runs", v}, {"median", sorted[sorted.size() / 2]}, {"min", sorted.front()}, {"max", sorted.back()}};
    }
    result["save_bytes_without"] = fs::file_size(dir / "plain.json");
    result["save_bytes_with"] = fs::file_size(dir / "with.json");
    std::ofstream(out) << result.dump(2);
}

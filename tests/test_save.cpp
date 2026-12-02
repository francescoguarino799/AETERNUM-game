// Saved games, phase 3.2 (docs/simulation.md): round trip of the whole dynamic
// state, metadata, atomic writing, damaged files, newer formats, changed scenarios.

#include <gtest/gtest.h>

#include <fstream>

#include <nlohmann/json.hpp>

#include "sim/save.hpp"
#include "test_support.hpp"

using namespace aeternum;
namespace fs = std::filesystem;

namespace {

sim::Simulation world_sim(std::uint64_t seed = 99, const std::string& player = "VEN") {
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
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
    const auto dir = test::temp_dir(name);
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir);
    return dir;
}

}  // namespace

TEST(Save, RoundTripRestoresTheWholeDynamicState) {
    auto s = world_sim();
    s.advance(365 * 3 + 40);  // reigns have ended, the log has entries
    s.state().campaign.provinces.at("venezia").controller = "MIL";  // a dynamic change the save must keep
    s.state().campaign.relations.push_back({"alliance", "VEN", "FIR", "1447", "draft", "low", "test"});
    s.schedule(s.state().today + 10, "message", "VEN", "un evento futuro");
    const auto dir = fresh_dir("save_roundtrip");
    std::string error;
    sim::SaveMeta meta;
    meta.game_version = "test";
    meta.label = "manuale";
    ASSERT_TRUE(sim::write_save(s, meta, dir / "a.json", error)) << error;

    std::vector<std::string> warnings;
    sim::SaveMeta read;
    auto back = sim::load_save(dir / "a.json", test::source_dir(), error, warnings, &read);
    ASSERT_TRUE(back.has_value()) << error;
    EXPECT_TRUE(warnings.empty()) << (warnings.empty() ? "" : warnings.front());
    EXPECT_EQ(back->checksum(), s.checksum()) << "everything the simulation can change is restored";
    EXPECT_EQ(back->state().date(), s.state().date());
    EXPECT_EQ(back->state().player, "VEN");
    EXPECT_EQ(back->state().seed, 99u);
    EXPECT_EQ(back->state().campaign.provinces.at("venezia").controller, "MIL");
    EXPECT_EQ(back->state().log.size(), s.state().log.size());
    EXPECT_EQ(back->state().schedule.size(), s.state().schedule.size());
    EXPECT_EQ(read.player_name, "Repubblica di Venezia");
    EXPECT_EQ(read.game_date, sim::format_iso(s.state().date()));
    EXPECT_FALSE(read.saved_at.empty());
    EXPECT_EQ(read.label, "manuale");

    // Continuing from the save gives the same future as continuing the original.
    sim::install_core_rules(*back);
    s.advance(2000);
    back->advance(2000);
    EXPECT_EQ(back->checksum(), s.checksum());
}

TEST(Save, WritingIsAtomicAndKeepsThePreviousFile) {
    auto s = world_sim();
    const auto dir = fresh_dir("save_atomic");
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "slot.json", error)) << error;
    s.advance(100);
    ASSERT_TRUE(sim::write_save(s, {}, dir / "slot.json", error)) << error;
    EXPECT_TRUE(fs::exists(dir / "slot.json.bak")) << "the previous save survives";
    EXPECT_FALSE(fs::exists(dir / "slot.json.tmp")) << "no temporary file left";
    EXPECT_EQ(sim::read_save_info(dir / "slot.json").meta.game_date, sim::format_iso(s.state().date()));
    EXPECT_NE(sim::read_save_info(dir / "slot.json.bak").meta.game_date, sim::format_iso(s.state().date()));
}

TEST(Save, DamagedAndForeignFilesAreReportedNotLoaded) {
    const auto dir = fresh_dir("save_damaged");
    auto s = world_sim();
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "good.json", error));
    // Truncated in the middle, as after a crash during an old non-atomic write.
    {
        std::ifstream in(dir / "good.json", std::ios::binary);
        std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        test::write_file(dir / "truncated.json", text.substr(0, text.size() / 2));
    }
    test::write_file(dir / "other.json", R"({"hello": "world"})");
    test::write_file(dir / "future.json", R"({"$format": "aeternum-save", "meta": {"format": 99, "seed": "1", "checksum": "0"}, "state": {}})");
    const auto list = sim::list_saves(dir);
    ASSERT_EQ(list.size(), 4u);
    int loadable = 0;
    for (const auto& i : list) {
        if (i.loadable) ++loadable;
        else EXPECT_FALSE(i.problem.empty()) << i.path;
    }
    EXPECT_EQ(loadable, 1);
    std::vector<std::string> warnings;
    EXPECT_FALSE(sim::load_save(dir / "truncated.json", test::source_dir(), error, warnings).has_value());
    EXPECT_NE(error.find("danneggiato"), std::string::npos);
    EXPECT_FALSE(sim::load_save(dir / "future.json", test::source_dir(), error, warnings).has_value());
    EXPECT_NE(error.find("più recente"), std::string::npos) << "a newer format is refused, not misread";
    EXPECT_FALSE(sim::load_save(dir / "missing.json", test::source_dir(), error, warnings).has_value());
    EXPECT_TRUE(sim::list_saves(dir / "nowhere").empty());
}

TEST(Save, ListNewestFirst) {
    const auto dir = fresh_dir("save_list");
    auto s = world_sim();
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "old.json", error));
    // Same second is possible: fake an older time in the first file.
    {
        std::ifstream in(dir / "old.json", std::ios::binary);
        std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        const auto at = text.find("\"saved_at\": \"") + 13;
        text.replace(at, 4, "1999");
        test::write_file(dir / "old.json", text);
    }
    ASSERT_TRUE(sim::write_save(s, {}, dir / "new.json", error));
    const auto list = sim::list_saves(dir);
    ASSERT_EQ(list.size(), 2u);
    EXPECT_EQ(list[0].path.filename(), "new.json");
}

TEST(Save, ScenarioChangesAreWarned) {
    auto s = world_sim();
    const auto dir = fresh_dir("save_changed");
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "x.json", error));
    std::ifstream in(dir / "x.json", std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    // Phase 2.13: a file of format 27 changed by hand fails its integrity check (test_save_system.cpp); the scenario's
    // change is simulated on a file of format 26, which has none.
    nlohmann::json j = nlohmann::json::parse(text);
    j["meta"]["format"] = 26;
    for (const char* k : {"kind", "name", "play_seconds", "integrity"}) j["meta"].erase(k);
    j["state"]["provinces"]["provincia_inesistente"] = {{"owner", "VEN"}, {"controller", ""}};
    test::write_file(dir / "x.json", j.dump(1));
    std::vector<std::string> warnings;
    auto back = sim::load_save(dir / "x.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    EXPECT_FALSE(warnings.empty()) << "a province missing from the scenario is reported";
}

// A file of format 1 (phase 3.2: events with "seq" from 0, "next_seq", no keys)
// is converted on loading, and its events are the same.
TEST(Save, FormatOneIsMigrated) {
    auto s = world_sim();
    s.advance(100);
    const auto dir = fresh_dir("save_migrate");
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "v2.json", error)) << error;
    std::ifstream in(dir / "v2.json", std::ios::binary);
    auto j = nlohmann::json::parse(in);
    j["meta"]["format"] = 1;
    auto& st = j["state"];
    for (auto& e : st["schedule"]) {
        e["seq"] = e["id"].get<std::uint64_t>() - 1;
        e.erase("id");
        e.erase("priority");
        e.erase("key");
    }
    st["next_seq"] = st["next_event_id"].get<std::uint64_t>() - 1;
    st.erase("next_event_id");
    st.erase("cancelled");
    st.erase("fired_keys");
    test::write_file(dir / "v1.json", j.dump(1));
    EXPECT_TRUE(sim::read_save_info(dir / "v1.json").loadable);
    std::vector<std::string> warnings;
    auto back = sim::load_save(dir / "v1.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    ASSERT_FALSE(warnings.empty());
    EXPECT_NE(warnings.front().find("convertito"), std::string::npos);
    ASSERT_EQ(back->state().schedule.size(), s.state().schedule.size());
    auto a = back->state().schedule.begin();
    for (const auto& e : s.state().schedule) {
        EXPECT_EQ(a->id, e.id);
        EXPECT_EQ(a->day, e.day);
        EXPECT_EQ(a->kind, e.kind);
        ++a;
    }
    EXPECT_EQ(back->state().next_event_id, s.state().next_event_id);
    EXPECT_EQ(back->state().date(), s.state().date());
}

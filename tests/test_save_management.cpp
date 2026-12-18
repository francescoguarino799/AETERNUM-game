// Phase 4.3 (docs/reports/PHASE_4_3_SAVE_UI_REPORT.md): the management of the saves that the interface uses, tested
// without a window. The catalog of a real folder (empty, several files, spaces and other alphabets in the names,
// damaged, temporary, older, newer and unreadable files, the order, what a file does not say), the names a player can
// give, collisions whatever the case, overwriting that keeps the previous file when the write fails, what the catalog
// calls loadable being exactly what loads (the game in progress left as it was), and deleting: only the save chosen,
// only inside the folder. The windows themselves (the questions, Enter and Esc, the choice that never loads) are checked
// by the scripts of the phase on the real game (artifacts/phase-4.3). AETERNUM_P43_BENCH=<file.json>: the benchmark.

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#if !defined(_WIN32)
#include <unistd.h>  // geteuid
#endif

#include <nlohmann/json.hpp>

#include "game/save_catalog.hpp"
#include "save_test_support.hpp"
#include "sim/engine.hpp"
#include "sim/save.hpp"
#include "test_support.hpp"
#include "world/world_map_io.hpp"

using namespace aeternum;
namespace fs = std::filesystem;
using nlohmann::json;

namespace {

const fs::path kRepo = test::source_dir();

sim::Simulation world_sim(std::uint64_t seed = 43) {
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
    return s;
}

fs::path fresh_dir(const std::string& name) {
    const auto dir = test::temp_dir("save4_3_" + name);
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir);
    return dir;
}

fs::path u8(const std::string& s) { return fs::path(std::u8string(reinterpret_cast<const char8_t*>(s.data()), s.size())); }

std::string read_all(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::ostringstream b;
    b << in.rdbuf();
    return b.str();
}

void write_all(const fs::path& p, const std::string& text) { std::ofstream(p, std::ios::binary) << text; }

const sim::SaveInfo* find(const std::vector<sim::SaveInfo>& list, const std::string& file) {
    for (const sim::SaveInfo& s : list)
        if (game::utf8_path(s.path.filename()) == file) return &s;
    return nullptr;
}

// The folder of the catalog tests: a save of each kind the list must tell apart, written here and nowhere else.
struct Folder {
    fs::path dir;
    std::vector<std::string> saves;  // the *.json files that are saves or claim to be
};

Folder make_folder(const sim::Simulation& s, const std::string& name) {
    Folder f;
    f.dir = fresh_dir(name);
    std::string error;
    sim::SaveMeta meta;
    meta.kind = "manual";
    meta.game_version = "4.3-test";  // the game fills it (Application::save_meta); write_save writes what it is given
    meta.name = "Roma 1444";
    EXPECT_TRUE(sim::write_save(s, meta, f.dir / "Roma 1444.json", error)) << error;
    meta.name = "Città di Venezia ✠ 1450";  // spaces and letters outside ASCII: the label and the file are the same text
    EXPECT_TRUE(sim::write_save(s, meta, f.dir / u8("Città di Venezia ✠ 1450.json"), error)) << error;
    const std::string current = read_all(f.dir / "Roma 1444.json");
    json j = json::parse(current);
    // Format 35 and 34, as the 4.2 matrix makes them (the inverse of the steps): older, supported files.
    j["state"].erase("strategies");
    j["meta"]["format"] = 35;
    test::reseal_save(j);
    write_all(f.dir / "Formato 35.json", j.dump());
    if (j["state"].contains("armies"))
        for (json& a : j["state"]["armies"]) a.erase("path");
    j["meta"]["format"] = 34;
    test::reseal_save(j);
    write_all(f.dir / "Formato 34.json", j.dump());
    json future = json::parse(current);
    future["meta"]["format"] = 99;
    test::reseal_save(future);
    write_all(f.dir / "Dal futuro.json", future.dump());
    json gone = json::parse(current);
    gone["meta"]["scenario"] = "scenario_rimosso";
    test::reseal_save(gone);
    write_all(f.dir / "Scenario rimosso.json", gone.dump());
    write_all(f.dir / "Troncato.json", current.substr(0, current.size() / 2));
    write_all(f.dir / "Non un salvataggio.json", R"({"lista":[1,2,3]})");
    f.saves = {"Roma 1444.json", "Città di Venezia ✠ 1450.json", "Formato 35.json", "Formato 34.json", "Dal futuro.json", "Scenario rimosso.json",
               "Troncato.json", "Non un salvataggio.json"};
    // What is in a saves folder and is not a save: never listed, never touched.
    write_all(f.dir / "Roma 1444.json.tmp", current.substr(0, 100));
    write_all(f.dir / "Roma 1444.json.bak", current);
    write_all(f.dir / "Roma 1444.preview.bmp", "BM");
    write_all(f.dir / "note.txt", "appunti");
    fs::create_directories(f.dir / "cartella.json");  // a directory with a save's extension
    return f;
}

}  // namespace

// --- catalog --------------------------------------------------------------------------------------------------

TEST(SaveManagement, TheCatalogOfAnEmptyOrMissingFolderIsEmpty) {
    const auto dir = fresh_dir("empty");
    EXPECT_TRUE(sim::list_saves(dir, kRepo).empty());
    EXPECT_TRUE(sim::list_saves(dir / "manca", kRepo).empty());
    EXPECT_TRUE(game::arrange_saves({}, {}).empty());
    EXPECT_FALSE(game::continue_save({}).has_value());
}

TEST(SaveManagement, TheCatalogListsEverySaveWithWhatItSaysAndTouchesNothing) {
    const auto s = world_sim();
    const Folder f = make_folder(s, "catalog");
    std::map<std::string, std::string> before;
    for (const auto& e : fs::directory_iterator(f.dir))
        if (e.is_regular_file()) before[game::utf8_path(e.path().filename())] = read_all(e.path());
    const auto list = sim::list_saves(f.dir, kRepo);
    ASSERT_EQ(list.size(), f.saves.size());  // no .tmp, .bak, picture, text file or directory
    for (const std::string& name : f.saves) {
        const sim::SaveInfo* info = find(list, name);
        ASSERT_NE(info, nullptr) << name;
        EXPECT_EQ(info->bytes, fs::file_size(info->path)) << name;
        EXPECT_GT(info->modified, 1'700'000'000) << name;  // the file's time, after 2023
    }
    using game::SaveStatus;
    const auto status = [&](const std::string& n) { return game::save_compatibility(*find(list, n)); };
    // The current format, with everything the list shows.
    const sim::SaveInfo& roma = *find(list, "Roma 1444.json");
    EXPECT_TRUE(roma.loadable);
    EXPECT_EQ(status("Roma 1444.json").status, SaveStatus::Current);
    EXPECT_EQ(status("Roma 1444.json").label, "Compatibile");
    EXPECT_EQ(status("Roma 1444.json").format, sim::kSaveFormat);
    EXPECT_EQ(roma.meta.name, "Roma 1444");
    EXPECT_EQ(roma.meta.scenario, "world_1444");
    EXPECT_EQ(roma.meta.player, "VEN");
    EXPECT_EQ(roma.meta.seed, 43u);
    EXPECT_EQ(roma.start_date, sim::format_iso(s.state().date()));  // a game not moved: it began today
    EXPECT_EQ(roma.meta.game_version, "4.3-test");
    EXPECT_EQ(find(list, "Città di Venezia ✠ 1450.json")->meta.name, "Città di Venezia ✠ 1450");
    EXPECT_EQ(status("Città di Venezia ✠ 1450.json").status, SaveStatus::Current);
    // Older formats: loadable, converted in memory; the one going through step 34 says the step's limit.
    EXPECT_EQ(status("Formato 35.json").status, SaveStatus::Migrated);
    EXPECT_EQ(status("Formato 35.json").format, 35);
    EXPECT_TRUE(status("Formato 35.json").warnings.empty());
    EXPECT_EQ(status("Formato 34.json").status, SaveStatus::Warnings);
    EXPECT_EQ(status("Formato 34.json").format, 34);
    ASSERT_EQ(status("Formato 34.json").warnings.size(), 1u);
    EXPECT_NE(status("Formato 34.json").warnings[0].find("percorso"), std::string::npos);
    // Not loadable: a newer format (its own words), a missing scenario, damaged files.
    EXPECT_EQ(status("Dal futuro.json").status, SaveStatus::Unsupported);
    EXPECT_EQ(status("Dal futuro.json").format, 99);
    EXPECT_NE(status("Dal futuro.json").detail.find("versione più recente"), std::string::npos);
    EXPECT_EQ(status("Scenario rimosso.json").status, SaveStatus::Unsupported);
    EXPECT_EQ(status("Scenario rimosso.json").label, "Scenario non disponibile");
    EXPECT_EQ(find(list, "Scenario rimosso.json")->start_date, roma.start_date);  // what the file says is still shown
    EXPECT_EQ(status("Troncato.json").status, SaveStatus::Invalid);
    EXPECT_EQ(status("Non un salvataggio.json").status, SaveStatus::Invalid);
    // What a file does not say is not invented: no format, no scenario, no state, no start.
    const sim::SaveInfo& broken = *find(list, "Troncato.json");
    EXPECT_EQ(broken.meta.format, 0);
    EXPECT_EQ(status("Troncato.json").format, 0);
    EXPECT_TRUE(broken.meta.scenario.empty());
    EXPECT_TRUE(broken.meta.player_name.empty());
    EXPECT_TRUE(broken.start_date.empty());
    EXPECT_FALSE(broken.problem.empty());
    // Reading the list changed no file and made none.
    std::map<std::string, std::string> after;
    for (const auto& e : fs::directory_iterator(f.dir))
        if (e.is_regular_file()) after[game::utf8_path(e.path().filename())] = read_all(e.path());
    EXPECT_EQ(after, before);
}

TEST(SaveManagement, AFileOverTheLimitIsNeverReadWholeForTheList) {
    const auto dir = fresh_dir("big");
    {  // a sparse file bigger than the limit: refused by its size, before any byte is parsed
        std::ofstream out(dir / "enorme.json", std::ios::binary);
        out.seekp(static_cast<std::streamoff>(sim::kMaxSaveBytes) + 16);
        out.put('}');
    }
    const auto t0 = std::chrono::steady_clock::now();
    const sim::SaveInfo info = sim::read_save_info(dir / "enorme.json", kRepo);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    EXPECT_FALSE(info.loadable);
    EXPECT_EQ(game::save_compatibility(info).status, game::SaveStatus::Invalid);
    EXPECT_EQ(info.meta.format, 0);
    EXPECT_LT(ms, 1000.0) << "a file over the limit was read";
    std::error_code ec;
    fs::remove(dir / "enorme.json", ec);
}

TEST(SaveManagement, TheOrdersOfTheListAndTheValuesAFileDoesNotHave) {
    const auto save = [](const std::string& name, const std::string& date, std::uintmax_t bytes, std::int64_t modified, bool loadable = true) {
        sim::SaveInfo s;
        s.path = fs::path("saves") / u8(name + ".json");
        s.meta.name = name;
        s.meta.game_date = date;
        s.meta.saved_at = "2026-12-01T10:00:00Z";
        s.bytes = bytes;
        s.modified = modified;
        s.loadable = loadable;
        if (!loadable) s.kind = sim::SaveProblem::Damaged;
        return s;
    };
    const std::vector<sim::SaveInfo> v = {save("Borgogna", "1450-01-01", 300, 30), save("Aragona", "", 100, 10), save("Castiglia", "1460-05-01", 200, 20),
                                          save("Danneggiato", "", 999, 99, false), save("Èpiro", "1444-11-11", 0, 0)};
    const auto names = [&](game::SaveSort sort) {
        game::SaveQuery q;
        q.sort = sort;
        std::vector<std::string> out;
        for (const std::size_t i : game::arrange_saves(v, q)) out.push_back(v[i].meta.name);
        return out;
    };
    using V = std::vector<std::string>;
    // Last written first; a file whose time is unknown after; the damaged one always last, whatever the order.
    EXPECT_EQ(names(game::SaveSort::Newest), (V{"Borgogna", "Castiglia", "Aragona", "Èpiro", "Danneggiato"}));
    EXPECT_EQ(names(game::SaveSort::Name), (V{"Aragona", "Borgogna", "Castiglia", "Èpiro", "Danneggiato"}));  // accents folded: È with E
    EXPECT_EQ(names(game::SaveSort::GameDate), (V{"Castiglia", "Borgogna", "Èpiro", "Aragona", "Danneggiato"}));  // no date: after the dates
    EXPECT_EQ(names(game::SaveSort::Size), (V{"Borgogna", "Castiglia", "Aragona", "Èpiro", "Danneggiato"}));
    EXPECT_EQ(game::size_label(812), "812 byte");
    EXPECT_EQ(game::size_label(412 * 1024), "412 KB");
    EXPECT_EQ(game::size_label(11'114'905), "10,6 MB");
}

// --- creating -------------------------------------------------------------------------------------------------

TEST(SaveManagement, NamesAreCheckedBeforeAFileIsMadeAndNeverLeaveTheFolder) {
    const auto dir = fresh_dir("names");
    for (const char* bad : {"", "   ", "\t", "../fuori", "..\\fuori", "sotto/cartella", "C:\\Windows\\x", "/assoluto", "C:", "con", "CON", "Lpt1", "nul.txt",
                            "a:b", "nome?", "virgolette\"", "stella*", "fine.", ".nascosto", "..", "autosave-1", "quicksave"}) {
        const game::NameCheck c = game::check_save_name(bad);
        EXPECT_FALSE(c.ok) << "accepted: [" << bad << "]";
        EXPECT_FALSE(c.reason.empty()) << bad;
    }
    EXPECT_FALSE(game::check_save_name(std::string(61, 'a')).ok);
    EXPECT_TRUE(game::check_save_name(std::string(60, 'a')).ok);
    for (const char* good : {"Nome con spazi", "Ducato di Milano — 1450 ✠", "Царство Сербия", "大越 1444", "  margini  "}) {
        const game::NameCheck c = game::check_save_name(good);
        ASSERT_TRUE(c.ok) << good << ": " << c.reason;
        const fs::path p = game::save_path(dir, c.name);
        EXPECT_EQ(p.parent_path(), dir) << good;  // the file is always directly in the folder
        EXPECT_EQ(p.extension(), ".json") << good;
    }
    EXPECT_EQ(game::check_save_name("  margini  ").name, "margini");
}

TEST(SaveManagement, ANewSaveAppearsInTheCatalogAndACollisionIsFoundWhateverTheCase) {
    const auto s = world_sim();
    const auto dir = fresh_dir("create");
    std::string error;
    sim::SaveMeta meta;
    meta.name = "Roma";
    ASSERT_TRUE(sim::write_save(s, meta, game::save_path(dir, "Roma"), error)) << error;
    auto list = sim::list_saves(dir, kRepo);
    ASSERT_EQ(list.size(), 1u);
    EXPECT_EQ(list[0].meta.name, "Roma");
    // Another name: another file, the first untouched.
    const std::string first = read_all(dir / "Roma.json");
    meta.name = "Roma, seconda";
    ASSERT_TRUE(sim::write_save(s, meta, game::save_path(dir, "Roma, seconda"), error)) << error;
    list = sim::list_saves(dir, kRepo);
    EXPECT_EQ(list.size(), 2u);
    EXPECT_EQ(read_all(dir / "Roma.json"), first);
    // The same name in other letters is the same file on Windows and macOS: it is a collision, asked about first.
    for (const char* same : {"Roma", "roma", "ROMA", "rOmA"}) {
        const auto i = game::find_save_named(list, same);
        ASSERT_TRUE(i.has_value()) << same;
        EXPECT_EQ(game::utf8_path(list[*i].path.filename()), "Roma.json") << same;
    }
    EXPECT_FALSE(game::find_save_named(list, "Roma 2").has_value());
}

TEST(SaveManagement, AFailedWriteLeavesTheFolderAsItWas) {
    const auto s = world_sim();
    const auto dir = fresh_dir("create_fail");
    std::string error;
    sim::save_testing::inject_write_fault(sim::save_testing::Fault::DiskFull);
    EXPECT_FALSE(sim::write_save(s, {}, dir / "Nuovo.json", error));
    EXPECT_NE(error.find("spazio insufficiente"), std::string::npos) << error;
    EXPECT_TRUE(sim::list_saves(dir, kRepo).empty());
    EXPECT_TRUE(fs::is_empty(dir));  // no file, no temporary left behind
}

// --- overwriting ----------------------------------------------------------------------------------------------

TEST(SaveManagement, OverwritingReplacesOnlyAfterAGoodWriteAndKeepsThePreviousAsBak) {
    auto s = world_sim();
    const auto dir = fresh_dir("overwrite");
    std::string error;
    sim::SaveMeta meta;
    meta.name = "Campagna";
    const fs::path file = game::save_path(dir, "Campagna");
    ASSERT_TRUE(sim::write_save(s, meta, file, error)) << error;
    const std::string before = read_all(file);
    s.advance(40);
    // Cancelled: nothing is written (the window answers "Annulla" before any call) - the file is the same.
    EXPECT_EQ(read_all(file), before);
    // Confirmed, the write fails: the previous save is whole and still loads.
    for (const auto fault : {sim::save_testing::Fault::Interrupted, sim::save_testing::Fault::Rename, sim::save_testing::Fault::Denied}) {
        sim::save_testing::inject_write_fault(fault);
        EXPECT_FALSE(sim::write_save(s, meta, file, error));
        EXPECT_EQ(read_all(file), before);
        EXPECT_TRUE(sim::read_save_info(file, kRepo).loadable);
        EXPECT_FALSE(fs::exists(fs::path(file).concat(".tmp")));
    }
    // Confirmed, the write succeeds: the new game is in the file, the previous one in the .bak.
    ASSERT_TRUE(sim::write_save(s, meta, file, error)) << error;
    EXPECT_NE(read_all(file), before);
    EXPECT_EQ(read_all(fs::path(file).concat(".bak")), before);
    const auto list = sim::list_saves(dir, kRepo);
    ASSERT_EQ(list.size(), 1u);  // the .bak is not a second save
    EXPECT_EQ(list[0].meta.game_date, sim::format_iso(s.state().date()));
}

// --- loading --------------------------------------------------------------------------------------------------

TEST(SaveManagement, WhatTheCatalogCallsLoadableIsWhatLoadsAndAFailureChangesNothing) {
    const auto active = world_sim(7);  // the game in progress: never touched by a load that fails, nor by one that works
    const std::uint64_t active_sum = active.checksum();
    const auto s = world_sim();
    const Folder f = make_folder(s, "load");
    for (const sim::SaveInfo& info : sim::list_saves(f.dir, kRepo)) {
        const std::string before = read_all(info.path);
        std::string error;
        std::vector<std::string> warnings;
        sim::SaveMeta meta;
        const auto loaded = sim::load_save(info.path, kRepo, error, warnings, &meta);
        const std::string name = game::utf8_path(info.path.filename());
        EXPECT_EQ(loaded.has_value(), info.loadable) << name << ": " << error;
        if (loaded) {
            EXPECT_EQ(meta.migrated_from, game::save_compatibility(info).format == sim::kSaveFormat ? 0 : game::save_compatibility(info).format) << name;
            EXPECT_EQ(sim::format_iso(loaded->state().date()), info.meta.game_date) << name;
        } else {
            EXPECT_FALSE(error.empty()) << name;
        }
        EXPECT_EQ(read_all(info.path), before) << name;  // never written by a load
    }
    // A conversion that stops in the middle: the catalog says it cannot be opened, the load refuses it, nothing changes.
    sim::save_testing::fail_migration_at(35);
    const sim::SaveInfo failing = sim::read_save_info(f.dir / "Formato 35.json", kRepo);
    EXPECT_FALSE(failing.loadable);
    EXPECT_EQ(failing.kind, sim::SaveProblem::MigrationFailed);
    EXPECT_EQ(game::save_compatibility(failing).status, game::SaveStatus::Invalid);
    sim::save_testing::fail_migration_at(35);
    std::string error;
    std::vector<std::string> warnings;
    EXPECT_FALSE(sim::load_save(f.dir / "Formato 35.json", kRepo, error, warnings).has_value());
    EXPECT_NE(error.find("conversione"), std::string::npos) << error;
    // Without the fault the same file loads again: the failure left nothing behind.
    EXPECT_TRUE(sim::read_save_info(f.dir / "Formato 35.json", kRepo).loadable);
    EXPECT_EQ(active.checksum(), active_sum);
}

// --- deleting -------------------------------------------------------------------------------------------------

TEST(SaveManagement, DeletingRemovesOnlyTheChosenSaveInsideTheFolder) {
    const auto s = world_sim();
    const auto root = fresh_dir("delete");
    const fs::path dir = root / "saves", outside = root / "fuori";
    fs::create_directories(dir / "sotto");
    fs::create_directories(outside);
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "Uno.json", error)) << error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "Uno.json", error)) << error;  // a .bak beside it
    ASSERT_TRUE(sim::write_save(s, {}, dir / u8("Due è ✠.json"), error)) << error;
    write_all(dir / "Uno.preview.bmp", "BM");
    write_all(outside / "Esterno.json", read_all(dir / "Uno.json"));
    write_all(dir / "sotto" / "Annidato.json", read_all(dir / "Uno.json"));
    fs::create_directories(dir / "Cartella.json");
    const auto exists = [](const fs::path& p) { return fs::exists(p); };

    // The save chosen goes; its .bak and its picture stay; the list no longer has it.
    ASSERT_TRUE(game::delete_save(dir, dir / "Uno.json", error)) << error;
    EXPECT_FALSE(exists(dir / "Uno.json"));
    EXPECT_TRUE(exists(dir / "Uno.json.bak"));
    EXPECT_TRUE(exists(dir / "Uno.preview.bmp"));
    auto list = sim::list_saves(dir, kRepo);
    ASSERT_EQ(list.size(), 1u);
    EXPECT_EQ(list[0].path.filename(), u8("Due è ✠.json"));
    ASSERT_TRUE(game::delete_save(dir, dir / u8("Due è ✠.json"), error)) << error;
    EXPECT_TRUE(sim::list_saves(dir, kRepo).empty());

    // Refused, each with its words, and nothing changes.
    struct Refusal {
        fs::path file;
        const char* words;
    };
    const Refusal refused[] = {
        {dir / "Uno.json", "non esiste più"},                           // gone already (deleted by another window, by hand)
        {outside / "Esterno.json", "non è nella cartella"},            // outside the folder
        {dir / ".." / "fuori" / "Esterno.json", "non è nella cartella"},  // traversal
        {dir / "sotto" / "Annidato.json", "non è nella cartella"},     // a folder inside the folder
        {dir / "Cartella.json", "è una cartella"},                     // a directory
        {dir / "Uno.json.bak", "non è un file di salvataggio"},        // not a save the list shows
        {dir / "Uno.preview.bmp", "non è un file di salvataggio"},
    };
    for (const Refusal& r : refused) {
        error.clear();
        EXPECT_FALSE(game::delete_save(dir, r.file, error)) << game::utf8_path(r.file);
        EXPECT_NE(error.find(r.words), std::string::npos) << game::utf8_path(r.file) << ": " << error;
    }
    EXPECT_TRUE(exists(outside / "Esterno.json"));
    EXPECT_TRUE(exists(dir / "sotto" / "Annidato.json"));
    EXPECT_TRUE(fs::is_directory(dir / "Cartella.json"));
    EXPECT_TRUE(exists(dir / "Uno.json.bak"));

    // A link inside the folder to a file outside: refused, the file it points to stays. Making a link needs a right
    // Windows gives only to some accounts; without it this part cannot be made and says so.
    std::error_code ec;
    fs::create_symlink(outside / "Esterno.json", dir / "Collegamento.json", ec);
    if (!ec) {
        EXPECT_FALSE(game::delete_save(dir, dir / "Collegamento.json", error));
        EXPECT_NE(error.find("collegamento"), std::string::npos) << error;
        EXPECT_TRUE(exists(outside / "Esterno.json"));
        fs::remove(dir / "Collegamento.json", ec);
    } else {
        std::cout << "[ note ] symbolic link not created (" << ec.message() << "): the link case is not exercised on this account\n";
    }
}

TEST(SaveManagement, ASaveTheSystemWillNotDeleteStaysAndSaysWhy) {
    const auto s = world_sim();
    const auto dir = fresh_dir("delete_denied");
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "Protetto.json", error)) << error;
    const std::string before = read_all(dir / "Protetto.json");
#if defined(_WIN32)
    // Windows: a read-only file is not deleted.
    fs::permissions(dir / "Protetto.json", fs::perms::owner_read | fs::perms::group_read | fs::perms::others_read, fs::perm_options::replace);
#else
    // POSIX: deleting is a right of the folder (not for root, who has every right).
    if (::geteuid() == 0) GTEST_SKIP() << "root deletes in any folder";
    fs::permissions(dir, fs::perms::owner_read | fs::perms::owner_exec, fs::perm_options::replace);
#endif
    EXPECT_FALSE(game::delete_save(dir, dir / "Protetto.json", error));
    EXPECT_NE(error.find("impossibile eliminare"), std::string::npos) << error;
    EXPECT_NE(error.find("è rimasto com'era"), std::string::npos) << error;
#if defined(_WIN32)
    fs::permissions(dir / "Protetto.json", fs::perms::owner_all, fs::perm_options::add);
#else
    fs::permissions(dir, fs::perms::owner_all, fs::perm_options::replace);
#endif
    EXPECT_EQ(read_all(dir / "Protetto.json"), before);
    EXPECT_EQ(sim::list_saves(dir, kRepo).size(), 1u);
}

// --- benchmark ------------------------------------------------------------------------------------------------
// AETERNUM_P43_BENCH=<file.json>: the operations of the panel on files of different sizes, 5 runs each (median, min,
// max): reading the head for the list (read_save_info), saving (write_save, replacing), loading (load_save), deleting.
// The large file is a world game moved with every system of the engine (as the 4.2 benchmark), when the world is built.

namespace {
struct Stat {
    double median = 0, min = 0, max = 0;
};
Stat stat(std::vector<double> v) {
    std::sort(v.begin(), v.end());
    return {v[v.size() / 2], v.front(), v.back()};
}
template <class F>
double ms(F&& f) {
    const auto t0 = std::chrono::steady_clock::now();
    f();
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}
}  // namespace

TEST(SaveManagementBench, OperationsOfThePanelBySize) {
    const char* out_file = std::getenv("AETERNUM_P43_BENCH");
    if (out_file == nullptr || *out_file == 0) GTEST_SKIP() << "set AETERNUM_P43_BENCH=<file.json> to run the benchmark";
    const auto dir = fresh_dir("bench");
    std::vector<std::pair<std::string, sim::Simulation>> games;
    games.emplace_back("mondo_1444_appena_iniziato", world_sim());
    if (fs::exists(kRepo / "data/geo/build/world.aegeo") && fs::exists(kRepo / "data/geo/build/environment.aeenv")) {
        sim::EngineRules rules = sim::load_engine_rules(kRepo);
        std::string err;
        auto map = world::read_world_map(kRepo / "data/geo/build/world.aegeo", err);
        auto graph = map ? sim::build_engine_graph(*map, kRepo, rules) : nullptr;
        if (graph) {
            auto g = world_sim(1444);
            (void)sim::install_engine_systems(g, rules, &*map, graph);
            g.advance(45);
            games.emplace_back("mondo_1444_45_giorni_motore", std::move(g));
        }
    }
    json report = json::object();
    report["runs"] = 5;
    for (auto& [name, game] : games) {
        const fs::path file = dir / (name + ".json");
        std::string error;
        ASSERT_TRUE(sim::write_save(game, {}, file, error)) << error;
        std::vector<double> list, save, load, del;
        for (int r = 0; r < 5; ++r) {
            list.push_back(ms([&] { EXPECT_TRUE(sim::read_save_info(file, kRepo).loadable); }));
            save.push_back(ms([&] { EXPECT_TRUE(sim::write_save(game, {}, file, error)) << error; }));
            std::vector<std::string> w;
            load.push_back(ms([&] { EXPECT_TRUE(sim::load_save(file, kRepo, error, w).has_value()) << error; }));
            fs::copy_file(file, dir / "copia.json", fs::copy_options::overwrite_existing);
            del.push_back(ms([&] { EXPECT_TRUE(game::delete_save(dir, dir / "copia.json", error)) << error; }));
        }
        json row;
        row["bytes"] = fs::file_size(file);
        for (const auto& [k, v] : {std::pair<const char*, std::vector<double>*>{"catalog_read_save_info_ms", &list}, {"save_write_save_ms", &save},
                                   {"load_load_save_ms", &load}, {"delete_save_ms", &del}}) {
            const Stat st = stat(*v);
            row[k] = {{"median", st.median}, {"min", st.min}, {"max", st.max}};
        }
        report[name] = row;
        std::cout << name << ": " << row.dump() << "\n";
    }
    // The fixture of format 26 (demo scenario): the small file, read for the list and loaded (migrated).
    const fs::path fixture = kRepo / "tests/fixtures/saves/format26_demo_1444_VEN.json";
    if (fs::exists(fixture)) {
        std::vector<double> list, load;
        for (int r = 0; r < 5; ++r) {
            list.push_back(ms([&] { EXPECT_TRUE(sim::read_save_info(fixture, kRepo).loadable); }));
            std::string error;
            std::vector<std::string> w;
            load.push_back(ms([&] { EXPECT_TRUE(sim::load_save(fixture, kRepo, error, w).has_value()) << error; }));
        }
        json row;
        row["bytes"] = fs::file_size(fixture);
        const Stat a = stat(list), b = stat(load);
        row["catalog_read_save_info_ms"] = {{"median", a.median}, {"min", a.min}, {"max", a.max}};
        row["load_load_save_ms"] = {{"median", b.median}, {"min", b.min}, {"max", b.max}};
        report["fixture_formato_26_demo"] = row;
        std::cout << "fixture 26: " << row.dump() << "\n";
    }
    std::ofstream(out_file) << report.dump(2);
}

// Phase 2.3: the application shell (scenes, pages over them, when the simulation runs) and the player's preferences
// (file missing, valid, damaged, values out of range, newer schema, atomic save, folder not available).

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include <nlohmann/json.hpp>

#include "app/preferences.hpp"
#include "app/shell.hpp"

using namespace aeternum;
using app::Page;
using app::Scene;

namespace {

// A fresh folder in the system temporary directory, removed at the end of the test.
struct TempDir {
    std::filesystem::path path;
    TempDir() {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        path = std::filesystem::temp_directory_path() / ("aeternum_prefs_" + std::to_string(stamp));
        std::filesystem::create_directories(path);
    }
    ~TempDir() {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
    }
};

void write_text(const std::filesystem::path& file, const std::string& text) {
    std::ofstream out(file, std::ios::binary);
    out << text;
}

std::string read_text(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}

app::Shell in_game() {
    app::Shell shell;
    shell.start_game();
    return shell;
}

}  // namespace

// ---- Shell -----------------------------------------------------------------------------------------------------------

TEST(Shell, StartsOnTheMainMenuWithNothingOpen) {
    const app::Shell shell;
    EXPECT_EQ(shell.scene(), Scene::Menu);
    EXPECT_TRUE(shell.pages().empty());
    EXPECT_FALSE(shell.game_in_progress());
    EXPECT_FALSE(shell.simulation_runs());
    EXPECT_FALSE(shell.quit_requested());
    EXPECT_EQ(shell.describe(), "menu");
}

TEST(Shell, MenuOptionsBackReturnsToTheMenu) {
    app::Shell shell;
    ASSERT_TRUE(shell.open(Page::Options));
    EXPECT_EQ(shell.describe(), "menu > opzioni");
    EXPECT_TRUE(shell.back());
    EXPECT_EQ(shell.scene(), Scene::Menu);
    EXPECT_TRUE(shell.pages().empty());
}

TEST(Shell, MenuPagesOneAtATime) {
    app::Shell shell;
    ASSERT_TRUE(shell.open(Page::Credits));
    EXPECT_FALSE(shell.open(Page::Options));  // from the list only
    EXPECT_FALSE(shell.open(Page::Pause));    // no game
    EXPECT_EQ(shell.pages().size(), 1u);
}

TEST(Shell, NewGameGoesThroughTheStartScreen) {
    app::Shell shell;
    shell.enter(Scene::Start);
    EXPECT_EQ(shell.scene(), Scene::Start);
    EXPECT_FALSE(shell.simulation_runs());
    EXPECT_FALSE(shell.back());  // the start screen handles its own Esc
    shell.start_game();
    EXPECT_EQ(shell.scene(), Scene::Map);
    EXPECT_TRUE(shell.game_in_progress());
    EXPECT_TRUE(shell.simulation_runs());
}

TEST(Shell, PauseSuspendsTheSimulation) {
    app::Shell shell = in_game();
    ASSERT_TRUE(shell.open(Page::Pause));
    EXPECT_FALSE(shell.simulation_runs());
    EXPECT_EQ(shell.scene(), Scene::Map);  // the map stays visible under the pause
    shell.resume();
    EXPECT_TRUE(shell.simulation_runs());
    EXPECT_TRUE(shell.pages().empty());
}

TEST(Shell, BackInTheGameOpensThePauseAndBackAgainResumes) {
    app::Shell shell = in_game();
    ASSERT_TRUE(shell.back());
    EXPECT_EQ(shell.top(), Page::Pause);
    ASSERT_TRUE(shell.back());
    EXPECT_TRUE(shell.simulation_runs());
}

TEST(Shell, OptionsFromThePauseGoBackToThePause) {
    app::Shell shell = in_game();
    ASSERT_TRUE(shell.open(Page::Pause));
    ASSERT_TRUE(shell.open(Page::Options));
    EXPECT_EQ(shell.describe(), "partita > pausa > opzioni");
    EXPECT_FALSE(shell.simulation_runs());
    ASSERT_TRUE(shell.back());
    EXPECT_EQ(shell.top(), Page::Pause);
    EXPECT_EQ(shell.scene(), Scene::Map);
    EXPECT_FALSE(shell.simulation_runs());
}

TEST(Shell, OptionsInTheGameOnlyFromThePause) {
    app::Shell shell = in_game();
    EXPECT_FALSE(shell.open(Page::Options));
    EXPECT_FALSE(shell.open(Page::AbandonConfirm));
    EXPECT_FALSE(shell.open(Page::Credits));
    EXPECT_TRUE(shell.simulation_runs());
}

TEST(Shell, AbandonAskedThenCancelledStaysInThePause) {
    app::Shell shell = in_game();
    ASSERT_TRUE(shell.open(Page::Pause));
    ASSERT_TRUE(shell.open(Page::AbandonConfirm));
    ASSERT_TRUE(shell.back());  // "Annulla"
    EXPECT_EQ(shell.top(), Page::Pause);
    EXPECT_TRUE(shell.game_in_progress());
}

TEST(Shell, AbandonConfirmedReturnsToTheMenu) {
    app::Shell shell = in_game();
    ASSERT_TRUE(shell.open(Page::Pause));
    shell.abandon();  // not asked yet: nothing happens
    EXPECT_EQ(shell.scene(), Scene::Map);
    ASSERT_TRUE(shell.open(Page::AbandonConfirm));
    shell.abandon();
    EXPECT_EQ(shell.scene(), Scene::Menu);
    EXPECT_TRUE(shell.pages().empty());
    EXPECT_FALSE(shell.game_in_progress());
    EXPECT_FALSE(shell.open(Page::Pause));
}

TEST(Shell, QuitOnlyAfterTheQuestion) {
    app::Shell shell;
    shell.confirm_quit();
    EXPECT_FALSE(shell.quit_requested());
    ASSERT_TRUE(shell.back());  // Esc on the menu asks
    EXPECT_EQ(shell.top(), Page::QuitConfirm);
    shell.confirm_quit();
    EXPECT_TRUE(shell.quit_requested());
}

TEST(Shell, EnteringASceneClosesThePages) {
    app::Shell shell;
    ASSERT_TRUE(shell.open(Page::Load));
    shell.start_game();  // a game loaded from the page
    EXPECT_TRUE(shell.pages().empty());
    EXPECT_TRUE(shell.simulation_runs());
}

// ---- Preferences -----------------------------------------------------------------------------------------------------

TEST(Preferences, MissingFileGivesTheDefaults) {
    const TempDir dir;
    const app::PrefsLoad r = app::load_preferences(dir.path / "preferences.json");
    EXPECT_EQ(r.status, app::PrefsStatus::Missing);
    EXPECT_EQ(r.prefs, app::Preferences{});
    EXPECT_TRUE(r.warnings.empty());
    EXPECT_EQ(r.prefs.ui_scale_percent, 100);
}

TEST(Preferences, SaveAndReadBack) {
    const TempDir dir;
    const auto file = dir.path / "preferences.json";
    app::Preferences p;
    p.fullscreen = true;
    p.width = 2560;
    p.height = 1440;
    p.vsync = false;
    p.ui_scale_percent = 130;
    p.map_names = false;
    p.emblems = false;
    p.rivers = false;
    p.animations = false;
    p.autosave = false;
    p.autosave_months = 60;
    p.autosave_copies = 8;
    ASSERT_EQ(app::save_preferences(file, p), "");
    EXPECT_FALSE(std::filesystem::exists(dir.path / "preferences.json.tmp"));
    const app::PrefsLoad r = app::load_preferences(file);
    EXPECT_EQ(r.status, app::PrefsStatus::Loaded);
    EXPECT_TRUE(r.warnings.empty());
    EXPECT_EQ(r.prefs, p);
    EXPECT_EQ(nlohmann::json::parse(read_text(file)).at("schema"), app::Preferences::kSchema);
}

TEST(Preferences, SaveReplacesAnExistingFile) {
    const TempDir dir;
    const auto file = dir.path / "preferences.json";
    app::Preferences p;
    p.ui_scale_percent = 90;
    ASSERT_EQ(app::save_preferences(file, p), "");
    p.ui_scale_percent = 150;
    ASSERT_EQ(app::save_preferences(file, p), "");
    EXPECT_EQ(app::load_preferences(file).prefs.ui_scale_percent, 150);
}

TEST(Preferences, SaveCreatesTheFolder) {
    const TempDir dir;
    const auto file = dir.path / "a" / "b" / "preferences.json";
    ASSERT_EQ(app::save_preferences(file, app::Preferences{}), "");
    EXPECT_TRUE(std::filesystem::exists(file));
}

TEST(Preferences, DamagedFileGivesDefaultsAndIsKeptAside) {
    const TempDir dir;
    const auto file = dir.path / "preferences.json";
    write_text(file, "{ \"schema\": 1, \"interface\": { \"ui_scale_percent\": 1");
    const app::PrefsLoad r = app::load_preferences(file);
    EXPECT_EQ(r.status, app::PrefsStatus::Damaged);
    EXPECT_EQ(r.prefs, app::Preferences{});
    EXPECT_FALSE(r.warnings.empty());
    EXPECT_FALSE(std::filesystem::exists(file));
    ASSERT_EQ(r.set_aside, dir.path / "preferences.json.damaged");
    EXPECT_EQ(read_text(r.set_aside), "{ \"schema\": 1, \"interface\": { \"ui_scale_percent\": 1");
}

TEST(Preferences, NotAnObjectIsDamaged) {
    const TempDir dir;
    const auto file = dir.path / "preferences.json";
    write_text(file, "[1, 2, 3]");
    EXPECT_EQ(app::load_preferences(file).status, app::PrefsStatus::Damaged);
    write_text(file, "");
    EXPECT_EQ(app::load_preferences(file).status, app::PrefsStatus::Damaged);
}

TEST(Preferences, OneInvalidValueDoesNotLoseTheOthers) {
    const TempDir dir;
    const auto file = dir.path / "preferences.json";
    write_text(file, R"({"schema": 1,
        "display": {"fullscreen": true, "width": 1920, "height": 1080, "vsync": "sì"},
        "interface": {"ui_scale_percent": 300, "map_names": false, "emblems": false, "rivers": 0, "animations": false},
        "game": {"autosave_months": 6}})");
    const app::PrefsLoad r = app::load_preferences(file);
    EXPECT_EQ(r.status, app::PrefsStatus::Loaded);
    EXPECT_EQ(r.warnings.size(), 3u);  // vsync, scale, rivers
    EXPECT_TRUE(r.prefs.fullscreen);
    EXPECT_EQ(r.prefs.width, 1920);
    EXPECT_EQ(r.prefs.height, 1080);
    EXPECT_TRUE(r.prefs.vsync);                // default
    EXPECT_EQ(r.prefs.ui_scale_percent, 100);  // default
    EXPECT_FALSE(r.prefs.map_names);
    EXPECT_FALSE(r.prefs.emblems);
    EXPECT_TRUE(r.prefs.rivers);  // default
    EXPECT_FALSE(r.prefs.animations);
    EXPECT_EQ(r.prefs.autosave_months, 3) << "phase 4.4: the 6 months of a file of before 4.4 become every 3 months, not an error";
    EXPECT_TRUE(r.prefs.autosave);
}

TEST(Preferences, ValidationOfEachRange) {
    std::vector<std::string> w;
    const auto with = [&](const char* text) {
        w.clear();
        return app::preferences_from_json(nlohmann::json::parse(text), w);
    };
    EXPECT_EQ(with(R"({"interface": {"ui_scale_percent": 85}})").ui_scale_percent, 85);
    EXPECT_EQ(with(R"({"interface": {"ui_scale_percent": 150}})").ui_scale_percent, 150);
    EXPECT_EQ(with(R"({"interface": {"ui_scale_percent": 80}})").ui_scale_percent, 100);
    EXPECT_EQ(with(R"({"interface": {"ui_scale_percent": 151}})").ui_scale_percent, 100);
    EXPECT_EQ(with(R"({"interface": {"ui_scale_percent": 97}})").ui_scale_percent, 100);   // not a step
    EXPECT_EQ(with(R"({"interface": {"ui_scale_percent": 125}})").ui_scale_percent, 100);  // not a step (120, 130)
    EXPECT_EQ(with(R"({"interface": {"ui_scale_percent": 130}})").ui_scale_percent, 130);
    EXPECT_EQ(with(R"({"interface": {"ui_scale_percent": 110.5}})").ui_scale_percent, 100);
    // Phase 4.4: on/off, every 1, 3, 12 or 60 months, 2-10 copies; the 0 and 6 of before 4.4 read as they meant.
    EXPECT_EQ(with(R"({"game": {"autosave_months": 3}})").autosave_months, 3);
    EXPECT_EQ(with(R"({"game": {"autosave_months": 60}})").autosave_months, 60);
    EXPECT_FALSE(with(R"({"game": {"autosave_months": 0}})").autosave);
    EXPECT_EQ(with(R"({"game": {"autosave_months": 0}})").autosave_months, 12);
    EXPECT_TRUE(w.empty());
    EXPECT_EQ(with(R"({"game": {"autosave": true, "autosave_months": 6}})").autosave_months, 12);  // a 4.4 file: 6 is not a choice
    EXPECT_EQ(w.size(), 1u);
    EXPECT_EQ(with(R"({"game": {"autosave_months": 2}})").autosave_months, 12);
    EXPECT_EQ(with(R"({"game": {"autosave_copies": 1}})").autosave_copies, 5);
    EXPECT_EQ(with(R"({"game": {"autosave_copies": 11}})").autosave_copies, 5);
    EXPECT_EQ(with(R"({"game": {"autosave_copies": 2}})").autosave_copies, 2);
    EXPECT_EQ(with(R"({"game": {"autosave_copies": 10}})").autosave_copies, 10);
    EXPECT_EQ(with(R"({"game": {"autosave": "sì"}})").autosave, true);
    // A size: both values or neither, so the window keeps its shape.
    const app::Preferences s = with(R"({"display": {"width": 1920, "height": 100}})");
    EXPECT_EQ(s.width, 1600);
    EXPECT_EQ(s.height, 900);
    EXPECT_EQ(w.size(), 1u);
    EXPECT_EQ(with(R"({"display": {"width": 99999999999, "height": 900}})").width, 1600);
    // Missing sections and keys: defaults, without warnings (a file written by an older version).
    EXPECT_EQ(with(R"({"schema": 1})"), app::Preferences{});
    EXPECT_TRUE(w.empty());
    EXPECT_EQ(with(R"({"display": 5, "interface": null})"), app::Preferences{});
}

TEST(Preferences, NewerSchemaIsReadButNotOverwritten) {
    const TempDir dir;
    const auto file = dir.path / "preferences.json";
    write_text(file, R"({"schema": 7, "interface": {"ui_scale_percent": 120, "theme": "dark"}})");
    const app::PrefsLoad r = app::load_preferences(file);
    EXPECT_EQ(r.status, app::PrefsStatus::Newer);
    EXPECT_EQ(r.prefs.ui_scale_percent, 120);
    EXPECT_FALSE(r.warnings.empty());
}

TEST(Preferences, MissingSchemaIsReadAsVersionOne) {
    const TempDir dir;
    const auto file = dir.path / "preferences.json";
    write_text(file, R"({"interface": {"ui_scale_percent": 90}})");
    const app::PrefsLoad r = app::load_preferences(file);
    EXPECT_EQ(r.status, app::PrefsStatus::Loaded);
    EXPECT_EQ(r.prefs.ui_scale_percent, 90);
    EXPECT_EQ(r.warnings.size(), 1u);
}

TEST(Preferences, FolderNotAvailableDoesNotThrow) {
    const TempDir dir;
    // A file where the folder should be: the folder cannot be created.
    const auto blocker = dir.path / "occupied";
    write_text(blocker, "x");
    const auto file = blocker / "preferences.json";
    std::string error;
    EXPECT_NO_THROW(error = app::save_preferences(file, app::Preferences{}));
    EXPECT_FALSE(error.empty());
    app::PrefsLoad r;
    EXPECT_NO_THROW(r = app::load_preferences(file));
    EXPECT_NE(r.status, app::PrefsStatus::Loaded);
    EXPECT_EQ(r.prefs, app::Preferences{});
}

TEST(Preferences, TheOfferedChoicesAreValid) {
    for (const auto& s : app::window_sizes()) {
        std::vector<std::string> w;
        const auto p = app::preferences_from_json({{"display", {{"width", s.width}, {"height", s.height}}}}, w);
        EXPECT_TRUE(w.empty()) << s.width << "x" << s.height;
        EXPECT_EQ(p.width, s.width);
    }
    EXPECT_EQ(app::window_sizes().front().width, 1280);
    EXPECT_EQ(app::window_sizes().back().width, 2560);
}

// Main menu (docs/main-menu.md, phase 2.3): entries of the main and pause menus, the column at the reference
// resolutions and interface scales, time-based animation, links, credits and scenarios.

#include <gtest/gtest.h>

#include <fstream>
#include <set>
#include <sstream>

#include "app/options.hpp"
#include "game/main_menu.hpp"
#include "test_support.hpp"

using namespace aeternum;

namespace {

bool overlap(const game::ScreenBox& a, const game::ScreenBox& b) { return a.x0 < b.x1 && b.x0 < a.x1 && a.y0 < b.y1 && b.y0 < a.y1; }
bool within(const game::ScreenBox& b, float w, float h) { return b.x0 >= 0 && b.y0 >= 0 && b.x1 <= w && b.y1 <= h; }

std::string read(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::ostringstream b;
    b << in.rdbuf();
    return b.str();
}

}  // namespace

// Phase 2.13: the order of the brief (new, load, continue, scenarios, options, quit), encyclopedia and credits kept.
TEST(MainMenu, EntriesInTheRequiredOrder) {
    const auto& e = game::main_menu_entries();
    const char* labels[] = {"Nuova partita", "Carica partita", "Continua", "Scenari", "Opzioni", "Enciclopedia", "Crediti", "Esci"};
    ASSERT_EQ(e.size(), 8u);
    std::set<std::string_view> ids;
    for (std::size_t i = 0; i < e.size(); ++i) {
        EXPECT_EQ(e[i].label, labels[i]);
        EXPECT_FALSE(e[i].icon.empty()) << labels[i];
        EXPECT_FALSE(e[i].description.empty()) << labels[i];
        ids.insert(e[i].id);
    }
    EXPECT_EQ(ids.size(), e.size()) << "ids are unique";
    EXPECT_EQ(e.back().action, game::MenuAction::Quit);
    // No placeholder entries: nothing that announces work in progress.
    for (const auto& entry : e) {
        EXPECT_EQ(std::string(entry.label).find("Multi"), std::string::npos);
        EXPECT_EQ(std::string(entry.label).find("Mod"), std::string::npos);
        EXPECT_EQ(std::string(entry.description).find("sviluppo"), std::string::npos);
    }
}

TEST(MainMenu, PauseEntries) {
    const auto& p = game::pause_menu_entries();
    const char* labels[] = {"Riprendi", "Salva", "Carica", "Opzioni", "Abbandona"};
    ASSERT_EQ(p.size(), 5u);
    for (std::size_t i = 0; i < p.size(); ++i) {
        EXPECT_EQ(p[i].label, labels[i]);
        EXPECT_FALSE(p[i].icon.empty());
    }
    EXPECT_EQ(p.front().action, game::PauseAction::Resume) << "the safe answer first";
}

// The reference resolutions at the three reference scales, in logical units (window / scale), and some other shapes:
// nothing cut, nothing overlapping, the entries large enough to click.
TEST(MainMenu, ColumnFitsEveryResolutionAndScale) {
    const std::pair<float, float> windows[] = {{1280, 720}, {1600, 900}, {1920, 1080}, {2560, 1440}, {1366, 768}, {3440, 1440}, {1280, 1024}};
    for (const auto& [ww, wh] : windows) {
        for (const float scale : {0.85f, 1.0f, 1.5f}) {
            const float w = ww / scale, h = wh / scale;
            SCOPED_TRACE(std::to_string(static_cast<int>(ww)) + "x" + std::to_string(static_cast<int>(wh)) + " at " +
                         std::to_string(static_cast<int>(scale * 100)) + "%");
            for (const std::size_t n : {game::kMenuEntries, game::kPauseEntries}) {
                const auto l = game::layout_menu_column(w, h, n);
                ASSERT_EQ(l.entries.size(), n);
                EXPECT_TRUE(within(l.column, w, h));
                EXPECT_GE(l.column.x1 - l.column.x0, game::kMenuColumnMin);
                EXPECT_TRUE(within(l.title, w, h));
                for (std::size_t i = 0; i < n; ++i) {
                    EXPECT_TRUE(within(l.entries[i], w, h));
                    EXPECT_LE(l.entries[i].x1, l.column.x1) << "inside the column";
                    EXPECT_GE(l.entries[i].y1 - l.entries[i].y0, 30.0f) << "large enough to click";
                    if (i > 0) EXPECT_FALSE(overlap(l.entries[i - 1], l.entries[i]));
                }
                EXPECT_GT(l.entries.front().y0, l.subtitle ? l.subtitle_box.y1 : l.title.y1) << "under the title";
                EXPECT_LT(l.entries.back().y1, l.footer.y0) << "above the footer";
                EXPECT_TRUE(within(l.footer, w, h));
                EXPECT_TRUE(within(l.page, w, h));
                if (!l.page_covers_column) {
                    EXPECT_GE(l.page.x0, l.column.x1) << "the page beside the column";
                    EXPECT_GE(l.page.x1 - l.page.x0, game::kMenuPageMin);
                }
                EXPECT_LE(l.page.x1 - l.page.x0, game::kMenuPageMax);
            }
        }
    }
    // The column grows to hold its title (measured at display size), whatever the window: the text is never shrunk.
    for (const float w : {853.0f, 1067.0f, 1280.0f, 1920.0f}) {
        const auto l = game::layout_menu_column(w, 600, game::kMenuEntries, 330.0f);
        EXPECT_GE(l.title.x1 - l.title.x0, 330.0f) << w;
        EXPECT_LE(l.column.x1, w);
        if (!l.page_covers_column) EXPECT_GE(l.page.x0, l.column.x1);
    }
    // A comfortable window: prominent entries, the page beside the column, the title at display size.
    const auto big = game::layout_menu_column(1920, 1080, game::kMenuEntries);
    EXPECT_FLOAT_EQ(big.entry_height, 46.0f);
    EXPECT_FALSE(big.page_covers_column);
    EXPECT_FLOAT_EQ(big.title_size, 48.0f);
    // 1280x720 at 150% (853x480 units): smaller controls, the page over the column.
    const auto small = game::layout_menu_column(1280 / 1.5f, 720 / 1.5f, game::kMenuEntries);
    EXPECT_LT(small.entry_height, 46.0f);
    EXPECT_TRUE(small.page_covers_column);
}

// Same elapsed time, same picture: at 30 fps, 300 fps or in one step.
TEST(MainMenu, AnimationDependsOnTimeNotFrames) {
    game::MenuAnimation one, many, slow;
    one.advance(0.5);
    for (int i = 0; i < 150; ++i) many.advance(0.5 / 150.0);
    for (int i = 0; i < 15; ++i) slow.advance(0.5 / 15.0);
    for (const auto* a : {&many, &slow}) {
        EXPECT_NEAR(a->intro, one.intro, 1e-5);
        for (std::size_t i = 0; i < game::kMenuEntries; ++i) EXPECT_NEAR(a->arrival(i), one.arrival(i), 1e-5);
    }
    game::MenuAnimation start;
    start.advance(0.0);
    EXPECT_FLOAT_EQ(start.intro, 0.0f) << "the menu fades in";
    EXPECT_FLOAT_EQ(start.arrival(0), 0.0f);
    start.advance(game::kEntryDelay * 3 + game::kEntrySeconds * 0.5);
    EXPECT_GT(start.arrival(0), start.arrival(3)) << "entries arrive one after the other";
    game::MenuAnimation settled;
    settled.finish();
    EXPECT_FLOAT_EQ(settled.intro, 1.0f);
    for (std::size_t i = 0; i < game::kMenuEntries; ++i) EXPECT_FLOAT_EQ(settled.arrival(i), 1.0f);
    // A pause of the window (huge dt) does not overshoot.
    game::MenuAnimation paused;
    paused.advance(1000.0);
    EXPECT_FLOAT_EQ(paused.intro, 1.0f);
    EXPECT_FLOAT_EQ(paused.arrival(game::kMenuEntries - 1), 1.0f);
}

TEST(MainMenu, LinksOnlyWhenConfigured) {
    const auto dir = test::temp_dir("menu_links");
    geo::IssueLog log;
    // The real file has no address yet: no button may pretend to work.
    EXPECT_TRUE(game::load_project_links(test::source_dir() / "data/config/links.json", log).empty());
    EXPECT_EQ(log.error_count(), 0u);
    test::write_file(dir / "links.json", R"({"discord": "", "github": "https://example.org/aeternum", "website": "aeternum.example"})");
    geo::IssueLog l2;
    const auto links = game::load_project_links(dir / "links.json", l2);
    ASSERT_EQ(links.size(), 1u);
    EXPECT_EQ(links[0].id, "github");
    EXPECT_EQ(l2.count("links.url"), 1u) << "an address without http(s) is ignored, with a warning";
    geo::IssueLog l3;
    EXPECT_TRUE(game::load_project_links(dir / "missing.json", l3).empty());
    EXPECT_EQ(l3.count("links.missing"), 1u);
}

TEST(MainMenu, CreditsComeFromThirdPartyFile) {
    const auto rows = game::parse_markdown_tables(read(test::source_dir() / "THIRD_PARTY.md"));
    bool sdl = false, font = false;
    for (const auto& r : rows) {
        ASSERT_GE(r.cells.size(), 3u);
        for (const auto& c : r.cells) EXPECT_EQ(c.find("]("), std::string::npos) << "links reduced to text";
        if (r.cells[0] == "SDL3") sdl = r.cells[2] == "zlib";
        if (r.cells[0].find("IM FELL English") != std::string::npos) font = true;
    }
    EXPECT_TRUE(sdl);
    EXPECT_TRUE(font);
    const auto mini = game::parse_markdown_tables("# A\n| x | y |\n|---|---|\n| [n](u) | `v` |\ntext\n| p | q |\n| r | s |\n");
    ASSERT_EQ(mini.size(), 2u);
    EXPECT_EQ(mini[0].cells[0], "n");
    EXPECT_EQ(mini[0].cells[1], "v");
    EXPECT_EQ(mini[1].cells[0], "r") << "a new table starts with its header row";
}

TEST(MainMenu, ScenariosAreTheCampaignsOnDisk) {
    geo::IssueLog log;
    const auto s = game::list_scenarios(test::source_dir(), log);
    ASSERT_GE(s.size(), 2u);
    EXPECT_EQ(s.front().id, "world_1444") << "the folder name, as --campaign uses it";
    EXPECT_EQ(s.front().nations, 300u);
    EXPECT_EQ(s.front().start_date, "1444-01-01");
    bool demo = false;
    for (const auto& x : s) demo = demo || x.id == "demo_1444";
    EXPECT_TRUE(demo);
}

TEST(MainMenu, MapOptionsSkipTheMenu) {
    app::Options o;
    EXPECT_EQ(app::parse_options({}, o), "");
    EXPECT_FALSE(o.skip_menu) << "the game opens on the menu";
    for (const std::vector<std::string>& args : std::vector<std::vector<std::string>>{
             {"--skip-menu"}, {"--view", "10,45,30"}, {"--select", "11,45"}, {"--mode", "political"}, {"--edit", "x"}, {"--editor-script", "s.txt"}}) {
        app::Options p;
        EXPECT_EQ(app::parse_options(args, p), "");
        EXPECT_TRUE(p.skip_menu) << args[0];
    }
    app::Options shot;
    EXPECT_EQ(app::parse_options({"--screenshot", "x.bmp", "--size", "1366x768"}, shot), "");
    EXPECT_FALSE(shot.skip_menu) << "a plain screenshot shows the menu";
}

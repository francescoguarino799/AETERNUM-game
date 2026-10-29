// Main menu (docs/main-menu.md): entries, layout at the reference resolutions,
// navigation, time-based animation, links, credits and scenarios.

#include <gtest/gtest.h>

#include <fstream>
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

TEST(MainMenu, EntriesInTheRequiredOrder) {
    const auto& e = game::main_menu_entries();
    const char* labels[] = {"Nuova Partita", "Carica Partita", "Multigiocatore", "Opzioni", "Enciclopedia", "Mod", "Crediti", "Esci"};
    ASSERT_EQ(e.size(), 8u);
    for (std::size_t i = 0; i < e.size(); ++i) EXPECT_EQ(e[i].label, labels[i]);
    EXPECT_EQ(e.back().screen, game::MenuScreen::QuitConfirm) << "Esci asks before quitting";
    for (const auto& entry : e) EXPECT_NE(entry.screen, game::MenuScreen::Main) << "every entry opens something";
}

// The reference resolutions and some other shapes: nothing cut, nothing overlapping, text readable.
TEST(MainMenu, LayoutFitsEveryResolution) {
    const std::pair<float, float> sizes[] = {{1920, 1080}, {1600, 900}, {1366, 768}, {1280, 1024}, {2560, 1080}, {1152, 648}, {3840, 2160}};
    for (const auto& [w, h] : sizes) {
        SCOPED_TRACE(std::to_string(static_cast<int>(w)) + "x" + std::to_string(static_cast<int>(h)));
        const auto l = game::layout_main_menu(w, h, 1107, 848, 3);
        ASSERT_EQ(l.buttons.size(), game::kMenuEntries);
        EXPECT_GE(l.label_size, game::kMinMenuLabel);
        EXPECT_LE(l.label_size, l.buttons[0].y1 - l.buttons[0].y0) << "the label fits its button";
        for (std::size_t i = 0; i < l.buttons.size(); ++i) {
            EXPECT_TRUE(within(l.buttons[i], w, h));
            if (i > 0) EXPECT_FALSE(overlap(l.buttons[i - 1], l.buttons[i]));
            EXPECT_GE(l.buttons[i].y1 - l.buttons[i].y0, 36.0f) << "large enough to click";
        }
        EXPECT_LT(l.buttons.back().y1, l.footer_y - l.footer_size) << "footer under the last entry";
        EXPECT_LE(l.footer_y + l.footer_size * 1.45f, h);
        EXPECT_GE(l.page.x0, l.buttons[0].x1) << "pages never cover the menu";
        EXPECT_GE(l.page.x0, l.logo.x1) << "nor the title";
        EXPECT_LE(l.page.x1, w);
        // Background: full height, its own proportions, anchored right.
        EXPECT_FLOAT_EQ(l.background.y1 - l.background.y0, h);
        EXPECT_NEAR((l.background.x1 - l.background.x0) / h, 1107.0f / 848.0f, 1e-3);
        EXPECT_FLOAT_EQ(l.background.x1, w);
        EXPECT_LE(l.blend_x0, l.blend_x1);
        for (const auto& link : l.links) {
            EXPECT_TRUE(within(link, w, h));
            for (const auto& b : l.buttons) EXPECT_FALSE(overlap(link, b));
        }
    }
    // 1920x1080 is the design grid: scale 1.
    EXPECT_FLOAT_EQ(game::layout_main_menu(1920, 1080, 0, 0, 0).scale, 1.0f);
    // Without a picture there is nothing to place.
    EXPECT_EQ(game::layout_main_menu(1600, 900, 0, 0, 0).background.x1, 0.0f);
}

TEST(MainMenu, KeyboardAndMouseNavigation) {
    game::MainMenu m;
    EXPECT_EQ(m.focus, 0);
    m.move(-1);
    EXPECT_EQ(m.focus, 7) << "wraps to Esci";
    m.move(1);
    EXPECT_EQ(m.focus, 0);
    m.hover(3);
    m.activate();
    EXPECT_EQ(m.screen, game::MenuScreen::Options);
    m.back();
    EXPECT_EQ(m.screen, game::MenuScreen::Main) << "Esc returns to the menu";
    m.hover(-1);
    EXPECT_EQ(m.focus, 3) << "leaving the buttons keeps the focus";
    m.confirm_quit();
    EXPECT_FALSE(m.quit) << "quitting needs the question";
    m.back();
    EXPECT_EQ(m.screen, game::MenuScreen::QuitConfirm) << "Esc on the menu asks to quit";
    m.back();
    EXPECT_EQ(m.screen, game::MenuScreen::Main) << "and Esc again cancels";
    m.hover(7);
    m.activate();
    m.confirm_quit();
    EXPECT_TRUE(m.quit);
}

// Same elapsed time, same picture: at 30 fps, 300 fps or in one step.
TEST(MainMenu, AnimationDependsOnTimeNotFrames) {
    game::MenuAnimation one, many, slow;
    one.advance(1.2, 2, true);
    for (int i = 0; i < 360; ++i) many.advance(1.2 / 360.0, 2, true);
    for (int i = 0; i < 36; ++i) slow.advance(1.2 / 36.0, 2, true);
    for (const auto* a : {&many, &slow}) {
        EXPECT_NEAR(a->intro, one.intro, 1e-5);
        EXPECT_NEAR(a->page, one.page, 1e-4);
        for (std::size_t i = 0; i < game::kMenuEntries; ++i) {
            EXPECT_NEAR(a->highlight[i], one.highlight[i], 1e-4);
            EXPECT_NEAR(a->arrival(i), one.arrival(i), 1e-5);
        }
    }
    EXPECT_FLOAT_EQ(one.intro, 1.0f);
    game::MenuAnimation start;
    start.advance(0.0, 0, false);
    EXPECT_FLOAT_EQ(start.intro, 0.0f) << "the menu fades in";
    EXPECT_FLOAT_EQ(start.arrival(0), 0.0f);
    start.advance(game::kEntryDelay * 3 + game::kEntrySeconds * 0.5, 0, false);
    EXPECT_GT(start.arrival(0), start.arrival(3)) << "entries arrive one after the other";
    game::MenuAnimation settled;
    settled.finish(4, false);
    for (std::size_t i = 0; i < game::kMenuEntries; ++i) EXPECT_FLOAT_EQ(settled.arrival(i), 1.0f);
    EXPECT_FLOAT_EQ(settled.highlight[4], 1.0f);
    // A pause of the window (huge dt) does not overshoot.
    game::MenuAnimation paused;
    paused.advance(1000.0, 1, true);
    EXPECT_LE(paused.highlight[1], 1.0f);
    EXPECT_GE(paused.highlight[0], 0.0f);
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

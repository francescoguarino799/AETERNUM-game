#pragma once
// Main menu of the game (docs/main-menu.md): its entries, where everything goes
// on screen at any resolution, keyboard and mouse navigation, the time-based
// animations, and the data the secondary pages show (scenarios, credits,
// project links). Pure logic: drawing and SDL events are in src/app/menu_ui.cpp.

#include <array>
#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "game/cartography.hpp"
#include "geo/issues.hpp"

namespace aeternum::game {

// Pages reachable from the menu. Main = no page open.
enum class MenuScreen { Main, NewGame, LoadGame, Multiplayer, Options, Encyclopedia, Mods, Credits, QuitConfirm };
enum class MenuIcon { Fleur, Books, Swords, Gear, OpenBook, Puzzle, Laurel, Door };

struct MenuEntry {
    std::string_view label;
    MenuIcon icon;
    MenuScreen screen;
};
inline constexpr std::size_t kMenuEntries = 8;
// The eight entries, in this order: Nuova Partita ... Esci.
[[nodiscard]] const std::array<MenuEntry, kMenuEntries>& main_menu_entries();
[[nodiscard]] std::string_view screen_title(MenuScreen screen);

// --- layout -------------------------------------------------------------------------
// Everything is designed on a 1920x1080 grid and scaled by the smaller of the
// two ratios, so the menu keeps its proportions on any aspect ratio; the logo
// and the buttons are anchored top left, the footer bottom left, the links
// bottom right. Pixels are drawable pixels.
struct MainMenuLayout {
    float scale = 1;
    ScreenBox logo{0, 0, 0, 0};
    float logo_text_size = 0;   // "AETERNUM"
    float compass_x = 0, compass_y = 0, compass_radius = 0;
    std::vector<ScreenBox> buttons;
    float label_size = 0, icon_size = 0;
    float footer_x = 0, footer_y = 0, footer_size = 0;  // baseline of the first footer line
    // Background picture: covers the full height, anchored to the right edge and
    // never stretched; on narrow screens its left part is cut, on wide screens
    // the dark wall on the left gets wider. The wall fades into the picture
    // between blend_x0 and blend_x1.
    ScreenBox background{0, 0, 0, 0};
    float blend_x0 = 0, blend_x1 = 0;
    std::vector<ScreenBox> links;  // one per configured link, bottom right
    ScreenBox page{0, 0, 0, 0};    // secondary pages, right of the menu
};
[[nodiscard]] MainMenuLayout layout_main_menu(float width, float height, int image_width, int image_height, std::size_t link_count);
inline constexpr float kMinMenuLabel = 16.0f;  // never smaller than this (pixels)

// --- navigation ----------------------------------------------------------------------
struct MainMenu {
    MenuScreen screen = MenuScreen::Main;  // open page
    int focus = 0;                         // highlighted entry (keyboard or mouse)
    bool quit = false;                     // Esci confirmed

    void move(int delta);           // up/down, wraps around
    void hover(int index);          // the mouse is over an entry (-1: none)
    void activate();                // Enter or click on the focused entry: opens its page
    void back();                    // Esc: closes the page; on the main list asks to quit
    void confirm_quit() { quit = screen == MenuScreen::QuitConfirm; }
};

// --- animation -----------------------------------------------------------------------
// Driven by real elapsed seconds, never by frame counts: the same time gives the
// same picture at 30 or 300 fps (exponential easing composes exactly).
struct MenuAnimation {
    double time = 0;   // since the menu was opened
    float intro = 0;   // fade-in of the whole menu, 0..1
    std::array<float, kMenuEntries> highlight{};  // per entry, 0..1
    float page = 0;    // opening of the secondary page, 0..1
    void advance(double seconds, int focused, bool page_open);
    void finish(int focused, bool page_open);  // jump to the resting state (screenshots)
    void restart() { *this = MenuAnimation{}; }
    // Entries arrive one after the other: 0..1 for entry `index`, from `time` only.
    [[nodiscard]] float arrival(std::size_t index) const;
};
inline constexpr double kIntroSeconds = 0.7;      // fade-in of the title and background
inline constexpr double kEntryDelay = 0.08, kEntrySeconds = 0.45;
inline constexpr double kSettledSeconds = kEntryDelay * (kMenuEntries - 1) + kEntrySeconds;  // everything in place

// --- data of the pages ---------------------------------------------------------------
// Links of the footer (data/config/links.json). Only http(s) addresses count; an
// empty value means "not configured" and the icon is not shown.
struct ProjectLink {
    std::string id;     // discord, github, website
    std::string label;  // shown on hover
    std::string url;
};
[[nodiscard]] std::vector<ProjectLink> load_project_links(const std::filesystem::path& path, geo::IssueLog& log);

// Rows of the tables of THIRD_PARTY.md, with the heading they are under; markdown
// links are reduced to their text. Credits read the file instead of a copy.
struct CreditRow {
    std::string section;
    std::vector<std::string> cells;
};
[[nodiscard]] std::vector<CreditRow> parse_markdown_tables(std::string_view markdown);

// Campaigns in data/campaigns/<id>/campaign.json that load.
struct ScenarioInfo {
    std::string id, name, start_date, status;
    std::size_t nations = 0;
};
[[nodiscard]] std::vector<ScenarioInfo> list_scenarios(const std::filesystem::path& root, geo::IssueLog& log);

}  // namespace aeternum::game

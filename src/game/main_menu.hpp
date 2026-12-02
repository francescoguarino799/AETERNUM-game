#pragma once
// Main menu and pause menu of the game (docs/main-menu.md, phase 2.3): their entries, where the column and the page go
// at any window size and interface scale, the time-based animation of the menu, and the data the pages show (scenarios,
// credits, project links). Pure logic: drawing and input are in src/app/menu_ui.cpp, which draws them with the
// interface components (src/ui); which page is open is the application shell's (src/app/shell.hpp).

#include <array>
#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "game/cartography.hpp"
#include "geo/issues.hpp"

namespace aeternum::game {

// --- entries ------------------------------------------------------------------------
enum class MenuAction { NewGame, Load, Continue, Scenarios, Options, Encyclopedia, Credits, Quit };
enum class PauseAction { Resume, Save, Load, Options, Abandon };

struct MenuEntry {
    std::string_view id;           // stable, for scripts and tests ("menu.options")
    std::string_view label;        // "Opzioni"
    std::string_view icon;         // a semantic icon (src/ui/icons.cpp)
    std::string_view description;  // the tooltip: what the label does not say
    MenuAction action;
};
struct PauseEntry {
    std::string_view id, label, icon, description;
    PauseAction action;
};
inline constexpr std::size_t kMenuEntries = 8, kPauseEntries = 5;
// Nuova partita, Carica partita, Continua, Scenari, Opzioni, Enciclopedia, Crediti, Esci.
[[nodiscard]] const std::array<MenuEntry, kMenuEntries>& main_menu_entries();
// Riprendi, Salva, Carica, Opzioni, Abbandona.
[[nodiscard]] const std::array<PauseEntry, kPauseEntries>& pause_menu_entries();

// --- layout -------------------------------------------------------------------------
// In logical units of the interface (src/ui: window pixels divided by the interface scale), so the same layout serves
// every window size and every scale: 1280x720 at 150% is 853x480 units. A column on the left holds the title and the
// entries, anchored to the top and the left edge; the map stays visible on the right, where the pages open. When the
// window is too narrow for both, the page covers the column.
struct MenuColumnLayout {
    ScreenBox column{0, 0, 0, 0};  // the band, full height
    ScreenBox title{0, 0, 0, 0};
    float title_size = 48;  // display; smaller in short windows
    bool subtitle = true;   // the line under the title, when there is room
    ScreenBox subtitle_box{0, 0, 0, 0};
    std::vector<ScreenBox> entries;
    float entry_height = 46;
    ScreenBox footer{0, 0, 0, 0};  // version and links
    ScreenBox page{0, 0, 0, 0};    // a page opened from the column
    bool page_covers_column = false;
};
// `title_width`: the title measured at display size (48), so the column is never narrower than its title (the text is
// never shrunk to fit; the column grows instead).
[[nodiscard]] MenuColumnLayout layout_menu_column(float width, float height, std::size_t entries, float title_width = 0);
inline constexpr float kMenuColumnMin = 300, kMenuColumnMax = 420, kMenuPageMin = 520, kMenuPageMax = 1040;

// --- animation ----------------------------------------------------------------------
// Driven by real elapsed seconds, never by frame counts: the same time gives the same picture at 30 or 300 fps. The
// title fades in, then the entries arrive one after the other; with the animations off (Opzioni) everything is in place
// at once.
struct MenuAnimation {
    double time = 0;  // since the menu was opened
    float intro = 0;  // fade-in of the title and the column, 0..1
    void advance(double seconds);
    void finish();  // the resting state (screenshots, animations off)
    void restart() { *this = MenuAnimation{}; }
    // Entry `index`: 0..1, from `time` only.
    [[nodiscard]] float arrival(std::size_t index) const;
};
inline constexpr double kIntroSeconds = 0.6;
inline constexpr double kEntryDelay = 0.06, kEntrySeconds = 0.35;
inline constexpr double kSettledSeconds = kEntryDelay * (kMenuEntries - 1) + kEntrySeconds;  // everything in place

// --- data of the pages ---------------------------------------------------------------
// Links of the footer (data/config/links.json). Only http(s) addresses count; an
// empty value means "not configured" and the link is not shown.
struct ProjectLink {
    std::string id;     // discord, github, website
    std::string label;  // shown in the footer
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

// Campaigns in data/campaigns/<id>/campaign.json (phase 2.13: every one, with what its file and the rules say; one
// that does not load is listed as unavailable, with the reason). Nothing is invented: a value the data do not give
// stays empty and the interface says so.
struct ScenarioInfo {
    std::string id, name, start_date, status;
    std::size_t nations = 0;
    std::string end_date;     // data/rules/time.json "end_date": the end of every campaign today
    std::string description;  // the file's own words
    std::size_t playable = 0;   // nations that can start a campaign (can_start_with)
    std::size_t provinces = 0;  // provinces with a holder in the file
    std::vector<std::pair<std::string, std::size_t>> regions;  // macro-region of the nations ("europe") -> nations
    std::size_t without_region = 0;                            // nations whose region the file does not give
    std::string source_dataset;  // the dataset it was generated from ("" = written by hand)
    std::string data_version;    // first 12 hex digits of the SHA-256 of campaign.json
    bool available = true;
    std::string unavailable_reason;
};
[[nodiscard]] std::vector<ScenarioInfo> list_scenarios(const std::filesystem::path& root, geo::IssueLog& log);
// "bozza", "dimostrativo", "rivisto"; the word of the file otherwise.
[[nodiscard]] std::string scenario_status_label(std::string_view status);
// "Mondo intero: 7 macroregioni" / "Europa" / "non indicata nei dati".
[[nodiscard]] std::string scenario_region_label(const ScenarioInfo& s);

}  // namespace aeternum::game

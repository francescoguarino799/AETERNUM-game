#pragma once
// Command-line options of the game executable.

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "geo/types.hpp"

namespace aeternum::app {

enum class StartMode { Physical, Political, Provinces, Review, Diagnostics, Seas };

struct Options {
    std::filesystem::path root;  // repository root (contains data/)
    std::string campaign = "world_1444";
    int width = 1600;
    int height = 900;
    StartMode mode = StartMode::Provinces;  // the atlas view of the provinces
    std::optional<geo::LonLat> view_center;
    std::optional<double> view_pixels_per_degree;
    std::optional<geo::LonLat> select;
    bool modern_borders = false;
    bool debug_panel = false;  // F3 panel at start: sources and verification state of the selection
    bool state_labels = true;  // names of the states on the political map (off: benchmarks)
    bool emblems = true;       // heraldic emblems next to the names (key C; off: benchmarks)
    bool rmlui = false;        // RmlUi prototype (docs/rmlui-evaluation.md; key F7)
    // The game opens on the main menu (docs/main-menu.md). Options that describe a
    // map view (--view, --select, --mode, --edit, --editor-script) or --skip-menu
    // open the map directly: tools, benchmarks and screenshots keep working.
    bool skip_menu = false;
    std::filesystem::path saves;  // directory of the saved games ("" = the user data folder)
    std::uint64_t seed = 1444;  // of the campaign simulation (reproducible runs, bug reports)
    // Province editor (docs/editor.md).
    std::string edit_province;              // start editing this province id
    std::string author;                     // recorded on save: github:<user> or person:<name>
    std::string reference_layer;            // reference layer shown at start ("regioni", "province", "comuni")
    std::filesystem::path editor_script;    // editor commands run after loading (automation)
    // Automation: render offscreen, save a BMP and exit (no input needed).
    std::filesystem::path screenshot;
    bool hidden = false;
    bool vsync = true;
    int frames = 0;  // > 0: run this many frames then exit (smoke test)
    bool help = false;
};

// Returns the error message, or "" on success.
[[nodiscard]] std::string parse_options(const std::vector<std::string>& args, Options& options);
[[nodiscard]] std::string usage();

}  // namespace aeternum::app

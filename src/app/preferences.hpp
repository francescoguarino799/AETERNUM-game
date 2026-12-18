#pragma once
// The player's preferences (phase 2.3): kept between sessions in preferences.json, in the folder SDL gives the game
// for its user data. Pure logic, no SDL: Application passes the path, tests/test_shell.cpp checks every case.
//
// The file is never a reason not to start: missing, unreadable or damaged, the game starts with the defaults. A value
// out of range or of the wrong type falls back to its default alone, the others are kept. A damaged file is kept aside
// (preferences.json.damaged) and not overwritten blindly. Saving writes a temporary file and renames it over the old
// one, so a crash mid-write leaves the previous file whole. A file written by a newer version of the game is read for
// the values this version knows and is not overwritten.

#include <filesystem>
#include <string>
#include <vector>

#include <nlohmann/json_fwd.hpp>

namespace aeternum::app {

struct Preferences {
    static constexpr int kSchema = 1;
    // Display.
    bool fullscreen = false;  // fullscreen on the desktop's resolution; windowed at width x height
    int width = 1600, height = 900;
    bool vsync = true;
    // Interface.
    int ui_scale_percent = 100;  // one of ui_scale_choices() (the steps of ui::UiScale), 85-150
    bool map_names = true;       // names of the states on the map
    bool emblems = true;         // emblems next to the names
    bool rivers = true;
    bool animations = true;  // interface animations (the national panel sliding in)
    // Game.
    // Phase 4.4: on or off, every 1, 3, 12 or 60 months of the game, kept copies 2-10 (game::kAutosaveCopiesMin/Max).
    // A file of before 4.4 had autosave_months 0 (off), 1, 6 or 12: 0 is read as off, 6 as every 3 months.
    bool autosave = true;
    int autosave_months = 12;
    int autosave_copies = 5;
    // Audio (phase 2.14): volumes in percent, 0-100, and the switches. Missing keys (a file of before 2.14) are the defaults.
    int volume_master = 80, volume_music = 60, volume_ui = 70, volume_game = 80, volume_ambient = 60;
    bool mute = false, mute_music = false, mute_effects = false;

    bool operator==(const Preferences&) const = default;
};

// The window sizes offered by the options (any size in range is accepted from the file).
struct WindowSize {
    int width, height;
};
[[nodiscard]] const std::vector<WindowSize>& window_sizes();
[[nodiscard]] const std::vector<int>& autosave_choices();  // months: 1, 3, 12, 60
[[nodiscard]] const std::vector<int>& autosave_copy_choices();  // 2-10
// Percent, the steps of the tokens (scale.user_steps, ui::UiScale::default_steps(); a test keeps them equal).
[[nodiscard]] const std::vector<int>& ui_scale_choices();

enum class PrefsStatus {
    Missing,     // no file: defaults (the first start)
    Loaded,      // read; single invalid values replaced (see warnings)
    Damaged,     // not JSON or not an object: defaults, the file moved aside
    Newer,       // written by a newer version: known values read, the file is not overwritten
    Unreadable,  // the file exists but cannot be opened: defaults
};

struct PrefsLoad {
    Preferences prefs;
    PrefsStatus status = PrefsStatus::Missing;
    std::vector<std::string> warnings;  // one per value replaced by its default, or the reason of the status
    std::filesystem::path set_aside;    // where a damaged file was moved ("" if it was not)
};

// Reads the preferences; never throws.
[[nodiscard]] PrefsLoad load_preferences(const std::filesystem::path& file);
// Writes them (temporary file, then rename); returns "" or the reason it failed. Creates the folder if needed.
[[nodiscard]] std::string save_preferences(const std::filesystem::path& file, const Preferences& prefs);

// The JSON form, for the file and the tests. from_json() fills `warnings` with the values it replaced.
[[nodiscard]] nlohmann::json to_json(const Preferences& prefs);
[[nodiscard]] Preferences preferences_from_json(const nlohmann::json& j, std::vector<std::string>& warnings);

}  // namespace aeternum::app

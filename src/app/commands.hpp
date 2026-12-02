#pragma once
// The keyboard commands of the map scene (phase 2.2C): one table with a stable id per command, the keys it had before
// this phase (nothing reassigned), a label and a description. Application::handle asks the table which command a key
// means; tooltips and the help read their keys from it; phase 2.14 can rebind them through ui::Shortcuts::rebind.
// No SDL here: the table is tested on its own (tests/test_ui_components.cpp).

#include <string>
#include <vector>

#include "ui/shortcuts.hpp"

namespace aeternum::app {

// Adds the game's commands to `shortcuts`; returns the conflicts found ("" when none).
std::string register_game_commands(ui::Shortcuts& shortcuts);

// Phase 2.8: the help (F1) read from the same table, in groups: time, game, panels, maps and layers, view (the mouse
// and the camera keys), armies, and the developer tools only in developer mode. A command without keys
// is left out; every other command of the table is in exactly one group.
struct HelpItem {
    std::string keys, label, description;
};
struct HelpGroup {
    std::string title;
    std::vector<HelpItem> items;
};
[[nodiscard]] std::vector<HelpGroup> help_groups(const ui::Shortcuts& shortcuts, bool developer);

}  // namespace aeternum::app

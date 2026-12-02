#pragma once
// Keyboard commands (phase 2.2C). Every command has a stable id ("game.pause"), a label, a description, a scope and the
// keys bound to it. The game asks the table which command a key press means instead of switching on keys, the
// interface shows the keys in tooltips and in the help, and phase 2.14 can rebind them (rebind) with the conflicts
// reported. Keys are named independently of SDL ("Space", "F5", "PageUp", "J", "1"): the executable translates.

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace aeternum::ui {

struct Chord {
    std::string key;  // "Space", "Enter", "Escape", "F1".."F12", "A".."Z", "0".."9", "PageUp", "Left", "Plus", ...
    bool ctrl = false, shift = false, alt = false;
    [[nodiscard]] bool operator==(const Chord&) const = default;
    // A chord without modifiers matches a press with Shift or Alt too (the game always ignored them); with Ctrl
    // it does not: Ctrl combinations stay free for explicit bindings.
    [[nodiscard]] bool matches(const Chord& pressed) const;
};

// Where a command applies. Global is always active; Map while no modal is open; Developer only in developer mode.
enum class Scope { Global, Map, Developer };

struct Command {
    std::string id;
    std::string label;        // "Pausa"
    std::string description;  // what it does, for the tooltip and the help
    Scope scope = Scope::Map;
    std::vector<Chord> chords;
};

struct Conflict {
    std::string first, second;  // command ids
    Chord chord;
};

class Shortcuts {
public:
    // Adds a command; "" or the conflicts it has with the commands already there (it is added anyway).
    std::string add(Command command);
    // Replaces the keys of a command (phase 2.14); "" or the conflicts. False id: "unknown command".
    std::string rebind(const std::string& id, std::vector<Chord> chords);
    [[nodiscard]] const Command* find(std::string_view id) const;
    // The command a key press means in the active scopes, or nullptr. `modal`: a modal is open (Map is off).
    [[nodiscard]] const Command* match(const Chord& pressed, bool modal, bool developer) const;
    // "Spazio", "Ctrl+S", "PagSu / PagGiù": the keys of a command as the player reads them ("" if none).
    [[nodiscard]] std::string keys_label(std::string_view id) const;
    [[nodiscard]] std::vector<Conflict> conflicts() const;
    [[nodiscard]] const std::vector<Command>& commands() const { return commands_; }

private:
    [[nodiscard]] std::vector<Conflict> conflicts_of(const Command& c) const;
    std::vector<Command> commands_;
};

// The Italian name of a key on the keyboard ("Space" → "Spazio", "PageUp" → "PagSu").
[[nodiscard]] std::string key_label(std::string_view key);
[[nodiscard]] std::string chord_label(const Chord& chord);

}  // namespace aeternum::ui

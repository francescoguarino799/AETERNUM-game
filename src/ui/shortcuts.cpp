#include "ui/shortcuts.hpp"

#include <algorithm>

namespace aeternum::ui {

namespace {

bool overlap(Scope a, Scope b) {
    // Global overlaps everything; Map and Developer are both active in a developer's map scene.
    return a == Scope::Global || b == Scope::Global || a == b || (a == Scope::Map && b == Scope::Developer) ||
           (a == Scope::Developer && b == Scope::Map);
}

std::string describe(const std::vector<Conflict>& list) {
    std::string out;
    for (const Conflict& c : list) {
        if (!out.empty()) out += "; ";
        out += chord_label(c.chord) + ": " + c.first + " e " + c.second;
    }
    return out;
}

}  // namespace

bool Chord::matches(const Chord& pressed) const {
    if (key != pressed.key) return false;
    if (!ctrl && !shift && !alt) return !pressed.ctrl;
    return ctrl == pressed.ctrl && shift == pressed.shift && alt == pressed.alt;
}

std::vector<Conflict> Shortcuts::conflicts_of(const Command& c) const {
    std::vector<Conflict> out;
    for (const Command& other : commands_) {
        if (other.id == c.id || !overlap(c.scope, other.scope)) continue;
        for (const Chord& a : c.chords) {
            for (const Chord& b : other.chords) {
                if (a == b) out.push_back(Conflict{other.id, c.id, a});
            }
        }
    }
    return out;
}

std::string Shortcuts::add(Command command) {
    const std::string conflicts = describe(conflicts_of(command));
    commands_.push_back(std::move(command));
    return conflicts;
}

std::string Shortcuts::rebind(const std::string& id, std::vector<Chord> chords) {
    const auto it = std::find_if(commands_.begin(), commands_.end(), [&](const Command& c) { return c.id == id; });
    if (it == commands_.end()) return "unknown command " + id;
    it->chords = std::move(chords);
    return describe(conflicts_of(*it));
}

const Command* Shortcuts::find(std::string_view id) const {
    for (const Command& c : commands_) {
        if (c.id == id) return &c;
    }
    return nullptr;
}

const Command* Shortcuts::match(const Chord& pressed, bool modal, bool developer) const {
    const Command* best = nullptr;
    for (const Command& c : commands_) {
        if (c.scope == Scope::Map && modal) continue;
        if (c.scope == Scope::Developer && (!developer || modal)) continue;
        for (const Chord& chord : c.chords) {
            if (!chord.matches(pressed)) continue;
            // An exact chord (with its modifiers) wins over a plain one that also matches.
            const bool exact = chord == pressed;
            if (best == nullptr || exact) best = &c;
            if (exact) return best;
        }
    }
    return best;
}

std::string Shortcuts::keys_label(std::string_view id) const {
    const Command* c = find(id);
    if (c == nullptr) return {};
    std::string out;
    for (const Chord& chord : c->chords) {
        if (!out.empty()) out += " / ";
        out += chord_label(chord);
    }
    return out;
}

std::vector<Conflict> Shortcuts::conflicts() const {
    std::vector<Conflict> out;
    for (std::size_t i = 0; i < commands_.size(); ++i) {
        for (std::size_t j = i + 1; j < commands_.size(); ++j) {
            if (!overlap(commands_[i].scope, commands_[j].scope)) continue;
            for (const Chord& a : commands_[i].chords) {
                for (const Chord& b : commands_[j].chords) {
                    if (a == b) out.push_back(Conflict{commands_[i].id, commands_[j].id, a});
                }
            }
        }
    }
    return out;
}

std::string key_label(std::string_view key) {
    static const std::pair<std::string_view, std::string_view> names[] = {
        {"Space", "Spazio"},     {"Enter", "Invio"},       {"Escape", "Esc"},       {"Backspace", "Backspace"}, {"Delete", "Canc"},
        {"PageUp", "PagSu"},     {"PageDown", "PagGiù"},   {"Left", "Freccia sinistra"}, {"Right", "Freccia destra"}, {"Up", "Freccia su"},
        {"Down", "Freccia giù"},           {"Plus", "+"},            {"Minus", "−"},          {"Tab", "Tab"},             {"Home", "Inizio"},
        {"End", "Fine"},
    };
    for (const auto& [k, label] : names) {
        if (k == key) return std::string(label);
    }
    return std::string(key);
}

std::string chord_label(const Chord& chord) {
    std::string out;
    if (chord.ctrl) out += "Ctrl+";
    if (chord.alt) out += "Alt+";
    if (chord.shift) out += "Maiusc+";
    return out + key_label(chord.key);
}

}  // namespace aeternum::ui

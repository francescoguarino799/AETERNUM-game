#pragma once
// ED-3.2 (docs/reports/phase-ed-3.2/ED_3_2_REPORT.md): the side of a movement in arms in the military system. The armies
// of a movement belong to its side, "~R<id>", and a province it takes is controlled by that side: its owner never
// changes. The side is at war only with the state it rose in, and only while the movement is in arms; it enters only
// that state's provinces and those it holds. This header is what sim/military needs; the rest is sim/rebellion.hpp.
#include <cstdint>
#include <string>

#include "sim/simulation.hpp"

namespace aeternum::sim {

[[nodiscard]] inline bool is_rebel_side(const std::string& tag) { return tag.size() > 2 && tag[0] == '~' && tag[1] == 'R'; }

// The movement of a side, or nullptr (not a side, or a movement no longer known).
[[nodiscard]] inline const RebelMovement* movement_of_side(const GameState& s, const std::string& tag) {
    if (!is_rebel_side(tag)) return nullptr;
    std::uint64_t id = 0;
    for (std::size_t i = 2; i < tag.size(); ++i) {
        if (tag[i] < '0' || tag[i] > '9') return nullptr;
        id = id * 10 + static_cast<std::uint64_t>(tag[i] - '0');
    }
    const auto it = s.movements.find(id);
    return it == s.movements.end() ? nullptr : &it->second;
}

// A side in arms against `other` (the state it rose in), in either order.
[[nodiscard]] inline bool rebel_war(const GameState& s, const std::string& a, const std::string& b) {
    if (const RebelMovement* m = movement_of_side(s, a)) return m->armed() && m->state == b;
    if (const RebelMovement* m = movement_of_side(s, b)) return m->armed() && m->state == a;
    return false;
}

// A movement in arms against this state.
[[nodiscard]] inline bool facing_revolt(const GameState& s, const std::string& tag) {
    for (const auto& [id, m] : s.movements)
        if (m.state == tag && m.armed()) return true;
    return false;
}

// What to call a side in the texts of the game ("" when the tag is not a side).
[[nodiscard]] inline std::string rebel_side_name(const GameState& s, const std::string& tag) {
    const RebelMovement* m = movement_of_side(s, tag);
    return m ? m->name : std::string();
}

// Called by sim/military when a battle ends and when a province changes hands (sim/rebellion.cpp): the events of the
// movements and the losses of their civil wars. Nothing happens when no side of a movement is involved.
void note_rebel_battle(GameState& state, const Battle& battle, bool attacker_won);
void note_rebel_control(GameState& state, const std::string& province, const std::string& before, const std::string& after);

}  // namespace aeternum::sim

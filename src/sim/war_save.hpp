#pragma once
// E4.5: sim/war_state.hpp in a save (sim/save.cpp), as JSON text so that this header needs no JSON library.

#include <string>

namespace aeternum::sim {

struct GameState;
[[nodiscard]] std::string war_state_dump(const GameState& state);
void war_state_load(const std::string& text, GameState& state);

}  // namespace aeternum::sim

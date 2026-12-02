#pragma once
// E4.5.4: the ruler before the fall of the capital (docs/military.md, "Destino della Corona"). Courts, characters
// and successions are those of sim/dynasty.hpp: nothing is invented here for a state with no individual ruler, and
// such a state simply has no such question. Fate is drawn once, from a stream of the seed, when the capital falls:
// never a roll a day.

#include <cstdint>
#include <memory>
#include <string>

#include "sim/dynasty.hpp"
#include "sim/military.hpp"

namespace aeternum::sim {

// Money from one state to another, in d.c.: as much as the payer's treasury holds, none of it made or lost.
std::int64_t pay_between_states(GameState& state, const std::string& payer, const std::string& payee, std::int64_t amount, const char* cause);

// Is there a person on this throne to ask, and a capital for it to be in?
[[nodiscard]] bool crown_applies(const GameState& state, const std::string& tag);
// Is its capital seriously threatened, today?
[[nodiscard]] bool crown_threatened(const GameState& state, const MilitaryRules& rules, const std::string& tag);
// Where the court could go: a province the state itself holds, with no enemy and no siege, by a road through friendly
// lands, within crown_max_flight_days. "" = none.
[[nodiscard]] std::string crown_refuge(const GameState& state, const MilitaryRules& rules, const MovementGraph& graph, const std::string& tag, int* days = nullptr);
[[nodiscard]] ActionResult can_stay_in_capital(const GameState& state, const MilitaryRules& rules, const std::string& tag);
ActionResult stay_in_capital(GameState& state, const MilitaryRules& rules, const std::string& tag, bool record = true);
[[nodiscard]] ActionResult can_flee_capital(const GameState& state, const MilitaryRules& rules, const MovementGraph& graph, const std::string& tag);
ActionResult flee_capital(GameState& state, const MilitaryRules& rules, const MovementGraph& graph, const std::string& tag, bool record = true);

// The AI's weighing: positive, it stays. Each term is in the diagnostics, by what it stands for.
struct CrownWeighing {
    int fall = 0;          // thousandths: how likely the city falls within a year
    bool relief = false;   // men of its own or its allies able to come
    bool adult_heir = false;
    int legitimacy = 600;  // thousandths
    int temper = 0;        // of this ruler: points, from the seed and its traits
    bool refuge = true;
};
[[nodiscard]] int crown_stay_score(const WarRules& rules, const CrownWeighing& weighing);
[[nodiscard]] CrownWeighing weigh_crown(const GameState& state, const MilitaryRules& rules, const MovementGraph& graph, const std::string& tag);

// What became of a ruler still in the capital when it fell: deterministic for a given seed, day and circumstances.
enum class CrownFate { Escaped, Captured, Died };
[[nodiscard]] const char* crown_fate_name(CrownFate fate);
struct CrownFall {
    bool surrendered = false, refuge = false;
    int blockade_days = 0;
};
// The chance of each, thousandths: for the tests and the diagnostics.
[[nodiscard]] int crown_escape_chance(const WarRules& rules, const CrownFall& fall);
[[nodiscard]] int crown_death_chance(const WarRules& rules, const CrownFall& fall);
[[nodiscard]] CrownFate crown_fate_from(const WarRules& rules, const CrownFall& fall, int escape_roll, int death_roll);

// A ransom paid now, outside any treaty, if the state can.
[[nodiscard]] ActionResult can_ransom(const GameState& state, const std::string& payer, std::uint64_t character);
ActionResult ransom_prisoner(GameState& state, const std::string& payer, std::uint64_t character, bool record = true);
// A prisoner goes home: to the throne if it is still there for it, to the court if someone else was proclaimed.
void release_prisoner(GameState& state, std::uint64_t character);
[[nodiscard]] bool ruler_in_captivity(const GameState& state, const std::string& tag);

// Daily, right after the occupations: the capitals that fell today. Monthly: the AI's choices, regencies, ransoms, captivity.
void install_war_crown(Simulation& simulation, const EconomyRules& economy, const MilitaryRules& rules, std::shared_ptr<const MovementGraph> graph, std::shared_ptr<const DynastyRules> dynasty);

}  // namespace aeternum::sim

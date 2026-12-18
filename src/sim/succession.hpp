#pragma once
// E4.5.1: thrones and who may claim them (docs/dynasties.md, "Corone unite e troni contesi"). Unions of crowns keep two
// states and put one person on both thrones: never an annexation. A contest or a forced abdication opens only from what
// stands in the realm: no heir, no legitimacy, a lost war, a strong claimant. Nothing here is drawn at random.

#include <memory>
#include <string>

#include "sim/dynasty.hpp"
#include "sim/economy.hpp"
#include "sim/simulation.hpp"

namespace aeternum::sim {

struct MilitaryRules;

// --- unions ----------------------------------------------------------------------------------------------
[[nodiscard]] const CrownUnion* union_of(const GameState& state, const std::string& tag);  // where tag is the junior
[[nodiscard]] bool same_ruler(const GameState& state, const std::string& a, const std::string& b);
[[nodiscard]] ActionResult can_unite_crowns(const GameState& state, const std::string& junior, const std::string& senior);
// One person on both thrones. kind: personal (its foreign policy follows) | common_ruler (it keeps its own).
ActionResult unite_crowns(GameState& state, const std::string& junior, const std::string& senior, const std::string& kind, const std::string& why);
// ED-3.6: a crown separated (not incorporated) leaves the former senior a dynastic claim on its capital, with an expiry.
void dissolve_union(GameState& state, const std::string& junior, const std::string& why, bool leaves_claim = true);
// The states of a union become one, by a lawful act after long years together; not a conquest.
[[nodiscard]] ActionResult can_incorporate(const GameState& state, const MilitaryRules& rules, const std::string& senior, const std::string& junior);
ActionResult incorporate(GameState& state, const MilitaryRules& rules, const std::string& senior, const std::string& junior, bool record = true);
// How the two stand, in words: for the interface and for the reports. Empty: no tie of crowns.
[[nodiscard]] std::string crown_tie(const GameState& state, const std::string& a, const std::string& b);

// --- the throne under pressure ---------------------------------------------------------------------------
// What pushes a realm towards a contest, thousandths, and each part of it.
struct ThronePressure {
    int total = 0;
    int no_heir = 0, minor = 0, legitimacy = 0, stability = 0, occupation = 0, war = 0, families = 0, army = 0, foreign = 0;
};
[[nodiscard]] ThronePressure throne_pressure(const GameState& state, const std::string& tag, bool crisis = false);
// The strongest claimant the realm has, 0 = none: a former ruler alive, the next in line, a great family, a foreign marriage.
struct Claimant {
    std::uint64_t character = 0;
    std::string backer;
    std::string why;
};
[[nodiscard]] Claimant find_claimant(const GameState& state, const DynastyRules& rules, const std::string& tag);
// Opens a contest if the pressure and a claimant are both there. Returns whether it did.
bool assess_contest(GameState& state, const DynastyRules& rules, const std::string& tag, bool crisis);

[[nodiscard]] int abdication_pressure(const GameState& state, const std::string& tag);
[[nodiscard]] ActionResult can_force_abdication(const GameState& state, const std::string& tag);
// The ruler goes and lives. Unlike a death: legitimacy and stability pay for it, and a claimant remains.
ActionResult force_abdication(GameState& state, const std::string& tag, const std::string& why, const std::string& how = "abdication");

// What follows a new reign: unions follow or break, a minor has a regency, the throne may be contested.
void after_succession(GameState& state, const DynastyRules& rules, const std::string& tag, std::uint64_t ruler, bool crisis);
// Monthly: regencies that end, contests and civil wars, abdications forced by events; yearly, the deaths of former rulers.
void install_succession(Simulation& simulation, std::shared_ptr<const DynastyRules> rules);

}  // namespace aeternum::sim

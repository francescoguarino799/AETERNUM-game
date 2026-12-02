#pragma once
// Rulers, heirs and succession (docs/dynasties.md). Every state has a court: a
// ruler (a character), a designated heir for a hereditary monarchy, the law of
// succession. Documented rulers of the 1444 dataset keep their name and reign
// (their birth year is estimated, and said so); heirs, and rulers the dataset
// does not document, are generated from the naming tradition of the state's
// culture and marked as not historical. Successions use the characters' ids
// and their parent links, never names. Everything is drawn from the campaign's
// random streams: the same campaign has the same courts.

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "geo/issues.hpp"
#include "sim/simulation.hpp"

namespace aeternum::sim {

// --- rules ----------------------------------------------------------------------------

struct NameTradition {
    std::string id, pattern, law;  // law: male_preference | agnatic
    std::vector<std::string> male, female, houses;
};
struct TraitEffects {
    int war_chance = 0, alliance_chance = 0, war_strength = 0, alliance_opinion = 0, pact_opinion = 0, peace_score = 0, betrayal = 0;
    TraitEffects& operator+=(const TraitEffects& o);
};
struct Trait {
    std::string id, name, opposite, summary;
    TraitEffects effects;
};
// E4.5.1: data/rules/dynasty.json, section "succession" (docs/dynasties.md). Thousandths where not said otherwise. None
// of these numbers comes from a historical source: they are balance values, and what they weigh is the realm's own state.
struct SuccessionRules {
    bool enabled = false;
    int adult_age = 16;
    int contest_from = 600, contest_start_support = 300;
    int pressure_crisis = 350, pressure_no_heir = 100, pressure_minor = 200;
    int pressure_legitimacy_below = 500, pressure_legitimacy = 800;
    int pressure_unstable = 100, pressure_occupation = 250, pressure_capital = 150, pressure_war = 150;
    int pressure_families = 300, pressure_army_below = 600, pressure_army = 500, pressure_foreign = 100;
    int claimant_family_power = 300;
    int crown_legitimacy = 500, crown_army = 300, crown_stable = 200;
    int backer_support = 100, support_divisor = 10;
    int contest_legitimacy_monthly = 2;
    int civil_war_from = 700, civil_war_stability = 1000, civil_war_treasury = 20, civil_war_max_months = 36;
    int claimant_wins_at = 950, claimant_loses_at = 100;
    int abdication_from = 900, abdication_occupation = 300, abdication_capital = 250, abdication_war = 300;
    int abdication_legitimacy = 1000, abdication_unstable = 100, abdication_army = 500;
    int abdication_legitimacy_cost = 100, abdication_stability_cost = 500;
    int minor_legitimacy_cost = 30, crisis_legitimacy_cost = 80;
};

struct DynastyRules {
    std::vector<std::string> elective_kinds;
    int reign_start_min = 18, reign_start_max = 34, generated_ruler_min = 24, generated_ruler_max = 58;
    int parent_gap_min = 18, parent_gap_max = 32, child_min_parent_age = 34, elective_head_min = 45, elective_head_max = 68;
    std::vector<std::pair<int, int>> mortality;  // (age upper bound, thousandths a year)
    int birth_min_age = 18, birth_max_age = 46, birth_chance = 220, daughter_share = 480;
    int traits_per_ruler = 2;
    std::vector<Trait> traits;
    std::map<std::string, NameTradition> traditions;
    std::map<std::string, std::string> cultures;  // culture label of the dataset -> tradition id
    std::string fallback;
    SuccessionRules succession;
    [[nodiscard]] const Trait* trait(const std::string& id) const;
    [[nodiscard]] const NameTradition& tradition_of(const world::Nation& nation) const;
    [[nodiscard]] bool elective(const world::Nation& nation) const;
};
// data/rules/dynasty.json and data/rules/names.json.
[[nodiscard]] std::optional<DynastyRules> load_dynasty_rules(const std::filesystem::path& dynasty, const std::filesystem::path& names, geo::IssueLog& log);

// --- queries ----------------------------------------------------------------------------

[[nodiscard]] const Character* ruler_of(const GameState& state, const std::string& tag);
[[nodiscard]] const Character* heir_of(const GameState& state, const std::string& tag);
[[nodiscard]] int age_of(const GameState& state, const Character& c);  // whole years at today
// Relation of `c` to the ruler of its court, as the interface says it ("figlio", "fratello"...).
[[nodiscard]] std::string relation_to_ruler(const GameState& state, const Character& c);
// The line of succession after the ruler: the designated heir first, then the
// others the law allows, by the law's order (ids, never names).
[[nodiscard]] std::vector<std::uint64_t> succession_line(const GameState& state, const DynastyRules& rules, const std::string& tag);
// Sum of the effects of the ruler's traits (zero without a court).
[[nodiscard]] TraitEffects ruler_effects(const GameState& state, const DynastyRules& rules, const std::string& tag);

// --- changes ----------------------------------------------------------------------------

// The ruler leaves the throne (death, or the documented end of the reign): the
// heir is crowned; with no valid heir a hereditary state has a succession crisis
// (a relative of the house is chosen, said so) and an elective one an election.
// The new heir is set from the new ruler's family. Logged; returns the new ruler.
// E4.5: `keep_alive`: the old ruler is not dead, only no longer on the throne (a prisoner, when the court proclaims the heir).
std::uint64_t succeed(GameState& state, const DynastyRules& rules, const std::string& tag, const std::string& reason, bool keep_alive = false);

// Courts for every state of the campaign, once (a new game, or a save older than
// the courts); then yearly: deaths of generated characters, births of heirs,
// successions; and the documented ends of reign of the scenario become successions.
void install_dynasties(Simulation& simulation, const DynastyRules& rules);

}  // namespace aeternum::sim

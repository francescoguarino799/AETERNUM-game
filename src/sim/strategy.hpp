#pragma once
// ED-3.8 (docs/reports/ED_3_8_INTEGRATION_REPORT.md): the strategy of the states the player does not govern.
//
// Two parts, neither of them a second engine:
//   memory   what a state remembers of its own history and of each other state, derived from the chronicle (ED-3.7):
//            wars fought, wars fought side by side, provinces lost and gained, violations suffered, recognitions refused,
//            and its own civil wars, regimes, dynasties and lost wars. Derived and indexed, never saved: rebuilt from the
//            chronicle (which is saved) in the order of its ids, so the same chronicle always gives the same memory. An
//            event never leaves it; its weight fades with age (hyperbolically: it never reaches zero) and a major event
//            keeps a floor. A state remembers only the events it took part in (there is no system of knowledge: it
//            knows its own history and what everybody can see on the map, never the private affairs of others).
//   plans    one strategic goal per state, with its target, priority, reason and the factors it was chosen on. Saved
//            (format 36) and in the checksum. Reviewed on the state's own month once a year, or earlier when something
//            happened to it (a new fact in its memory); held for a minimum time unless an emergency comes, and changed
//            only when the new goal is clearly better (anti-oscillation).
//
// The goals act only through the decisions that already exist (sim/diplomacy, sim/treaties, sim/war_peace,
// sim/rebellion): they open or close a door, move a threshold, choose among valid targets. Every action still goes
// through the same functions and checks as the player's. No random number is drawn here.

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "geo/issues.hpp"

namespace aeternum::sim {

class Simulation;
struct GameState;
class MovementGraph;

struct StrategyRules {
    bool enabled = true;
    // Plans.
    int review_months = 12;     // ordinary review, on a month of the state's own (from its tag)
    int min_hold_months = 24;   // a goal holds at least this long...
    int emergency_score = 700;  // ...unless survival or consolidation score this much
    int switch_margin = 120;    // a new goal must beat the current one, weighed again today, by this much
    // Memory: weight = value * H / (H + age), H = half_life_years (half at H years, a third at 2H, never zero).
    int half_life_years = 25;
    int floor_permille = 100;          // a major or epochal event never weighs less than this share of itself
    int war_grievance = 25;            // opinion points for a war fought against the other state (at age 0)
    int war_grievance_per_level = 10;  // and for each level of importance above normal
    int province_grievance = 6;        // for each province lost to it
    int province_grievance_max = 60;   // for one event
    int ally_gratitude = 15;           // for a war fought on the same side
    int memory_min = -60, memory_max = 30;  // the part of the opinion called "memoria storica"
    int rival_wars = 2;                // wars fought against each other within rival_years: rivals
    int rival_years = 100;
    // Goals.
    int threat_permille = 1500;           // a hostile neighbour with this many times our forces threatens us
    int recover_years = 50;               // provinces lost this recently can be wanted back
    int recover_strength_permille = 800;  // ... by a state with at least this share of the holder's forces
    int rebuild_years = 10;               // a lost war weighs this long
    int consolidate_years = 5;            // a new regime or dynasty, a civil war ended, weigh this long
    // Effects on the decisions that exist.
    int peace_tolerance_consolidate = 15, peace_tolerance_survive = 10, peace_tolerance_rebuild = 10;  // points of the score
    int alliance_opinion_relief = 20;      // survival and containment: an ally liked this much less is still wanted
    int common_enemy_bonus = 30;           // a partner that also fears or hates the threat
    int recover_war_chance = 150;          // thousandths added to the chance of war against the target of a recovery
    int grievance_target_permille = 300;   // a remembered grievance makes a target look up to this much weaker
    int survive_negotiate_ratio = 600;     // a state fighting for survival talks to rebels this strong (instead of 800)
};
[[nodiscard]] StrategyRules load_strategy_rules(const std::filesystem::path& file, geo::IssueLog& log);

// --- memory (derived) -----------------------------------------------------------------------------------------------

struct MemoryFact {
    int day = 0;
    // Between two states (A remembers B): 'W' a war fought against B, 'A' a war fought on B's side, 'L' provinces lost to
    // B, 'G' provinces gained from B, 'V' a treaty B violated against A, 'R' a recognition B refused or revoked to A.
    // Of the state itself: 'C' a civil war began, 'E' a civil war ended, 'X' a change of regime, 'D' its dynasty ended,
    // 'Q' an insurrection, 'P' provinces ceded by treaty, 'N' founded or freed, 'S' a contested succession.
    char kind = 0;
    int amount = 1;          // provinces for 'L', 'G' and 'P', 1 otherwise
    int importance = 2;      // of the chronicle event
    int reliability = 1000;  // thousandths, from the event's reliability
    std::uint64_t event = 0; // chronicle id
};
struct StrategicMemory {
    std::unordered_map<std::string, std::vector<MemoryFact>> pairs;  // "A>B": what A remembers of B, oldest first
    std::unordered_map<std::string, std::vector<MemoryFact>> self;   // tag: its own history, oldest first
    std::unordered_map<std::string, std::vector<std::string>> known;  // tag: the states it has a memory of (sorted)
    std::unordered_map<std::string, int> last_day;  // tag: the last day of a fact concerning it
    std::size_t upto = 0;  // chronicle events read
};

// --- plans (saved) --------------------------------------------------------------------------------------------------

struct StrategicPlan {
    std::string goal;    // consolidate | survive | rebuild | recover | contain | expand | secure
    std::string target;  // the state the goal is about, "" = none
    int since = 0;       // serial day it was chosen
    int checked = 0;     // serial day of the last review
    int score = 0;       // its priority then, 0..1000
    std::string reason;  // the main factor, a stable code
    std::vector<std::pair<std::string, std::int64_t>> factors;  // the values it was chosen on
    int changes = 0;     // goals changed since the start (diagnostics of oscillation)
};

// What a state remembers of another, weighed today.
struct MemorySummary {
    int wars = 0, wars_together = 0, provinces_lost = 0, provinces_gained = 0, violations = 0, refusals = 0;  // counts, all ages
    int last_war = 0;          // serial day of the last war fought against it, 0 = none
    int grievance = 0;         // weighted, >= 0
    int gratitude = 0;         // weighted, >= 0
    int opinion = 0;           // the part of the opinion: gratitude - grievance, within the rules' bounds
    bool rival = false;        // rival_wars wars within rival_years
    int lost_recently = 0;     // provinces lost to it within recover_years
};

// The memory, read up to the end of the chronicle (incrementally; a pure function of the chronicle's events).
[[nodiscard]] const StrategicMemory& strategic_memory(const GameState& state);
[[nodiscard]] MemorySummary remember_of(const GameState& state, const std::string& from, const std::string& to);
// The part "memoria storica" of from's opinion of to: 0 without strategy rules or chronicle.
[[nodiscard]] int memory_opinion(const GameState& state, const std::string& from, const std::string& to);
// The states `tag` has a memory of (sorted).
[[nodiscard]] const std::vector<std::string>& remembered_states(const GameState& state, const std::string& tag);
// Facts of the state's own history of `kind` since `day`, weighted by nothing: how many.
[[nodiscard]] int own_facts_since(const GameState& state, const std::string& tag, char kind, int day);

// --- effects on the decisions that exist ----------------------------------------------------------------------------

[[nodiscard]] const StrategicPlan* plan_of(const GameState& state, const std::string& tag);
// May the state begin a war of its own choosing? (consolidation, survival and rebuilding say no.)
[[nodiscard]] bool goal_allows_offensive_war(const GameState& state, const std::string& tag);
// Thousandths added to the chance of war against `target`.
[[nodiscard]] int goal_war_chance(const GameState& state, const std::string& tag, const std::string& target);
// How much weaker `target` looks to `tag` because of what it remembers (thousandths, 0..grievance_target_permille).
[[nodiscard]] int grievance_discount(const GameState& state, const std::string& tag, const std::string& target);
// Points of opinion an ally may lack and still be wanted (survival, containment).
[[nodiscard]] int goal_alliance_relief(const GameState& state, const std::string& tag);
// The threat or rival the goal is about, "" = none: a partner that also dislikes it is worth common_enemy_bonus.
[[nodiscard]] int goal_partner_bonus(const GameState& state, const std::string& tag, const std::string& partner, int partner_opinion_of_threat);
// Points of the score a loser bears more in a peace because of its goal.
[[nodiscard]] int goal_peace_tolerance(const GameState& state, const std::string& tag);
// The ratio of rebel to state forces at which a government negotiates (thousandths), given the goal; `normal` otherwise.
[[nodiscard]] int goal_negotiate_ratio(const GameState& state, const std::string& tag, int normal);
[[nodiscard]] const char* strategic_goal_name(const std::string& goal);  // Italian, for the reports

// The candidates weighed for a state today, best first: (goal, target, score, reason, factors). Public for the tests and
// the diagnostics; the monthly system chooses from it.
struct GoalOption {
    std::string goal, target, reason;
    int score = 0;
    std::vector<std::pair<std::string, std::int64_t>> factors;
};
[[nodiscard]] std::vector<GoalOption> weigh_goals(const GameState& state, const MovementGraph& graph, const std::string& tag);

// The monthly system "strategy" (after the states, before diplomacy): reviews the plans that are due.
void install_strategy(Simulation& simulation, std::shared_ptr<const StrategyRules> rules, std::shared_ptr<const MovementGraph> graph);
// Plans of states that no longer exist go; called by the system, public for the tests.
void review_plans(GameState& state, const MovementGraph& graph);

}  // namespace aeternum::sim

#pragma once
// Fatigue of an army (E4.2, docs/military.md, "Fatica e ritmo di marcia"): what marching costs
// and what rest gives back. A number of its own, apart from morale, men, supply and climate:
// it slows a march and the recovery of morale, and nothing else. No men are lost by it.
//
// Fixed point: thousandths of a point on a scale of 0-100. Pure functions of their arguments.
// The ground enters as one number, the difficulty of the leg that E4.1 already computed (geography
// x altitude x climate): snow, mud and height are never read again here, so none counts twice.

#include <cstdint>

namespace aeternum::sim {

inline constexpr int kFatigueMax = 100000;  // 100 points

// The order's pace. Rest keeps the destination and the share of the leg done, and stops the march.
enum class MarchPace : std::uint8_t { Ordinary = 0, Forced = 1, Rest = 2 };
[[nodiscard]] const char* march_pace_name(MarchPace pace);  // Italian, for the interface

struct ArmyFatigue {
    int level = 0;       // 0..kFatigueMax
    int march_days = 0;  // days of march in a row
    int rest_days = 0;   // days of rest in a row, while there is fatigue to lose
};

// data/rules/military.json, fatigue. Each value is classified in that file. In thousandths.
struct FatigueRules {
    bool enabled = false;  // without the section: no fatigue, as before E4.2
    // A day of march.
    int day_points = 2500;
    int time_weight = 600, distance_weight = 400;  // of the day itself, of the share of a normal day's distance covered
    int streak_step = 200;  // more per day of march in a row
    int streak_cap_days = 10;
    int ordinary_ceiling = 60000, forced_ceiling = kFatigueMax;
    int difficulty_ceiling = 20000;  // the ceiling rises with the difficulty, per 1.0 of it
    // Forced march.
    int forced_effort = 2500;
    int forced_speed = 1330;
    int forced_fades_at = 70000;  // at this fatigue it gains nothing
    int forced_worst = 900;       // at the top of the scale it loses this
    // Consequences, rising in a straight line from `from` to the top of the scale.
    int slow_from = 25000, slow_max = 400;
    int morale_from = 25000, morale_max = 600;
    // A day of rest.
    int rest_short = 3000, rest_long = 6000;
    int rest_ramp_days = 4;
    int rest_no_supply = 500;   // of the recovery, with no supply at all
    int rest_besieging = 500;   // of the recovery, while besieging
    int rest_least = 200;       // never below: no army is stuck tired for ever
    // AI, local: it rests when tired, and forces a march only when fresh.
    int ai_rest_from = 65000, ai_resume_below = 35000;
    int ai_forced_below = 15000;
    int ai_new_march_below = 50000;
};

// Thousandths of the normal speed under this fatigue and pace. Always above zero.
[[nodiscard]] int fatigue_speed_permille(const FatigueRules& rules, int level, MarchPace pace);
// Thousandths of the normal monthly recovery of morale under this fatigue.
[[nodiscard]] int fatigue_morale_permille(const FatigueRules& rules, int level);
// A day of march. `difficulty_permille`: of the leg (E4.1), at least 1000. `distance_permille`:
// the distance covered that day over a normal day's distance at this army's speed.
[[nodiscard]] int march_day_gain(const FatigueRules& rules, const ArmyFatigue& fatigue, MarchPace pace, int difficulty_permille, int distance_permille);
void add_march_day(const FatigueRules& rules, ArmyFatigue& fatigue, MarchPace pace, int difficulty_permille, int distance_permille);
// A day without marching. `harshness_permille`: how hard the ground and the season are there, at least 1000.
// `recovery_permille`: E4.4, winter quarters.
[[nodiscard]] int rest_day_loss(const FatigueRules& rules, const ArmyFatigue& fatigue, int supply_permille, int harshness_permille, bool besieging, int recovery_permille = 1000);
void add_rest_day(const FatigueRules& rules, ArmyFatigue& fatigue, int supply_permille, int harshness_permille, bool besieging, int recovery_permille = 1000);
// Two bodies of men becoming one: the fatigue of the whole, weighted by their men. Never more than the worse one.
[[nodiscard]] int blended_fatigue(int level_a, int men_a, int level_b, int men_b);

}  // namespace aeternum::sim

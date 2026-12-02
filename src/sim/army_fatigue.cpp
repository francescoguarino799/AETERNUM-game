#include "sim/army_fatigue.hpp"

#include <algorithm>

namespace aeternum::sim {

namespace {

// Thousandths: 0 at `from` or below, 1000 at the top of the scale.
std::int64_t above(int level, int from) {
    if (from >= kFatigueMax) return 0;
    return std::clamp<std::int64_t>((static_cast<std::int64_t>(level) - from) * 1000 / (kFatigueMax - from), 0, 1000);
}

std::int64_t forced_gain_permille(const FatigueRules& r, int level) {
    if (level <= r.forced_fades_at) return 1000 + (r.forced_speed - 1000) * static_cast<std::int64_t>(r.forced_fades_at - level) / std::max(1, r.forced_fades_at);
    return 1000 - (1000 - r.forced_worst) * above(level, r.forced_fades_at) / 1000;
}

}  // namespace

const char* march_pace_name(MarchPace pace) {
    switch (pace) {
        case MarchPace::Ordinary: return "ordinaria";
        case MarchPace::Forced: return "forzata";
        case MarchPace::Rest: return "riposo";
    }
    return "?";
}

int fatigue_speed_permille(const FatigueRules& r, int level, MarchPace pace) {
    const std::int64_t tired = 1000 - r.slow_max * above(level, r.slow_from) / 1000;
    const std::int64_t gain = pace == MarchPace::Forced ? forced_gain_permille(r, level) : 1000;
    return static_cast<int>(std::max<std::int64_t>(1, tired * gain / 1000));
}

int fatigue_morale_permille(const FatigueRules& r, int level) { return static_cast<int>(1000 - r.morale_max * above(level, r.morale_from) / 1000); }

int march_day_gain(const FatigueRules& r, const ArmyFatigue& f, MarchPace pace, int difficulty_permille, int distance_permille) {
    const std::int64_t difficulty = std::max(1000, difficulty_permille);
    const std::int64_t work = r.time_weight + r.distance_weight * static_cast<std::int64_t>(std::max(0, distance_permille)) / 1000;
    const std::int64_t streak = 1000 + r.streak_step * static_cast<std::int64_t>(std::min(f.march_days, r.streak_cap_days));
    std::int64_t ceiling = pace == MarchPace::Forced ? r.forced_ceiling : r.ordinary_ceiling;
    ceiling = std::min<std::int64_t>(kFatigueMax, ceiling + r.difficulty_ceiling * (difficulty - 1000) / 1000);
    const std::int64_t room = ceiling > 0 ? std::clamp<std::int64_t>((ceiling - f.level) * 1000 / ceiling, 0, 1000) : 0;
    std::int64_t gain = r.day_points;
    gain = gain * work / 1000 * difficulty / 1000 * streak / 1000 * room / 1000;
    if (pace == MarchPace::Forced) gain = gain * r.forced_effort / 1000;
    return static_cast<int>(std::clamp<std::int64_t>(gain, 0, kFatigueMax));
}

void add_march_day(const FatigueRules& r, ArmyFatigue& f, MarchPace pace, int difficulty_permille, int distance_permille) {
    f.level = std::min(kFatigueMax, f.level + march_day_gain(r, f, pace, difficulty_permille, distance_permille));
    f.march_days = std::min(f.march_days + 1, 100000);
    f.rest_days = 0;
}

int rest_day_loss(const FatigueRules& r, const ArmyFatigue& f, int supply_permille, int harshness_permille, bool besieging, int recovery_permille) {
    const std::int64_t ramp = std::min(f.rest_days, std::max(1, r.rest_ramp_days));
    std::int64_t loss = r.rest_short + (r.rest_long - r.rest_short) * ramp / std::max(1, r.rest_ramp_days);
    const std::int64_t supply = std::clamp(supply_permille, 0, 1000);
    loss = loss * (r.rest_no_supply + (1000 - r.rest_no_supply) * supply / 1000) / 1000;
    loss = loss * 1000 / std::max(1000, harshness_permille);
    if (besieging) loss = loss * r.rest_besieging / 1000;
    loss = loss * std::max(0, recovery_permille) / 1000;
    return static_cast<int>(std::max<std::int64_t>(loss, r.rest_least));
}

void add_rest_day(const FatigueRules& r, ArmyFatigue& f, int supply_permille, int harshness_permille, bool besieging, int recovery_permille) {
    f.march_days = 0;
    if (f.level <= 0) {
        f.level = 0;
        f.rest_days = 0;
        return;
    }
    f.level = std::max(0, f.level - rest_day_loss(r, f, supply_permille, harshness_permille, besieging, recovery_permille));
    f.rest_days = f.level > 0 ? std::min(f.rest_days + 1, 100000) : 0;
}

int blended_fatigue(int level_a, int men_a, int level_b, int men_b) {
    const std::int64_t men = static_cast<std::int64_t>(std::max(0, men_a)) + std::max(0, men_b);
    if (men <= 0) return std::max(level_a, level_b);
    return static_cast<int>((static_cast<std::int64_t>(level_a) * std::max(0, men_a) + static_cast<std::int64_t>(level_b) * std::max(0, men_b)) / men);
}

}  // namespace aeternum::sim

#include "sim/climate_exposure.hpp"

#include <algorithm>

#include "sim/army_fatigue.hpp"

namespace aeternum::sim {

namespace {

// 0 at `from`, 1000 at `to`, either way round.
std::int64_t share(int value, int from, int to) {
    if (from == to) return value == to ? 1000 : 0;
    return std::clamp<std::int64_t>((static_cast<std::int64_t>(value) - from) * 1000 / (to - from), 0, 1000);
}

std::int64_t ramp(int exposure, int from, int to) { return from >= to ? (exposure >= to ? 1000 : 0) : share(exposure, from, to); }

// Exposure of one kind for a day.
int next_exposure(int exposure, int severity, int gain, int recovery, std::int64_t vulnerability) {
    if (severity <= 0) return std::max(0, exposure - recovery);
    const std::int64_t room = std::clamp<std::int64_t>((static_cast<std::int64_t>(kExposureMax) - exposure) * 1000 / kExposureMax, 0, 1000);
    const std::int64_t add = static_cast<std::int64_t>(gain) * severity / 1000 * vulnerability / 1000 * room / 1000;
    return static_cast<int>(std::min<std::int64_t>(kExposureMax, exposure + add));
}

}  // namespace

const char* check_climate_exposure(const ClimateExposureRules& r) {
    if (!(r.cold_from > r.cold_moderate && r.cold_moderate > r.cold_intense && r.cold_intense > r.cold_extreme)) return "cold limits must fall in order";
    if (!(r.heat_from < r.heat_high && r.heat_high < r.heat_extreme)) return "heat limits must rise in order";
    if (r.cold_gain <= 0 || r.heat_gain <= 0 || r.cold_recovery <= 0 || r.heat_recovery <= 0) return "gain and recovery must be above zero: an army always recovers";
    if (r.cold_ramp_from >= r.cold_ramp_to || r.heat_ramp_from >= r.heat_ramp_to || r.cold_ramp_from < 0 || r.heat_ramp_from < 0 || r.cold_ramp_to > kExposureMax || r.heat_ramp_to > kExposureMax) return "exposure ramps must lie in order on the scale";
    if (r.cold_rate_moderate < 0 || r.cold_rate_intense < r.cold_rate_moderate || r.cold_rate_extreme < r.cold_rate_intense || r.heat_rate_high < 0 || r.heat_rate_extreme < r.heat_rate_high) return "rates must not fall as the severity grows";
    if (r.shelter_cold < 0 || r.shelter_heat < 0 || r.fatigue_vulnerability < 0 || r.supply_vulnerability < 0) return "shelter and vulnerability must not be negative";
    if (r.monthly_cap_ppm <= 0 || r.monthly_cap_ppm > kPerMillion) return "the monthly cap must be a share above 0, at most 1";
    return nullptr;
}

int cold_severity(const ClimateExposureRules& r, int low) {
    if (low >= r.cold_from) return 0;
    if (low >= r.cold_moderate) return static_cast<int>(share(low, r.cold_from, r.cold_moderate));
    if (low >= r.cold_intense) return static_cast<int>(1000 + share(low, r.cold_moderate, r.cold_intense));
    return static_cast<int>(2000 + share(low, r.cold_intense, r.cold_extreme));
}

int heat_severity(const ClimateExposureRules& r, int high) {
    if (high <= r.heat_from) return 0;
    if (high <= r.heat_high) return static_cast<int>(share(high, r.heat_from, r.heat_high));
    return static_cast<int>(1000 + share(high, r.heat_high, r.heat_extreme));
}

int cold_loss_ppm(const ClimateExposureRules& r, int exposure, int severity) {
    std::int64_t rate;
    if (severity <= 1000) rate = static_cast<std::int64_t>(r.cold_rate_moderate) * severity / 1000;
    else if (severity <= 2000) rate = r.cold_rate_moderate + (static_cast<std::int64_t>(r.cold_rate_intense) - r.cold_rate_moderate) * (severity - 1000) / 1000;
    else rate = r.cold_rate_intense + (static_cast<std::int64_t>(r.cold_rate_extreme) - r.cold_rate_intense) * (std::min(severity, 3000) - 2000) / 1000;
    return static_cast<int>(rate * ramp(exposure, r.cold_ramp_from, r.cold_ramp_to) / 1000);
}

int heat_loss_ppm(const ClimateExposureRules& r, int exposure, int severity) {
    std::int64_t rate;
    if (severity <= 1000) rate = static_cast<std::int64_t>(r.heat_rate_high) * severity / 1000;
    else rate = r.heat_rate_high + (static_cast<std::int64_t>(r.heat_rate_extreme) - r.heat_rate_high) * (std::min(severity, 2000) - 1000) / 1000;
    return static_cast<int>(rate * ramp(exposure, r.heat_ramp_from, r.heat_ramp_to) / 1000);
}

ExposureLoss exposure_day(const ClimateExposureRules& r, ArmyExposure& x, const ThermalDay& t, bool sheltered, int fatigue_level, int supply_permille, int men, bool apply, int extra_cold, int extra_heat, int extra_vulnerability) {
    const int cold = std::max(0, cold_severity(r, t.low) - (sheltered ? r.shelter_cold : 0) - extra_cold);
    const int heat = std::max(0, heat_severity(r, t.high) - (sheltered ? r.shelter_heat : 0) - extra_heat);
    const std::int64_t tired = 1000 + static_cast<std::int64_t>(r.fatigue_vulnerability) * std::clamp(fatigue_level, 0, kFatigueMax) / kFatigueMax;
    const std::int64_t hungry = 1000 + static_cast<std::int64_t>(r.supply_vulnerability) * (1000 - std::clamp(supply_permille, 0, 1000)) / 1000;
    x.cold = next_exposure(x.cold, cold, r.cold_gain, r.cold_recovery, tired * hungry / 1000 * (1000 + std::max(0, extra_vulnerability)) / 1000);
    x.heat = next_exposure(x.heat, heat, r.heat_gain, r.heat_recovery, 1000);
    ExposureLoss out;
    if (men <= 0) return out;
    // The cap holds the sum of the month, whichever the cause.
    const int left = std::max(0, r.monthly_cap_ppm - x.month_ppm);
    const int cold_ppm = std::min(left, cold_loss_ppm(r, x.cold, cold));
    const int heat_ppm = std::min(left - cold_ppm, heat_loss_ppm(r, x.heat, heat));
    x.month_ppm += cold_ppm + heat_ppm;
    x.cold_rest += men * static_cast<std::int64_t>(cold_ppm);
    x.heat_rest += men * static_cast<std::int64_t>(heat_ppm);
    if (!apply) return out;
    out.cold_men = static_cast<int>(std::min<std::int64_t>(men, x.cold_rest / kPerMillion));
    x.cold_rest -= out.cold_men * kPerMillion;
    out.heat_men = static_cast<int>(std::min<std::int64_t>(men - out.cold_men, x.heat_rest / kPerMillion));
    x.heat_rest -= out.heat_men * kPerMillion;
    x.month_men += out.cold_men + out.heat_men;
    return out;
}

void blend_exposure(ArmyExposure& a, int men_a, const ArmyExposure& b, int men_b) {
    const std::int64_t men = static_cast<std::int64_t>(std::max(0, men_a)) + std::max(0, men_b);
    if (men > 0) {
        a.cold = static_cast<int>((static_cast<std::int64_t>(a.cold) * std::max(0, men_a) + static_cast<std::int64_t>(b.cold) * std::max(0, men_b)) / men);
        a.heat = static_cast<int>((static_cast<std::int64_t>(a.heat) * std::max(0, men_a) + static_cast<std::int64_t>(b.heat) * std::max(0, men_b)) / men);
        a.month_ppm = static_cast<int>((static_cast<std::int64_t>(a.month_ppm) * std::max(0, men_a) + static_cast<std::int64_t>(b.month_ppm) * std::max(0, men_b)) / men);
    }
    a.cold_rest += b.cold_rest;  // each below one man: nothing is lost or made
    a.heat_rest += b.heat_rest;
    a.month_men += b.month_men;
    a.last_loss_day = std::max(a.last_loss_day, b.last_loss_day);
}

}  // namespace aeternum::sim

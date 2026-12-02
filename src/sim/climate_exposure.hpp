#pragma once
// Exposure of an army to cold and heat, and the men it costs (E4.3, docs/military.md, "Esposizione
// climatica"). The state is how long the army has borne bad conditions, not the weather of the day:
// a quick crossing costs nothing, a long stay costs more and more. A cause of losses of its own,
// apart from hunger (monthly, sim/military.cpp) and battle.
//
// Monthly climate only: the mean daily minimum and maximum of the month, for the terrain the army
// is on, with the anomalies of the Constrained mode. No day is invented. Heat is the air alone:
// there is no humidity or wind in the data yet, so nothing here measures dehydration or
// physiological strain. Index and rate are a design: no source gives deaths per degree. Fixed point.

#include <cstdint>

namespace aeternum::sim {

inline constexpr int kExposureMax = 100000;     // 100 points
inline constexpr std::int64_t kPerMillion = 1000000;

struct ArmyExposure {
    int cold = 0, heat = 0;                      // 0..kExposureMax
    std::int64_t cold_rest = 0, heat_rest = 0;   // what is owed of a man, in men x millionths: below one man
    int month_ppm = 0;                           // millionths of the army lost to exposure this month, against the cap
    int month_men = 0;                           // men, for the journal of the month
    int last_loss_day = 0;                       // serial day it last lost a man to exposure (for the military report)
    [[nodiscard]] bool idle() const { return cold == 0 && heat == 0 && cold_rest == 0 && heat_rest == 0 && month_ppm == 0 && month_men == 0; }
};

// data/rules/military.json, climate_exposure. Each value is classified in that file. Temperatures
// in tenths of a degree, points in thousandths, rates in millionths of the men a day.
struct ClimateExposureRules {
    bool enabled = false;  // without the section: no exposure, as before E4.3
    // Severity 0-3000 of the cold from the mean daily minimum: 1000 moderate, 2000 intense, 3000 extreme.
    int cold_from = -20, cold_moderate = -150, cold_intense = -250, cold_extreme = -350;
    // Severity 0-2000 of the heat from the mean daily maximum.
    int heat_from = 320, heat_high = 380, heat_extreme = 440;
    // Exposure: gained at this pace per 1000 of severity, slowing as it fills; lost at this pace when the severity is zero.
    int cold_gain = 4000, cold_recovery = 3000;
    int heat_gain = 2500, heat_recovery = 4000;
    // Losses begin above `ramp_from` and are full at `ramp_to`.
    int cold_ramp_from = 25000, cold_ramp_to = 75000;
    int heat_ramp_from = 40000, heat_ramp_to = 90000;
    // Millionths of the men a day, at each severity; in a straight line between them, from 0.
    int cold_rate_moderate = 1000, cold_rate_intense = 2000, cold_rate_extreme = 4000;
    int heat_rate_high = 150, heat_rate_extreme = 500;
    // A halt in lands where its state has supply lines takes this from the severity: towns, not gear.
    int shelter_cold = 1000, shelter_heat = 1000;
    // Cold only (Young et al. 1998): a worn, underfed body holds heat worse. They hasten the exposure, never the loss itself.
    int fatigue_vulnerability = 250;  // thousandths more at full fatigue
    int supply_vulnerability = 500;   // thousandths more at no supply
    int monthly_cap_ppm = 200000;     // a safety limit, not a historical value
};
// Empty when consistent.
[[nodiscard]] const char* check_climate_exposure(const ClimateExposureRules& rules);

// What the army stands in today: tenths of a degree.
struct ThermalDay {
    int low = 100, high = 200;  // mild: a missing value is no winter
    // E4.4: for the costs of a campaign. Tenths of a degree; thousandths.
    int mean = 150, snow = 0, drought = 0;
};

// Severity, thousandths; `shelter` already taken off.
[[nodiscard]] int cold_severity(const ClimateExposureRules& rules, int low_tenths);
[[nodiscard]] int heat_severity(const ClimateExposureRules& rules, int high_tenths);
// Millionths of the men lost today for this exposure and severity, before the cap.
[[nodiscard]] int cold_loss_ppm(const ClimateExposureRules& rules, int exposure, int severity);
[[nodiscard]] int heat_loss_ppm(const ClimateExposureRules& rules, int exposure, int severity);

struct ExposureLoss {
    int cold_men = 0, heat_men = 0;
};
// One day. Changes the exposure and what is owed; returns the whole men to take, never more than `men`.
// `apply` false (in battle, or on the close of the month): the exposure runs, no man is taken today.
// E4.4: `extra_cold` and `extra_heat` come off the severity like the shelter (quarters, preparation);
// `extra_vulnerability` hastens the exposure to the cold when fuel and clothing were not provided.
ExposureLoss exposure_day(const ClimateExposureRules& rules, ArmyExposure& exposure, const ThermalDay& thermal, bool sheltered, int fatigue_level, int supply_permille, int men, bool apply, int extra_cold = 0, int extra_heat = 0, int extra_vulnerability = 0);

// Two bodies of men becoming one: exposures weighted by their men; a part keeps what the whole had.
void blend_exposure(ArmyExposure& into, int men_into, const ArmyExposure& from, int men_from);

}  // namespace aeternum::sim

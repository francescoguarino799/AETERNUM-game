#include "world/seasonal_climate.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <numbers>

#include <nlohmann/json.hpp>

namespace aeternum::world {
namespace {

constexpr std::array<double, 12> kDays{31, 28.25, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
constexpr std::array<int, 12> kMidDay{15, 46, 74, 105, 135, 166, 196, 227, 258, 288, 319, 349};  // day of the year of the 15th, as in the examples of FAO-56

double ramp(double x, double from, double to) { return std::clamp((x - from) / (to - from), 0.0, 1.0); }

// Sunset hour angle, FAO-56 equation 25, and the solar declination of the month.
struct SunAngles {
    double phi = 0, delta = 0, sunset = 0, distance = 0;
};
SunAngles sun_angles(double latitude_deg, int month) {
    const double pi = std::numbers::pi;
    SunAngles s;
    s.phi = std::clamp(latitude_deg, -89.9, 89.9) * pi / 180.0;
    const double j = kMidDay[static_cast<std::size_t>(month)];
    s.distance = 1 + 0.033 * std::cos(2 * pi * j / 365);
    s.delta = 0.409 * std::sin(2 * pi * j / 365 - 1.39);
    s.sunset = std::acos(std::clamp(-std::tan(s.phi) * std::tan(s.delta), -1.0, 1.0));
    return s;
}

// Longest run of true across the new year.
int longest_run(const std::array<bool, 12>& on) {
    int best = 0, run = 0;
    for (int i = 0; i < 24; ++i) {
        run = on[static_cast<std::size_t>(i % 12)] ? run + 1 : 0;
        best = std::max(best, run);
    }
    return std::min(best, 12);
}

// Peel et al. 2007, table 1: E, then B, then A, C, D. Summer is the warmer of AMJJAS and ONDJFM.
char koppen_main(const std::array<SeasonalMonth, 12>& m) {
    double cold = 1e9, warm = -1e9, annual_t = 0, annual_p = 0, north_warm = 0, north_rain = 0;
    for (std::size_t i = 0; i < 12; ++i) {
        cold = std::min(cold, m[i].mean_c);
        warm = std::max(warm, m[i].mean_c);
        annual_t += m[i].mean_c / 12;
        annual_p += m[i].rain_mm;
        if (i >= 3 && i <= 8) {  // April to September
            north_warm += m[i].mean_c;
            north_rain += m[i].rain_mm;
        }
    }
    if (warm < 10) return 'E';
    const bool north_summer = north_warm >= annual_t * 6;
    const double summer_rain = north_summer ? north_rain : annual_p - north_rain;
    const double threshold = annual_t * 20 + (summer_rain >= 0.7 * annual_p ? 280 : summer_rain >= 0.3 * annual_p ? 140 : 0);
    if (annual_p < std::max(threshold, 0.0)) return 'B';
    if (cold >= 18) return 'A';
    return cold > 0 ? 'C' : 'D';
}

double terrain_mix(const TerrainShares& terrain, const SeasonalParams& p) {
    if (terrain.status == DataStatus::Missing) return 1.0;
    double sum = 0, weight = 0;
    for (std::size_t k = 0; k < p.terrain_wetness.size(); ++k) {
        sum += p.terrain_wetness[k] * terrain.share[k];
        weight += terrain.share[k];
    }
    return weight > 0 ? sum / weight : 1.0;
}

}  // namespace

const char* to_string(ClimateBasis b) {
    switch (b) {
        case ClimateBasis::Missing: return "missing";
        case ClimateBasis::ProvinceMean: return "province mean";
        case ClimateBasis::PointSample: return "point sample";
        case ClimateBasis::ElevationBin: return "elevation bin";
    }
    return "?";
}

std::optional<SeasonalParams> load_seasonal_params(const std::filesystem::path& path, std::string& error) {
    std::ifstream in(path);
    if (!in) {
        error = "cannot open " + path.generic_string();
        return std::nullopt;
    }
    try {
        const nlohmann::json j = nlohmann::json::parse(in);
        SeasonalParams p;
        const auto& snow = j.at("snow");
        p.all_snow_below_c = snow.at("all_snow_below_c").get<double>();
        p.all_rain_above_c = snow.at("all_rain_above_c").get<double>();
        p.melt_fraction_max = snow.at("melt_fraction_max").get<double>();
        p.melt_beyond_maximum = snow.at("melt_beyond_maximum").get<bool>();
        p.melt_all_above_c = snow.at("melt_all_above_c").get<double>();
        p.perennial_cap_mm = snow.at("perennial_cap_mm").get<double>();
        p.cover_full_mm = snow.at("cover_full_mm").get<double>();
        const auto& soil = j.at("soil");
        p.soil_capacity_mm = soil.at("capacity_mm").get<double>();
        p.direct_runoff_fraction = soil.at("direct_runoff_fraction").get<double>();
        p.runoff_factor = soil.at("runoff_factor").get<double>();
        p.frozen_month_no_demand = soil.at("frozen_month_no_demand").get<bool>();
        const std::string demand = soil.at("demand").get<std::string>();
        if (demand != "hargreaves" && demand != "hamon") {
            error = path.filename().generic_string() + ": unknown demand method";
            return std::nullopt;
        }
        p.demand = demand == "hamon" ? DemandMethod::Hamon : DemandMethod::Hargreaves;
        p.thaw_from_c = soil.at("thaw_from_c").get<double>();
        p.thaw_to_c = soil.at("thaw_to_c").get<double>();
        p.frost_margin_c = j.at("frost").at("margin_c").get<double>();
        p.sea_ice_coefficient_cm = j.at("frost").at("sea_ice_coefficient_cm").get<double>();
        p.inland_ice_coefficient_cm = j.at("frost").at("inland_ice_coefficient_cm").get<double>();
        const auto& heat = j.at("heat");
        p.thermal_load_from_c = heat.at("load_from_c").get<double>();
        p.thermal_load_to_c = heat.at("load_to_c").get<double>();
        p.hot_c = heat.at("hot_c").get<double>();
        p.hot_margin_c = heat.at("hot_margin_c").get<double>();
        p.min_demand_mm = j.at("drought").at("min_demand_mm").get<double>();
        p.dry_month_ratio = j.at("drought").at("dry_month_ratio").get<double>();
        const auto& mud = j.at("mud");
        p.saturation_from = mud.at("saturation_from").get<double>();
        p.saturation_to = mud.at("saturation_to").get<double>();
        p.wet_input_full_mm_per_day = mud.at("wet_input_full_mm_per_day").get<double>();
        const auto& t = mud.at("terrain_wetness");
        p.terrain_wetness = {t.at("plain").get<double>(), t.at("hill").get<double>(), t.at("plateau").get<double>(), t.at("mountain").get<double>()};
        const bool ok = p.all_snow_below_c < p.all_rain_above_c && p.melt_fraction_max > 0 && p.melt_fraction_max <= 1 && p.melt_all_above_c > p.all_rain_above_c && p.perennial_cap_mm > 0 && p.cover_full_mm > 0 && p.soil_capacity_mm > 0 &&
                        p.direct_runoff_fraction >= 0 && p.direct_runoff_fraction < 1 && p.runoff_factor > 0 && p.runoff_factor <= 1 && p.thaw_from_c < p.thaw_to_c && p.frost_margin_c > 0 && p.hot_margin_c > 0 && p.sea_ice_coefficient_cm > 0 &&
                        p.inland_ice_coefficient_cm > 0 && p.thermal_load_from_c < p.thermal_load_to_c && p.min_demand_mm > 0 && p.dry_month_ratio > 0 && p.dry_month_ratio < 1 && p.saturation_from < p.saturation_to &&
                        p.wet_input_full_mm_per_day > 0;
        if (!ok) {
            error = path.filename().generic_string() + ": a parameter is out of range";
            return std::nullopt;
        }
        return p;
    } catch (const std::exception& e) {
        error = path.filename().generic_string() + ": " + e.what();
        return std::nullopt;
    }
}

SeasonalParams usgs_reference_params(double t_snow_c) {
    SeasonalParams p;
    p.all_snow_below_c = t_snow_c;
    p.all_rain_above_c = 3.3;
    p.melt_fraction_max = 0.5;
    p.melt_beyond_maximum = false;
    p.direct_runoff_fraction = 0.05;
    p.runoff_factor = 0.5;
    p.soil_capacity_mm = 150;
    p.demand = DemandMethod::Hamon;
    p.frozen_month_no_demand = false;
    return p;
}

// FAO-56, equations 21 to 25, in mm of evaporation per day (0.408 x MJ m-2 day-1).
double extraterrestrial_radiation_mm_day(double latitude_deg, int month) {
    const double pi = std::numbers::pi;
    const SunAngles s = sun_angles(latitude_deg, month);
    const double ra = 24 * 60 / pi * 0.0820 * s.distance * (s.sunset * std::sin(s.phi) * std::sin(s.delta) + std::cos(s.phi) * std::cos(s.delta) * std::sin(s.sunset));
    return 0.408 * std::max(ra, 0.0);
}

// 13.97 d D^2 Wt, with D the hours of daylight in units of 12 (FAO-56 equation 34: 24/pi x sunset angle).
double hamon_demand_mm(double mean_c, double latitude_deg, int month) {
    const double daylight = 24 / std::numbers::pi * sun_angles(latitude_deg, month).sunset / 12;
    return 13.97 * kDays[static_cast<std::size_t>(month)] * daylight * daylight * (4.95 * std::exp(0.062 * mean_c) / 100);
}

SeasonalClimate seasonal_climate(const std::array<MonthClimate, 12>& input, double latitude_deg, ClimateBasis basis, double terrain_wetness, const SeasonalParams& p, const ClimateAnomaly* anomaly) {
    SeasonalClimate out;
    for (const MonthClimate& m : input)
        if (m.mean == kNoClimateValue || m.low == kNoClimateValue || m.high == kNoClimateValue || m.rain == kNoClimateValue) return out;
    out.basis = basis;
    auto& months = out.months;
    double coldest = 1e9, warmest = -1e9;
    for (std::size_t i = 0; i < 12; ++i) {
        SeasonalMonth& s = months[i];
        s.mean_c = input[i].mean / 10.0;
        s.low_c = input[i].low / 10.0;
        s.high_c = input[i].high / 10.0;
        s.rain_mm = input[i].rain / 10.0;
        if (anomaly != nullptr) {
            if (anomaly->temperature_c[i]) {
                s.mean_c += *anomaly->temperature_c[i];
                s.low_c += *anomaly->temperature_c[i];
                s.high_c += *anomaly->temperature_c[i];
                s.anomaly_applied = true;
            }
            if (anomaly->rain_ratio[i]) {
                s.rain_mm *= *anomaly->rain_ratio[i];
                s.anomaly_applied = true;
            }
        }
        coldest = std::min(coldest, s.mean_c);
        warmest = std::max(warmest, s.mean_c);
        out.annual_rain_mm += s.rain_mm;
    }
    out.annual_range_c = warmest - coldest;

    // What does not depend on the state of the year before.
    std::array<bool, 12> freezing{};
    for (std::size_t i = 0; i < 12; ++i) {
        SeasonalMonth& s = months[i];
        s.frost_potential = 1 - ramp(s.low_c, -p.frost_margin_c, p.frost_margin_c);
        s.freeze_potential = 1 - ramp(s.high_c, -p.frost_margin_c, p.frost_margin_c);
        s.hot_potential = ramp(s.high_c, p.hot_c - p.hot_margin_c, p.hot_c + p.hot_margin_c);
        s.freezing_degree_days = kDays[i] * std::max(0.0, -s.mean_c);
        s.thermal_load = ramp(s.high_c, p.thermal_load_from_c, p.thermal_load_to_c);
        s.snow_share = 1 - ramp(s.mean_c, p.all_snow_below_c, p.all_rain_above_c);
        s.snowfall_mm = s.rain_mm * s.snow_share;
        // FAO-56 equation 52, or Hamon as in the report. The first needs a positive T + 17.8.
        const double range = std::max(0.0, s.high_c - s.low_c);
        if (p.demand == DemandMethod::Hamon) {
            s.demand_mm = hamon_demand_mm(s.mean_c, latitude_deg, static_cast<int>(i));
        } else {
            s.demand_mm = kDays[i] * 0.0023 * extraterrestrial_radiation_mm_day(latitude_deg, static_cast<int>(i)) * std::max(0.0, s.mean_c + 17.8) * std::sqrt(range);
        }
        if (p.frozen_month_no_demand && s.mean_c <= 0) s.demand_mm = 0;
        freezing[i] = s.mean_c < 0;
        out.freezing_months += freezing[i] ? 1 : 0;
    }
    out.longest_freeze_months = longest_run(freezing);

    // Ice grows through the cold season: from the first month after the warmest to the warmest.
    std::size_t warmest_month = 0;
    for (std::size_t i = 1; i < 12; ++i)
        if (months[i].mean_c > months[warmest_month].mean_c) warmest_month = i;
    double season_fdd = 0;
    for (std::size_t k = 1; k <= 12; ++k) {
        SeasonalMonth& s = months[(warmest_month + k) % 12];
        season_fdd = s.mean_c < 0 ? season_fdd + s.freezing_degree_days : 0;
        s.season_freezing_degree_days = season_fdd;
        s.sea_ice_potential_cm = p.sea_ice_coefficient_cm * std::sqrt(season_fdd);
        s.inland_ice_potential_cm = p.inland_ice_coefficient_cm * std::sqrt(season_fdd);
        out.max_sea_ice_potential_cm = std::max(out.max_sea_ice_potential_cm, s.sea_ice_potential_cm);
        out.max_inland_ice_potential_cm = std::max(out.max_inland_ice_potential_cm, s.inland_ice_potential_cm);
    }

    // Snowpack and soil bucket over the calendar, repeated until a year ends as it began.
    double pack = 0, soil = p.soil_capacity_mm, surplus_store = 0;
    for (int year = 0; year < 200; ++year) {
        const double pack_before = pack, soil_before = soil, store_before = surplus_store;
        for (std::size_t i = 0; i < 12; ++i) {
            SeasonalMonth& s = months[i];
            pack += s.snowfall_mm;
            const double liquid = s.rain_mm - s.snowfall_mm;
            const double melting = s.mean_c < p.all_rain_above_c || !p.melt_beyond_maximum ? p.melt_fraction_max * ramp(s.mean_c, p.all_snow_below_c, p.all_rain_above_c)
                                                                                           : p.melt_fraction_max + (1 - p.melt_fraction_max) * ramp(s.mean_c, p.all_rain_above_c, p.melt_all_above_c);
            s.melt_mm = pack * melting;
            pack -= s.melt_mm;
            if (pack > p.perennial_cap_mm) pack = p.perennial_cap_mm;  // an ice sheet: what falls beyond this leaves as ice
            s.direct_runoff_mm = liquid * p.direct_runoff_fraction;
            const double water = liquid - s.direct_runoff_mm + s.melt_mm;
            s.surplus_mm = 0;
            if (water < s.demand_mm) {
                const double taken = std::min(soil, (s.demand_mm - water) * soil / p.soil_capacity_mm);
                soil -= taken;
                s.evaporation_mm = water + taken;
            } else {
                soil += water - s.demand_mm;
                s.evaporation_mm = s.demand_mm;
                if (soil > p.soil_capacity_mm) {
                    s.surplus_mm = soil - p.soil_capacity_mm;
                    soil = p.soil_capacity_mm;
                }
            }
            surplus_store += s.surplus_mm;
            const double leaving = surplus_store * p.runoff_factor;
            surplus_store -= leaving;
            s.runoff_mm = s.direct_runoff_mm + leaving;
            s.snowpack_mm = pack;
            s.soil = soil / p.soil_capacity_mm;
        }
        if (year > 0 && std::abs(pack - pack_before) < 0.01 && std::abs(soil - soil_before) < 0.01 && std::abs(surplus_store - store_before) < 0.01) break;
    }

    std::array<bool, 12> dry{};
    double least_pack = 1e18;
    for (std::size_t i = 0; i < 12; ++i) {
        SeasonalMonth& s = months[i];
        s.snow_cover = std::min(1.0, s.snowpack_mm / p.cover_full_mm);
        s.drought = s.demand_mm < p.min_demand_mm ? 0.0 : std::clamp(1 - s.evaporation_mm / s.demand_mm, 0.0, 1.0);
        dry[i] = s.demand_mm >= p.min_demand_mm && s.evaporation_mm / s.demand_mm < p.dry_month_ratio;
        const double wet = (s.rain_mm - s.snowfall_mm + s.melt_mm - s.demand_mm) / kDays[i];
        s.saturation_potential = ramp(s.soil, p.saturation_from, p.saturation_to) * ramp(wet, 0, p.wet_input_full_mm_per_day) * ramp(s.mean_c, p.thaw_from_c, p.thaw_to_c);
        s.mud_potential = s.saturation_potential * terrain_wetness;
        least_pack = std::min(least_pack, s.snowpack_mm);
    }
    out.longest_dry_months = longest_run(dry);
    out.perennial_snow = least_pack >= p.cover_full_mm;
    out.koppen_main = koppen_main(months);
    return out;
}

SeasonalClimate province_seasons(const ProvinceClimate& climate, const TerrainShares& terrain, double latitude_deg, int group, const SeasonalParams& p, const ClimateAnomaly* anomaly) {
    if (group < 0 || group >= kClimateGroups || !climate.has_group(group)) return {};
    const double wetness = group == 0 ? terrain_mix(terrain, p) : p.terrain_wetness[static_cast<std::size_t>(group - 1)];
    const ClimateBasis basis = climate.status == DataStatus::Derived ? ClimateBasis::PointSample : ClimateBasis::ProvinceMean;
    return seasonal_climate(climate.groups[static_cast<std::size_t>(group)].months, latitude_deg, basis, wetness, p, anomaly);
}

SeasonalClimate elevation_seasons(const ProvinceClimate& climate, const TerrainShares& terrain, double latitude_deg, int bin, const SeasonalParams& p, const ClimateAnomaly* anomaly) {
    for (const ElevationBinClimate& b : climate.by_elevation)
        if (b.bin == bin) return seasonal_climate(b.months, latitude_deg, ClimateBasis::ElevationBin, terrain_mix(terrain, p), p, anomaly);
    return {};
}

char koppen_main_of_code(int code) {
    if (code >= 1 && code <= 3) return 'A';
    if (code >= 4 && code <= 7) return 'B';
    if (code >= 8 && code <= 16) return 'C';
    if (code >= 17 && code <= 28) return 'D';
    if (code >= 29 && code <= 30) return 'E';
    return '?';
}

}  // namespace aeternum::world

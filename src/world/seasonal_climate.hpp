#pragma once
// Seasonal climate model (E3.3, E3.4, docs/environment.md): what the twelve months of a
// climatology suggest about frost, snow, soil water, wet ground, heat and drought. A pure
// calculation over MonthClimate values. In the simulation only the march reads it. The water
// balance follows McCabe and Markstrom 2007; indices named "potential" are exploratory.
//
// Every result is climatological: the expected state of a calendar month under the
// 1991-2020 reference, or under a documented historical anomaly when one is given. It
// is never the weather of a day: monthly data cannot say which day it snowed.
//
// CHELSA already carries latitude, elevation, distance from the sea and orography. So
// none of them is applied here again: elevation comes in only by reading the months of
// another terrain group or elevation bin of the same province.

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "world/climate.hpp"

namespace aeternum::world {

enum class DemandMethod : std::uint8_t {
    Hargreaves = 0,  // FAO-56 equation 52: uses the daily range CHELSA provides
    Hamon = 1,       // McCabe and Markstrom 2007, equations 7 and 8
};

struct SeasonalParams {
    // Snow: a share of the precipitation between the two temperatures (monthly mean).
    double all_snow_below_c = -1.0, all_rain_above_c = 3.3;
    double melt_fraction_max = 0.5;     // of the pack, in a month at all_rain_above_c
    double melt_all_above_c = 8.0;      // and all of it from this monthly mean (a design choice: the report stops at the maximum)
    bool melt_beyond_maximum = true;    // false: as in the report
    double perennial_cap_mm = 1000.0;   // water equivalent kept in the model: ice sheets would grow without end
    double cover_full_mm = 20.0;        // water equivalent at which the ground counts as fully covered
    // Soil: one bucket.
    double soil_capacity_mm = 150.0;
    double direct_runoff_fraction = 0.05;
    double runoff_factor = 0.5;         // share of the surplus that runs off in a month; the rest carries over
    DemandMethod demand = DemandMethod::Hargreaves;
    bool frozen_month_no_demand = true;  // a design choice; the report's Hamon term stays above zero
    double thaw_from_c = -2.0, thaw_to_c = 3.0;  // monthly mean: frozen ground below, thawed above
    // Exploratory exposure indices: never a count of days. 0 to 1 across threshold +- margin.
    double frost_margin_c = 4.0, hot_c = 35.0, hot_margin_c = 3.0;
    // Stefan 3.5 cm per root of degree-day, by a local coefficient (Frederking 2019):
    // 0.7 on Arctic sea ice, 0.9 at one freshwater lake. Not interchangeable.
    double sea_ice_coefficient_cm = 2.45, inland_ice_coefficient_cm = 3.15;
    double thermal_load_from_c = 30.0, thermal_load_to_c = 40.0;  // mean daily maximum
    double min_demand_mm = 5.0;    // evaporative demand below this: drought has no meaning
    double dry_month_ratio = 0.5;  // actual over potential evaporation below this: a dry month
    double saturation_from = 0.5, saturation_to = 1.0;  // share of the soil capacity
    double wet_input_full_mm_per_day = 3.0;
    std::array<double, 4> terrain_wetness{1.0, 0.8, 0.9, 0.5};  // plain, hill, plateau, mountain
};
// Empty optional and a reason when the file is missing, incomplete or out of range.
// The water balance exactly as in McCabe and Markstrom 2007, with its usual values. Tsnow is an
// argument: the report gives -10 C below 1000 m and -1 C above, from gauges in the United States.
[[nodiscard]] SeasonalParams usgs_reference_params(double t_snow_c);
[[nodiscard]] std::optional<SeasonalParams> load_seasonal_params(const std::filesystem::path& path, std::string& error);

// What the numbers rest on. Kept with the result so that no use can mistake one for another.
enum class ClimateBasis : std::uint8_t {
    Missing = 0,
    ProvinceMean = 1,   // spatial mean of the CHELSA cells of a province or terrain group
    PointSample = 2,    // the one cell under the label point of a tiny province
    ElevationBin = 3,   // CHELSA cells stratified by elevation: a local estimate inside the province
};
[[nodiscard]] const char* to_string(ClimateBasis b);

// A difference from the reference, for one place in one year, from a reconstruction.
// Filled from climate_history.aehist by world::year_anomaly (docs/environment.md).
struct ClimateAnomaly {
    std::array<std::optional<double>, 12> temperature_c{};  // added to mean, low and high
    std::array<std::optional<double>, 12> rain_ratio{};     // multiplies the precipitation
};

struct SeasonalMonth {
    double mean_c = 0, low_c = 0, high_c = 0, rain_mm = 0;
    bool anomaly_applied = false;  // false: the modern reference, whatever the year
    // Frost. Exposure of the month, 0 to 1: monthly data say nothing of how many days froze.
    double frost_potential = 0;    // from the mean daily minimum
    double freeze_potential = 0;   // from the mean daily maximum: cold that lasts through the day
    double freezing_degree_days = 0;         // of this month, from the monthly mean
    double season_freezing_degree_days = 0;  // of the cold season so far
    double sea_ice_potential_cm = 0;         // only where there is salt water to freeze
    double inland_ice_potential_cm = 0;      // still fresh water: coefficient from one lake
    // Snow.
    double snow_share = 0;         // 0-1, share of the month's precipitation falling as snow
    double snowfall_mm = 0;        // water equivalent
    double snowpack_mm = 0;        // water equivalent at the end of the month
    double snow_cover = 0;         // 0-1, potential cover at the end of the month
    double melt_mm = 0;
    // Water.
    double demand_mm = 0;          // potential evaporation (Hargreaves)
    double evaporation_mm = 0;     // actual
    double soil = 0;               // 0-1, share of the capacity at the end of the month
    double surplus_mm = 0;         // beyond the capacity this month
    double direct_runoff_mm = 0;   // share of the rain that never reaches the soil
    double runoff_mm = 0;          // direct runoff plus what leaves the surplus
    // Exploratory indices, 0-1. None is an observation: soil above is the water balance.
    double saturation_potential = 0;  // wet soil, water still arriving, ground not frozen
    double mud_potential = 0;         // the same scaled by terrain: not trafficability, there is no soil type or drainage
    double thermal_load = 0;          // air temperature only: not a physiological index, there is no humidity
    double hot_potential = 0;         // exposure to maxima around hot_c
    double drought = 0;               // 1 - evaporation / demand
};

struct SeasonalClimate {
    ClimateBasis basis = ClimateBasis::Missing;
    std::array<SeasonalMonth, 12> months{};
    double annual_range_c = 0;      // warmest month minus coldest month
    double annual_rain_mm = 0;
    int freezing_months = 0;        // monthly mean below 0 C
    int longest_freeze_months = 0;  // consecutive, across the new year
    int longest_dry_months = 0;     // consecutive, across the new year
    bool perennial_snow = false;    // the model keeps snow through the warmest month
    double max_sea_ice_potential_cm = 0, max_inland_ice_potential_cm = 0;
    char koppen_main = '?';         // A B C D E from these same months (Peel et al. 2007)
};

[[nodiscard]] double extraterrestrial_radiation_mm_day(double latitude_deg, int month);  // month 0-11
[[nodiscard]] double hamon_demand_mm(double mean_c, double latitude_deg, int month);     // McCabe and Markstrom 2007, equations 7 and 8

// One set of twelve months. `terrain_wetness` scales the mud index only.
// Missing when a month has no value. `anomaly`, when given, changes only the months it has.
[[nodiscard]] SeasonalClimate seasonal_climate(const std::array<MonthClimate, 12>& months, double latitude_deg, ClimateBasis basis, double terrain_wetness, const SeasonalParams& params,
                                               const ClimateAnomaly* anomaly = nullptr);

// Group: 0 the province, 1-4 plain, hill, plateau, mountain. Missing when it has no such group.
[[nodiscard]] SeasonalClimate province_seasons(const ProvinceClimate& climate, const TerrainShares& terrain, double latitude_deg, int group, const SeasonalParams& params,
                                               const ClimateAnomaly* anomaly = nullptr);
// A local estimate: the cells of one elevation bin of the province. Missing when it has none:
// a bin without cells is never extrapolated with a lapse rate.
[[nodiscard]] SeasonalClimate elevation_seasons(const ProvinceClimate& climate, const TerrainShares& terrain, double latitude_deg, int bin, const SeasonalParams& params,
                                                const ClimateAnomaly* anomaly = nullptr);

// Main class of Beck et al. 2018 legend codes 1-30: A B C D E, '?' outside.
[[nodiscard]] char koppen_main_of_code(int code);

}  // namespace aeternum::world

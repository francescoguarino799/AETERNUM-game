#pragma once
// Checks of the seasonal climate model against the real data (E3.3): the report of
// `aeternum_import climate-model` and the numbers the tests hold it to. Reads nothing
// but its arguments, and writes nothing.

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "world/climate.hpp"
#include "world/environment.hpp"
#include "world/seasonal_climate.hpp"
#include "world/world_map.hpp"

namespace aeternum::importer {

struct ClimateStation {
    std::string id, name, province;
    int elevation_m = 0;
    std::array<double, 3> jan{}, jul{};  // mean, mean daily minimum, mean daily maximum, degrees C
    double annual_mm = 0;
};
[[nodiscard]] std::optional<std::vector<ClimateStation>> load_climate_stations(const std::filesystem::path& path, std::string& error);

struct StationCheck {
    std::string id;
    bool bin_found = false;
    double jan_error = 0, jul_error = 0;  // model minus station, elevation bin of the station
    double jan_province_error = 0, jul_province_error = 0;  // the same with the mean of the whole province
    double rain_ratio = 0;                // model over station, elevation bin
};

struct WorstLink {
    std::string a, b;
    double difference_c = 0, elevation_km = 0;
};

struct ClimateValidation {
    std::size_t provinces = 0, province_means = 0, point_samples = 0, missing = 0;
    std::vector<StationCheck> stations;
    // Hemispheres: the warmest month of provinces beyond the tropics.
    std::size_t north_checked = 0, north_summer_ok = 0, south_checked = 0, south_summer_ok = 0;
    // Köppen main class from these months against the dominant class of Beck et al. 2018.
    std::size_t koppen_checked = 0, koppen_same = 0;
    std::array<std::array<std::size_t, 5>, 5> koppen_table{};  // Beck ABCDE x model ABCDE
    // Within-province gradient of the temperature with elevation (CHELSA itself, no correction).
    std::size_t gradient_provinces = 0;
    double gradient_median_jan = 0, gradient_median_jul = 0;  // degrees C per km, cooling positive
    double gradient_alps_jul = 0;
    // Provinces with both groups: plain minus mountain, July.
    std::size_t plain_mountain_checked = 0, plain_warmer = 0;
    // Temperate belt, by the median distance from open water: mean annual range.
    std::array<double, 4> range_by_distance{};
    std::array<std::size_t, 4> count_by_distance{};
    // Adjacent provinces.
    std::size_t links_checked = 0, links_over_5c = 0, links_unexplained = 0;
    std::size_t compact_links = 0, compact_unexplained = 0;  // both provinces under about 35 000 km2
    double link_p50 = 0, link_p99 = 0;
    std::vector<WorstLink> worst_links;
    // Rain and soil.
    double wet_mean_soil = 0, dry_mean_soil = 0;  // annual rain over 1500 mm and under 250 mm
    std::size_t order_violations = 0;             // low > mean or mean > high
    // Perennial snow of the model against permanent ice seen by WorldCover (a separate source).
    std::size_t ice_provinces = 0, ice_and_perennial = 0;  // over half of the province in ice
    std::size_t perennial_without_ice = 0;                 // perennial, with under a tenth in ice
    std::string perennial_without_ice_names;
    // Lowest elevation bin the model keeps snow through the year; -1 none.
    struct Snowline {
        std::string province;
        int lower_edge_m = -1;
    };
    std::vector<Snowline> snowlines;
    struct Sensitivity {
        std::string parameter;
        double saturation = 0, drought = 0, snowpack_mm = 0, frost = 0;  // mean absolute change per province-month, parameter +-20 %, the larger
    };
    std::vector<Sensitivity> sensitivity;
    // The water balance as in McCabe and Markstrom 2007, against the configuration in use.
    struct UsgsVariant {
        std::string name;
        double demand_ratio = 0;           // annual demand, all provinces, over the configuration in use
        double snowpack_change_mm = 0;     // mean absolute, per province-month
        double soil_change = 0;            // mean absolute, per province-month
        std::size_t perennial = 0, ice_and_perennial = 0, perennial_without_ice = 0;
        double moscow_april_mm = 0, moscow_july_mm = 0, moscow_snow_share_march = 0;
        int valais_line_m = -1;
    };
    std::vector<UsgsVariant> usgs;
    std::size_t perennial = 0, inactive = 0;      // perennial snow; months with values out of 0-1
    std::uint64_t fingerprint = 0;                // of every number computed, in the order of the map
    std::string report;
};

[[nodiscard]] ClimateValidation validate_climate_model(const world::WorldMap& map, const world::EnvironmentDb& environment, const world::ClimateDb& climate, const world::SeasonalParams& params,
                                                       const std::vector<ClimateStation>& stations);

}  // namespace aeternum::importer

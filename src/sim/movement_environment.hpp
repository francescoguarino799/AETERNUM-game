#pragma once
// What geography and season do to the time of a leg of march (E4.1, docs/military.md,
// "Ambiente e movimento"). Reads the static geography, the monthly climate and the
// historical anomalies the importer built, and only them; nothing here is saved.
//
//   days = base x geography x altitude x climate + crossing
//
// Each source feeds one component only, so no effect counts twice: terrain and wetland shares
// the geography; the height of the passage and the range the altitude; snow, frost and wet ground
// the climate; rivers the crossing. Every factor is at least 1, so a leg is never shorter than its
// base and A* stays exact; every factor has a ceiling, so no leg is ever closed.
//
// The numbers are monthly: the expected state of a calendar month, never the weather of a day. A
// month's value holds at its middle and the days between two middles interpolate, which smooths
// the change of month and adds no information. mud_potential and the other "potential" indices are
// exploratory: their weights here are gameplay choices, not measures of trafficability.

#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>

#include <vector>

#include "geo/issues.hpp"
#include "sim/movement_graph.hpp"
#include "world/climate.hpp"
#include "world/climate_history.hpp"
#include "world/environment.hpp"
#include "world/seasonal_climate.hpp"

namespace aeternum::world {
struct WorldMap;
}

namespace aeternum::sim {

// data/rules/military.json, movement.environment. Each value is classified in that file.
struct MovementEnvironmentRules {
    bool enabled = false;  // without the section: the base cost, as before E4.1
    bool use_history = true;
    // Geography. Terrain order: plain, hill, plateau, mountain.
    std::array<double, 4> terrain_factor{1.0, 1.2, 1.1, 1.5};
    std::array<double, 4> route_preference{1.0, 0.8, 0.9, 0.4};  // an army keeps to the low ground: weight on each class's area
    double wetland_factor = 2.0;                                 // on the share of wetland
    // Altitude.
    double climb_km_per_1000m = 8.33;   // extra distance per 1000 m climbed to the passage
    double high_from_m = 1500, high_per_1000m = 0.15;  // on the stretch of the passage
    double range_factor = 1.15;         // a range separates the two provinces
    double max_altitude_factor = 4.0;
    // The stretch of a leg spent on the passage.
    double passage_from_m = 1000, passage_km = 25, max_passage_share = 0.5;
    // Climate. Terrain order as above.
    std::array<double, 4> snow_cover{0.3, 0.45, 0.45, 0.8};
    std::array<double, 4> snow_depth{0.2, 0.25, 0.25, 0.4};
    double deep_snow_mm = 200;
    double freeze = 0.1;
    double mud = 0.5;
    double wetland_mud = 0.5;      // more mud with the share of wetland
    double bare_drainage = 0.5;    // less with the share of rock and desert (no soil data: a proxy)
    double passage_snow_cover = 1.5, passage_snow_depth = 0.5;
    double max_climate_factor = 6.0;
    // Crossing, in days. The first class with `from_m` not above the width applies, from the widest.
    struct RiverClass {
        double from_m = 0, days = 0;
    };
    std::vector<RiverClass> river_classes{{800, 3}, {300, 2}, {100, 1}, {30, 0.5}};
    int major_river_rank = 4;  // no measured width: Natural Earth rank at most this
    double major_river_days = 1, minor_river_days = 0.5;
    int along_share_from = 100;     // thousandths of the border within 3 km of the river
    double extra_river_days = 0.25;
    double high_water = 0.5;        // more days in a month of high runoff
    double ice_from_cm = 30, ice_full_cm = 60;  // potential ice, where the monthly mean is below zero
    double ice_relief = 0.5;        // at most this share of the crossing is saved on ice
    double max_total_factor = 12.0;  // of base x geography x altitude x climate over the base
};
// Empty when consistent: factors at least 1, shares in 0-1, limits in order.
[[nodiscard]] std::string check_movement_environment(const MovementEnvironmentRules& rules);

// The time of a leg, by component.
struct LegCost {
    double base_days = 0;
    double geography = 1, altitude = 1, climate = 1;
    double crossing_days = 0;
    double total_days = 0;
    bool anomaly = false;  // a historical anomaly reached this day's value
};

class MovementEnvironment final : public LegTimeModel {
public:
    struct Inputs {
        world::EnvironmentDb environment;
        world::ClimateDb climate;
        std::optional<world::ClimateHistory> history;  // read in the Constrained mode only
        world::SeasonalParams seasonal;
    };
    // The vertices of the graph must be the provinces of the data, in the same order.
    [[nodiscard]] static std::shared_ptr<const MovementEnvironment> build(const MovementGraph& graph, Inputs inputs, const MovementEnvironmentRules& rules, std::string& error);

    [[nodiscard]] double leg_days(int from, int to, double base_days, int day) const override;
    [[nodiscard]] int march_days(int from, int to, double base_days, int first_day, std::int64_t progress) const override;
    [[nodiscard]] int difficulty_permille(int from, int to, int day) const override;
    [[nodiscard]] int harshness_permille(int province, int day) const override;
    [[nodiscard]] ThermalDay thermal_day(int province, int to, int day) const override;
    [[nodiscard]] ThermalDay forecast_day(int province, int day) const override;
    [[nodiscard]] LegCost cost(int from, int to, double base_days, int day) const;
    [[nodiscard]] bool has_history() const { return history_.has_value(); }

private:
    MovementEnvironment() = default;

    // The twelve months of a province, thousandths; reference or one historical year.
    struct ProvinceYear {
        std::array<std::int32_t, 12> ground{};     // climate factor off the passage
        std::array<std::int32_t, 12> high_water{};
        std::array<std::int32_t, 12> ice{};
        std::array<bool, 12> anomaly{};
        std::vector<std::array<std::int32_t, 12>> passage;  // one per entry of Province::bins
        // E4.3: tenths of a degree, on the terrain of the route; a month with no data is mild.
        std::array<std::int32_t, 12> low{}, high{};
        // E4.4: the whole province, for what a campaign costs there. Tenths of a degree; thousandths.
        std::array<std::int32_t, 12> mean{}, snow{}, drought{};
        std::vector<std::array<std::int32_t, 12>> passage_low;
    };
    struct Province {
        std::array<double, 4> weight{};  // of each terrain on the route
        double geography = 1;
        std::vector<std::uint8_t> bins;  // the elevation bins some passage of it uses
        std::shared_ptr<const ProvinceYear> reference;
        std::vector<std::pair<int, std::shared_ptr<const ProvinceYear>>> years;  // the latest few
    };
    struct Link {
        int other = 0;
        double km = 0;
        double geography = 1;
        double altitude = 1;  // in this direction: the climb differs
        double passage_share = 0;
        int passage_from = -1, passage_to = -1;  // index in each side's bins; -1 none
        double crossing_days = 0;
    };
    struct MonthValue {
        std::int32_t climate = 1000, crossing = 1000;  // thousandths of the factor; of the days
        bool anomaly = false;
    };

    [[nodiscard]] std::shared_ptr<const ProvinceYear> make_year(int province, const world::ClimateAnomaly* anomaly) const;
    [[nodiscard]] const ProvinceYear& year_of(int province, int year) const;
    [[nodiscard]] MonthValue month_value(int from, const Link& link, int year, int month) const;
    [[nodiscard]] LegCost combine(const Link& link, double base_days, const MonthValue& v0, const MonthValue& v1, int numerator, int denominator) const;
    [[nodiscard]] const Link* find_link(int from, int to) const;

    MovementEnvironmentRules rules_;
    world::SeasonalParams seasonal_;
    world::EnvironmentDb environment_;
    world::ClimateDb climate_;
    std::optional<world::ClimateHistory> history_;
    std::vector<double> latitude_;
    std::vector<std::vector<Link>> links_;
    // The years are computed when first read: pure, so the order does not matter. Not for several
    // threads: the simulation has one.
    mutable std::vector<Province> provinces_;
};

// Reads data/geo/build/{environment.aeenv, climate.aeclim, climate_history.aehist} and
// data/geo/climate_model.json and sets the model of the graph. Off in the rules: nothing happens.
// When data are missing or built for another map it warns and leaves the base cost; without the
// history alone it keeps the modern reference.
void attach_movement_environment(MovementGraph& graph, const std::filesystem::path& root, const MovementEnvironmentRules& rules, geo::IssueLog& log);

}  // namespace aeternum::sim

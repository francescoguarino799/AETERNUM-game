// Seasonal climate model (E3.3, docs/environment.md). Hand-made months check the arithmetic;
// the real climate.aeclim checks the geography. The ranges come from the station normals in
// data/geo/climate_stations.json and from the sources named beside each test.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <string>

#include "importer/climate_validation.hpp"
#include "test_support.hpp"
#include "world/climate.hpp"
#include "world/environment.hpp"
#include "world/seasonal_climate.hpp"
#include "world/world_map_io.hpp"

namespace aeternum {
namespace {

using world::ClimateBasis;
using world::MonthClimate;
using world::SeasonalClimate;
using world::SeasonalParams;

std::array<MonthClimate, 12> flat(double mean, double rain_mm) {
    std::array<MonthClimate, 12> out;
    for (auto& m : out) {
        m.mean = static_cast<std::int16_t>(std::lround(mean * 10));
        m.low = static_cast<std::int16_t>(std::lround((mean - 4) * 10));
        m.high = static_cast<std::int16_t>(std::lround((mean + 4) * 10));
        m.rain = static_cast<std::int16_t>(std::lround(rain_mm * 10));
    }
    return out;
}

// A year from -10 C in January to +20 C in July, north of the equator.
std::array<MonthClimate, 12> seasons_of_the_north(double rain_mm) {
    constexpr std::array<double, 12> mean{-10, -8, -2, 6, 13, 18, 20, 18, 12, 5, -2, -8};
    auto out = flat(0, rain_mm);
    for (std::size_t i = 0; i < 12; ++i) {
        out[i].mean = static_cast<std::int16_t>(mean[i] * 10);
        out[i].low = static_cast<std::int16_t>((mean[i] - 4) * 10);
        out[i].high = static_cast<std::int16_t>((mean[i] + 4) * 10);
    }
    return out;
}

SeasonalClimate run(const std::array<MonthClimate, 12>& months, double lat = 50) { return world::seasonal_climate(months, lat, ClimateBasis::ProvinceMean, 1.0, SeasonalParams{}); }

TEST(SeasonalModel, AMonthWithoutAValueLeavesEverythingMissing) {
    auto months = flat(10, 50);
    months[4].rain = world::kNoClimateValue;
    EXPECT_EQ(run(months).basis, ClimateBasis::Missing);
}

TEST(SeasonalModel, SnowAndRainSplitOnTheThresholds) {
    EXPECT_DOUBLE_EQ(run(flat(-1.0, 50)).months[0].snow_share, 1.0);
    EXPECT_DOUBLE_EQ(run(flat(3.3, 50)).months[0].snow_share, 0.0);
    EXPECT_NEAR(run(flat(1.15, 50)).months[0].snow_share, 0.5, 0.03);  // tenths of a degree in the file
}

TEST(SeasonalModel, NothingEvaporatesFromAFrozenMonth) {
    const auto s = run(seasons_of_the_north(40));
    EXPECT_DOUBLE_EQ(s.months[0].demand_mm, 0.0);
    EXPECT_DOUBLE_EQ(s.months[0].drought, 0.0);
    EXPECT_GT(s.months[6].demand_mm, 50.0);
}

TEST(SeasonalModel, TheWaterOfAYearIsAccountedFor) {
    const auto s = run(seasons_of_the_north(60));
    double in = 0, out = 0;
    for (const auto& m : s.months) {
        in += m.rain_mm;
        out += m.evaporation_mm + m.runoff_mm;
    }
    EXPECT_NEAR(in, out, 0.1);  // once the year repeats, what falls leaves
}

TEST(SeasonalModel, SnowpackGrowsInWinterAndIsGoneInSummer) {
    const auto s = run(seasons_of_the_north(60));
    EXPECT_GT(s.months[1].snowpack_mm, s.months[11].snowpack_mm);
    EXPECT_DOUBLE_EQ(s.months[7].snowpack_mm, 0.0);
    EXPECT_FALSE(s.perennial_snow);
    EXPECT_GT(s.months[3].melt_mm, 0.0);
}

TEST(SeasonalModel, AnIceSheetStopsAtTheCapAndIsPerennial) {
    const auto s = run(flat(-20, 50));
    EXPECT_TRUE(s.perennial_snow);
    EXPECT_DOUBLE_EQ(s.months[6].snowpack_mm, SeasonalParams{}.perennial_cap_mm);
    EXPECT_EQ(s.longest_freeze_months, 12);
    EXPECT_DOUBLE_EQ(s.months[6].mud_potential, 0.0);
}

TEST(SeasonalModel, ColdRunsAcrossTheNewYearAndIceFollowsStefan) {
    const auto s = run(seasons_of_the_north(40));
    EXPECT_EQ(s.freezing_months, 5);
    EXPECT_EQ(s.longest_freeze_months, 5);  // Nov, Dec, Jan, Feb, Mar
    const double fdd = 30 * 2 + 31 * 8 + 31 * 10 + 28.25 * 8 + 31 * 2;
    EXPECT_NEAR(s.months[2].season_freezing_degree_days, fdd, 0.01);
    EXPECT_DOUBLE_EQ(s.months[3].season_freezing_degree_days, 0.0);
}

// An exposure of the month, 0 to 1. Monthly data do not say how many days froze: no day count.
TEST(SeasonalModel, FrostIsAnExposureNotACountOfDays) {
    EXPECT_DOUBLE_EQ(run(flat(30, 50)).months[0].frost_potential, 0.0);
    EXPECT_NEAR(run(flat(4, 50)).months[0].frost_potential, 0.5, 1e-9);  // minimum exactly 0 C
    EXPECT_DOUBLE_EQ(run(flat(-30, 50)).months[0].frost_potential, 1.0);
    EXPECT_LE(run(flat(-30, 50)).months[0].freeze_potential, 1.0);
    EXPECT_DOUBLE_EQ(run(flat(30, 50)).months[0].freeze_potential, 0.0);
    EXPECT_LE(run(flat(50, 50)).months[0].hot_potential, 1.0);
}

// Soil is the water balance; saturation adds the water arriving and thaw; only the last names
// the ground, and it is a potential: there is no soil type, drainage or timing of the rain.
TEST(SeasonalModel, SoilWaterSaturationAndMudAreThreeThings) {
    auto months = flat(8, 300);
    const auto wet = run(months);
    EXPECT_DOUBLE_EQ(wet.months[0].soil, 1.0);
    EXPECT_GT(wet.months[0].saturation_potential, 0.9);
    auto after_the_rain = seasons_of_the_north(120);
    for (auto& m : after_the_rain) m.rain = 900;  // 90 mm: the soil is full in autumn, little arrives beyond the demand
    const auto calm = run(after_the_rain);
    double soil_only = 0;
    for (const auto& m : calm.months) soil_only = std::max(soil_only, m.soil - m.saturation_potential);
    EXPECT_GT(soil_only, 0.3);
    const auto mountain = world::seasonal_climate(months, 50, ClimateBasis::ProvinceMean, 0.5, SeasonalParams{});
    EXPECT_DOUBLE_EQ(mountain.months[0].saturation_potential, wet.months[0].saturation_potential);
    EXPECT_NEAR(mountain.months[0].mud_potential, wet.months[0].mud_potential * 0.5, 1e-9);
}

// Air temperature alone: the load is the same at any humidity, because humidity is not an input.
TEST(SeasonalModel, ThermalLoadIsAirTemperatureOnly) {
    auto hot = flat(32, 300), dry = flat(32, 0);
    const auto a = run(hot), b = run(dry);
    EXPECT_DOUBLE_EQ(a.months[6].thermal_load, b.months[6].thermal_load);
    EXPECT_DOUBLE_EQ(a.months[6].hot_potential, b.months[6].hot_potential);
    EXPECT_NEAR(a.months[6].thermal_load, 0.6, 1e-9);  // maximum 36 C between 30 and 40
}

TEST(SeasonalModel, SeaIceAndInlandIceKeepTheirOwnCoefficients) {
    const auto s = run(seasons_of_the_north(40));
    const double fdd = s.months[2].season_freezing_degree_days;
    EXPECT_GT(fdd, 0.0);
    EXPECT_NEAR(s.months[2].sea_ice_potential_cm, 3.5 * 0.7 * std::sqrt(fdd), 1e-9);    // Arctic sea ice
    EXPECT_NEAR(s.months[2].inland_ice_potential_cm, 3.5 * 0.9 * std::sqrt(fdd), 1e-9);  // Baker Lake
    EXPECT_GT(s.max_inland_ice_potential_cm, s.max_sea_ice_potential_cm);
}

// McCabe and Markstrom 2007, written out again from the report, equation by equation. The
// model with the report's configuration must give the same numbers.
struct UsgsMonth {
    double snow = 0, melt = 0, dro = 0, pet = 0, aet = 0, soil = 0, surplus = 0, runoff = 0;
};
std::array<UsgsMonth, 12> usgs_by_hand(const std::array<MonthClimate, 12>& input, double lat, double t_snow) {
    const double t_rain = 3.3, meltmax = 0.5, drofrac = 0.05, rfactor = 0.5, stc = 150;
    double snostor = 0, st = stc, stored = 0;
    std::array<UsgsMonth, 12> out;
    for (int year = 0; year < 200; ++year) {
        for (std::size_t i = 0; i < 12; ++i) {
            UsgsMonth& u = out[i];
            const double t = input[i].mean / 10.0, p = input[i].rain / 10.0;
            const double p_snow = t <= t_snow ? p : t >= t_rain ? 0.0 : p * (t_rain - t) / (t_rain - t_snow);  // (1)
            const double p_rain = p - p_snow;                                                                  // (2)
            u.dro = p_rain * drofrac;                                                                          // (3)
            const double p_remain = p_rain - u.dro;                                                            // (4)
            snostor += p_snow;
            const double smf = std::clamp((t - t_snow) / (t_rain - t_snow) * meltmax, 0.0, meltmax);  // (5)
            u.melt = snostor * smf;                                                                   // (6)
            snostor -= u.melt;
            const double p_total = p_remain + u.melt;
            u.pet = world::hamon_demand_mm(t, lat, static_cast<int>(i));  // (7), (8): checked by hand below
            u.surplus = 0;
            if (p_total < u.pet) {
                const double withdrawn = std::abs(p_total - u.pet) * st / stc;  // (9)
                const double taken = std::min(st, withdrawn);
                st -= taken;
                u.aet = p_total + taken;
            } else {
                st += p_total - u.pet;
                u.aet = u.pet;
                if (st > stc) {
                    u.surplus = st - stc;
                    st = stc;
                }
            }
            stored += u.surplus;
            const double ro = stored * rfactor;
            stored -= ro;
            u.runoff = u.dro + ro;
            u.soil = st / stc;
            u.snow = snostor;
        }
    }
    return out;
}

TEST(SeasonalModelUsgs, TheModelGivesTheNumbersOfTheReportEquations) {
    for (const double t_snow : {-1.0, -10.0}) {
        const auto months = seasons_of_the_north(70);
        const auto hand = usgs_by_hand(months, 52, t_snow);
        const auto model = world::seasonal_climate(months, 52, ClimateBasis::ProvinceMean, 1.0, world::usgs_reference_params(t_snow));
        for (std::size_t i = 0; i < 12; ++i) {
            EXPECT_NEAR(model.months[i].snowpack_mm, hand[i].snow, 0.02) << i;
            EXPECT_NEAR(model.months[i].melt_mm, hand[i].melt, 0.02) << i;
            EXPECT_NEAR(model.months[i].direct_runoff_mm, hand[i].dro, 1e-6) << i;
            EXPECT_NEAR(model.months[i].demand_mm, hand[i].pet, 1e-9) << i;
            EXPECT_NEAR(model.months[i].evaporation_mm, hand[i].aet, 0.02) << i;
            EXPECT_NEAR(model.months[i].soil, hand[i].soil, 2e-4) << i;
            EXPECT_NEAR(model.months[i].runoff_mm, hand[i].runoff, 0.02) << i;
        }
    }
}

TEST(SeasonalModelUsgs, HamonIsTheFormulaOfTheReport) {
    // At the equator the day lasts 12 hours, D = 1: 13.97 x 31 x 1 x 4.95 x exp(0.062 x 20) / 100.
    EXPECT_NEAR(world::hamon_demand_mm(20, 0, 0), 13.97 * 31 * 4.95 * std::exp(1.24) / 100, 1e-9);
    EXPECT_NEAR(world::hamon_demand_mm(20, 0, 0), 74.08, 0.05);
    EXPECT_DOUBLE_EQ(world::hamon_demand_mm(10, 80, 11), 0.0);  // polar night
    EXPECT_GT(world::hamon_demand_mm(10, 60, 5), world::hamon_demand_mm(10, 60, 11));
    EXPECT_GT(world::hamon_demand_mm(-5, 40, 0), 0.0);  // unlike the configuration in use, it never stops
}

TEST(SeasonalModelUsgs, TheSharesOfTheReportAreLinearBetweenTheThresholds) {
    const auto p = world::usgs_reference_params(-10);
    const auto mid = world::seasonal_climate(flat(-3.35, 100), 45, ClimateBasis::ProvinceMean, 1.0, p);
    EXPECT_NEAR(mid.months[0].snow_share, 0.5, 0.01);  // the file holds tenths of a degree
    const auto melting = world::seasonal_climate(flat(25, 100), 45, ClimateBasis::ProvinceMean, 1.0, p);
    EXPECT_DOUBLE_EQ(melting.months[0].snow_share, 0.0);
    auto with_snow = seasons_of_the_north(60);
    const auto capped = world::seasonal_climate(with_snow, 52, ClimateBasis::ProvinceMean, 1.0, world::usgs_reference_params(-1));
    EXPECT_GT(capped.months[7].snowpack_mm, 0.0);  // the maximum of 0.5 leaves a remnant of snow in summer
    const auto full = world::seasonal_climate(with_snow, 52, ClimateBasis::ProvinceMean, 1.0, SeasonalParams{});
    EXPECT_DOUBLE_EQ(full.months[7].snowpack_mm, 0.0);  // the configuration in use melts it all
}

TEST(SeasonalModelUsgs, LimitsAndUnitsHold) {
    for (const double t_snow : {-1.0, -10.0}) {
        const auto s = world::seasonal_climate(seasons_of_the_north(70), 52, ClimateBasis::ProvinceMean, 1.0, world::usgs_reference_params(t_snow));
        double rain = 0, out = 0;
        for (const auto& m : s.months) {
            EXPECT_GE(m.snowpack_mm, 0.0);
            EXPECT_GE(m.soil, 0.0);
            EXPECT_LE(m.soil, 1.0);
            EXPECT_LE(m.evaporation_mm, m.demand_mm + 1e-9);
            EXPECT_GE(m.runoff_mm, m.direct_runoff_mm - 1e-9);
            rain += m.rain_mm;
            out += m.evaporation_mm + m.runoff_mm;
        }
        EXPECT_NEAR(rain, out, 0.2);  // once the year repeats, what falls leaves
    }
}

TEST(SeasonalModel, RadiationFollowsTheHemisphere) {
    EXPECT_GT(world::extraterrestrial_radiation_mm_day(50, 5), 3 * world::extraterrestrial_radiation_mm_day(50, 11));
    EXPECT_GT(world::extraterrestrial_radiation_mm_day(-50, 11), 3 * world::extraterrestrial_radiation_mm_day(-50, 5));
    EXPECT_NEAR(world::extraterrestrial_radiation_mm_day(80, 11), 0.0, 1e-9);  // polar night
}

TEST(SeasonalModel, MudNeedsWetSoilWaterArrivingAndThawedGround) {
    const auto wet = run(flat(12, 300));
    EXPECT_GT(wet.months[0].mud_potential, 0.9);
    EXPECT_DOUBLE_EQ(run(flat(25, 2)).months[0].mud_potential, 0.0);    // dry
    EXPECT_DOUBLE_EQ(run(flat(-15, 300)).months[0].mud_potential, 0.0); // frozen
    const auto mountain = world::seasonal_climate(flat(12, 300), 50, ClimateBasis::ProvinceMean, 0.5, SeasonalParams{});
    EXPECT_NEAR(mountain.months[0].mud_potential, wet.months[0].mud_potential * 0.5, 1e-9);
}

TEST(SeasonalModel, WithoutAnAnomalyTheResultIsTheReferenceAndSaysSo) {
    const auto months = seasons_of_the_north(50);
    const SeasonalParams p;
    const auto reference = world::seasonal_climate(months, 50, ClimateBasis::ProvinceMean, 1.0, p);
    const world::ClimateAnomaly nothing;
    const auto same = world::seasonal_climate(months, 50, ClimateBasis::ProvinceMean, 1.0, p, &nothing);
    for (std::size_t m = 0; m < 12; ++m) {
        EXPECT_FALSE(reference.months[m].anomaly_applied);
        EXPECT_FALSE(same.months[m].anomaly_applied);
        EXPECT_DOUBLE_EQ(reference.months[m].mud_potential, same.months[m].mud_potential);
    }
}

TEST(SeasonalModel, AnAnomalyChangesOnlyTheMonthsItHas) {
    const auto months = seasons_of_the_north(50);
    world::ClimateAnomaly a;
    a.temperature_c[0] = -2.0;
    a.rain_ratio[6] = 0.5;
    const auto s = world::seasonal_climate(months, 50, ClimateBasis::ProvinceMean, 1.0, SeasonalParams{}, &a);
    EXPECT_DOUBLE_EQ(s.months[0].mean_c, -12.0);
    EXPECT_DOUBLE_EQ(s.months[0].low_c, -16.0);
    EXPECT_DOUBLE_EQ(s.months[0].high_c, -8.0);
    EXPECT_TRUE(s.months[0].anomaly_applied);
    EXPECT_DOUBLE_EQ(s.months[6].rain_mm, 25.0);
    EXPECT_TRUE(s.months[6].anomaly_applied);
    EXPECT_DOUBLE_EQ(s.months[3].mean_c, 6.0);
    EXPECT_FALSE(s.months[3].anomaly_applied);
}

TEST(SeasonalModel, ABinWithoutCellsIsMissingNotExtrapolated) {
    world::ProvinceClimate c;
    c.status = world::DataStatus::Measured;
    c.by_elevation.push_back({3, flat(10, 50)});
    const world::TerrainShares terrain;
    EXPECT_EQ(world::elevation_seasons(c, terrain, 45, 3, SeasonalParams{}).basis, ClimateBasis::ElevationBin);
    EXPECT_EQ(world::elevation_seasons(c, terrain, 45, 4, SeasonalParams{}).basis, ClimateBasis::Missing);
}

TEST(SeasonalModel, GroupsAndBasisFollowTheProvince) {
    world::ProvinceClimate c;
    c.status = world::DataStatus::Derived;
    c.groups[0].share = 1000;
    c.groups[0].months = flat(10, 50);
    const world::TerrainShares terrain;
    EXPECT_EQ(world::province_seasons(c, terrain, 45, 0, SeasonalParams{}).basis, ClimateBasis::PointSample);
    EXPECT_EQ(world::province_seasons(c, terrain, 45, 4, SeasonalParams{}).basis, ClimateBasis::Missing);  // no such group
    c.status = world::DataStatus::Missing;
    EXPECT_EQ(world::province_seasons(c, terrain, 45, 0, SeasonalParams{}).basis, ClimateBasis::Missing);
}

TEST(SeasonalModel, TheCheckedInParametersLoadAndWrongOnesAreRefused) {
    std::string error;
    const auto p = world::load_seasonal_params(test::source_dir() / "data/geo/climate_model.json", error);
    ASSERT_TRUE(p.has_value()) << error;
    const SeasonalParams d;
    EXPECT_DOUBLE_EQ(p->all_rain_above_c, d.all_rain_above_c);
    EXPECT_DOUBLE_EQ(p->melt_all_above_c, d.melt_all_above_c);
    EXPECT_DOUBLE_EQ(p->soil_capacity_mm, d.soil_capacity_mm);
    EXPECT_DOUBLE_EQ(p->sea_ice_coefficient_cm, d.sea_ice_coefficient_cm);
    EXPECT_DOUBLE_EQ(p->inland_ice_coefficient_cm, d.inland_ice_coefficient_cm);
    EXPECT_EQ(p->demand, d.demand);
    EXPECT_DOUBLE_EQ(p->terrain_wetness[3], d.terrain_wetness[3]);
    EXPECT_FALSE(world::load_seasonal_params(test::source_dir() / "data/geo/no_such_file.json", error).has_value());
    const auto dir = test::temp_dir("climate_model_params");
    std::filesystem::create_directories(dir);
    std::ifstream in(test::source_dir() / "data/geo/climate_model.json");
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const auto at = text.find("\"capacity_mm\": 150.0");
    ASSERT_NE(at, std::string::npos);
    text.replace(at, 20, "\"capacity_mm\": -10.0");
    const auto file = dir / "wrong.json";
    std::ofstream(file) << text;
    EXPECT_FALSE(world::load_seasonal_params(file, error).has_value());
    EXPECT_NE(error.find("out of range"), std::string::npos);
}

TEST(SeasonalModel, KoppenMainClassesFollowPeel) {
    EXPECT_EQ(run(flat(26, 200), 0).koppen_main, 'A');
    EXPECT_EQ(run(flat(26, 5), 20).koppen_main, 'B');
    EXPECT_EQ(run(flat(14, 80), 45).koppen_main, 'C');
    EXPECT_EQ(run(seasons_of_the_north(60)).koppen_main, 'D');
    EXPECT_EQ(run(flat(-5, 40), 75).koppen_main, 'E');
    EXPECT_EQ(world::koppen_main_of_code(1), 'A');
    EXPECT_EQ(world::koppen_main_of_code(7), 'B');
    EXPECT_EQ(world::koppen_main_of_code(16), 'C');
    EXPECT_EQ(world::koppen_main_of_code(28), 'D');
    EXPECT_EQ(world::koppen_main_of_code(30), 'E');
    EXPECT_EQ(world::koppen_main_of_code(0), '?');
}

TEST(ClimateFormat, ElevationBinsSurviveTheFileAndOutOfOrderOnesAreRefused) {
    world::ClimateDb db;
    world::ProvinceExtra p;
    p.id = "a";
    p.climate.status = world::DataStatus::Measured;
    p.climate.coverage = 1000;
    p.climate.groups[0].share = 1000;
    p.climate.groups[0].months = flat(10, 50);
    p.climate.by_elevation.push_back({1, flat(9, 60)});
    p.climate.by_elevation.push_back({5, flat(3, 90)});
    db.provinces.push_back(p);
    std::string error;
    const auto back = world::decode_climate(world::encode_climate(db), error);
    ASSERT_TRUE(back.has_value()) << error;
    ASSERT_EQ(back->provinces[0].climate.by_elevation.size(), 2u);
    EXPECT_EQ(back->provinces[0].climate.by_elevation[1].bin, 5);
    EXPECT_EQ(back->provinces[0].climate.by_elevation[1].months[3].mean, 30);
    std::swap(db.provinces[0].climate.by_elevation[0], db.provinces[0].climate.by_elevation[1]);
    EXPECT_FALSE(world::decode_climate(world::encode_climate(db), error).has_value());
    EXPECT_NE(error.find("out of order"), std::string::npos);
}

// --- the real data ---------------------------------------------------------------------

struct RealModel {
    std::optional<world::WorldMap> map;
    std::optional<world::EnvironmentDb> environment;
    std::optional<world::ClimateDb> climate;
    std::optional<SeasonalParams> params;
    std::optional<std::vector<importer::ClimateStation>> stations;
    std::optional<importer::ClimateValidation> validation;
    std::map<std::string, std::size_t> index;
    [[nodiscard]] SeasonalClimate seasons(const std::string& id, int group = 0) const {
        const std::size_t i = index.at(id);
        return world::province_seasons(climate->provinces[i].climate, environment->provinces[i].terrain, map->provinces[i].label_point.lat, group, *params);
    }
};

const RealModel& real_model() {
    static RealModel r;
    static bool tried = false;
    if (tried) return r;
    tried = true;
    std::string error;
    const auto root = test::source_dir();
    r.map = world::read_world_map(root / "data/geo/build/world.aegeo", error);
    r.environment = world::read_environment(root / "data/geo/build/environment.aeenv", error);
    r.climate = world::read_climate(root / "data/geo/build/climate.aeclim", error);
    r.params = world::load_seasonal_params(root / "data/geo/climate_model.json", error);
    r.stations = importer::load_climate_stations(root / "data/geo/climate_stations.json", error);
    if (!r.map || !r.environment || !r.climate || !r.params || !r.stations) return r;
    for (std::size_t i = 0; i < r.climate->provinces.size(); ++i) r.index[r.climate->provinces[i].id] = i;
    const auto lisbon = r.index.find("prt_lisboa");
    if (lisbon == r.index.end() || r.climate->provinces[lisbon->second].climate.status == world::DataStatus::Missing) return r;
    r.validation = importer::validate_climate_model(*r.map, *r.environment, *r.climate, *r.params, *r.stations);
    return r;
}

#define REQUIRE_MODEL()                                                                              \
    const RealModel& r = real_model();                                                               \
    if (!r.validation) {                                                                             \
        GTEST_SKIP() << "real climate not imported: aeternum_import environment after fetch_chelsa"; \
    }                                                                                                \
    const importer::ClimateValidation& v = *r.validation;                                            \
    (void)v

TEST(RealSeasonalModel, BasisSeparatesMeansFromSamples) {
    REQUIRE_MODEL();
    EXPECT_EQ(v.provinces, 2934u);
    EXPECT_EQ(v.province_means, 2932u);
    EXPECT_EQ(v.point_samples, 2u);
    EXPECT_EQ(v.missing, 0u);
    EXPECT_EQ(r.seasons("vatican").basis, ClimateBasis::PointSample);
    EXPECT_EQ(r.seasons("coral_sea_islands").basis, ClimateBasis::PointSample);
    EXPECT_TRUE(r.climate->provinces[r.index.at("vatican")].climate.by_elevation.empty());
    EXPECT_EQ(r.seasons("prt_lisboa").basis, ClimateBasis::ProvinceMean);
}

TEST(RealSeasonalModel, ElevationBinsAddUpToTheProvince) {
    REQUIRE_MODEL();
    int checked = 0, off = 0;
    for (const auto& p : r.climate->provinces) {
        if (p.climate.status != world::DataStatus::Measured || p.climate.coverage < 1000) continue;
        for (const std::size_t m : {std::size_t{0}, std::size_t{6}}) {
            double sum = 0, weight = 0;
            for (const auto& b : p.climate.by_elevation) {
                sum += static_cast<double>(p.elevation.bins[b.bin]) * b.months[m].mean;
                weight += p.elevation.bins[b.bin];
            }
            if (weight < 900) continue;  // tiny bins round to zero in the shares
            ++checked;
            off += std::abs(sum / weight - p.climate.groups[0].months[m].mean) > 5 ? 1 : 0;  // half a degree
        }
    }
    EXPECT_GT(checked, 5000);
    EXPECT_LE(off, checked / 100);
}

// Stations: one point against the cells of its elevation band. In a province smaller than a
// region the two describe the same climate up to the urban effect and the 2' cell: 3 C.
// Large provinces hold a whole climate gradient: 7 C, and they say little about the model.
TEST(RealSeasonalModel, StationsAgreeWithTheirElevationBand) {
    REQUIRE_MODEL();
    const std::set<std::string> regional{"lisbon", "moscow", "innsbruck", "lyon", "gothenburg", "warsaw", "athens", "singapore"};
    ASSERT_EQ(v.stations.size(), 13u);
    double bias = 0;
    int compact = 0;
    for (const auto& s : v.stations) {
        ASSERT_TRUE(s.bin_found) << s.id;
        const double limit = regional.count(s.id) != 0 ? 3.0 : 7.0;
        EXPECT_LE(std::abs(s.jan_error), limit) << s.id;
        EXPECT_LE(std::abs(s.jul_error), limit) << s.id;
        if (regional.count(s.id) != 0) {
            EXPECT_GE(s.rain_ratio, 0.6) << s.id;
            EXPECT_LE(s.rain_ratio, 1.5) << s.id;
            bias += s.jan_error + s.jul_error;
            compact += 2;
        }
    }
    bias /= compact;
    EXPECT_LT(bias, 0.0);  // city stations are warmer than the land around them
    EXPECT_GT(bias, -2.0);
}

TEST(RealSeasonalModel, InTheMountainsTheBandIsRightAndTheProvinceMeanIsNot) {
    REQUIRE_MODEL();
    for (const auto& s : v.stations) {
        if (s.id != "innsbruck") continue;
        EXPECT_LE(std::abs(s.jul_error), 1.5);
        EXPECT_GE(std::abs(s.jul_province_error), 5.0);
    }
}

// CHELSA already has elevation in it: measured here, not added. A second correction would
// double this gradient; 6.5 C per km is the standard atmosphere.
TEST(RealSeasonalModel, TheGradientInsideProvincesIsThatOfCHELSANotASecondOne) {
    REQUIRE_MODEL();
    EXPECT_GE(v.gradient_provinces, 1500u);
    EXPECT_GE(v.gradient_median_jul, 4.0);
    EXPECT_LE(v.gradient_median_jul, 6.5);
    EXPECT_GE(v.gradient_median_jan, 3.5);
    EXPECT_LE(v.gradient_median_jan, 6.5);
    EXPECT_GE(v.gradient_alps_jul, 4.5);
    EXPECT_LE(v.gradient_alps_jul, 6.5);
}

TEST(RealSeasonalModel, SeasonsFollowTheHemisphere) {
    REQUIRE_MODEL();
    EXPECT_GE(v.north_summer_ok * 100, v.north_checked * 99);
    EXPECT_GE(v.south_summer_ok * 100, v.south_checked * 98);
    EXPECT_GT(r.seasons("chl_antofagasta").months[0].mean_c, r.seasons("chl_antofagasta").months[6].mean_c);
    EXPECT_LT(r.seasons("rus_moskva").months[0].mean_c, r.seasons("rus_moskva").months[6].mean_c);
}

// Beck et al. 2018 is a separate map of 1980-2016; it shares no code with this classification.
TEST(RealSeasonalModel, KoppenAgreesWithTheBeckMap) {
    REQUIRE_MODEL();
    EXPECT_GE(v.koppen_checked, 2900u);
    EXPECT_GE(v.koppen_same * 100, v.koppen_checked * 85);
}

TEST(RealSeasonalModel, ContinentalityGrowsAwayFromOpenWater) {
    REQUIRE_MODEL();
    for (std::size_t k = 0; k < 4; ++k) EXPECT_GE(v.count_by_distance[k], 20u);
    for (std::size_t k = 0; k + 1 < 4; ++k) EXPECT_LT(v.range_by_distance[k] + 2, v.range_by_distance[k + 1]);
}

TEST(RealSeasonalModel, PlainsAreWarmerThanMountainsOfTheirProvince) {
    REQUIRE_MODEL();
    EXPECT_GE(v.plain_warmer * 100, v.plain_mountain_checked * 98);
}

// Compact neighbours: nothing but elevation (up to 8 C per km) separates them beyond 5 C. Very
// large provinces do show jumps: their means are a thousand kilometres apart, not a defect.
TEST(RealSeasonalModel, NoUnexplainedJumpBetweenCompactNeighbours) {
    REQUIRE_MODEL();
    EXPECT_GE(v.compact_links, 4000u);
    EXPECT_EQ(v.compact_unexplained, 0u);
    EXPECT_LE(v.link_p50, 2.5);
}

TEST(RealSeasonalModel, IndicesStayInRangeAndTemperaturesInOrder) {
    REQUIRE_MODEL();
    EXPECT_EQ(v.inactive, 0u);
    EXPECT_LE(v.order_violations, 5u);  // tasmax just under tas in Norway, docs/environment.md
}

TEST(RealSeasonalModel, RainFillsTheSoil) {
    REQUIRE_MODEL();
    EXPECT_GT(v.wet_mean_soil, v.dry_mean_soil + 0.5);
    EXPECT_GT(r.seasons("prt_lisboa").months[0].soil, r.seasons("prt_lisboa").months[6].soil + 0.5);
    for (const auto& m : r.seasons("sau_ar_riyad").months) EXPECT_LT(m.mud_potential, 0.05);
    for (const auto& m : r.seasons("singapore").months) EXPECT_GT(m.soil, 0.8);
}

// WorldCover sees the ice from satellites; the model works it out from temperature and rain.
TEST(RealSeasonalModel, PerennialSnowMatchesTheIceSeenByWorldCover) {
    REQUIRE_MODEL();
    EXPECT_GE(v.ice_provinces, 5u);
    EXPECT_EQ(v.ice_and_perennial, v.ice_provinces);
    EXPECT_LE(v.perennial, 20u);
    EXPECT_LE(v.perennial_without_ice, 4u);
}

// The equilibrium line of Alpine glaciers is near 3000 m. The bins are 500 m wide here.
TEST(RealSeasonalModel, TheAlpineSnowlineIsWhereGlaciersAre) {
    REQUIRE_MODEL();
    int alps = 0;
    for (const auto& s : v.snowlines) {
        if (s.province == "che_valais" || s.province == "aosta" || s.province == "aut_tirol" || s.province == "che_graubunden") {
            ++alps;
            EXPECT_GE(s.lower_edge_m, 2500) << s.province;
            EXPECT_LE(s.lower_edge_m, 3500) << s.province;
        }
        if (s.province == "chn_xizang") EXPECT_GE(s.lower_edge_m, 5000);
        if (s.province == "ken_central") EXPECT_EQ(s.lower_edge_m, -1);
    }
    EXPECT_EQ(alps, 4);
}

// The pairs of the design. Station differences: Lisbon - Moscow 18.0 C in January and 3.5 in
// July; Gothenburg - Kiruna 13.2 in January; Athens - Warsaw 11.7 in January.
TEST(RealSeasonalPairs, LisbonAndMoscow) {
    REQUIRE_MODEL();
    const auto lisbon = r.seasons("prt_lisboa"), moscow = r.seasons("rus_moskva");
    EXPECT_GE(lisbon.months[0].mean_c - moscow.months[0].mean_c, 15.0);
    EXPECT_LE(lisbon.months[0].mean_c - moscow.months[0].mean_c, 21.0);
    EXPECT_GE(lisbon.months[6].mean_c - moscow.months[6].mean_c, 0.0);
    EXPECT_LE(lisbon.months[6].mean_c - moscow.months[6].mean_c, 5.0);
    EXPECT_GT(moscow.months[0].snowpack_mm, 50.0);
    EXPECT_DOUBLE_EQ(lisbon.months[0].snowpack_mm, 0.0);
    EXPECT_GT(moscow.months[0].frost_potential, 0.9);
    EXPECT_LT(lisbon.months[0].frost_potential, 0.1);
    EXPECT_GT(moscow.max_inland_ice_potential_cm, 25.0);
    EXPECT_DOUBLE_EQ(lisbon.max_inland_ice_potential_cm, 0.0);
    EXPECT_GT(lisbon.months[6].drought, moscow.months[6].drought + 0.4);
}

TEST(RealSeasonalPairs, TheRussianThawIsTheMuddiestSeason) {
    REQUIRE_MODEL();
    const auto moscow = r.seasons("rus_moskva");
    EXPECT_DOUBLE_EQ(moscow.months[0].mud_potential, 0.0);
    EXPECT_GT(moscow.months[3].mud_potential, 0.5);
    EXPECT_GT(moscow.months[9].mud_potential, moscow.months[6].mud_potential);
    EXPECT_GT(moscow.months[3].melt_mm, moscow.months[3].rain_mm);
}

TEST(RealSeasonalPairs, PoValleyAndTheAlps) {
    REQUIRE_MODEL();
    const auto po = r.seasons("milano"), alps = r.seasons("aosta");
    EXPECT_GE(po.months[6].mean_c - alps.months[6].mean_c, 8.0);
    EXPECT_GE(po.months[0].mean_c - alps.months[0].mean_c, 8.0);
    EXPECT_EQ(po.freezing_months, 0);
    EXPECT_GE(alps.freezing_months, 4);
    EXPECT_GT(alps.months[3].snowpack_mm, 100.0);
    EXPECT_DOUBLE_EQ(po.months[3].snowpack_mm, 0.0);
    EXPECT_GT(alps.annual_rain_mm, po.annual_rain_mm);
}

TEST(RealSeasonalPairs, RhoneValleyAndTheAlps) {
    REQUIRE_MODEL();
    const auto rhone = r.seasons("fra_vaucluse"), alps = r.seasons("che_valais");
    EXPECT_GE(rhone.months[6].mean_c - alps.months[6].mean_c, 8.0);
    EXPECT_LT(rhone.months[0].frost_potential, alps.months[0].frost_potential - 0.3);
    EXPECT_GT(rhone.months[6].drought, alps.months[6].drought + 0.3);
}

TEST(RealSeasonalPairs, SouthernAndNorthernScandinavia) {
    REQUIRE_MODEL();
    const auto south = r.seasons("swe_skane"), north = r.seasons("swe_norrbotten");
    EXPECT_GE(south.months[0].mean_c - north.months[0].mean_c, 8.0);
    EXPECT_LE(south.months[0].mean_c - north.months[0].mean_c, 16.0);
    EXPECT_LE(south.freezing_months, 1);
    EXPECT_GE(north.longest_freeze_months, 5);
    EXPECT_GT(north.months[3].snowpack_mm, south.months[3].snowpack_mm + 100);
}

TEST(RealSeasonalPairs, MediterraneanAndContinentalEurope) {
    REQUIRE_MODEL();
    const auto med = r.seasons("grc_attiki"), land = r.seasons("pol_masovian");
    EXPECT_GE(med.months[0].mean_c - land.months[0].mean_c, 8.0);
    EXPECT_LE(med.months[0].mean_c - land.months[0].mean_c, 14.0);
    EXPECT_GT(med.months[6].drought, land.months[6].drought + 0.4);
    EXPECT_GT(med.months[6].thermal_load, land.months[6].thermal_load);
    EXPECT_EQ(med.koppen_main, 'C');
    EXPECT_EQ(land.koppen_main, 'D');
}

TEST(RealSeasonalPairs, TropicsAndDesert) {
    REQUIRE_MODEL();
    const auto wet = r.seasons("singapore"), desert = r.seasons("sau_ar_riyad");
    EXPECT_LT(wet.annual_range_c, 3.0);
    EXPECT_GT(desert.annual_range_c, 15.0);
    EXPECT_GT(wet.annual_rain_mm, desert.annual_rain_mm * 15);
    EXPECT_EQ(desert.longest_dry_months, 12);
    EXPECT_EQ(wet.longest_dry_months, 0);
    EXPECT_DOUBLE_EQ(desert.months[6].thermal_load, 1.0);
    EXPECT_LT(wet.months[6].thermal_load, 0.1);  // hot and humid: this index knows no humidity
    EXPECT_EQ(wet.koppen_main, 'A');
    EXPECT_EQ(desert.koppen_main, 'B');
}

TEST(RealSeasonalPairs, GreenlandAndTheArctic) {
    REQUIRE_MODEL();
    const auto greenland = r.seasons("grl_kommuneqarfik_sermersooq"), murmansk = r.seasons("rus_murmansk");
    EXPECT_TRUE(greenland.perennial_snow);
    EXPECT_EQ(greenland.koppen_main, 'E');
    EXPECT_FALSE(murmansk.perennial_snow);
    EXPECT_DOUBLE_EQ(murmansk.months[7].snowpack_mm, 0.0);
    EXPECT_LT(greenland.months[6].mean_c, murmansk.months[6].mean_c - 10);
}

TEST(RealSeasonalPairs, ValleyAndHeightsOfTheSameProvinceAreDifferentPlaces) {
    REQUIRE_MODEL();
    const std::size_t i = r.index.at("aut_tirol");
    const auto& c = r.climate->provinces[i].climate;
    const auto& terrain = r.environment->provinces[i].terrain;
    const double lat = r.map->provinces[i].label_point.lat;
    const auto valley = world::elevation_seasons(c, terrain, lat, 2, *r.params);    // 400-600 m
    const auto heights = world::elevation_seasons(c, terrain, lat, 10, *r.params);  // 2500-3000 m
    ASSERT_EQ(valley.basis, ClimateBasis::ElevationBin);
    ASSERT_EQ(heights.basis, ClimateBasis::ElevationBin);
    EXPECT_GT(valley.months[6].mean_c, heights.months[6].mean_c + 6);
    EXPECT_GT(heights.months[5].snowpack_mm, valley.months[5].snowpack_mm);
}

// What the report names: potentials, not days of frost, mud on the ground or physiology.
TEST(RealSeasonalModel, TheReportCallsThingsWhatTheyAre) {
    REQUIRE_MODEL();
    EXPECT_EQ(v.report.find("frost days"), std::string::npos);
    EXPECT_EQ(v.report.find("mud"), std::string::npos);
    EXPECT_EQ(v.report.find("heat stress"), std::string::npos);
    EXPECT_NE(v.report.find("frost potential"), std::string::npos);
    EXPECT_NE(v.report.find("thermal load"), std::string::npos);
    EXPECT_NE(v.report.find("inland ice potential"), std::string::npos);
}

TEST(RealSeasonalModel, TheReportComparesTheBalanceOfTheReference) {
    REQUIRE_MODEL();
    ASSERT_EQ(v.usgs.size(), 2u);
    for (const auto& u : v.usgs) {
        EXPECT_GT(u.demand_ratio, 0.3);
        EXPECT_LT(u.demand_ratio, 2.0);
    }
}

TEST(RealSeasonalModel, TheResultIsDeterministic) {
    REQUIRE_MODEL();
    const auto again = importer::validate_climate_model(*r.map, *r.environment, *r.climate, *r.params, *r.stations);
    EXPECT_EQ(again.fingerprint, v.fingerprint);
    EXPECT_EQ(again.report, v.report);
}

}  // namespace
}  // namespace aeternum

// Historical climate (E3.4, docs/environment.md). The first part uses small hand-made files
// and checks the arithmetic; RealClimateHistory reads the ModE-RA import and is skipped without it.
#include <gtest/gtest.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "geodata/netcdf.hpp"
#include "importer/climate_history.hpp"
#include "test_support.hpp"
#include "world/climate.hpp"
#include "world/climate_history.hpp"
#include "world/environment.hpp"
#include "world/seasonal_climate.hpp"
#include "world/world_map_io.hpp"

namespace aeternum {
namespace {

// --- a classic NetCDF file, big-endian, as the ModE-RA files are --------------------------

struct NcWriter {
    std::string out;
    void u32(std::uint32_t v) {
        for (int s = 24; s >= 0; s -= 8) out.push_back(static_cast<char>((v >> s) & 0xFF));
    }
    void name(const std::string& s) {
        u32(static_cast<std::uint32_t>(s.size()));
        out += s;
        while (out.size() % 4 != 0) out.push_back('\0');
    }
    void text_attribute(const std::string& k, const std::string& v) {
        name(k);
        u32(2);
        name(v);
    }
    void f32(float v) { u32(std::bit_cast<std::uint32_t>(v)); }
    void f64(double v) {
        const auto x = std::bit_cast<std::uint64_t>(v);
        u32(static_cast<std::uint32_t>(x >> 32));
        u32(static_cast<std::uint32_t>(x));
    }
};

// Two records of a 3 x 2 field; coordinates before them; time and field in the records.
std::string small_netcdf() {
    NcWriter w;
    const auto header = [&](std::uint32_t lat_begin, std::uint32_t lon_begin, std::uint32_t time_begin, std::uint32_t field_begin) {
        w.out.clear();
        w.out += "CDF";
        w.out.push_back('\1');
        w.u32(2);
        w.u32(10);
        w.u32(3);
        w.name("time");
        w.u32(0);
        w.name("longitude");
        w.u32(3);
        w.name("latitude");
        w.u32(2);
        w.u32(12);
        w.u32(1);
        w.text_attribute("title", "test");
        w.u32(11);
        w.u32(4);
        const auto variable = [&](const std::string& n, std::vector<std::uint32_t> dims, const std::string& units, std::uint32_t type, std::uint32_t size, std::uint32_t begin) {
            w.name(n);
            w.u32(static_cast<std::uint32_t>(dims.size()));
            for (const auto d : dims) w.u32(d);
            w.u32(12);
            w.u32(1);
            w.text_attribute("units", units);
            w.u32(type);
            w.u32(size);
            w.u32(begin);
        };
        variable("longitude", {1}, "degrees_east", 6, 24, lon_begin);
        variable("latitude", {2}, "degrees_north", 6, 16, lat_begin);
        variable("time", {0}, "hours since 1400-1-1", 6, 8, time_begin);
        variable("temp2", {0, 2, 1}, "K", 5, 24, field_begin);
    };
    header(0, 0, 0, 0);
    const auto size = static_cast<std::uint32_t>(w.out.size());
    header(size + 24, size, size + 40, size + 48);
    for (const double v : {0.0, 10.0, 20.0}) w.f64(v);
    for (const double v : {50.0, 40.0}) w.f64(v);
    for (int r = 0; r < 2; ++r) {
        w.f64(100.0 * r);
        for (int c = 0; c < 6; ++c) w.f32(static_cast<float>(r * 10 + c));
    }
    return w.out;
}

std::filesystem::path save(const std::string& name, const std::string& bytes) {
    const auto dir = test::temp_dir("climate_history");
    std::filesystem::create_directories(dir);
    const auto path = dir / name;
    std::ofstream(path, std::ios::binary) << bytes;
    return path;
}

TEST(NetCdfReader, ReadsDimensionsAttributesCoordinatesAndRecords) {
    std::string error;
    auto nc = geodata::NetCdf::open(save("small.nc", small_netcdf()), error);
    ASSERT_TRUE(nc.has_value()) << error;
    EXPECT_EQ(nc->records(), 2u);
    EXPECT_EQ(nc->dimension("longitude"), 3u);
    EXPECT_EQ(nc->dimension("nothing"), 0u);
    EXPECT_EQ(nc->global_text().at("title"), "test");
    EXPECT_EQ(nc->variable("temp2")->text.at("units"), "K");
    const auto lat = nc->read_all("latitude", error);
    ASSERT_TRUE(lat.has_value()) << error;
    EXPECT_DOUBLE_EQ((*lat)[1], 40.0);
    const auto time = nc->read_all("time", error);
    ASSERT_TRUE(time.has_value()) << error;
    EXPECT_DOUBLE_EQ((*time)[1], 100.0);
    std::vector<float> field;
    ASSERT_TRUE(nc->read_record("temp2", 1, field, error)) << error;
    ASSERT_EQ(field.size(), 6u);
    EXPECT_FLOAT_EQ(field[0], 10.0f);
    EXPECT_FLOAT_EQ(field[5], 15.0f);
    EXPECT_FALSE(nc->read_record("temp2", 2, field, error));
}

TEST(NetCdfReader, RefusesWhatItCannotRead) {
    std::string error;
    EXPECT_FALSE(geodata::NetCdf::open(save("hdf.nc", std::string("\x89HDF\r\n\x1a\n") + std::string(100, '\0')), error).has_value());
    EXPECT_NE(error.find("HDF5"), std::string::npos);
    EXPECT_FALSE(geodata::NetCdf::open(save("other.nc", std::string(100, 'x')), error).has_value());
    EXPECT_FALSE(geodata::NetCdf::open(save("short.nc", small_netcdf().substr(0, 30)), error).has_value());
    auto cut = geodata::NetCdf::open(save("cut.nc", small_netcdf().substr(0, small_netcdf().size() - 8)), error);
    ASSERT_TRUE(cut.has_value()) << error;
    std::vector<float> field;
    EXPECT_FALSE(cut->read_record("temp2", 1, field, error));
    EXPECT_NE(error.find("truncated"), std::string::npos);
}

// --- the bridge ---------------------------------------------------------------------------

TEST(ClimateBridge, TemperatureRemovesTheCommonPeriodAndNothingElse) {
    importer::CellBridge b;
    b.temperature_shift = 0.8;  // anomaly of 1991-2008 is 1.0 over 1901-2000, and CHELSA 1991-2008 is 0.2 under 1991-2020
    EXPECT_DOUBLE_EQ(importer::bridged_temperature(1.0, b), 0.2);
    EXPECT_NEAR(importer::bridged_temperature(-2.0, b), -2.8, 1e-12);
}

TEST(ClimateBridge, RainIsAFactorOnTheScaleOfTheCommonPeriod) {
    importer::CellBridge b;
    b.rain_shift = 5;
    b.rain_scale = 100;
    b.rain_level = 1;
    EXPECT_DOUBLE_EQ(importer::bridged_rain_factor(5, b, 5), 1.0);    // the mean of the common period: the reference
    EXPECT_DOUBLE_EQ(importer::bridged_rain_factor(55, b, 5), 1.5);
    EXPECT_DOUBLE_EQ(importer::bridged_rain_factor(-45, b, 5), 0.5);
    b.rain_level = 0.9;
    EXPECT_DOUBLE_EQ(importer::bridged_rain_factor(5, b, 5), 0.9);
}

TEST(ClimateBridge, RainIsNeverNegativeAndNeverExplodesInADesert) {
    importer::CellBridge desert;
    desert.rain_scale = 10;  // the floor: the true mean is below it
    EXPECT_DOUBLE_EQ(importer::bridged_rain_factor(-500, desert, 5), 0.0);
    EXPECT_DOUBLE_EQ(importer::bridged_rain_factor(1000, desert, 5), 5.0);
    EXPECT_DOUBLE_EQ(importer::bridged_rain_factor(1, desert, 5), 1.1);  // with a mean of 1 mm the bare ratio would be 2
}

TEST(ClimateBridge, AProvinceSharesItsCellsAndTheSharesAddUp) {
    importer::SourceGrid source;
    source.lon = {0, 10, 20, 30};
    source.lat = {40, 30, 20};  // descending, as in many files
    importer::ClimateGrid grid;
    grid.ni = 40;
    grid.nj = 30;
    grid.west = 0;
    grid.north = 40;
    grid.step = 1;
    // One 1-degree cell whose centre is at (5.5, 35.5): between two rows and two columns.
    std::vector<importer::ClimateWeight> cells{{grid.cell(5.5, 35.5), 0, 0, 7}};
    const auto w = importer::source_weights(cells, grid, source, 1, false);
    ASSERT_EQ(w.size(), 4u);
    double total = 0, largest = 0;
    for (const auto& x : w) {
        total += x.weight;
        largest = std::max<double>(largest, x.weight);
    }
    EXPECT_NEAR(total, 1.0, 1e-5);
    EXPECT_NEAR(largest, 0.55 * 0.55, 1e-5);  // 0.55 of the way east, 0.45 of the way south
    const auto block = importer::source_weights(cells, grid, source, 1, true);
    ASSERT_EQ(block.size(), 1u);
    EXPECT_FLOAT_EQ(block[0].weight, 1.0f);
}

TEST(ClimateBridge, LongitudesWrapAroundTheWorld) {
    importer::SourceGrid source;
    source.lon = {0, 90, 180, 270};
    source.lat = {10, -10};
    importer::ClimateGrid grid;
    grid.ni = 360;
    grid.nj = 20;
    grid.west = -180;
    grid.north = 10;
    grid.step = 1;
    std::vector<importer::ClimateWeight> cells{{grid.cell(-1.5, 0.5), 0, 0, 1}};  // just west of Greenwich
    const auto w = importer::source_weights(cells, grid, source, 1, false);
    bool first_column = false, last_column = false;
    for (const auto& x : w) {
        first_column = first_column || x.cell % 4 == 0;
        last_column = last_column || x.cell % 4 == 3;
    }
    EXPECT_TRUE(first_column);
    EXPECT_TRUE(last_column);
}

// --- the file -----------------------------------------------------------------------------

world::ClimateHistory small_history() {
    world::ClimateHistory h;
    h.fingerprint = 11;
    h.climate_fingerprint = 22;
    h.sources.push_back({"a", "b", "c", "d", true});
    h.baseline = "base";
    h.resolution = "res";
    h.citation = "cite";
    h.first_year = 1500;
    h.last_year = 1501;
    h.provinces = {{"p", 3}, {"q", 4}};
    h.months.resize(2 * 24);
    for (std::size_t i = 0; i < h.months.size(); ++i) {
        h.months[i].temperature = static_cast<std::int16_t>(i * 10);
        h.months[i].rain = 1000;
        h.months[i].temperature_remaining = 50;
        h.months[i].rain_remaining = 100;
    }
    return h;
}

TEST(ClimateHistoryFile, SurvivesTheFileAndRefusesDamage) {
    const auto dir = test::temp_dir("climate_history");
    const auto path = dir / "h.aehist";
    const auto h = small_history();
    ASSERT_EQ(world::write_climate_history(path, h), "");
    std::string error;
    const auto back = world::read_climate_history(path, error);
    ASSERT_TRUE(back.has_value()) << error;
    EXPECT_EQ(back->climate_fingerprint, 22u);
    EXPECT_EQ(back->citation, "cite");
    EXPECT_EQ(back->provinces[1].source_cells, 4);
    ASSERT_NE(back->at(1, 1501, 12), nullptr);
    EXPECT_EQ(back->at(1, 1501, 12)->temperature, 470);
    EXPECT_EQ(back->at(1, 1502, 1), nullptr);
    EXPECT_EQ(back->at(1, 1499, 12), nullptr);
    EXPECT_EQ(back->at(2, 1500, 1), nullptr);
    EXPECT_EQ(back->at(0, 1500, 13), nullptr);

    std::ifstream in(path, std::ios::binary);
    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    auto damaged = bytes;
    damaged[damaged.size() / 2] ^= 0x55;
    EXPECT_FALSE(world::decode_climate_history(damaged, error).has_value());
    EXPECT_NE(error.find("checksum"), std::string::npos);
    auto negative = small_history();
    negative.months[3].rain = -5;
    const auto wrong = dir / "n.aehist";
    ASSERT_EQ(world::write_climate_history(wrong, negative), "");
    EXPECT_FALSE(world::read_climate_history(wrong, error).has_value());
    auto short_one = small_history();
    short_one.months.pop_back();
    EXPECT_NE(world::write_climate_history(dir / "s.aehist", short_one), "");
}

TEST(ClimateHistoryFile, SupportComesFromTheSpreadLeft) {
    const auto h = small_history();
    world::HistoryMonth m;
    m.temperature = 0;
    m.rain = 1000;
    m.temperature_remaining = 40;
    m.rain_remaining = 100;
    EXPECT_EQ(h.temperature_support(m), world::HistorySupport::RelativelyHigh);
    EXPECT_EQ(h.rain_support(m), world::HistorySupport::ModelDominated);
    m.temperature_remaining = 90;
    EXPECT_EQ(h.temperature_support(m), world::HistorySupport::Mixed);
    m.temperature_remaining = 68;
    EXPECT_EQ(h.temperature_support(m), world::HistorySupport::Mixed);
    m.temperature_remaining = 67;
    EXPECT_EQ(h.temperature_support(m), world::HistorySupport::RelativelyHigh);
    m.temperature_remaining = 99;
    EXPECT_EQ(h.temperature_support(m), world::HistorySupport::ModelDominated);
    m.temperature_remaining = world::kNoHistoryRatio;
    EXPECT_EQ(h.temperature_support(m), world::HistorySupport::Missing);
    m.temperature_remaining = 40;
    m.temperature = world::kNoHistoryValue;
    EXPECT_EQ(h.temperature_support(m), world::HistorySupport::Missing);
}

TEST(ClimateHistoryFile, AYearGivesOnlyWhatItSupports) {
    const auto h = small_history();
    const auto strict = world::year_anomaly(h, 0, 1500);  // the Constrained mode
    EXPECT_TRUE(strict.temperature_c[0].has_value());
    EXPECT_DOUBLE_EQ(*strict.temperature_c[5], 0.5);  // the sixth month holds 50 hundredths
    EXPECT_FALSE(strict.rain_ratio[0].has_value());   // the rain is the simulation: no anomaly
    const auto open = world::year_anomaly(h, 0, 1500, world::HistorySupport::ModelDominated);
    EXPECT_TRUE(open.rain_ratio[0].has_value());  // the value is kept: only the mode decides
    const auto outside = world::year_anomaly(h, 0, 1400, world::HistorySupport::ModelDominated);
    EXPECT_FALSE(outside.temperature_c[0].has_value());
}

// The limit of the Constrained mode: the variance of a 20-member ensemble reduced beyond what a
// one-sided F test at 5 % would call chance. Worked out here, not copied from a table.
TEST(ClimateHistoryFile, TheHighSupportLimitIsTheOneOfTheFTest) {
    const auto density = [](double x) { return std::pow(x, 8.5) * std::pow(1 + x, -19.0); };
    const auto integral = [&](double a, double b) {
        constexpr int n = 200000;
        const double step = (b - a) / n;
        double s = density(a) + density(b);
        for (int i = 1; i < n; ++i) s += density(a + i * step) * (i % 2 == 0 ? 2 : 4);
        return s * step / 3;
    };
    const double whole = integral(0, 400);
    double low = 1, high = 5;
    const double step_total = integral(0, 1);
    for (int i = 0; i < 40; ++i) {
        const double middle = (low + high) / 2;
        (step_total + integral(1, middle) < 0.95 * whole ? low : high) = middle;
    }
    const double critical = (low + high) / 2;
    EXPECT_NEAR(critical, 2.17, 0.01);
    EXPECT_NEAR(std::sqrt(1 / critical), 0.68, 0.005);
    std::string error;
    const auto s = importer::load_history_settings(test::source_dir() / "data/geo/climate_model.json", error);
    ASSERT_TRUE(s.has_value()) << error;
    EXPECT_NEAR(s->high_support_below, std::sqrt(1 / critical), 0.005);
}

TEST(ClimateHistoryFile, ErasAndWarningsFollowThePublication) {
    EXPECT_EQ(world::history_era(1444), world::HistoryEra::ProxyAndDocumentary);
    EXPECT_EQ(world::history_era(1657), world::HistoryEra::ProxyAndDocumentary);
    EXPECT_EQ(world::history_era(1658), world::HistoryEra::EarlyInstrumental);
    EXPECT_EQ(world::history_era(1850), world::HistoryEra::EarlyInstrumental);
    EXPECT_EQ(world::history_era(1851), world::HistoryEra::Instrumental);
    EXPECT_FALSE(world::rain_trend_warning(1800));
    EXPECT_TRUE(world::rain_trend_warning(1850));
    EXPECT_FALSE(world::rain_trend_warning(1901));
}

TEST(ClimateHistorySettings, TheCheckedInOnesLoad) {
    std::string error;
    const auto s = importer::load_history_settings(test::source_dir() / "data/geo/climate_model.json", error);
    ASSERT_TRUE(s.has_value()) << error;
    EXPECT_GT(s->rain_floor_mm, 0);
    EXPECT_LT(s->high_support_below, s->no_reduction_from);
}

// --- the real data ------------------------------------------------------------------------

struct RealHistory {
    std::optional<world::WorldMap> map;
    std::optional<world::EnvironmentDb> environment;
    std::optional<world::ClimateDb> climate;
    std::optional<world::ClimateHistory> history;
    std::optional<world::SeasonalParams> params;
    std::map<std::string, std::size_t> index;
};

const RealHistory& real_history() {
    static RealHistory r;
    static bool tried = false;
    if (tried) return r;
    tried = true;
    std::string error;
    const auto root = test::source_dir();
    r.history = world::read_climate_history(root / "data/geo/build/climate_history.aehist", error);
    if (!r.history) return r;
    r.map = world::read_world_map(root / "data/geo/build/world.aegeo", error);
    r.environment = world::read_environment(root / "data/geo/build/environment.aeenv", error);
    r.climate = world::read_climate(root / "data/geo/build/climate.aeclim", error);
    r.params = world::load_seasonal_params(root / "data/geo/climate_model.json", error);
    if (r.climate)
        for (std::size_t i = 0; i < r.climate->provinces.size(); ++i) r.index[r.climate->provinces[i].id] = i;
    return r;
}

#define REQUIRE_HISTORY()                                                                                    \
    const RealHistory& r = real_history();                                                                   \
    if (!r.history || !r.climate || !r.map || !r.environment || !r.params) {                                 \
        GTEST_SKIP() << "climate history not imported: fetch_modera, verify-modera, climate-history";        \
    }                                                                                                        \
    const world::ClimateHistory& h = *r.history;                                                             \
    (void)h

double season_mean(const world::ClimateHistory& h, std::size_t p, int year, int first, int last, bool rain) {
    double s = 0;
    for (int m = first; m <= last; ++m) s += rain ? h.at(p, year, m)->rain / 1000.0 : h.at(p, year, m)->temperature / 100.0;
    return s / (last - first + 1);
}

TEST(RealClimateHistory, CoversTheGameAndThePeriodsAroundIt) {
    REQUIRE_HISTORY();
    EXPECT_EQ(h.first_year, 1421);
    EXPECT_EQ(h.last_year, 2008);
    ASSERT_EQ(h.provinces.size(), 2934u);
    EXPECT_EQ(h.months.size(), 2934u * 7056u);
    for (std::size_t p = 0; p < h.provinces.size(); ++p) {
        EXPECT_EQ(h.provinces[p].id, r.climate->provinces[p].id);
        EXPECT_GE(h.provinces[p].source_cells, 1) << h.provinces[p].id;
    }
    std::size_t missing = 0;
    for (const auto& m : h.months) missing += m.temperature == world::kNoHistoryValue || m.rain == world::kNoHistoryValue ? 1 : 0;
    EXPECT_EQ(missing, 0u);
}

TEST(RealClimateHistory, IsTiedToTheModernFileWithoutTouchingIt) {
    REQUIRE_HISTORY();
    EXPECT_EQ(h.climate_fingerprint, r.climate->fingerprint);
    EXPECT_NE(h.baseline.find("1991-2008"), std::string::npos);
    EXPECT_NE(h.resolution.find("1.8"), std::string::npos);
    EXPECT_NE(h.citation.find("10.26050/WDCC/ModE-RA_s14203-18501"), std::string::npos);
    ASSERT_EQ(h.sources.size(), 1u);
    EXPECT_EQ(h.sources[0].licence, "CC-BY-4.0");
}

// Over the common period the anomaly returns the reference, up to CHELSA's own 1991-2008 against 1991-2020.
TEST(RealClimateHistory, TheCommonPeriodReturnsTheReference) {
    REQUIRE_HISTORY();
    std::size_t off = 0, rain_off = 0;
    for (std::size_t p = 0; p < h.provinces.size(); ++p) {
        double t = 0, f = 0;
        for (int y = 1991; y <= 2008; ++y)
            for (int m = 1; m <= 12; ++m) {
                t += h.at(p, y, m)->temperature / 100.0;
                f += h.at(p, y, m)->rain / 1000.0;
            }
        t /= 216;
        f /= 216;
        off += t < -0.6 || t > 0.1 ? 1 : 0;
        rain_off += f < 0.85 || f > 1.15 ? 1 : 0;
    }
    EXPECT_LE(off, h.provinces.size() / 100);
    EXPECT_LE(rain_off, h.provinces.size() / 10);
}

TEST(RealClimateHistory, RainIsNeverNegative) {
    REQUIRE_HISTORY();
    std::int16_t lowest = 32000;
    for (const auto& m : h.months) lowest = std::min(lowest, m.rain);
    EXPECT_GE(lowest, 0);
}

// The elevation differences are those of CHELSA: an anomaly moves all of a province alike.
TEST(RealClimateHistory, ElevationDifferencesAreKeptExactly) {
    REQUIRE_HISTORY();
    const std::size_t i = r.index.at("aut_tirol");
    const auto& c = r.climate->provinces[i].climate;
    const auto& terrain = r.environment->provinces[i].terrain;
    const double lat = r.map->provinces[i].label_point.lat;
    const auto anomaly = world::year_anomaly(h, i, 1816, world::HistorySupport::ModelDominated);
    const auto low0 = world::elevation_seasons(c, terrain, lat, 2, *r.params), high0 = world::elevation_seasons(c, terrain, lat, 10, *r.params);
    const auto low1 = world::elevation_seasons(c, terrain, lat, 2, *r.params, &anomaly), high1 = world::elevation_seasons(c, terrain, lat, 10, *r.params, &anomaly);
    ASSERT_EQ(low1.basis, world::ClimateBasis::ElevationBin);
    ASSERT_EQ(high1.basis, world::ClimateBasis::ElevationBin);
    for (std::size_t m = 0; m < 12; ++m) EXPECT_NEAR(low1.months[m].mean_c - high1.months[m].mean_c, low0.months[m].mean_c - high0.months[m].mean_c, 1e-9);
    EXPECT_LT(low1.months[6].mean_c, low0.months[6].mean_c);
    EXPECT_TRUE(low1.months[6].anomaly_applied);
}

// No year and no era is one number for the whole world.
TEST(RealClimateHistory, AnomaliesAreNotUniform) {
    REQUIRE_HISTORY();
    for (const int year : {1500, 1650, 1700, 1816}) {
        double s = 0, ss = 0;
        for (std::size_t p = 0; p < h.provinces.size(); ++p) {
            const double t = season_mean(h, p, year, 1, 12, false);
            s += t;
            ss += t * t;
        }
        const double n = static_cast<double>(h.provinces.size());
        EXPECT_GT(std::sqrt(ss / n - s * s / n / n), 0.3) << year;
    }
    // Nor one number for the Little Ice Age: the years of a place differ, in both directions.
    const std::size_t bavaria = r.index.at("deu_bayern");
    double coldest = 99, warmest = -99;
    for (int y = 1650; y <= 1715; ++y) {
        const double t = season_mean(h, bavaria, y, 1, 12, false);
        coldest = std::min(coldest, t);
        warmest = std::max(warmest, t);
    }
    EXPECT_GT(warmest - coldest, 1.5);
}

// Valler et al. 2024: information is sparse before 1500, and in the south before 1800.
TEST(RealClimateHistory, ConfidenceGrowsWithTimeAndDiffersByPlace) {
    REQUIRE_HISTORY();
    const auto left = [&](const std::string& id, int first, int last) {
        const std::size_t p = r.index.at(id);
        double s = 0;
        for (int y = first; y <= last; ++y)
            for (int m = 1; m <= 12; ++m) s += h.at(p, y, m)->temperature_remaining / 100.0;
        return s / ((last - first + 1) * 12);
    };
    EXPECT_GT(left("deu_bayern", 1444, 1499), left("deu_bayern", 1658, 1750));
    EXPECT_GT(left("deu_bayern", 1658, 1750), left("deu_bayern", 1851, 1900));
    EXPECT_GT(left("chl_antofagasta", 1658, 1750), left("deu_bayern", 1658, 1750) + 0.2);
    EXPECT_GT(left("singapore", 1444, 1499), 0.9);
    const std::size_t tropics = r.index.at("singapore");
    EXPECT_NE(h.temperature_support(*h.at(tropics, 1450, 7)), world::HistorySupport::RelativelyHigh);
    EXPECT_EQ(h.temperature_support(*h.at(r.index.at("deu_bayern"), 1900, 7)), world::HistorySupport::RelativelyHigh);
}

// Read, not forced: these years are in the sources ModE-RA assimilated, so this is a check of
// the chain from the file to the provinces, not an independent validation.
TEST(RealClimateHistory, DocumentedYearsReachTheProvinces) {
    REQUIRE_HISTORY();
    const std::size_t bavaria = r.index.at("deu_bayern");
    EXPECT_LT(season_mean(h, bavaria, 1816, 6, 8, false), -2.0);  // the year without a summer
    EXPECT_LT(season_mean(h, bavaria, 1709, 1, 1, false), -3.0);  // the great frost
    EXPECT_LT(season_mean(h, bavaria, 1540, 6, 8, true), 1.0);    // the drought of 1540
    EXPECT_GT(season_mean(h, bavaria, 1789, 6, 8, true), 1.0);    // the wet summer the publication discusses
    EXPECT_EQ(h.temperature_support(*h.at(bavaria, 1816, 7)), world::HistorySupport::RelativelyHigh);
}

// In the Constrained mode the tropics of the 15th century keep the modern reference, and say so;
// the reconstruction and its uncertainty stay in the file.
TEST(RealClimateHistory, WithoutSupportTheModelKeepsTheReference) {
    REQUIRE_HISTORY();
    const std::size_t i = r.index.at("singapore");
    const auto& c = r.climate->provinces[i].climate;
    const double lat = r.map->provinces[i].label_point.lat;
    const auto reference = world::province_seasons(c, r.environment->provinces[i].terrain, lat, 0, *r.params);
    const auto strict = world::year_anomaly(h, i, 1450);
    for (int m = 1; m <= 12; ++m) {
        EXPECT_NE(h.at(i, 1450, m)->temperature, world::kNoHistoryValue);
        EXPECT_GT(h.at(i, 1450, m)->temperature_spread, 0);
    }
    const auto kept = world::province_seasons(c, r.environment->provinces[i].terrain, lat, 0, *r.params, &strict);
    for (std::size_t m = 0; m < 12; ++m) {
        EXPECT_FALSE(kept.months[m].anomaly_applied) << m;
        EXPECT_DOUBLE_EQ(kept.months[m].mean_c, reference.months[m].mean_c);
    }
}

TEST(RealClimateHistory, TheSeasonalModelFeelsAColdYearWhereTheDataSupportIt) {
    REQUIRE_HISTORY();
    const std::size_t i = r.index.at("deu_bayern");
    const auto& c = r.climate->provinces[i].climate;
    const double lat = r.map->provinces[i].label_point.lat;
    const auto reference = world::province_seasons(c, r.environment->provinces[i].terrain, lat, 0, *r.params);
    const auto cold = world::year_anomaly(h, i, 1816);
    const auto year = world::province_seasons(c, r.environment->provinces[i].terrain, lat, 0, *r.params, &cold);
    EXPECT_LT(year.months[6].mean_c, reference.months[6].mean_c - 2);
    EXPECT_GE(year.months[6].frost_potential, reference.months[6].frost_potential);
    EXPECT_LE(year.months[6].thermal_load, reference.months[6].thermal_load);
    EXPECT_GE(year.months[6].rain_mm, 0.0);
}

// The numbers of the common period are worked out once, by the import, and kept in its report.
TEST(RealClimateHistory, TheReportOfTheImportHoldsTheCommonPeriod) {
    REQUIRE_HISTORY();
    std::ifstream in(test::source_dir() / "data/geo/build/climate_history_report.txt");
    ASSERT_TRUE(in.good());
    std::string line;
    bool europe = false, wet = false, junction = false;
    while (std::getline(in, line)) {
        double a = 0, b = 0, c = 0, d = 0;
        unsigned long n = 0;
        if (!europe && std::sscanf(line.c_str(), "  Europe: %lu, %lf, %lf; %lf", &n, &a, &b, &c) == 4) {
            europe = true;
            EXPECT_GE(a, 0.9);  // temperature correlation
            EXPECT_LE(b, 0.8);  // K
            EXPECT_GE(c, 0.6);  // rain correlation
        }
        if (std::sscanf(line.c_str(), "  Over 1500 mm a year: %lu, %lf, %lf; %lf, %lf", &n, &a, &b, &c, &d) == 5) {
            wet = true;
            EXPECT_LT(d, c);  // with a perfect source, a factor transfers better than millimetres
        }
        if (std::sscanf(line.c_str(), "Model sets at 1850/51, change of 20-year land means: %lf K; 95th percentile elsewhere: %lf", &a, &b) == 2) {
            junction = true;
            EXPECT_LT(a, b);  // the two model sets leave no step of their own
        }
    }
    EXPECT_TRUE(europe);
    EXPECT_TRUE(wet);
    EXPECT_TRUE(junction);
}

TEST(RealClimateHistory, TheDistributionUsedIsRecorded) {
    REQUIRE_HISTORY();
    EXPECT_NE(h.citation.find("10.25921/e9ww-z810"), std::string::npos);
    EXPECT_NE(h.citation.find("study/38239"), std::string::npos);
    EXPECT_NE(h.sources[0].version.find("38239"), std::string::npos);
}

TEST(RealClimateHistory, ModelledYearsAreNotPresentedAsHistoryInTheConstrainedMode) {
    REQUIRE_HISTORY();
    std::size_t applied = 0, withheld = 0;
    for (std::size_t p = 0; p < h.provinces.size(); p += 7) {
        const auto a = world::year_anomaly(h, p, 1450);
        for (int m = 1; m <= 12; ++m) {
            const auto s = h.temperature_support(*h.at(p, 1450, m));
            const bool has = a.temperature_c[static_cast<std::size_t>(m - 1)].has_value();
            EXPECT_EQ(has, s == world::HistorySupport::RelativelyHigh);
            (has ? applied : withheld) += 1;
        }
    }
    EXPECT_GT(withheld, applied);  // most of the world in 1450 keeps the reference
}

TEST(RealClimateHistory, TheLockPinsSixFiles) {
    REQUIRE_HISTORY();
    std::ifstream in(test::source_dir() / "data/geo/modera.lock");
    std::string name, sha;
    int n = 0;
    while (in >> name >> sha) {
        ++n;
        EXPECT_EQ(sha.size(), 64u) << name;
    }
    EXPECT_EQ(n, 6);
}

}  // namespace
}  // namespace aeternum

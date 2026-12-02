#include "importer/climate_history.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <limits>
#include <map>
#include <sstream>

#include <nlohmann/json.hpp>

#include "geodata/geotiff.hpp"
#include "geodata/netcdf.hpp"
#include "provinces/sha256.hpp"

namespace aeternum::importer {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr std::array<double, 12> kDays{31, 28.2425, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
constexpr int kOverlapFirst = 1991, kOverlapLast = 2008;
constexpr int kMonths = (kModeRaLastYear - kModeRaFirstYear + 1) * 12;

std::uint64_t record_of(int year, int month0) { return static_cast<std::uint64_t>(year - kModeRaFirstYear) * 12 + static_cast<std::uint64_t>(month0); }
double millimetres(double flux, std::size_t month0) { return flux * 86400.0 * kDays[month0]; }
std::string fixed(double v, int digits = 2) {
    char text[48];
    std::snprintf(text, sizeof text, "%.*f", digits, v);
    return text;
}

// Fractional position on a regular longitude axis, in [0, n).
double longitude_position(double lon, const std::vector<double>& axis) {
    const double step = axis[1] - axis[0];
    const auto n = static_cast<double>(axis.size());
    double x = (lon - axis[0]) / step;
    x = std::fmod(x, n);
    return x < 0 ? x + n : x;
}

// The two latitudes around `lat` and the share of the second; the last row beyond the ends.
struct LatitudeBracket {
    std::size_t a = 0, b = 0;
    double share = 0;
};
LatitudeBracket latitude_bracket(double lat, const std::vector<double>& axis) {
    const bool ascending = axis.front() < axis.back();
    const auto before = [&](double x) { return ascending ? x <= lat : x >= lat; };
    if (!before(axis.front())) return {0, 0, 0};
    if (before(axis.back())) return {axis.size() - 1, axis.size() - 1, 0};
    std::size_t j = 0;
    while (j + 2 < axis.size() && before(axis[j + 1])) ++j;
    return {j, j + 1, (lat - axis[j]) / (axis[j + 1] - axis[j])};
}

struct Region {
    const char* name;
    double west, east, south, north;
    [[nodiscard]] bool has(double lon, double lat) const { return lon >= west && lon <= east && lat >= south && lat <= north; }
};
// Europe is the box of the reconstruction the authors compare with (Valler et al. 2024).
constexpr std::array<Region, 6> kRegions{{
    {"Europe", -25, 40, 35, 70},
    {"North America", -170, -50, 25, 75},
    {"Asia north of 25", 40, 180, 25, 80},
    {"Tropics", -180, 180, -23.5, 23.5},
    {"South of the tropics", -180, 180, -60, -23.5},
    {"World", -180, 180, -90, 90},
}};

struct Accumulated {
    double sum = 0, sxy = 0, sxx = 0, syy = 0, se = 0, weight = 0;
    void add(double x, double y, double w) {
        sxy += w * x * y;
        sxx += w * x * x;
        syy += w * y * y;
        se += w * (x - y) * (x - y);
        weight += w;
    }
    [[nodiscard]] double correlation() const { return sxx > 0 && syy > 0 ? sxy / std::sqrt(sxx * syy) : 0; }
    [[nodiscard]] double rmse() const { return weight > 0 ? std::sqrt(se / weight) : 0; }
};

// Files with the same grid, opened once.
struct Files {
    std::vector<geodata::NetCdf> open;
    SourceGrid grid;
};
std::optional<Files> open_files(const std::filesystem::path& dir, std::string& error) {
    Files f;
    for (const ModeRaFile& m : kModeRaFiles) {
        auto nc = geodata::NetCdf::open(dir / m.name, error);
        if (!nc) return std::nullopt;
        f.open.push_back(std::move(*nc));
    }
    const auto lon = f.open[0].read_all("longitude", error), lat = lon ? f.open[0].read_all("latitude", error) : std::nullopt;
    if (!lon || !lat || lon->size() < 2 || lat->size() < 2) {
        if (error.empty()) error = "no grid in the first file";
        return std::nullopt;
    }
    f.grid.lon = *lon;
    f.grid.lat = *lat;
    return f;
}

}  // namespace

std::filesystem::path modera_dir(const std::filesystem::path& root) { return root / "data/geo/raw/environment/modera"; }
std::filesystem::path modera_lock_path(const std::filesystem::path& root) { return root / "data/geo/modera.lock"; }
std::filesystem::path climate_history_output(const std::filesystem::path& root) { return root / "data/geo/build/climate_history.aehist"; }
std::filesystem::path climate_history_report(const std::filesystem::path& root) { return root / "data/geo/build/climate_history_report.txt"; }

ModeRaCheck verify_modera(const std::filesystem::path& dir, const std::filesystem::path& lock) {
    ModeRaCheck out;
    std::map<std::string, std::string> pinned;
    {
        std::ifstream in(lock);
        std::string name, sha;
        while (in >> name >> sha) pinned[name] = sha;
    }
    std::ostringstream r;
    r << "ModE-RA statistics, " << kModeRaFirstYear << "-" << kModeRaLastYear << "\n";
    std::size_t found = 0;
    std::vector<double> reference_lat, reference_lon;
    for (const ModeRaFile& m : kModeRaFiles) {
        const auto path = dir / m.name;
        std::error_code ec;
        if (!std::filesystem::exists(path, ec)) {
            out.problems.push_back(std::string(m.name) + ": missing");
            continue;
        }
        ++found;
        const std::uint64_t size = std::filesystem::file_size(path, ec);
        out.bytes += size;
        const auto sha = provinces::sha256_file_hex(path);
        if (!sha) {
            out.problems.push_back(std::string(m.name) + ": cannot be read");
            continue;
        }
        out.hashes.emplace_back(m.name, *sha);
        const auto at = pinned.find(m.name);
        if (at != pinned.end() && at->second != *sha) out.problems.push_back(std::string(m.name) + ": SHA-256 differs from the lock");
        std::string error;
        auto nc = geodata::NetCdf::open(path, error);
        if (!nc) {
            out.problems.push_back(error);
            continue;
        }
        const auto* v = nc->variable(m.variable);
        if (v == nullptr) {
            out.problems.push_back(std::string(m.name) + ": no variable " + m.variable);
            continue;
        }
        const auto units = v->text.find("units");
        if (units == v->text.end() || units->second != m.units) out.problems.push_back(std::string(m.name) + ": units are '" + (units == v->text.end() ? "" : units->second) + "', expected " + m.units);
        // ModE-RA says latitude and longitude, ModE-Sim lat and lon: the same grid, checked below.
        const char* lat_name = nc->dimension("latitude") != 0 ? "latitude" : "lat";
        const char* lon_name = nc->dimension("longitude") != 0 ? "longitude" : "lon";
        if (nc->records() != kMonths || nc->dimension(lat_name) != 96 || nc->dimension(lon_name) != 192) {
            out.problems.push_back(std::string(m.name) + ": unexpected dimensions");
            continue;
        }
        const auto axis_lat = nc->read_all(lat_name, error), axis_lon = nc->read_all(lon_name, error);
        if (!axis_lat || !axis_lon) {
            out.problems.push_back(std::string(m.name) + ": " + error);
            continue;
        }
        if (reference_lat.empty()) {
            reference_lat = *axis_lat;
            reference_lon = *axis_lon;
        }
        for (std::size_t i = 0; i < reference_lat.size(); ++i)
            if (std::abs((*axis_lat)[i] - reference_lat[i]) > 1e-3) {
                out.problems.push_back(std::string(m.name) + ": latitudes differ from the first file");
                break;
            }
        for (std::size_t i = 0; i < reference_lon.size(); ++i)
            if (std::abs((*axis_lon)[i] - reference_lon[i]) > 1e-3) {
                out.problems.push_back(std::string(m.name) + ": longitudes differ from the first file");
                break;
            }
        // Calendar: one record per month, from January 1421.
        const auto time = nc->read_all("time", error);
        const auto* tv = nc->variable("time");
        if (!time || tv == nullptr || tv->text.count("units") == 0 || tv->text.at("units").rfind("hours since 1400", 0) != 0) {
            out.problems.push_back(std::string(m.name) + ": time axis not as expected");
            continue;
        }
        const double first_days = (*time)[0] / 24.0, expected_first = 21 * 365.25;
        if (first_days < expected_first - 3 || first_days > expected_first + 32) out.problems.push_back(std::string(m.name) + ": the first month is not January 1421");
        std::size_t bad_steps = 0;
        for (std::size_t i = 1; i < time->size(); ++i) {
            const double days = ((*time)[i] - (*time)[i - 1]) / 24.0;
            // In the "standard" calendar October 1582 lost ten days: September to October is 20.
            const bool switch_1582 = i == record_of(1582, 9) && std::abs(days - 20) < 0.5 && tv->text.count("calendar") != 0 && tv->text.at("calendar") == "standard";
            if ((days < 27.5 || days > 32) && !switch_1582) ++bad_steps;
        }
        if (bad_steps != 0) out.problems.push_back(std::string(m.name) + ": " + std::to_string(bad_steps) + " steps of the time axis are not a month");
        // Values, and the reference the file declares.
        const bool mean_file = std::string(m.name).find("ensmean") != std::string::npos;
        const bool rain = std::string(m.variable) == "totprec";
        std::vector<float> field;
        const std::size_t cells = 96 * 192;
        std::array<std::vector<double>, 12> base;
        for (auto& b : base) b.assign(cells, 0.0);
        double low = std::numeric_limits<double>::max(), high = std::numeric_limits<double>::lowest();
        std::uint64_t not_finite = 0;
        for (int rec = 0; rec < kMonths; ++rec) {
            if (!nc->read_record(m.variable, static_cast<std::uint64_t>(rec), field, error)) {
                out.problems.push_back(error);
                break;
            }
            const int year = kModeRaFirstYear + rec / 12;
            const auto mon = static_cast<std::size_t>(rec % 12);
            for (std::size_t c = 0; c < cells; ++c) {
                const double x = rain ? millimetres(field[c], mon) : field[c];
                if (!std::isfinite(x) || std::abs(x) > 1e6) {
                    ++not_finite;
                    continue;
                }
                low = std::min(low, x);
                high = std::max(high, x);
                if (year >= 1901 && year <= 2000) base[mon][c] += x / 100.0;
            }
        }
        if (not_finite != 0) out.problems.push_back(std::string(m.name) + ": " + std::to_string(not_finite) + " values not finite");
        if (!mean_file && low < 0) out.problems.push_back(std::string(m.name) + ": a negative standard deviation");
        // The anomalies were taken before the assimilation, member by member, so their mean
        // over 1901-2000 is small, not zero: what is tested is that no other reference is in use.
        std::vector<double> means;
        means.reserve(12 * cells);
        for (const auto& b : base)
            for (const double x : b) means.push_back(std::abs(x));
        std::sort(means.begin(), means.end());
        const double worst = means.back(), almost = means[means.size() * 99 / 100];
        const std::string unit = rain ? " mm/month" : " K";
        r << m.name << ": " << size << " bytes, " << *sha << ", values " << fixed(low) << " to " << fixed(high) << unit;
        if (mean_file) {
            r << ", cell mean of 1901-2000 by calendar month: 99% within " << fixed(almost, 3) << ", largest " << fixed(worst, 3) << unit;
            (rain ? out.baseline_rain_mm : out.baseline_temperature_c) = almost;
            if (almost > (rain ? 2.0 : 0.1)) out.problems.push_back(std::string(m.name) + ": does not average to zero over 1901-2000");
        }
        r << "\n";
    }
    out.complete = found == kModeRaFiles.size() && out.problems.empty();
    r << (out.complete ? "COMPLETE" : "NOT COMPLETE") << ": " << found << " of " << kModeRaFiles.size() << " files, " << out.bytes << " bytes\n";
    for (const auto& p : out.problems) r << "problem: " << p << "\n";
    out.report = r.str();
    return out;
}

std::optional<HistorySettings> load_history_settings(const std::filesystem::path& file, std::string& error) {
    std::ifstream in(file);
    if (!in) {
        error = "cannot open " + file.generic_string();
        return std::nullopt;
    }
    try {
        const auto j = nlohmann::json::parse(in).at("history");
        HistorySettings s;
        s.rain_floor_mm = j.at("rain_floor_mm").get<double>();
        s.rain_factor_max = j.at("rain_factor_max").get<double>();
        s.high_support_below = j.at("high_support_below").get<double>();
        s.no_reduction_from = j.at("no_reduction_from").get<double>();
        if (s.rain_floor_mm <= 0 || s.rain_factor_max <= 1 || s.high_support_below <= 0 || s.high_support_below >= s.no_reduction_from) {
            error = "history settings out of range";
            return std::nullopt;
        }
        return s;
    } catch (const std::exception& e) {
        error = file.filename().generic_string() + ": " + e.what();
        return std::nullopt;
    }
}

std::vector<SourceWeight> source_weights(const std::vector<ClimateWeight>& province_cells, const ClimateGrid& grid, const SourceGrid& source, std::size_t provinces, bool blocks) {
    std::vector<std::map<std::uint32_t, double>> by_province(provinces);
    const auto nx = source.lon.size();
    std::vector<double> x_at(static_cast<std::size_t>(grid.ni));
    for (int i = 0; i < grid.ni; ++i) x_at[static_cast<std::size_t>(i)] = longitude_position(grid.west + (i + 0.5) * grid.step, source.lon);
    std::vector<LatitudeBracket> y_at(static_cast<std::size_t>(grid.nj));
    for (int j = 0; j < grid.nj; ++j) y_at[static_cast<std::size_t>(j)] = latitude_bracket(grid.north - (j + 0.5) * grid.step, source.lat);
    for (const ClimateWeight& w : province_cells) {
        if (w.cell == kNoCell) continue;
        const std::size_t col = w.cell % static_cast<std::uint32_t>(grid.ni), row = w.cell / static_cast<std::uint32_t>(grid.ni);
        const double x = x_at[col];
        const LatitudeBracket& y = y_at[row];
        auto& out = by_province[w.province];
        const auto i0 = static_cast<std::size_t>(x);
        const double fx = x - static_cast<double>(i0);
        const std::size_t i1 = (i0 + 1) % nx;
        if (blocks) {
            const std::size_t i = fx < 0.5 ? i0 : i1, j = y.share < 0.5 ? y.a : y.b;
            out[static_cast<std::uint32_t>(j * nx + i)] += w.weight;
            continue;
        }
        const double a = (1 - fx) * (1 - y.share), b = fx * (1 - y.share), c = (1 - fx) * y.share, d = fx * y.share;
        out[static_cast<std::uint32_t>(y.a * nx + i0)] += a * w.weight;
        out[static_cast<std::uint32_t>(y.a * nx + i1)] += b * w.weight;
        out[static_cast<std::uint32_t>(y.b * nx + i0)] += c * w.weight;
        out[static_cast<std::uint32_t>(y.b * nx + i1)] += d * w.weight;
    }
    std::vector<SourceWeight> out;
    for (std::size_t p = 0; p < provinces; ++p) {
        double total = 0;
        for (const auto& [cell, weight] : by_province[p]) total += weight;
        if (total <= 0) continue;
        for (const auto& [cell, weight] : by_province[p])
            if (weight > 0) out.push_back({cell, static_cast<std::uint16_t>(p), static_cast<float>(weight / total)});
    }
    return out;
}

double bridged_temperature(double anomaly_k, const CellBridge& b) { return anomaly_k - b.temperature_shift; }

double bridged_rain_factor(double anomaly_mm, const CellBridge& b, double factor_max) {
    const double relative = std::clamp(1 + (anomaly_mm - b.rain_shift) / b.rain_scale, 0.0, factor_max);
    return std::clamp(relative * b.rain_level, 0.0, factor_max);
}

HistoryBuild build_climate_history(const world::WorldMap& map, const world::EnvironmentDb& environment, const world::ClimateDb& climate, const std::filesystem::path& modera, const std::filesystem::path& chelsa,
                                   const ClimateGrid& grid, const HistorySettings& settings, const std::string& source_identity) {
    HistoryBuild out;
    std::string error;
    auto files = open_files(modera, error);
    if (!files) {
        out.problems.push_back(error);
        return out;
    }
    auto& nc = files->open;
    const SourceGrid& source = files->grid;
    const std::size_t nc_cells = source.cells(), nx = source.lon.size(), np = climate.provinces.size();

    // Where each province lies on the source grid.
    const std::vector<ClimateWeight> province_cells = province_grid_cells(map, grid);
    const std::vector<SourceWeight> weights = source_weights(province_cells, grid, source, np, false);
    const std::vector<SourceWeight> blocks = source_weights(province_cells, grid, source, np, true);
    std::vector<std::uint8_t> land(nc_cells, 0);
    std::vector<std::uint16_t> reach(np, 0);
    std::vector<double> province_total(np, 0.0);
    for (const SourceWeight& w : weights) {
        land[w.cell] = 1;
        reach[w.province] = static_cast<std::uint16_t>(reach[w.province] + 1);
        province_total[w.province] += w.weight;
    }
    for (std::size_t p = 0; p < np; ++p)
        if (province_total[p] <= 0) out.problems.push_back(climate.provinces[p].id + ": no cell of the source grid");
    if (!out.problems.empty()) return out;

    // CHELSA, year by year, on the cells of the source grid: nearest cell, by area.
    const int years = grid.last_year - grid.first_year + 1;
    const auto index_of = [&](int variable, int year, int month0) { return (static_cast<std::size_t>(variable) * static_cast<std::size_t>(years) + static_cast<std::size_t>(year - grid.first_year)) * 12 + static_cast<std::size_t>(month0); };
    std::vector<std::vector<float>> series(static_cast<std::size_t>(years) * 12 * 2);
    std::vector<std::vector<float>> province_series(series.size());  // only the common period
    std::vector<std::uint16_t> owner(static_cast<std::size_t>(grid.ni) * static_cast<std::size_t>(grid.nj), 0xFFFF);
    for (const ClimateWeight& w : province_cells)
        if (w.cell != kNoCell) owner[w.cell] = w.province;
    std::vector<std::size_t> nearest_x(static_cast<std::size_t>(grid.ni));
    for (int i = 0; i < grid.ni; ++i) nearest_x[static_cast<std::size_t>(i)] = static_cast<std::size_t>(std::lround(longitude_position(grid.west + (i + 0.5) * grid.step, source.lon))) % nx;
    std::vector<std::size_t> nearest_y(static_cast<std::size_t>(grid.nj));
    std::vector<double> row_area(static_cast<std::size_t>(grid.nj));
    for (int j = 0; j < grid.nj; ++j) {
        const double lat = grid.north - (j + 0.5) * grid.step;
        const LatitudeBracket y = latitude_bracket(lat, source.lat);
        nearest_y[static_cast<std::size_t>(j)] = y.share < 0.5 ? y.a : y.b;
        row_area[static_cast<std::size_t>(j)] = std::cos(lat * kPi / 180);
    }
    std::atomic<bool> failed{false};
    std::vector<std::string> read_problems(series.size());
    parallel_for(series.size(), [&](std::size_t k) {
        if (failed) return;
        const auto variable = static_cast<int>(k / (static_cast<std::size_t>(years) * 12));
        const std::size_t rest = k % (static_cast<std::size_t>(years) * 12);
        const int year = grid.first_year + static_cast<int>(rest / 12), month = static_cast<int>(rest % 12) + 1;
        std::string problem;
        auto file = geodata::GeoTiff::open(chelsa / chelsa_file_name(variable == 0 ? "tas" : "pr", year, month), problem);
        if (!file) {
            read_problems[k] = problem;
            failed = true;
            return;
        }
        std::vector<double> sum(nc_cells, 0.0), area(nc_cells, 0.0);
        const bool overlap = year >= kOverlapFirst && year <= kOverlapLast;
        std::vector<double> province_sum(overlap ? np : 0, 0.0), province_area(overlap ? np : 0, 0.0);
        constexpr int kChunk = 256;
        for (int row = 0; row < grid.nj; row += kChunk) {
            const int count = std::min(kChunk, grid.nj - row);
            const auto values = file->read_rows(grid.level, row, count, problem);
            if (!values) {
                read_problems[k] = problem;
                failed = true;
                return;
            }
            for (int j = 0; j < count; ++j) {
                const auto r = static_cast<std::size_t>(row + j);
                if (grid.north - (static_cast<double>(r) + 0.5) * grid.step < kChelsaPolarLimit) continue;
                const float* line = values->data() + static_cast<std::size_t>(j) * static_cast<std::size_t>(grid.ni);
                for (std::size_t i = 0; i < static_cast<std::size_t>(grid.ni); ++i) {
                    if (line[i] == 65535.0f) continue;
                    const std::size_t cell = nearest_y[r] * nx + nearest_x[i];
                    sum[cell] += static_cast<double>(line[i]) * row_area[r];
                    area[cell] += row_area[r];
                    if (overlap) {
                        const std::uint16_t p = owner[r * static_cast<std::size_t>(grid.ni) + i];
                        if (p != 0xFFFF) {
                            province_sum[p] += static_cast<double>(line[i]) * row_area[r];
                            province_area[p] += row_area[r];
                        }
                    }
                }
            }
        }
        std::vector<float>& to = series[k];
        to.assign(nc_cells, std::numeric_limits<float>::quiet_NaN());
        for (std::size_t c = 0; c < nc_cells; ++c)
            if (area[c] > 0) to[c] = static_cast<float>(variable == 0 ? chelsa_celsius(sum[c] / area[c]) : chelsa_millimetres(sum[c] / area[c]));
        if (overlap) {
            std::vector<float>& by_province = province_series[k];
            by_province.assign(np, std::numeric_limits<float>::quiet_NaN());
            for (std::size_t p = 0; p < np; ++p)
                if (province_area[p] > 0) by_province[p] = static_cast<float>(variable == 0 ? chelsa_celsius(province_sum[p] / province_area[p]) : chelsa_millimetres(province_sum[p] / province_area[p]));
        }
    });
    for (const auto& p : read_problems)
        if (!p.empty()) out.problems.push_back(p);
    if (!out.problems.empty()) return out;

    const auto chelsa_mean = [&](int variable, std::size_t month0, std::size_t cell, int first, int last) {
        double total = 0;
        int n = 0;
        for (int y = first; y <= last; ++y) {
            const float v = series[index_of(variable, y, static_cast<int>(month0))][cell];
            if (!std::isnan(v)) {
                total += v;
                ++n;
            }
        }
        return n > 0 ? total / n : std::numeric_limits<double>::quiet_NaN();
    };

    // The anomalies of the common period.
    std::array<std::vector<double>, 12> mean_t, mean_p;
    for (std::size_t m = 0; m < 12; ++m) {
        mean_t[m].assign(nc_cells, 0.0);
        mean_p[m].assign(nc_cells, 0.0);
    }
    const int overlap_years = kOverlapLast - kOverlapFirst + 1;
    std::vector<float> field_t, field_p, spread_t, spread_p, sim_t, sim_p;
    for (int y = kOverlapFirst; y <= kOverlapLast; ++y) {
        for (std::size_t m = 0; m < 12; ++m) {
            if (!nc[0].read_record("temp2", record_of(y, static_cast<int>(m)), field_t, error) || !nc[1].read_record("totprec", record_of(y, static_cast<int>(m)), field_p, error)) {
                out.problems.push_back(error);
                return out;
            }
            for (std::size_t c = 0; c < nc_cells; ++c) {
                mean_t[m][c] += field_t[c] / static_cast<double>(overlap_years);
                mean_p[m][c] += millimetres(field_p[c], m) / static_cast<double>(overlap_years);
            }
        }
    }

    // The tie, cell by cell and month by month.
    std::array<std::vector<CellBridge>, 12> bridge;
    double shift_sum = 0, level_sum = 0, land_area = 0;
    for (std::size_t m = 0; m < 12; ++m) {
        bridge[m].resize(nc_cells);
        for (std::size_t c = 0; c < nc_cells; ++c) {
            const double t_overlap = chelsa_mean(0, m, c, kOverlapFirst, kOverlapLast), t_all = chelsa_mean(0, m, c, grid.first_year, grid.last_year);
            const double p_overlap = chelsa_mean(1, m, c, kOverlapFirst, kOverlapLast), p_all = chelsa_mean(1, m, c, grid.first_year, grid.last_year);
            CellBridge& b = bridge[m][c];
            const double level = std::isnan(t_overlap) ? 0.0 : t_overlap - t_all;  // beyond 84 N CHELSA has nothing to compare with
            b.temperature_shift = mean_t[m][c] - level;
            b.rain_shift = mean_p[m][c];
            b.rain_scale = std::isnan(p_overlap) ? settings.rain_floor_mm : std::max(p_overlap, settings.rain_floor_mm);
            b.rain_level = std::isnan(p_overlap) ? 1.0 : b.rain_scale / std::max(p_all, settings.rain_floor_mm);
            if (land[c] != 0) {
                const double a = std::cos(source.lat[c / nx] * kPi / 180);
                shift_sum += a * mean_t[m][c];
                level_sum += a * level;
                land_area += a;
            }
        }
    }
    out.temperature_shift_mean = shift_sum / land_area;
    out.level_shift_mean = level_sum / land_area;

    // The common period, month by month: both anomalies from their own 1991-2008 mean.
    std::array<Accumulated, kRegions.size()> fit_t, fit_p;
    std::array<double, kRegions.size()> se_add{}, se_mult{}, weight_rain{};
    std::array<std::size_t, kRegions.size()> cell_months{}, negative{};
    for (int y = kOverlapFirst; y <= kOverlapLast; ++y) {
        for (std::size_t m = 0; m < 12; ++m) {
            if (!nc[0].read_record("temp2", record_of(y, static_cast<int>(m)), field_t, error) || !nc[1].read_record("totprec", record_of(y, static_cast<int>(m)), field_p, error)) {
                out.problems.push_back(error);
                return out;
            }
            const auto& tas = series[index_of(0, y, static_cast<int>(m))];
            const auto& pr = series[index_of(1, y, static_cast<int>(m))];
            for (std::size_t c = 0; c < nc_cells; ++c) {
                if (land[c] == 0 || std::isnan(tas[c]) || std::isnan(pr[c])) continue;
                const double lat = source.lat[c / nx];
                double lon = source.lon[c % nx];
                if (lon > 180) lon -= 360;
                const double a = std::cos(lat * kPi / 180);
                const double t_model = field_t[c] - mean_t[m][c], t_chelsa = tas[c] - chelsa_mean(0, m, c, kOverlapFirst, kOverlapLast);
                const double p_base = chelsa_mean(1, m, c, kOverlapFirst, kOverlapLast);
                const double p_model = millimetres(field_p[c], m) - mean_p[m][c], p_chelsa = pr[c] - p_base;
                const double additive = p_base + p_model;
                const double multiplicative = p_base * std::clamp(1 + p_model / std::max(p_base, settings.rain_floor_mm), 0.0, settings.rain_factor_max);
                for (std::size_t r = 0; r < kRegions.size(); ++r) {
                    if (!kRegions[r].has(lon, lat)) continue;
                    fit_t[r].add(t_model, t_chelsa, a);
                    fit_p[r].add(p_model, p_chelsa, a);
                    se_add[r] += a * (std::max(additive, 0.0) - pr[c]) * (std::max(additive, 0.0) - pr[c]);
                    se_mult[r] += a * (multiplicative - pr[c]) * (multiplicative - pr[c]);
                    weight_rain[r] += a;
                    ++cell_months[r];
                    negative[r] += additive < 0 ? 1 : 0;
                }
            }
        }
    }
    for (std::size_t r = 0; r < kRegions.size(); ++r) {
        RegionFit f;
        f.region = kRegions[r].name;
        f.cell_months = cell_months[r];
        f.temperature_correlation = fit_t[r].correlation();
        f.temperature_rmse = fit_t[r].rmse();
        f.rain_correlation = fit_p[r].correlation();
        f.additive_rmse = weight_rain[r] > 0 ? std::sqrt(se_add[r] / weight_rain[r]) : 0;
        f.multiplicative_rmse = weight_rain[r] > 0 ? std::sqrt(se_mult[r] / weight_rain[r]) : 0;
        f.additive_negative = negative[r];
        out.fits.push_back(f);
    }

    // The transfer: the same anomalies, province by province, against CHELSA in the province.
    {
        struct Totals {
            std::size_t n = 0, negative = 0;
            double added = 0, multiplied = 0, perfect_added = 0, perfect_multiplied = 0;
            Accumulated temperature;
        };
        constexpr std::array<const char*, 4> kLabels{"Under 250 mm a year", "250 to 1500 mm a year", "Over 1500 mm a year", "Half or more mountain"};
        std::array<Totals, 4> totals;
        std::vector<std::array<double, 12>> base_rain(np), base_tas(np);
        std::vector<std::uint8_t> usable(np, 1);
        for (std::size_t p = 0; p < np; ++p) {
            for (std::size_t m = 0; m < 12; ++m) {
                double rain = 0, tas = 0;
                for (int y = kOverlapFirst; y <= kOverlapLast; ++y) {
                    const float pv = province_series[index_of(1, y, static_cast<int>(m))][p], tv = province_series[index_of(0, y, static_cast<int>(m))][p];
                    if (std::isnan(pv) || std::isnan(tv)) usable[p] = 0;
                    rain += pv;
                    tas += tv;
                }
                base_rain[p][m] = rain / overlap_years;
                base_tas[p][m] = tas / overlap_years;
            }
        }
        std::vector<double> t_model(np), t_cell(np), add_model(np), add_cell(np), factor_model(np), factor_cell(np);
        for (int y = kOverlapFirst; y <= kOverlapLast; ++y) {
            for (std::size_t m = 0; m < 12; ++m) {
                if (!nc[0].read_record("temp2", record_of(y, static_cast<int>(m)), field_t, error) || !nc[1].read_record("totprec", record_of(y, static_cast<int>(m)), field_p, error)) {
                    out.problems.push_back(error);
                    return out;
                }
                std::fill(t_model.begin(), t_model.end(), 0.0);
                std::fill(t_cell.begin(), t_cell.end(), 0.0);
                std::fill(add_model.begin(), add_model.end(), 0.0);
                std::fill(add_cell.begin(), add_cell.end(), 0.0);
                std::fill(factor_model.begin(), factor_model.end(), 0.0);
                std::fill(factor_cell.begin(), factor_cell.end(), 0.0);
                const auto& tas = series[index_of(0, y, static_cast<int>(m))];
                const auto& pr = series[index_of(1, y, static_cast<int>(m))];
                for (const SourceWeight& w : weights) {
                    const std::uint32_t c = w.cell;
                    const double weight = w.weight;
                    const double scale = bridge[m][c].rain_scale;
                    const double model_mm = millimetres(field_p[c], m) - mean_p[m][c];
                    const double cell_mm = std::isnan(pr[c]) ? 0.0 : pr[c] - chelsa_mean(1, m, c, kOverlapFirst, kOverlapLast);
                    t_model[w.province] += weight * (field_t[c] - mean_t[m][c]);
                    t_cell[w.province] += weight * (std::isnan(tas[c]) ? 0.0 : tas[c] - chelsa_mean(0, m, c, kOverlapFirst, kOverlapLast));
                    add_model[w.province] += weight * model_mm;
                    add_cell[w.province] += weight * cell_mm;
                    factor_model[w.province] += weight * std::clamp(1 + model_mm / scale, 0.0, settings.rain_factor_max);
                    factor_cell[w.province] += weight * std::clamp(1 + cell_mm / scale, 0.0, settings.rain_factor_max);
                }
                const auto& actual_rain = province_series[index_of(1, y, static_cast<int>(m))];
                const auto& actual_tas = province_series[index_of(0, y, static_cast<int>(m))];
                for (std::size_t p = 0; p < np; ++p) {
                    if (usable[p] == 0) continue;
                    double annual = 0;
                    for (const double x : base_rain[p]) annual += x;
                    const auto& shares = environment.provinces[p].terrain;
                    std::array<bool, 4> in{annual < 250, annual >= 250 && annual <= 1500, annual > 1500, shares.status != world::DataStatus::Missing && shares.share[world::kMountain] >= 500};
                    const double base = base_rain[p][m], actual = actual_rain[p];
                    const auto square = [](double x) { return x * x; };
                    for (std::size_t k = 0; k < 4; ++k) {
                        if (!in[k]) continue;
                        Totals& s = totals[k];
                        ++s.n;
                        s.negative += base + add_model[p] < 0 ? 1 : 0;
                        s.added += square(std::max(base + add_model[p], 0.0) - actual);
                        s.multiplied += square(base * factor_model[p] - actual);
                        s.perfect_added += square(std::max(base + add_cell[p], 0.0) - actual);
                        s.perfect_multiplied += square(base * factor_cell[p] - actual);
                        s.temperature.add(t_model[p], actual_tas[p] - base_tas[p][m], 1);
                    }
                }
            }
        }
        for (std::size_t k = 0; k < 4; ++k) {
            const Totals& s = totals[k];
            const double n = static_cast<double>(std::max<std::size_t>(s.n, 1));
            out.transfers.push_back({kLabels[k], s.n, std::sqrt(s.added / n), std::sqrt(s.multiplied / n), std::sqrt(s.perfect_added / n), std::sqrt(s.perfect_multiplied / n), s.negative, s.temperature.rmse(), s.temperature.correlation()});
        }
    }

    // Every month into the provinces.
    world::ClimateHistory& h = out.history;
    h.first_year = kModeRaFirstYear;
    h.last_year = kModeRaLastYear;
    h.high_support_below = settings.high_support_below;
    h.no_reduction_from = settings.no_reduction_from;
    h.climate_fingerprint = climate.fingerprint;
    h.baseline = "ModE-RA anomaly minus its mean of 1991-2008, plus CHELSA 1991-2008 minus CHELSA 1991-2020; rain as a factor over CHELSA 1991-2008, floor " + fixed(settings.rain_floor_mm, 1) + " mm per month";
    h.resolution = "T63, about 1.8 degrees; bilinear on the 2' cells of each province; monthly detail from half-yearly assimilation windows";
    h.citation = "Valler, V., Franke, J., Brugnara, Y., et al. (2024). ModE-RA: a global monthly paleo-reanalysis of the modern era 1421 to 2008. Scientific Data 11, 36. doi:10.1038/s41597-023-02733-8. Data: doi:10.26050/WDCC/ModE-RA_s14203-18501; files from NOAA NCEI Paleoclimatology, study 38239, doi:10.25921/e9ww-z810, https://www.ncei.noaa.gov/access/paleo-search/study/38239, accessed 2026-11-03";
    h.sources.push_back({"modera_valler2024", "ModE-RA, ensemble mean and spread of temp2 and totprec; ModE-Sim spread; NOAA NCEI study 38239 version 1.0", "CC-BY-4.0", source_identity, true});
    h.provinces.resize(np);
    for (std::size_t p = 0; p < np; ++p) h.provinces[p] = {climate.provinces[p].id, reach[p]};
    h.months.resize(np * h.month_count());
    // Fingerprint of what the numbers depend on.
    {
        std::uint64_t f = 14695981039346656037ULL;
        const auto mix = [&](const std::string& s) {
            for (const char c : s) {
                f ^= static_cast<unsigned char>(c);
                f *= 1099511628211ULL;
            }
        };
        mix(source_identity);
        mix(h.baseline);
        mix(fixed(settings.rain_factor_max, 3) + fixed(settings.high_support_below, 3) + fixed(settings.no_reduction_from, 3) + std::to_string(climate.fingerprint));
        h.fingerprint = f;
    }
    std::vector<double> t(np), r(np), st(np), sr(np), qt(np), qp(np), wt(np), wp(np), t_block(np);
    std::vector<double> land_year(static_cast<std::size_t>(kModeRaLastYear - kModeRaFirstYear + 1), 0.0);
    std::vector<std::vector<double>> sample_links(2);
    for (int rec = 0; rec < kMonths; ++rec) {
        const auto rec64 = static_cast<std::uint64_t>(rec);
        if (!nc[0].read_record("temp2", rec64, field_t, error) || !nc[1].read_record("totprec", rec64, field_p, error) || !nc[2].read_record("temp2", rec64, spread_t, error) || !nc[3].read_record("totprec", rec64, spread_p, error) ||
            !nc[4].read_record("temp2", rec64, sim_t, error) || !nc[5].read_record("totprec", rec64, sim_p, error)) {
            out.problems.push_back(error);
            return out;
        }
        const auto m = static_cast<std::size_t>(rec % 12);
        const int year = kModeRaFirstYear + rec / 12;
        std::fill(t.begin(), t.end(), 0.0);
        std::fill(r.begin(), r.end(), 0.0);
        std::fill(st.begin(), st.end(), 0.0);
        std::fill(sr.begin(), sr.end(), 0.0);
        std::fill(qt.begin(), qt.end(), 0.0);
        std::fill(qp.begin(), qp.end(), 0.0);
        std::fill(wt.begin(), wt.end(), 0.0);
        std::fill(wp.begin(), wp.end(), 0.0);
        for (const SourceWeight& w : weights) {
            const std::uint32_t c = w.cell;
            const CellBridge& b = bridge[m][c];
            const double weight = w.weight;
            t[w.province] += weight * bridged_temperature(field_t[c], b);
            const double factor = bridged_rain_factor(millimetres(field_p[c], m), b, settings.rain_factor_max);
            r[w.province] += weight * factor;
            ++out.rain_months;
            out.rain_clamped += factor <= 0 || factor >= settings.rain_factor_max ? 1 : 0;
            st[w.province] += weight * spread_t[c];
            sr[w.province] += weight * millimetres(spread_p[c], m) / b.rain_scale;
            if (sim_t[c] > 1e-6f) {
                qt[w.province] += weight * std::min(static_cast<double>(spread_t[c]) / sim_t[c], 2.5);
                wt[w.province] += weight;
            }
            if (sim_p[c] > 1e-12f) {
                qp[w.province] += weight * std::min(static_cast<double>(spread_p[c]) / sim_p[c], 2.5);
                wp[w.province] += weight;
            }
        }
        for (std::size_t p = 0; p < np; ++p) {
            world::HistoryMonth& to = h.months[p * h.month_count() + static_cast<std::size_t>(rec)];
            to.temperature = static_cast<std::int16_t>(std::clamp(std::round(t[p] * 100), -32000.0, 32000.0));
            to.rain = static_cast<std::int16_t>(std::clamp(std::round(r[p] * 1000), 0.0, 32000.0));
            const double spread_scaled = st[p] * 20, rain_scaled = sr[p] * 100;
            out.spread_saturated += spread_scaled > 254 || rain_scaled > 254 ? 1 : 0;
            to.temperature_spread = static_cast<std::uint8_t>(std::min(std::round(spread_scaled), 254.0));
            to.rain_spread = static_cast<std::uint8_t>(std::min(std::round(rain_scaled), 254.0));
            to.temperature_remaining = wt[p] > 0 ? static_cast<std::uint8_t>(std::min(std::round(qt[p] / wt[p] * 100), 254.0)) : world::kNoHistoryRatio;
            to.rain_remaining = wp[p] > 0 ? static_cast<std::uint8_t>(std::min(std::round(qp[p] / wp[p] * 100), 254.0)) : world::kNoHistoryRatio;
            land_year[static_cast<std::size_t>(year - kModeRaFirstYear)] += t[p] / (12.0 * static_cast<double>(np));
        }
        // Cell borders: the same month if each province took its nearest cells instead.
        if (rec == static_cast<int>(record_of(1816, 6)) || rec == static_cast<int>(record_of(1709, 0)) || rec == static_cast<int>(record_of(1783, 6)) || rec == static_cast<int>(record_of(1540, 6))) {
            std::fill(t_block.begin(), t_block.end(), 0.0);
            for (const SourceWeight& w : blocks) t_block[w.province] += static_cast<double>(w.weight) * bridged_temperature(field_t[w.cell], bridge[m][w.cell]);
            for (const world::LinkEnvironment& l : environment.links) {
                if (l.a >= np || l.b >= np) continue;
                sample_links[0].push_back(std::abs(t[l.a] - t[l.b]));
                sample_links[1].push_back(std::abs(t_block[l.a] - t_block[l.b]));
            }
        }
    }
    const auto p99 = [](std::vector<double> v) {
        if (v.empty()) return 0.0;
        std::sort(v.begin(), v.end());
        return v[std::min(v.size() - 1, static_cast<std::size_t>(0.99 * static_cast<double>(v.size())))];
    };
    out.link_p99_bilinear = p99(sample_links[0]);
    out.link_p99_blocks = p99(sample_links[1]);

    // The change of the two model sets at 1850/51 against the same change anywhere else.
    {
        const auto window = [&](int first, int last) {
            double s = 0;
            for (int y = first; y <= last; ++y) s += land_year[static_cast<std::size_t>(y - kModeRaFirstYear)];
            return s / (last - first + 1);
        };
        out.junction_1850 = std::abs(window(1851, 1870) - window(1831, 1850));
        std::vector<double> others;
        for (int y = 1441; y <= 1870; ++y)
            if (y < 1840 || y > 1860) others.push_back(std::abs(window(y + 1, y + 20) - window(y - 19, y)));
        std::sort(others.begin(), others.end());
        out.junction_typical = others[others.size() * 95 / 100];
    }

    // The spread across the change of model sets.
    {
        const auto mean_spread = [&](int first, int last) {
            double s = 0, n = 0;
            for (std::size_t p = 0; p < np; ++p)
                for (int y = first; y <= last; ++y)
                    for (int mon = 1; mon <= 12; ++mon) {
                        s += h.at(p, y, mon)->temperature_spread / 20.0;
                        n += 1;
                    }
            return s / n;
        };
        out.spread_before_1851 = mean_spread(1841, 1850);
        out.spread_after_1851 = mean_spread(1851, 1860);
    }

    // Quality by region and era: each province counts once.
    struct EraSpan {
        const char* label;
        int first, last;
    };
    constexpr std::array<EraSpan, 6> kEras{{{"1444-1499", 1444, 1499}, {"1500-1657", 1500, 1657}, {"1658-1800", 1658, 1800}, {"1801-1850", 1801, 1850}, {"1851-1900", 1851, 1900}, {"1901-2008", 1901, 2008}}};
    for (const Region& region : kRegions) {
        RegionEra row;
        row.region = region.name;
        for (const EraSpan& era : kEras) {
            double spread = 0, remaining = 0, rain = 0, high = 0, model = 0, n = 0;
            for (std::size_t p = 0; p < np; ++p) {
                const auto& label = map.provinces[p].label_point;
                if (!region.has(label.lon, label.lat)) continue;
                for (int y = era.first; y <= era.last; ++y) {
                    for (int mon = 1; mon <= 12; ++mon) {
                        const world::HistoryMonth* x = h.at(p, y, mon);
                        spread += x->temperature_spread / 20.0;
                        remaining += x->temperature_remaining / 100.0;
                        rain += x->rain_remaining / 100.0;
                        const auto s = h.temperature_support(*x);
                        high += s == world::HistorySupport::RelativelyHigh ? 1 : 0;
                        model += s == world::HistorySupport::ModelDominated ? 1 : 0;
                        n += 1;
                    }
                }
            }
            if (n > 0) row.eras.push_back({era.label, spread / n, remaining / n, rain / n, high / n, model / n});
        }
        out.quality.push_back(row);
    }

    // Documented years, for reading: the source may or may not show them.
    struct EventSpec {
        const char* name;
        int year, first_month, last_month;
        Region box;
    };
    constexpr Region central{"Central Europe", 5, 16, 45, 52};
    const std::array<EventSpec, 6> kEvents{{{"Summer 1816, Central Europe", 1816, 6, 8, central},
                                            {"January 1709, Central Europe", 1709, 1, 1, central},
                                            {"Summer 1540, Central Europe", 1540, 6, 8, central},
                                            {"Summer 1789, Central Europe", 1789, 6, 8, central},
                                            {"July 1783, Central Europe", 1783, 7, 7, central},
                                            {"Summer 1816, tropical Asia", 1816, 6, 8, Region{"", 95, 125, -10, 10}}}};
    for (const EventSpec& e : kEvents) {
        double tt = 0, rr = 0, ss = 0, qq = 0, n = 0;
        for (std::size_t p = 0; p < np; ++p) {
            const auto& label = map.provinces[p].label_point;
            if (!e.box.has(label.lon, label.lat)) continue;
            for (int mon = e.first_month; mon <= e.last_month; ++mon) {
                const world::HistoryMonth* x = h.at(p, e.year, mon);
                tt += x->temperature / 100.0;
                rr += x->rain / 1000.0;
                ss += x->temperature_spread / 20.0;
                qq += x->temperature_remaining / 100.0;
                n += 1;
            }
        }
        if (n > 0) out.events.push_back({e.name, tt / n, rr / n, ss / n, qq / n});
    }

    std::ostringstream rep;
    rep << "Climate history: ModE-RA anomalies tied to CHELSA 1991-2020 over 1991-2008\n";
    rep << "Provinces " << np << ", months " << h.month_count() << " (" << h.first_year << "-" << h.last_year << "), source cells on land " << std::count(land.begin(), land.end(), std::uint8_t{1}) << "\n";
    rep << "Mean anomaly of 1991-2008 against 1901-2000, land: " << fixed(out.temperature_shift_mean) << " K; CHELSA 1991-2008 minus 1991-2020, land: " << fixed(out.level_shift_mean) << " K\n";
    rep << "Rain factors at a limit: " << out.rain_clamped << " of " << out.rain_months << " cell shares; spreads saturated in storage: " << out.spread_saturated << "\n\n";
    rep << "Common period 1991-2008, anomalies against CHELSA: region, cell-months, temperature correlation, RMSE K; rain correlation; RMSE mm/month added, multiplied; negative if added\n";
    for (const RegionFit& f : out.fits)
        rep << "  " << f.region << ": " << f.cell_months << ", " << fixed(f.temperature_correlation) << ", " << fixed(f.temperature_rmse) << "; " << fixed(f.rain_correlation) << "; " << fixed(f.additive_rmse, 1) << ", " << fixed(f.multiplicative_rmse, 1) << "; " << f.additive_negative << "\n";
    rep << "\nTransfer to provinces, 1991-2008: class, province-months, rain RMSE mm/month added, multiplied; the same with CHELSA's own coarse anomaly (perfect source) added, multiplied; negative if added; temperature RMSE K, correlation\n";
    for (const TransferFit& f : out.transfers)
        rep << "  " << f.label << ": " << f.province_months << ", " << fixed(f.added_rmse, 1) << ", " << fixed(f.multiplied_rmse, 1) << "; " << fixed(f.perfect_added_rmse, 1) << ", " << fixed(f.perfect_multiplied_rmse, 1) << "; " << f.added_negative << "; " << fixed(f.temperature_rmse) << ", " << fixed(f.temperature_correlation) << "\n";
    rep << "\nMean spread across the change of model sets: 1841-1850 " << fixed(out.spread_before_1851) << " K, 1851-1860 " << fixed(out.spread_after_1851) << " K\n";
    rep << "Model sets at 1850/51, change of 20-year land means: " << fixed(out.junction_1850, 3) << " K; 95th percentile elsewhere: " << fixed(out.junction_typical, 3) << " K\n";
    rep << "Adjacent provinces, temperature anomaly difference, 99%, sample months: bilinear " << fixed(out.link_p99_bilinear) << " K, nearest cell " << fixed(out.link_p99_blocks) << " K\n\n";
    rep << "Quality: era, mean spread C, spread left temperature, rain; temperature months of relatively high support, mostly the model\n";
    for (const RegionEra& row : out.quality) {
        rep << "  " << row.region << "\n";
        for (const EraQuality& e : row.eras) rep << "    " << e.label << ": " << fixed(e.temperature_spread_c) << ", " << fixed(e.temperature_remaining) << ", " << fixed(e.rain_remaining) << "; " << fixed(e.share_high) << ", " << fixed(e.share_model) << "\n";
    }
    rep << "\nDocumented years: temperature anomaly C, rain factor, spread C, spread left\n";
    for (const HistoricEvent& e : out.events) rep << "  " << e.name << ": " << fixed(e.temperature_c) << ", " << fixed(e.rain_factor) << ", " << fixed(e.spread_c) << ", " << fixed(e.remaining) << "\n";
    out.report = rep.str();
    out.written = true;
    return out;
}

}  // namespace aeternum::importer

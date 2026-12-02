#include "importer/climate.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <fstream>
#include <limits>
#include <map>
#include <numeric>
#include <set>
#include <thread>
#include <tuple>

#include <nlohmann/json.hpp>

#include "geodata/geotiff.hpp"
#include "provinces/sha256.hpp"
#include "world/world_map.hpp"

namespace aeternum::importer {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kEarthKm = 6371.0;
constexpr int kChelsaNoData = 65535;
double rad(double d) { return d * kPi / 180.0; }

std::int16_t tenths(double v) { return static_cast<std::int16_t>(std::clamp(std::round(v * 10.0), -32000.0, 32000.0)); }

// ------------------------------------------------------- nearest point on the coast
struct Vec3 {
    double x, y, z;
};
Vec3 to_vec(double lon, double lat) {
    const double cl = std::cos(rad(lat));
    return {cl * std::cos(rad(lon)), cl * std::sin(rad(lon)), std::sin(rad(lat))};
}
double chord2(const Vec3& a, const Vec3& b) {
    const double x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
    return x * x + y * y + z * z;
}
class KdTree {
public:
    explicit KdTree(std::vector<Vec3> points) : p_(std::move(points)) { build(0, p_.size(), 0); }
    [[nodiscard]] double nearest_km(const Vec3& q) const {
        double best = std::numeric_limits<double>::max();
        search(0, p_.size(), 0, q, best);
        // Chord to great-circle distance.
        return 2.0 * std::asin(std::min(1.0, std::sqrt(best) / 2.0)) * kEarthKm;
    }
    [[nodiscard]] bool empty() const { return p_.empty(); }

private:
    static double axis(const Vec3& v, int a) { return a == 0 ? v.x : a == 1 ? v.y : v.z; }
    void build(std::size_t lo, std::size_t hi, int depth) {
        if (hi - lo <= 8) return;
        const std::size_t mid = lo + (hi - lo) / 2;
        const int a = depth % 3;
        std::nth_element(p_.begin() + static_cast<std::ptrdiff_t>(lo), p_.begin() + static_cast<std::ptrdiff_t>(mid), p_.begin() + static_cast<std::ptrdiff_t>(hi),
                         [a](const Vec3& l, const Vec3& r) { return axis(l, a) < axis(r, a); });
        build(lo, mid, depth + 1);
        build(mid + 1, hi, depth + 1);
    }
    void search(std::size_t lo, std::size_t hi, int depth, const Vec3& q, double& best) const {
        if (hi - lo <= 8) {
            for (std::size_t i = lo; i < hi; ++i) best = std::min(best, chord2(q, p_[i]));
            return;
        }
        const std::size_t mid = lo + (hi - lo) / 2;
        const int a = depth % 3;
        best = std::min(best, chord2(q, p_[mid]));
        const double d = axis(q, a) - axis(p_[mid], a);
        if (d < 0) {
            search(lo, mid, depth + 1, q, best);
            if (d * d < best) search(mid + 1, hi, depth + 1, q, best);
        } else {
            search(mid + 1, hi, depth + 1, q, best);
            if (d * d < best) search(lo, mid, depth + 1, q, best);
        }
    }
    std::vector<Vec3> p_;
};

std::uint16_t km16(double km) { return static_cast<std::uint16_t>(std::clamp(std::round(km), 0.0, 65000.0)); }

// Shaded relief from the land elevation, light from the north-west; 206 is flat.
void shade_relief(const std::vector<float>& elevation, const std::vector<std::uint8_t>& filled, int width, int height, double exaggeration, std::uint8_t* out, std::size_t stride) {
    const std::size_t w = static_cast<std::size_t>(width), h = static_cast<std::size_t>(height);
    const double pixel_km = 40030.0 / width;
    const double lx = -0.5, ly = -0.5, lz = std::sqrt(0.5);  // towards the light
    for (std::size_t y = 0; y < h; ++y) {
        const double lat = 90.0 - (static_cast<double>(y) + 0.5) * 180.0 / height;
        const double dx_m = std::max(100.0, pixel_km * 1000.0 * std::cos(rad(lat))), dy_m = pixel_km * 1000.0;
        for (std::size_t x = 0; x < w; ++x) {
            const std::size_t i = y * w + x;
            out[i * stride] = 206;
            if (!filled[i]) continue;
            const std::size_t left = y * w + (x + w - 1) % w, right = y * w + (x + 1) % w;
            const std::size_t up = y > 0 ? i - w : i, down = y + 1 < h ? i + w : i;
            const double e = elevation[i];
            const double zl = filled[left] ? elevation[left] : e, zr = filled[right] ? elevation[right] : e;
            const double zu = filled[up] ? elevation[up] : e, zd = filled[down] ? elevation[down] : e;
            const double sx = (zr - zl) / (2.0 * dx_m) * exaggeration, sy = (zd - zu) / (2.0 * dy_m) * exaggeration;
            const double len = std::sqrt(sx * sx + sy * sy + 1.0);
            // Normal (-sx, -sy, 1) in x east, y south.
            const double lit = (-sx * lx - sy * ly + lz) / len;
            const double shade = (lit - lz) / lz;  // 0 on flat ground
            out[i * stride] = static_cast<std::uint8_t>(std::clamp(std::round(206.0 + 48.0 * shade * 1.6), 0.0, 255.0));
        }
    }
}

std::uint8_t mix8(double a, double b, double t) { return static_cast<std::uint8_t>(std::clamp(std::round(a + (b - a) * t), 0.0, 255.0)); }

Colour read_colour(const nlohmann::json& j, const char* key, Colour fallback) {
    if (j.contains(key) && j[key].is_array() && j[key].size() == 3) {
        return {static_cast<std::uint8_t>(j[key][0].get<int>()), static_cast<std::uint8_t>(j[key][1].get<int>()), static_cast<std::uint8_t>(j[key][2].get<int>())};
    }
    return fallback;
}

}  // namespace

int ClimateGrid::row(double lat) const { return static_cast<int>(std::floor((north - lat) / step)); }

std::uint32_t ClimateGrid::cell(double lon, double lat) const {
    const int r = row(lat);
    if (r < 0 || r >= nj || lat < kChelsaPolarLimit) return kNoCell;
    int c = static_cast<int>(std::floor((lon - west) / step));
    // A global grid starts a fraction of a pixel west of 180 W.
    if (c < 0 || c >= ni) c = static_cast<int>(std::floor((lon + (c < 0 ? 360.0 : -360.0) - west) / step));
    if (c < 0 || c >= ni) return kNoCell;
    return static_cast<std::uint32_t>(r) * static_cast<std::uint32_t>(ni) + static_cast<std::uint32_t>(c);
}

double ClimateGrid::lon_of(std::uint32_t cell) const { return west + (static_cast<double>(cell % static_cast<std::uint32_t>(ni)) + 0.5) * step; }
double ClimateGrid::lat_of(std::uint32_t cell) const { return north - (static_cast<double>(cell / static_cast<std::uint32_t>(ni)) + 0.5) * step; }

std::string chelsa_file_name(const char* variable, int year, int month) {
    char buf[96];
    std::snprintf(buf, sizeof buf, "%s/%d/CHELSA_%s_%02d_%d_V.2.1.tif", variable, year, variable, month, year);
    return buf;
}

std::vector<std::string> chelsa_file_names(const ClimateGrid& grid) {
    std::vector<std::string> out;
    for (const char* v : kChelsaVariables)
        for (int y = grid.first_year; y <= grid.last_year; ++y)
            for (int m = 1; m <= 12; ++m) out.push_back(chelsa_file_name(v, y, m));
    return out;
}

void parallel_for(std::size_t n, const std::function<void(std::size_t)>& body) {
    std::atomic<std::size_t> next{0};
    const auto work = [&] {
        for (std::size_t i = next++; i < n; i = next++) body(i);
    };
    const unsigned count = std::clamp(std::thread::hardware_concurrency(), 1u, 8u);
    std::vector<std::thread> threads;
    for (unsigned k = 1; k < count; ++k) threads.emplace_back(work);
    work();
    for (std::thread& t : threads) t.join();
}

namespace {

// The file's own description against what the import expects of it. Empty when it fits.
std::string check_chelsa_file(const geodata::GeoTiff& f, const char* variable, int year, int month, const ClimateGrid& grid) {
    if (grid.level >= static_cast<int>(f.levels().size())) return "no overview " + std::to_string(grid.level);
    const geodata::GeoTiffLevel& level = f.levels()[static_cast<std::size_t>(grid.level)];
    if (level.width != grid.ni || level.height != grid.nj) return "unexpected grid (" + std::to_string(level.width) + "x" + std::to_string(level.height) + ")";
    if (std::abs(f.west() - grid.west) > 1e-3 || std::abs(f.north() - grid.north) > 1e-3 || std::abs(f.pixel_x(grid.level) - grid.step) > 1e-6 ||
        std::abs(f.pixel_y(grid.level) - grid.step) > 1e-6)
        return "unexpected georeferencing";
    if (level.bits != 16 || level.sample_format != 1) return "unexpected sample type";
    if (!f.nodata() || *f.nodata() != kChelsaNoData) return "unexpected nodata value";
    const std::string& m = f.metadata();
    const auto has = [&](const std::string& text) { return m.find(text) != std::string::npos; };
    if (!has("name=\"variable\">" + std::string(variable) + "<")) return "another variable in its metadata";
    if (!has("name=\"source_id\">CHELSA_V2.1<")) return "not CHELSA V2.1 by its metadata";
    char date[32];
    std::snprintf(date, sizeof date, "name=\"datetime\">%04d-%02d-", year, month);
    if (!has(date)) return "another date in its metadata";
    const bool rain = std::string(variable) == "pr";
    if (!has(rain ? "name=\"variable_unit\">kg m-2 month-1<" : "name=\"variable_unit\">K<")) return "another unit in its metadata";
    // pr has no scale: its values are the unit. If that changes, so must the conversion.
    if (rain ? has("role=\"scale\"") : !has("role=\"scale\">0.1")) return "another scale in its metadata";
    return {};
}

// A stored value that cannot belong to its unit.
bool chelsa_value_ok(bool rain, float raw) { return rain ? (raw >= 0.0f && raw <= 20000.0f) : (raw >= 1500.0f && raw <= 3450.0f); }

}  // namespace

bool fill_climatology(const std::filesystem::path& dir, const ClimateGrid& grid, std::vector<ClimateWeight> weights, const std::vector<ClimateBinWeight>& bin_weights,
                      const world::WorldMap& map, std::vector<world::ProvinceExtra>& provinces, std::vector<std::string>& problems, std::string& log) {
    const std::size_t np = provinces.size();
    for (const std::string& name : chelsa_file_names(grid))
        if (!std::filesystem::exists(dir / name)) problems.push_back("CHELSA file missing: " + name);
    if (!problems.empty()) return false;
    // A province too small for a cell of the rasters has the climate of the place it is.
    std::vector<std::uint64_t> total(np * world::kClimateGroups, 0);
    std::vector<std::uint8_t> has_cells(np, 0);
    for (const ClimateWeight& w : weights) {
        has_cells[w.province] = 1;
        total[w.province * static_cast<std::size_t>(world::kClimateGroups)] += w.weight;
        if (w.group >= 1 && w.group < world::kClimateGroups) total[w.province * static_cast<std::size_t>(world::kClimateGroups) + w.group] += w.weight;
    }
    for (std::size_t p = 0; p < np; ++p)
        if (!has_cells[p]) weights.push_back({grid.cell(map.provinces[p].label_point.lon, map.provinces[p].label_point.lat), static_cast<std::uint16_t>(p), kClimateLabel, 1});
    // Dense numbering of the cells in use, in cell order.
    std::vector<std::uint32_t> cells;
    cells.reserve(weights.size());
    for (const ClimateWeight& w : weights)
        if (w.cell != kNoCell) cells.push_back(w.cell);
    std::sort(cells.begin(), cells.end());
    cells.erase(std::unique(cells.begin(), cells.end()), cells.end());
    const std::size_t nc = cells.size();
    std::vector<std::uint32_t> dense(weights.size(), kNoCell);
    for (std::size_t i = 0; i < weights.size(); ++i)
        if (weights[i].cell != kNoCell) dense[i] = static_cast<std::uint32_t>(std::lower_bound(cells.begin(), cells.end(), weights[i].cell) - cells.begin());
    std::vector<std::uint32_t> bin_dense(bin_weights.size(), kNoCell);
    for (std::size_t i = 0; i < bin_weights.size(); ++i) {
        if (bin_weights[i].cell == kNoCell) continue;
        const auto at = std::lower_bound(cells.begin(), cells.end(), bin_weights[i].cell);
        if (at != cells.end() && *at == bin_weights[i].cell) bin_dense[i] = static_cast<std::uint32_t>(at - cells.begin());
    }
    constexpr std::size_t kBins = world::kElevationBinEdges.size();
    const int years = grid.last_year - grid.first_year + 1;

    // One field: a variable in a calendar month, over all the years. Each is worked
    // out alone and kept by index, so the result does not depend on the threads.
    struct Field {
        std::string problem;
        std::vector<double> sum;           // province x group: value x weight
        std::vector<std::uint64_t> valid;  // province x group: weight with a value
        std::vector<float> label;          // province: value under the label point
        std::vector<double> bin_sum;       // province x elevation bin: value x weight
        std::vector<std::uint64_t> bin_valid;
    };
    constexpr std::size_t kVariables = kChelsaVariables.size();
    std::vector<Field> fields(kVariables * 12);
    std::atomic<bool> failed{false};
    parallel_for(fields.size(), [&](std::size_t index) {
        if (failed) return;
        Field& field = fields[index];
        const char* variable = kChelsaVariables[index / 12];
        const int month = static_cast<int>(index % 12) + 1;
        const bool rain = std::string(variable) == "pr";
        std::vector<std::uint32_t> sum(nc, 0);
        std::vector<std::uint8_t> count(nc, 0);
        for (int y = grid.first_year; y <= grid.last_year; ++y) {
            const std::string name = chelsa_file_name(variable, y, month);
            std::string error;
            auto file = geodata::GeoTiff::open(dir / name, error);
            if (!file) {
                field.problem = "CHELSA " + error;
                failed = true;
                return;
            }
            const std::string wrong = check_chelsa_file(*file, variable, y, month, grid);
            if (!wrong.empty()) {
                field.problem = name + ": " + wrong;
                failed = true;
                return;
            }
            for (std::size_t c = 0; c < nc;) {
                const int row = static_cast<int>(cells[c] / static_cast<std::uint32_t>(grid.ni));
                const auto values = file->read_rows(grid.level, row, 1, error);
                if (!values) {
                    field.problem = name + ": " + error;
                    failed = true;
                    return;
                }
                for (; c < nc && static_cast<int>(cells[c] / static_cast<std::uint32_t>(grid.ni)) == row; ++c) {
                    const float raw = (*values)[cells[c] % static_cast<std::uint32_t>(grid.ni)];
                    if (raw == static_cast<float>(kChelsaNoData)) continue;
                    if (!chelsa_value_ok(rain, raw)) {
                        field.problem = name + ": value " + std::to_string(raw) + " does not fit its unit";
                        failed = true;
                        return;
                    }
                    sum[c] += static_cast<std::uint32_t>(raw);
                    ++count[c];
                }
            }
        }
        field.sum.assign(np * world::kClimateGroups, 0.0);
        field.valid.assign(np * world::kClimateGroups, 0);
        field.label.assign(np, std::numeric_limits<float>::quiet_NaN());
        // A cell counts only with all its years.
        for (std::size_t i = 0; i < weights.size(); ++i) {
            const std::uint32_t c = dense[i];
            if (c == kNoCell || count[c] != years) continue;
            const double raw = static_cast<double>(sum[c]) / years;
            const double value = rain ? chelsa_millimetres(raw) : chelsa_celsius(raw);
            const ClimateWeight& w = weights[i];
            if (w.group == kClimateLabel) {
                field.label[w.province] = static_cast<float>(value);
                continue;
            }
            const std::size_t at = w.province * static_cast<std::size_t>(world::kClimateGroups);
            field.sum[at] += value * w.weight;
            field.valid[at] += w.weight;
            if (w.group >= 1 && w.group < world::kClimateGroups) {
                field.sum[at + w.group] += value * w.weight;
                field.valid[at + w.group] += w.weight;
            }
        }
        field.bin_sum.assign(np * kBins, 0.0);
        field.bin_valid.assign(np * kBins, 0);
        for (std::size_t i = 0; i < bin_weights.size(); ++i) {
            const std::uint32_t c = bin_dense[i];
            if (c == kNoCell || count[c] != years) continue;
            const double raw = static_cast<double>(sum[c]) / years;
            const ClimateBinWeight& w = bin_weights[i];
            const std::size_t at = w.province * kBins + w.bin;
            field.bin_sum[at] += (rain ? chelsa_millimetres(raw) : chelsa_celsius(raw)) * w.weight;
            field.bin_valid[at] += w.weight;
        }
    });
    for (const Field& f : fields)
        if (!f.problem.empty()) problems.push_back(f.problem);
    if (!problems.empty()) return false;

    const auto put = [](world::MonthClimate& m, std::size_t variable, double value) {
        (variable == 0 ? m.mean : variable == 1 ? m.low : variable == 2 ? m.high : m.rain) = tenths(value);
    };
    std::size_t measured = 0, derived = 0, none = 0, partial = 0;
    for (std::size_t p = 0; p < np; ++p) {
        world::ProvinceClimate& pc = provinces[p].climate;
        const std::size_t at = p * static_cast<std::size_t>(world::kClimateGroups);
        if (!has_cells[p]) {
            bool complete = true;
            for (const Field& f : fields) complete = complete && !std::isnan(f.label[p]);
            if (!complete) {
                ++none;
                continue;
            }
            pc.status = world::DataStatus::Derived;
            pc.groups[0].share = 1000;
            for (std::size_t k = 0; k < fields.size(); ++k) put(pc.groups[0].months[k % 12], k / 12, static_cast<double>(fields[k].label[p]));
            ++derived;
            continue;
        }
        // Twelve months of all four variables, or nothing.
        const auto group_complete = [&](std::size_t g) {
            for (const Field& f : fields)
                if (f.valid[at + g] == 0) return false;
            return true;
        };
        if (!group_complete(0)) {
            ++none;
            continue;
        }
        pc.status = world::DataStatus::Measured;
        std::uint64_t least = total[at];
        for (const Field& f : fields) least = std::min(least, f.valid[at]);
        pc.coverage = static_cast<std::uint16_t>(least * 1000 / std::max<std::uint64_t>(1, total[at]));
        if (pc.coverage < 1000) ++partial;
        std::uint64_t classified = 0;
        for (std::size_t g = 1; g < world::kClimateGroups; ++g) classified += total[at + g];
        for (std::size_t g = 0; g < world::kClimateGroups; ++g) {
            world::ClimateGroup& out = pc.groups[g];
            if (g == 0) out.share = 1000;
            else if (classified == 0 || !group_complete(g)) out.share = 0;
            else out.share = static_cast<std::uint16_t>(std::max<std::uint64_t>(1, total[at + g] * 1000 / classified));
            if (out.share == 0) continue;
            for (std::size_t k = 0; k < fields.size(); ++k) put(out.months[k % 12], k / 12, fields[k].sum[at + g] / static_cast<double>(fields[k].valid[at + g]));
        }
        for (std::size_t b = 0; b < kBins; ++b) {
            const std::size_t where = p * kBins + b;
            bool complete = true;
            for (const Field& f : fields) complete = complete && f.bin_valid[where] > 0;
            if (!complete) continue;
            world::ElevationBinClimate bin;
            bin.bin = static_cast<std::uint8_t>(b);
            for (std::size_t k = 0; k < fields.size(); ++k) put(bin.months[k % 12], k / 12, fields[k].bin_sum[where] / static_cast<double>(fields[k].bin_valid[where]));
            pc.by_elevation.push_back(bin);
        }
        ++measured;
    }
    log += "CHELSA V2.1 climatology 1991-2020: " + std::to_string(nc) + " cells read; provinces measured " + std::to_string(measured) + " (" + std::to_string(partial) + " only in part), from the cell under the label point " +
           std::to_string(derived) + ", missing " + std::to_string(none) + "\n";
    return true;
}

ChelsaCheck verify_chelsa(const std::filesystem::path& dir, const ClimateGrid& grid, const std::filesystem::path& lock) {
    ChelsaCheck out;
    std::map<std::string, std::string> pinned;
    {
        std::ifstream in(lock);
        for (std::string name, sha; in >> name >> sha;) pinned[name] = sha;
    }
    struct File {
        std::string name, sha;
        const char* variable = nullptr;
        int year = 0, month = 0;
        bool present = false;
        std::uint64_t bytes = 0, nodata = 0, polar = 0;
        float low = std::numeric_limits<float>::max(), high = std::numeric_limits<float>::lowest();
        std::vector<std::string> problems;
    };
    std::vector<File> files;
    for (const char* v : kChelsaVariables)
        for (int y = grid.first_year; y <= grid.last_year; ++y)
            for (int m = 1; m <= 12; ++m) {
                File f;
                f.name = chelsa_file_name(v, y, m);
                f.variable = v;
                f.year = y;
                f.month = m;
                files.push_back(std::move(f));
            }
    parallel_for(files.size(), [&](std::size_t index) {
        File& f = files[index];
        const std::filesystem::path path = dir / f.name;
        std::error_code ec;
        if (!std::filesystem::exists(path, ec)) {
            f.problems.push_back(f.name + ": missing");
            return;
        }
        f.present = true;
        f.bytes = std::filesystem::file_size(path, ec);
        const auto sha = provinces::sha256_file_hex(path);
        if (!sha) {
            f.problems.push_back(f.name + ": cannot be read");
            return;
        }
        f.sha = *sha;
        const auto it = pinned.find(f.name);
        if (it != pinned.end() && it->second != f.sha) f.problems.push_back(f.name + ": SHA-256 differs from the lock");
        std::string error;
        auto tiff = geodata::GeoTiff::open(path, error);
        if (!tiff) {
            f.problems.push_back(error);
            return;
        }
        const std::string wrong = check_chelsa_file(*tiff, f.variable, f.year, f.month, grid);
        if (!wrong.empty()) {
            f.problems.push_back(f.name + ": " + wrong);
            return;
        }
        const bool rain = std::string(f.variable) == "pr";
        for (int row = 0; row < grid.nj; ++row) {
            const auto values = tiff->read_rows(grid.level, row, 1, error);
            if (!values) {
                f.problems.push_back(f.name + ": " + error);
                return;
            }
            const bool polar = grid.north - (row + 0.5) * grid.step < kChelsaPolarLimit;
            for (const float raw : *values) {
                if (raw == static_cast<float>(kChelsaNoData)) {
                    ++f.nodata;
                    continue;
                }
                if (polar) {
                    if (!chelsa_value_ok(rain, raw)) ++f.polar;
                    continue;
                }
                f.low = std::min(f.low, raw);
                f.high = std::max(f.high, raw);
            }
        }
        if (f.high >= f.low && (!chelsa_value_ok(rain, f.low) || !chelsa_value_ok(rain, f.high)))
            f.problems.push_back(f.name + ": values " + std::to_string(f.low) + " to " + std::to_string(f.high) + " do not fit the unit");
    });
    std::size_t present = 0;
    std::string detail;
    for (const char* v : kChelsaVariables) {
        std::size_t n = 0;
        std::uint64_t bytes = 0, nodata = 0;
        float low = std::numeric_limits<float>::max(), high = std::numeric_limits<float>::lowest();
        const bool rain = std::string(v) == "pr";
        for (const File& f : files) {
            if (f.variable != v || !f.present) continue;
            ++n;
            bytes += f.bytes;
            nodata = std::max(nodata, f.nodata);
            if (f.high >= f.low) {
                low = std::min(low, f.low);
                high = std::max(high, f.high);
            }
        }
        present += n;
        out.bytes += bytes;
        out.summary += std::string(v) + ": " + std::to_string(n) + " files, " + std::to_string(bytes) + " bytes";
        if (high >= low) {
            char buf[96];
            if (rain) std::snprintf(buf, sizeof buf, ", %.0f to %.0f mm/month", chelsa_millimetres(static_cast<double>(low)), chelsa_millimetres(static_cast<double>(high)));
            else std::snprintf(buf, sizeof buf, ", %.1f to %.1f C", chelsa_celsius(static_cast<double>(low)), chelsa_celsius(static_cast<double>(high)));
            out.summary += buf;
        }
        out.summary += ", at most " + std::to_string(nodata) + " nodata cells in a file\n";
    }
    std::size_t polar_files = 0;
    for (const File& f : files) {
        out.polar_values += f.polar;
        polar_files += f.polar > 0 ? 1 : 0;
    }
    if (out.polar_values > 0) out.summary += "south of 89.9 S, not read: " + std::to_string(out.polar_values) + " impossible values in " + std::to_string(polar_files) + " files\n";
    for (File& f : files) {
        if (f.polar > 0) detail += f.name + ": " + std::to_string(f.polar) + " impossible values south of 89.9 S, not read\n";
        if (!f.sha.empty()) {
            out.hashes.push_back({f.name, f.sha});
            detail += f.name + " " + std::to_string(f.bytes) + " " + f.sha + "\n";
        }
        for (std::string& p : f.problems) out.problems.push_back(std::move(p));
    }
    out.complete = out.problems.empty() && present == files.size();
    out.summary = "CHELSA V2.1 monthly check: " + std::to_string(present) + " of " + std::to_string(files.size()) + " files, years " + std::to_string(grid.first_year) + "-" + std::to_string(grid.last_year) +
                  ", overview " + std::to_string(grid.level) + (out.complete ? ", COMPLETE\n" : ", NOT COMPLETE\n") + out.summary;
    for (std::size_t i = 0; i < out.problems.size() && i < 20; ++i) out.summary += "problem: " + out.problems[i] + "\n";
    if (out.problems.size() > 20) out.summary += std::to_string(out.problems.size() - 20) + " more problems in the report\n";
    out.report = out.summary + "\n";
    for (const std::string& p : out.problems) out.report += "problem: " + p + "\n";
    out.report += detail;
    return out;
}

std::vector<std::string> check_climate_results(const world::ClimateDb& db) {
    std::vector<std::string> problems;
    std::size_t with_climate = 0;
    for (const world::ProvinceExtra& p : db.provinces) {
        if (p.climate.status == world::DataStatus::Missing) continue;
        ++with_climate;
        for (std::size_t g = 0; g < p.climate.groups.size(); ++g) {
            const world::ClimateGroup& group = p.climate.groups[g];
            if (group.share == 0) continue;
            for (std::size_t m = 0; m < 12; ++m) {
                const world::MonthClimate& c = group.months[m];
                const std::string where = p.id + " group " + std::to_string(g) + " month " + std::to_string(m + 1);
                if (c.mean == world::kNoClimateValue || c.low == world::kNoClimateValue || c.high == world::kNoClimateValue || c.rain == world::kNoClimateValue) problems.push_back(where + ": a value is missing");
                else if (c.mean < -700 || c.mean > 500) problems.push_back(where + ": mean temperature out of range");
                else if (c.low > c.mean + 15 || c.high < c.mean - 15) problems.push_back(where + ": low and high do not surround the mean");
                else if (c.rain < 0 || c.rain >= 32000) problems.push_back(where + ": precipitation out of range");
            }
        }
    }
    if (with_climate == 0) {
        problems.push_back("the climatology is missing");
        return problems;
    }
    const auto find = [&](const char* id) -> const world::ProvinceExtra* {
        for (const auto& p : db.provinces)
            if (p.id == id) return &p;
        return nullptr;
    };
    const auto month = [](const world::ProvinceExtra* p, std::size_t m) { return p->climate.groups[0].months[m]; };
    // Places whose climate is not in doubt: signs and orderings, no invented numbers.
    const auto* lisbon = find("prt_lisboa");
    const auto* moscow = find("rus_moskva");
    if (lisbon != nullptr && moscow != nullptr && lisbon->climate.status != world::DataStatus::Missing && moscow->climate.status != world::DataStatus::Missing) {
        if (month(lisbon, 0).mean <= 0) problems.push_back("Lisbon: January mean at or below freezing");
        if (month(moscow, 0).mean >= 0) problems.push_back("Moscow: January mean above freezing");
        if (month(moscow, 6).mean <= month(moscow, 0).mean) problems.push_back("Moscow: July not warmer than January");
        if (month(moscow, 6).mean - month(moscow, 0).mean <= month(lisbon, 6).mean - month(lisbon, 0).mean) problems.push_back("Moscow: not more continental than Lisbon");
    }
    return problems;
}

void fill_coast_distance(const world::WorldMap& map, const std::vector<ClimateWeight>& cells, const ClimateGrid& grid, std::vector<world::ProvinceExtra>& provinces) {
    const geo::MapLayer* seas = map.layer(world::layer_id::kSeaZones);
    const geo::MapLayer* layer = map.layer(world::layer_id::kProvinces);
    if (seas == nullptr || layer == nullptr || map.sea_zones.empty()) return;
    // The vertices of each kind of water. Those between two zones lie offshore, so
    // the nearest one from land is always on the coast.
    std::vector<Vec3> ocean, open_water, closed;
    for (const world::SeaZoneRecord& zone : map.sea_zones) {
        const geo::MapFeature& f = seas->features[zone.feature];
        for (std::uint32_t r = f.ring_first; r < f.ring_first + f.ring_count; ++r) {
            const geo::RingRange& ring = seas->rings[r];
            for (std::uint32_t k = 0; k < ring.count; ++k) {
                const geo::LonLat v = seas->vertex(ring.first + k);
                const Vec3 p = to_vec(v.lon, v.lat);
                if (zone.isolated) {
                    closed.push_back(p);
                } else {
                    open_water.push_back(p);
                    if (zone.category == "ocean") ocean.push_back(p);
                }
            }
        }
    }
    const KdTree ocean_tree(std::move(ocean)), open_tree(std::move(open_water)), closed_tree(std::move(closed));
    const std::array<const KdTree*, 3> trees{&ocean_tree, &open_tree, &closed_tree};
    // Area-weighted cells of each province, on a 0.1 degree grid: a distance needs no
    // more, and the climate grid can be much finer.
    constexpr std::uint32_t kCoastColumns = 3600;
    std::vector<std::vector<std::pair<std::uint32_t, std::uint32_t>>> by_province(provinces.size());
    for (const ClimateWeight& w : cells) {
        if (w.cell == kNoCell) continue;
        const std::uint32_t row = static_cast<std::uint32_t>(std::clamp((90.0 - grid.lat_of(w.cell)) * 10.0, 0.0, 1799.0));
        const std::uint32_t col = static_cast<std::uint32_t>(std::clamp((grid.lon_of(w.cell) + 180.0) * 10.0, 0.0, 3599.0));
        by_province[w.province].push_back({row * kCoastColumns + col, w.weight});
    }
    for (auto& list : by_province) {
        std::sort(list.begin(), list.end());
        std::size_t kept = 0;
        for (std::size_t i = 0; i < list.size(); ++i) {
            if (kept > 0 && list[kept - 1].first == list[i].first) list[kept - 1].second += list[i].second;
            else list[kept++] = list[i];
        }
        list.resize(kept);
    }
    for (std::size_t p = 0; p < provinces.size(); ++p) {
        const world::ProvinceRecord& rec = map.provinces[p];
        world::CoastDistance& out = provinces[p].coast;
        out.island = rec.island_parts > 0;
        for (const std::uint32_t z : rec.sea_zones) {
            if (z >= map.sea_zones.size()) continue;
            const world::SeaZoneRecord& zone = map.sea_zones[z];
            if (zone.isolated) {
                out.on_closed_sea = true;
            } else {
                out.on_open_sea = true;
                if (zone.category == "ocean") out.on_ocean = true;
            }
        }
        const std::array<world::WaterReach*, 3> reach{&out.ocean, &out.open_water, &out.closed_sea};
        const std::array<bool, 3> touches{out.on_ocean, out.on_open_sea, out.on_closed_sea};
        const geo::MapFeature& f = layer->features[rec.feature];
        for (std::size_t kind = 0; kind < 3; ++kind) {
            if (trees[kind]->empty()) continue;
            std::vector<std::pair<float, std::uint32_t>> list;
            for (const auto& [cell, weight] : by_province[p]) {
                const double lat = 90.0 - (static_cast<double>(cell / kCoastColumns) + 0.5) * 0.1, lon = (static_cast<double>(cell % kCoastColumns) + 0.5) * 0.1 - 180.0;
                list.push_back({static_cast<float>(trees[kind]->nearest_km(to_vec(lon, lat))), weight});
            }
            if (list.empty()) list.push_back({static_cast<float>(trees[kind]->nearest_km(to_vec(rec.label_point.lon, rec.label_point.lat))), 1});
            std::sort(list.begin(), list.end());
            std::uint64_t total = 0, cum = 0;
            for (const auto& [km, w] : list) total += w;
            float median = list.back().first;
            for (const auto& [km, w] : list) {
                cum += w;
                if (cum * 2 >= total) {
                    median = km;
                    break;
                }
            }
            double nearest = static_cast<double>(list.front().first);
            for (std::uint32_t r = f.ring_first; r < f.ring_first + f.ring_count; ++r) {
                const geo::RingRange& ring = layer->rings[r];
                for (std::uint32_t k = 0; k < ring.count; ++k) {
                    const geo::LonLat v = layer->vertex(ring.first + k);
                    nearest = std::min(nearest, trees[kind]->nearest_km(to_vec(v.lon, v.lat)));
                }
            }
            reach[kind]->status = world::DataStatus::Derived;
            reach[kind]->nearest_km = touches[kind] ? std::uint16_t{0} : km16(nearest);
            reach[kind]->median_km = km16(static_cast<double>(median));
        }
    }
}

std::vector<world::MountainPass> load_mountain_passes(const std::filesystem::path& file, const world::WorldMap& map, std::vector<std::string>& problems) {
    std::vector<world::MountainPass> out;
    if (file.empty()) return out;
    std::ifstream in(file);
    if (!in) {
        problems.push_back("mountain passes: cannot open " + file.generic_string());
        return out;
    }
    nlohmann::json j;
    try {
        j = nlohmann::json::parse(in);
    } catch (const std::exception& e) {
        problems.push_back(std::string("mountain passes: ") + e.what());
        return out;
    }
    if (!j.contains("passes") || !j["passes"].is_array()) {
        problems.push_back("mountain passes: no 'passes' list");
        return out;
    }
    auto index_of = [&](const std::string& id) -> int {
        for (std::size_t p = 0; p < map.provinces.size(); ++p)
            if (map.provinces[p].id == id) return static_cast<int>(p);
        return -1;
    };
    std::set<std::string> ids;
    for (const auto& e : j["passes"]) {
        world::MountainPass p;
        p.id = e.value("id", "");
        p.name = e.value("name", "");
        if (p.id.empty() || !ids.insert(p.id).second) {
            problems.push_back("mountain passes: empty or duplicate id '" + p.id + "'");
            continue;
        }
        if (!e.contains("height_m") || !e["height_m"].is_number() || !e.contains("lon") || !e.contains("lat") || e.value("source", "").empty()) {
            problems.push_back(p.id + ": height, coordinates and source are required; not recorded");
            continue;
        }
        p.lon = e["lon"].get<double>();
        p.lat = e["lat"].get<double>();
        p.height_m = static_cast<std::int16_t>(e["height_m"].get<int>());
        p.source = e.value("source", "");
        p.note = e.value("note", "");
        const std::string role = e.value("role", "");
        const std::string confidence = e.value("confidence", "");
        if (role != "lowest_crossing" && role != "historic_route") {
            problems.push_back(p.id + ": unknown role '" + role + "'; not recorded");
            continue;
        }
        p.role = role == "lowest_crossing" ? world::PassRole::LowestCrossing : world::PassRole::HistoricRoute;
        if (confidence != "high" && confidence != "medium" && confidence != "low") {
            problems.push_back(p.id + ": unknown confidence '" + confidence + "'; not recorded");
            continue;
        }
        p.confidence = confidence == "high" ? world::PassConfidence::High : confidence == "medium" ? world::PassConfidence::Medium : world::PassConfidence::Low;
        const int a = index_of(e.value("province_a", "")), b = index_of(e.value("province_b", ""));
        if (a < 0 || b < 0 || a == b) {
            problems.push_back(p.id + ": provinces '" + e.value("province_a", "") + "' and '" + e.value("province_b", "") + "' not found; not recorded");
            continue;
        }
        p.a = static_cast<std::uint16_t>(std::min(a, b));
        p.b = static_cast<std::uint16_t>(std::max(a, b));
        out.push_back(std::move(p));
    }
    return out;
}

ZoneSettings load_zone_settings(const std::filesystem::path& file, std::vector<std::string>& problems) {
    ZoneSettings s;
    std::ifstream in(file);
    if (!in) return s;
    try {
        const nlohmann::json j = nlohmann::json::parse(in);
        std::vector<world::ElevationZone> zones;
        for (const auto& z : j.at("zones")) {
            world::ElevationZone e;
            e.id = z.at("id").get<std::string>();
            e.upper_m = z.contains("upper_m") ? z["upper_m"].get<int>() : std::numeric_limits<int>::max();
            zones.push_back(e);
        }
        const std::string error = world::check_elevation_zones(zones);
        if (!error.empty()) throw std::runtime_error(error);
        s.zones = zones;
        s.valley_margin_m = j.value("valley_margin_m", s.valley_margin_m);
        s.valley_min_relief_m = j.value("valley_min_relief_m", s.valley_min_relief_m);
    } catch (const std::exception& e) {
        problems.push_back("elevation zones: " + std::string(e.what()) + "; defaults used");
        s = ZoneSettings{};
    }
    return s;
}

PhysicalPalette load_physical_palette(const std::filesystem::path& file, std::vector<std::string>& problems) {
    PhysicalPalette p;
    std::ifstream in(file);
    if (!in) return p;
    try {
        const nlohmann::json j = nlohmann::json::parse(in);
        p.plain = read_colour(j, "plain", p.plain);
        p.hill = read_colour(j, "hill", p.hill);
        p.plateau = read_colour(j, "plateau", p.plateau);
        p.mountain = read_colour(j, "mountain", p.mountain);
        p.high_mountain = read_colour(j, "high_mountain", p.high_mountain);
        p.desert = read_colour(j, "desert", p.desert);
        p.ice = read_colour(j, "ice", p.ice);
        p.wetland = read_colour(j, "wetland", p.wetland);
        p.unclassified = read_colour(j, "unclassified", p.unclassified);
        p.high_mountain_m = j.value("high_mountain_m", p.high_mountain_m);
        p.relief_exaggeration = j.value("relief_exaggeration", p.relief_exaggeration);
        p.fine_relief_exaggeration = j.value("fine_relief_exaggeration", p.fine_relief_exaggeration);
    } catch (const std::exception& e) {
        problems.push_back("physical palette: " + std::string(e.what()) + "; defaults used");
        p = PhysicalPalette{};
    }
    return p;
}

double smallest_palette_distance(const PhysicalPalette& p) {
    const std::array<Colour, 8> all{p.plain, p.hill, p.plateau, p.mountain, p.high_mountain, p.desert, p.ice, p.wetland};
    double best = std::numeric_limits<double>::max();
    for (std::size_t i = 0; i < all.size(); ++i)
        for (std::size_t j = i + 1; j < all.size(); ++j) {
            const double dr = all[i].r - all[j].r, dg = all[i].g - all[j].g, db = all[i].b - all[j].b;
            best = std::min(best, std::sqrt(dr * dr + dg * dg + db * db));
        }
    return best;
}

void compose_relief_image(const std::vector<std::int32_t>& sum, const std::vector<std::uint8_t>& count, int width, int height, double exaggeration, geodata::Raster& relief) {
    const std::size_t n = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    relief.width = width;
    relief.height = height;
    relief.channels = 1;
    relief.pixels.assign(n, 206);
    std::vector<float> elevation(n, 0.0f);
    std::vector<std::uint8_t> filled(n, 0);
    for (std::size_t i = 0; i < n; ++i)
        if (count[i] > 0) {
            elevation[i] = static_cast<float>(sum[i]) / static_cast<float>(count[i]);
            filled[i] = 1;
        }
    shade_relief(elevation, filled, width, height, exaggeration, relief.pixels.data(), 1);
}

void compose_physical_images(const std::vector<PhysicalPixel>& pixels, int width, int height, const PhysicalPalette& palette, geodata::Raster& land, geodata::Raster& sea) {
    const std::size_t w = static_cast<std::size_t>(width), h = static_cast<std::size_t>(height), n = w * h;
    land.width = sea.width = width;
    land.height = sea.height = height;
    land.channels = 4;
    sea.channels = 3;
    land.pixels.assign(n * 4, 0);
    sea.pixels.assign(n * 3, 0);
    std::vector<std::uint8_t> water(n, 1), filled(n, 0);
    std::vector<float> elevation(n, 0.0f);
    constexpr double kDeepest = 11000.0;
    for (std::size_t i = 0; i < n; ++i) {
        const PhysicalPixel& x = pixels[i];
        int land_cells = 0;
        for (const std::uint8_t c : x.classes) land_cells += c;
        const int all = land_cells + x.sea;
        // Depth on a square-root scale: shelves and basins are both legible.
        const double depth = x.sea > 0 ? std::max(0.0, -static_cast<double>(x.sea_sum) / x.sea) : 0.0;
        sea.pixels[i * 3] = static_cast<std::uint8_t>(std::clamp(std::round(255.0 * (1.0 - std::sqrt(depth / kDeepest))), 0.0, 255.0));
        if (land_cells == 0) continue;
        if (all > 0 && land_cells * 2 >= all) water[i] = 0;
        elevation[i] = static_cast<float>(x.land_sum) / static_cast<float>(land_cells);
        filled[i] = 1;
        // The categories in their shares: the colour is the cells', never one label.
        const double t = land_cells;
        const double desert = std::min<double>(x.desert, x.classes[0] + x.classes[1] + x.classes[2]);
        const double rest = std::max(0.0, x.classes[0] + x.classes[1] + x.classes[2] - desert);
        const double scale = (x.classes[0] + x.classes[1] + x.classes[2]) > 0 ? rest / (x.classes[0] + x.classes[1] + x.classes[2]) : 0.0;
        const double high = std::min<double>(x.high, x.classes[3]);
        double r = 0, g = 0, b = 0;
        auto add = [&](const Colour& c, double weight) {
            r += c.r * weight;
            g += c.g * weight;
            b += c.b * weight;
        };
        add(palette.plain, x.classes[0] * scale);
        add(palette.hill, x.classes[1] * scale);
        add(palette.plateau, x.classes[2] * scale);
        add(palette.desert, desert);
        add(palette.mountain, x.classes[3] - high);
        add(palette.high_mountain, high);
        add(palette.unclassified, x.classes[4]);
        r /= t;
        g /= t;
        b /= t;
        // Permanent ice and wetland over the morphology, in their measured shares.
        const double ice = x.wc_total > 0 ? static_cast<double>(x.wc_ice) / x.wc_total : static_cast<double>(x.ice_sheet) / t;
        const double wet = x.wc_total > 0 ? static_cast<double>(x.wc_wetland) / x.wc_total : 0.0;
        r = r + (palette.wetland.r - r) * wet;
        g = g + (palette.wetland.g - g) * wet;
        b = b + (palette.wetland.b - b) * wet;
        land.pixels[i * 4] = mix8(r, palette.ice.r, ice);
        land.pixels[i * 4 + 1] = mix8(g, palette.ice.g, ice);
        land.pixels[i * 4 + 2] = mix8(b, palette.ice.b, ice);
    }
    shade_relief(elevation, filled, width, height, palette.relief_exaggeration, land.pixels.data() + 3, 4);
    // Land colours reach a few pixels beyond the coast: polygons are finer than the image.
    for (int pass = 0; pass < 6; ++pass) {
        std::vector<std::uint8_t> next = filled;
        for (std::size_t y = 0; y < h; ++y)
            for (std::size_t x = 0; x < w; ++x) {
                const std::size_t i = y * w + x;
                if (filled[i]) continue;
                const std::array<std::size_t, 4> around{y * w + (x + w - 1) % w, y * w + (x + 1) % w, y > 0 ? i - w : i, y + 1 < h ? i + w : i};
                for (const std::size_t a : around)
                    if (filled[a]) {
                        for (std::size_t c = 0; c < 3; ++c) land.pixels[i * 4 + c] = land.pixels[a * 4 + c];
                        next[i] = 1;
                        break;
                    }
            }
        filled = std::move(next);
    }
    const std::vector<std::uint8_t> distance = geodata::coast_distance(water, width, height);
    for (std::size_t i = 0; i < n; ++i) {
        sea.pixels[i * 3 + 1] = distance[i];
        sea.pixels[i * 3 + 2] = water[i] ? 255 : 0;
    }
}

}  // namespace aeternum::importer

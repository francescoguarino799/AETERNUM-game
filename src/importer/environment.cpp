#include "importer/environment.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <limits>
#include <map>
#include <numeric>
#include <set>
#include <sstream>
#include <tuple>
#include <unordered_map>

#include <nlohmann/json.hpp>

#include "geo/geojson.hpp"
#include "geo/issues.hpp"
#include "geodata/geotiff.hpp"
#include "geodata/shapefile.hpp"
#include "provinces/sha256.hpp"

namespace aeternum::importer {

namespace {

using world::DataStatus;
using world::TerrainClass;

// Part of the fingerprint: change it whenever the output of the pipeline changes, or an
// up-to-date check would keep a database built by older code.
constexpr const char* kImporterVersion = "environment-7";
constexpr double kPi = 3.14159265358979323846;
constexpr double kEarthRadiusM = 6371000.0;
constexpr double kReliefRadiusKm = 7.0;   // Kapos et al. 2000: local elevation range within 7 km
constexpr double kClimateNearbyKm = 3.0;  // a climate class may come from a land cell this close
constexpr double kAlongRiverKm = 3.0;     // a border sample this close to a river follows it
constexpr double kWidthMatchKm = 3.0;     // GRWL centreline this close gives the width
constexpr double kPassBorderKm = 5.0;        // a documented pass must be this close to the shared border (the 1:10m lines are off by about 1 km)
constexpr int kPassDemAgreementM = 150;      // and GLO-90 at its coordinates this close to its height
constexpr std::uint16_t kNone = 0xFFFF;
constexpr std::int16_t kNoValue = std::numeric_limits<std::int16_t>::min();
constexpr int kHistMin = -500, kHistMax = 9000;  // elevation histogram range (m); values are clamped into it

enum SourceIndex : std::uint8_t { kEtopo = 0, kGlo90 = 1, kWorldCover = 2, kKoppen = 3, kRivers = 4, kGrwl = 5, kSourceCount = 6 };
constexpr std::array<const char*, kSourceCount> kSourceIds{"etopo_2022_30s", "copernicus_glo90", "esa_worldcover_2021", "koppen_geiger_2018",
                                                           "natural_earth_rivers", "grwl"};

double radians(double d) { return d * kPi / 180.0; }

// Distance in km for points close together (equirectangular).
double km_between(double lon1, double lat1, double lon2, double lat2) {
    const double x = radians(lon2 - lon1) * std::cos(radians((lat1 + lat2) / 2)), y = radians(lat2 - lat1);
    return std::sqrt(x * x + y * y) * kEarthRadiusM / 1000.0;
}

template <typename T>
T clamp_to(double v) {
    return static_cast<T>(std::clamp(v, static_cast<double>(std::numeric_limits<T>::min()), static_cast<double>(std::numeric_limits<T>::max())));
}

// ---------------------------------------------------------------- raster grid
struct Grid {
    int width = 0, height = 0;
    double west = 0, north = 0, px = 0, py = 0;
    bool wraps = false;  // covers 360 degrees of longitude
    [[nodiscard]] double lon(int i) const { return west + (i + 0.5) * px; }
    [[nodiscard]] double lat(int j) const { return north - (j + 0.5) * py; }
    [[nodiscard]] int col(double lon) const { return static_cast<int>(std::floor((lon - west) / px)); }
    [[nodiscard]] int row(double lat) const { return static_cast<int>(std::floor((north - lat) / py)); }
};
Grid grid_of(const geodata::GeoTiff& t, int level) {
    const geodata::GeoTiffLevel& l = t.levels()[static_cast<std::size_t>(level)];
    Grid g{l.width, l.height, t.west(), t.north(), t.pixel_x(level), t.pixel_y(level), false};
    g.wraps = std::abs(g.px * g.width - 360.0) < g.px / 2;
    return g;
}
// Area-proportional integer weight of a row (cell area shrinks with cos(lat)).
std::uint64_t row_weight(double lat) { return std::max<std::uint64_t>(1, static_cast<std::uint64_t>(std::llround(std::cos(radians(lat)) * 1000.0))); }

// ------------------------------------------------------- province rasterizer
struct Edge {
    double x1, y1, x2, y2;
    std::uint16_t province;
};

std::vector<Edge> province_edges(const world::WorldMap& map) {
    std::vector<Edge> edges;
    const geo::MapLayer* layer = map.layer("provinces");
    if (layer == nullptr) return edges;
    for (std::size_t p = 0; p < map.provinces.size(); ++p) {
        const geo::MapFeature& f = layer->features[map.provinces[p].feature];
        for (std::uint32_t r = f.ring_first; r < f.ring_first + f.ring_count; ++r) {
            const geo::RingRange& ring = layer->rings[r];
            for (std::uint32_t k = 0; k < ring.count; ++k) {
                const geo::LonLat a = layer->vertex(ring.first + k), b = layer->vertex(ring.first + (k + 1) % ring.count);
                if (a.lat != b.lat) edges.push_back({a.lon, a.lat, b.lon, b.lat, static_cast<std::uint16_t>(p)});
            }
        }
    }
    return edges;
}

// Owner (province index) of every cell centre of a grid, row by row, rows in
// increasing order: an active-edge scanline over all provinces at once.
class RowRasterizer {
public:
    RowRasterizer(const std::vector<Edge>& edges, const Grid& g) : edges_(&edges), g_(g), bucket_(static_cast<std::size_t>(std::max(0, g.height))), last_(edges.size(), -1) {
        for (std::size_t e = 0; e < edges.size(); ++e) {
            const Edge& x = edges[e];
            const double top = std::max(x.y1, x.y2), bottom = std::min(x.y1, x.y2);
            const int j0 = std::max(0, static_cast<int>(std::ceil((g.north - top) / g.py - 0.5)));
            const int j1 = std::min(g.height - 1, static_cast<int>(std::floor((g.north - bottom) / g.py - 0.5)));
            if (j0 > j1) continue;
            bucket_[static_cast<std::size_t>(j0)].push_back(static_cast<std::uint32_t>(e));
            last_[e] = j1;
        }
    }

    // Fills owner[i] for row j (rows must be asked in increasing order).
    void fill(int j, std::vector<std::uint16_t>& owner) {
        owner.assign(static_cast<std::size_t>(g_.width), kNone);
        for (int r = next_; r <= j && r < g_.height; ++r)
            for (const std::uint32_t e : bucket_[static_cast<std::size_t>(r)]) active_.push_back(e);
        next_ = std::max(next_, j + 1);
        active_.erase(std::remove_if(active_.begin(), active_.end(), [&](std::uint32_t e) { return last_[e] < j; }), active_.end());
        const double y = g_.lat(j);
        hits_.clear();
        for (const std::uint32_t e : active_) {
            const Edge& x = (*edges_)[e];
            if ((x.y1 > y) != (x.y2 > y)) hits_.push_back({x.province, x.x1 + (y - x.y1) * (x.x2 - x.x1) / (x.y2 - x.y1)});
        }
        std::sort(hits_.begin(), hits_.end());
        for (std::size_t k = 0; k < hits_.size();) {
            std::size_t end = k;
            while (end < hits_.size() && hits_[end].first == hits_[k].first) ++end;
            if ((end - k) % 2 != 0) ++odd_;  // a damaged ring: the last crossing is ignored
            for (std::size_t m = k; m + 1 < end; m += 2) {
                const int i0 = std::max(0, static_cast<int>(std::ceil((hits_[m].second - g_.west) / g_.px - 0.5)));
                const int i1 = std::min(g_.width - 1, static_cast<int>(std::floor((hits_[m + 1].second - g_.west) / g_.px - 0.5)));
                for (int i = i0; i <= i1; ++i) {
                    std::uint16_t& o = owner[static_cast<std::size_t>(i)];
                    if (o == kNone) {
                        o = hits_[m].first;
                    } else {
                        ++overlaps_;
                    }
                }
            }
            k = end;
        }
    }
    [[nodiscard]] std::uint64_t overlaps() const { return overlaps_; }
    [[nodiscard]] std::uint64_t odd() const { return odd_; }

private:
    const std::vector<Edge>* edges_;
    Grid g_;
    std::vector<std::vector<std::uint32_t>> bucket_;
    std::vector<int> last_;
    std::vector<std::uint32_t> active_;
    std::vector<std::pair<std::uint16_t, double>> hits_;
    int next_ = 0;
    std::uint64_t overlaps_ = 0, odd_ = 0;
};

}  // namespace

std::vector<ClimateWeight> province_grid_cells(const world::WorldMap& map, const ClimateGrid& grid) {
    const std::vector<Edge> edges = province_edges(map);
    Grid g{grid.ni, grid.nj, grid.west, grid.north, grid.step, grid.step, false};
    RowRasterizer raster(edges, g);
    std::vector<ClimateWeight> out;
    std::vector<std::uint8_t> has(map.provinces.size(), 0);
    std::vector<std::uint16_t> owner;
    for (int j = 0; j < g.height; ++j) {
        raster.fill(j, owner);
        const double lat = g.lat(j);
        if (lat < kChelsaPolarLimit) continue;
        const auto weight = static_cast<std::uint32_t>(row_weight(lat));
        for (int i = 0; i < g.width; ++i) {
            const std::uint16_t p = owner[static_cast<std::size_t>(i)];
            if (p == kNone) continue;
            has[p] = 1;
            out.push_back({static_cast<std::uint32_t>(j) * static_cast<std::uint32_t>(grid.ni) + static_cast<std::uint32_t>(i), p, 0, weight});
        }
    }
    for (std::size_t p = 0; p < map.provinces.size(); ++p)
        if (has[p] == 0) out.push_back({grid.cell(map.provinces[p].label_point.lon, map.provinces[p].label_point.lat), static_cast<std::uint16_t>(p), 0, 1});
    return out;
}

namespace {

// ---------------------------------------- sliding window max/min (van Herk / Gil-Werman)
// out[i] = max (or min) of a[i-h .. i+h], wrapping around when `wrap`, else padded.
void window_extreme(const std::vector<std::int16_t>& a, int h, bool wrap, bool is_max, std::vector<std::int16_t>& out) {
    const int n = static_cast<int>(a.size());
    const std::int16_t pad = is_max ? std::numeric_limits<std::int16_t>::min() : std::numeric_limits<std::int16_t>::max();
    out.assign(a.size(), pad);
    if (n == 0) return;
    auto better = [is_max](std::int16_t x, std::int16_t y) { return is_max ? std::max(x, y) : std::min(x, y); };
    if (wrap && 2 * h + 1 >= n) {  // the window holds the whole row
        std::int16_t all = pad;
        for (const std::int16_t v : a) all = better(all, v);
        out.assign(a.size(), all);
        return;
    }
    const int k = 2 * h + 1, m = n + 2 * h;
    std::vector<std::int16_t> e(static_cast<std::size_t>(m)), g(static_cast<std::size_t>(m)), s(static_cast<std::size_t>(m));
    for (int t = 0; t < m; ++t) {
        const int src = t - h;
        e[static_cast<std::size_t>(t)] = (src >= 0 && src < n) ? a[static_cast<std::size_t>(src)] : (wrap ? a[static_cast<std::size_t>((src % n + n) % n)] : pad);
    }
    for (int t = 0; t < m; ++t) g[static_cast<std::size_t>(t)] = (t % k == 0) ? e[static_cast<std::size_t>(t)] : better(g[static_cast<std::size_t>(t - 1)], e[static_cast<std::size_t>(t)]);
    for (int t = m - 1; t >= 0; --t)
        s[static_cast<std::size_t>(t)] = (t == m - 1 || (t + 1) % k == 0) ? e[static_cast<std::size_t>(t)] : better(s[static_cast<std::size_t>(t + 1)], e[static_cast<std::size_t>(t)]);
    for (int i = 0; i < n; ++i) out[static_cast<std::size_t>(i)] = better(s[static_cast<std::size_t>(i)], g[static_cast<std::size_t>(i + k - 1)]);
}

// ------------------------------------------------------------- accumulators
struct ProvinceAcc {
    std::uint64_t w_total = 0, w_valid = 0;
    std::uint32_t cells = 0;
    std::int64_t sum_e = 0;
    std::uint64_t sum_relief = 0, sum_slope = 0;  // weighted, slope in hundredths of a degree
    int min = std::numeric_limits<int>::max(), max = std::numeric_limits<int>::min();
    std::vector<std::uint64_t> hist;  // weighted, 1 m bins from kHistMin
    std::array<std::uint64_t, 8> bands{};
    std::array<std::uint64_t, 5> classes{};
    std::array<std::uint64_t, 31> kg{};
    std::uint64_t kg_w = 0, conf_w = 0;
    std::uint64_t valley = 0, ice = 0, ice_surface = 0;  // weights (E3)
    // Smaller than a cell: the cell under the label point.
    bool has_fallback_cell = false;
    std::int16_t fallback_e = kNoValue;
    std::uint8_t fallback_kg = 0, fallback_conf = 0;
};

struct Sample {
    float lon = 0, lat = 0;
    std::uint32_t link = 0;
    std::int16_t etopo = kNoValue, fine = kNoValue;
    std::uint8_t cls = world::kUnclassified;
};

struct RiverIndex {
    struct Segment {
        double x1, y1, x2, y2;
        std::uint16_t river;
    };
    std::vector<Segment> segments;
    std::unordered_map<std::int64_t, std::vector<std::uint32_t>> grid;  // 0.25 degree buckets
    static std::int64_t key(int x, int y) { return static_cast<std::int64_t>(x) * 4096 + y; }
    static int cell(double v) { return static_cast<int>(std::floor(v * 4)); }
    void add(double x1, double y1, double x2, double y2, std::uint16_t river) {
        const std::uint32_t id = static_cast<std::uint32_t>(segments.size());
        segments.push_back({x1, y1, x2, y2, river});
        for (int x = cell(std::min(x1, x2)); x <= cell(std::max(x1, x2)); ++x)
            for (int y = cell(std::min(y1, y2)); y <= cell(std::max(y1, y2)); ++y) grid[key(x, y)].push_back(id);
    }
};

struct WidthIndex {  // GRWL centreline vertices with their median width
    struct Point {
        float lon, lat;
        std::uint16_t width;
    };
    std::vector<Point> points;
    std::unordered_map<std::int64_t, std::vector<std::uint32_t>> grid;  // 0.05 degree buckets
    static int cell(double v) { return static_cast<int>(std::floor(v * 20)); }
    static std::int64_t key(int x, int y) { return static_cast<std::int64_t>(x) * 8192 + y; }
    // Width of the nearest centreline vertex within max_km, or kNone.
    [[nodiscard]] std::uint16_t near(double lon, double lat, double max_km) const {
        const int reach = static_cast<int>(std::ceil(max_km / 111.0 * 20 / std::max(0.2, std::cos(radians(lat))))) + 1;
        double best = max_km;
        std::uint16_t width = kNone;
        for (int x = cell(lon) - reach; x <= cell(lon) + reach; ++x)
            for (int y = cell(lat) - reach; y <= cell(lat) + reach; ++y) {
                const auto it = grid.find(key(x, y));
                if (it == grid.end()) continue;
                for (const std::uint32_t id : it->second) {
                    const Point& p = points[id];
                    const double d = km_between(lon, lat, p.lon, p.lat);
                    if (d < best || (d == best && width != kNone && p.width > width)) {
                        best = d;
                        width = p.width;
                    }
                }
            }
        return width;
    }
};

bool segments_cross(double ax, double ay, double bx, double by, double cx, double cy, double dx, double dy, double& t) {
    const double den = (bx - ax) * (dy - cy) - (by - ay) * (dx - cx);
    if (den == 0) return false;
    t = ((cx - ax) * (dy - cy) - (cy - ay) * (dx - cx)) / den;
    const double u = ((cx - ax) * (by - ay) - (cy - ay) * (bx - ax)) / den;
    return t >= 0 && t <= 1 && u >= 0 && u <= 1;
}

double point_segment_km(double px, double py, const RiverIndex::Segment& s) {
    const double k = std::cos(radians(py));
    const double vx = (s.x2 - s.x1) * k, vy = s.y2 - s.y1, wx = (px - s.x1) * k, wy = py - s.y1;
    const double len = vx * vx + vy * vy;
    const double t = len > 0 ? std::clamp((wx * vx + wy * vy) / len, 0.0, 1.0) : 0.0;
    const double dx = wx - t * vx, dy = wy - t * vy;
    return std::sqrt(dx * dx + dy * dy) * kPi / 180.0 * kEarthRadiusM / 1000.0;
}

std::vector<std::filesystem::path> files_matching(const std::filesystem::path& dir, const std::string& prefix, const std::string& suffix) {
    std::vector<std::filesystem::path> out;
    std::error_code ec;
    if (!std::filesystem::is_directory(dir, ec)) return out;
    for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
        const std::string name = e.path().filename().string();
        if (e.is_regular_file() && name.rfind(prefix, 0) == 0 && name.size() >= suffix.size() && name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0)
            out.push_back(e.path());
    }
    std::sort(out.begin(), out.end());  // the order of the directory never matters
    return out;
}

std::set<std::string> absent_list(const std::filesystem::path& dir) {
    std::set<std::string> out;
    std::ifstream in(dir / "absent.txt");
    for (std::string line; std::getline(in, line);) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (!line.empty() && line[0] != '#') out.insert(line);
    }
    return out;
}

std::string hex64(std::uint64_t v) {
    char buf[17];
    std::snprintf(buf, sizeof buf, "%016llx", static_cast<unsigned long long>(v));
    return buf;
}

std::uint64_t fnv(std::uint64_t h, const std::string& s) {
    for (const char c : s) {
        h ^= static_cast<std::uint8_t>(c);
        h *= 1099511628211ull;
    }
    h ^= 0xFF;
    return h * 1099511628211ull;
}

const char* class_name(std::size_t c) {
    static constexpr std::array<const char*, 5> kNames{"pianura", "collina", "altopiano", "montagna", "non classificato"};
    return c < kNames.size() ? kNames[c] : "?";
}
const char* koppen_code(std::uint8_t k) {
    static constexpr std::array<const char*, 31> kCodes{"-",   "Af",  "Am",  "Aw",  "BWh", "BWk", "BSh", "BSk", "Csa", "Csb", "Csc",
                                                        "Cwa", "Cwb", "Cwc", "Cfa", "Cfb", "Cfc", "Dsa", "Dsb", "Dsc", "Dsd", "Dwa",
                                                        "Dwb", "Dwc", "Dwd", "Dfa", "Dfb", "Dfc", "Dfd", "ET",  "EF"};
    return k < kCodes.size() ? kCodes[k] : "?";
}

}  // namespace

// ============================================================== public helpers

EnvironmentInputs default_environment_inputs(const std::filesystem::path& root) {
    const std::filesystem::path raw = root / "data/geo/raw/environment";
    EnvironmentInputs in;
    in.manifest = root / "data/geo/environment_sources.json";
    in.etopo = raw / "etopo/ETOPO_2022_v1_30s_N90W180_surface.tif";
    in.koppen = raw / "koppen/Beck_KG_V1_present_0p0083.tif";
    in.koppen_confidence = raw / "koppen/Beck_KG_V1_present_conf_0p0083.tif";
    in.glo90_dir = raw / "glo90";
    in.worldcover_dir = raw / "worldcover";
    in.rivers = root / "data/geo/raw/ne_10m_rivers_lake_centerlines.geojson";
    in.grwl = raw / "grwl/GRWL_summaryStats.shp";
    in.chelsa_dir = raw / "chelsa_monthly";
    in.passes = root / "data/geo/mountain_passes.json";
    in.zones = root / "data/geo/elevation_zones.json";
    in.palette = root / "data/geo/physical_palette.json";
    return in;
}
std::filesystem::path environment_output(const std::filesystem::path& root) { return root / "data/geo/build/environment.aeenv"; }
std::filesystem::path environment_report_path(const std::filesystem::path& root) { return root / "data/geo/build/environment_report.txt"; }
std::filesystem::path environment_plan_path(const std::filesystem::path& root) { return root / "data/geo/build/environment_tiles.txt"; }
std::filesystem::path climate_output(const std::filesystem::path& root) { return root / "data/geo/build/climate.aeclim"; }
std::filesystem::path physical_land_path(const std::filesystem::path& root) { return root / "data/geo/build/terrain/physical_land.aetimg"; }
std::filesystem::path physical_sea_path(const std::filesystem::path& root) { return root / "data/geo/build/terrain/physical_sea.aetimg"; }
std::filesystem::path physical_relief_path(const std::filesystem::path& root) { return root / "data/geo/build/terrain/physical_relief.aetimg"; }
std::filesystem::path chelsa_lock_path(const std::filesystem::path& root) { return root / "data/geo/chelsa_monthly.lock"; }
std::filesystem::path chelsa_report_path(const std::filesystem::path& root) { return root / "data/geo/build/chelsa_verify_report.txt"; }

world::TerrainClass classify_cell(int e, double slope, int relief, bool ice) {
    if (ice && relief <= 300) return world::kUnclassified;  // an ice surface, not ground
    const bool rough = slope >= 5.0 || relief > 300;  // Kapos class 5 test
    if (e >= 2500 && rough) return world::kMountain;   // above 2500 m only with relief (E2 rule: no altitude-only mountains)
    if (e >= 1500 && e < 2500 && slope >= 2.0) return world::kMountain;  // Kapos class 4
    if (e >= 1000 && e < 1500 && rough) return world::kMountain;         // Kapos class 5
    if (e >= 300 && e < 1000 && relief > 300) return world::kHill;       // Kapos class 6
    if (e >= 500) return world::kPlateau;                                // Meybeck 2001: plateaus from 500 m
    return world::kPlain;
}

std::vector<std::uint16_t> thousandths(const std::vector<std::uint64_t>& parts, std::uint64_t total) {
    std::vector<std::uint16_t> out(parts.size(), 0);
    if (total == 0) return out;
    std::vector<std::pair<std::uint64_t, std::size_t>> rest;
    std::uint64_t given = 0, sum = 0;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        const std::uint64_t scaled = parts[i] * 1000u;  // weights stay far below 2^54
        out[i] = static_cast<std::uint16_t>(scaled / total);
        rest.push_back({static_cast<std::uint64_t>(scaled % total), i});
        given += out[i];
        sum += parts[i];
    }
    if (sum != total) return out;  // the parts do not cover the total: plain rounding down
    std::stable_sort(rest.begin(), rest.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    for (std::size_t k = 0; given < 1000 && k < rest.size(); ++k, ++given) ++out[rest[k].second];
    return out;
}

std::string glo90_tile_name(int lat, int lon) {
    char buf[96];
    std::snprintf(buf, sizeof buf, "Copernicus_DSM_COG_30_%c%02d_00_%c%03d_00_DEM.tif", lat >= 0 ? 'N' : 'S', std::abs(lat), lon >= 0 ? 'E' : 'W', std::abs(lon));
    return buf;
}
std::string worldcover_tile_name(int lat, int lon) {
    char buf[96];
    std::snprintf(buf, sizeof buf, "ESA_WorldCover_10m_2021_v200_%c%02d%c%03d_Map.tif", lat >= 0 ? 'N' : 'S', std::abs(lat), lon >= 0 ? 'E' : 'W', std::abs(lon));
    return buf;
}

EnvironmentIdentity identify_environment(const world::WorldMap& map, const EnvironmentInputs& in, const EnvironmentOptions& options) {
    EnvironmentIdentity id;
    nlohmann::json manifest;
    {
        std::ifstream f(in.manifest);
        if (f) {
            try {
                manifest = nlohmann::json::parse(f);
            } catch (...) {
                manifest = nlohmann::json();
            }
        }
    }
    auto meta = [&](const char* source, world::SourceRecord& r) {
        r.id = source;
        r.version = "unknown (no manifest entry)";
        r.licence = "unknown";
        if (manifest.is_object() && manifest.contains("datasets") && manifest["datasets"].is_array())
            for (const auto& d : manifest["datasets"])
                if (d.is_object() && d.value("id", "") == source) {
                    r.version = d.value("version", r.version);
                    r.licence = d.value("licence", r.licence);
                }
    };
    auto file_identity = [](const std::vector<std::filesystem::path>& files) -> std::string {
        std::string all;
        for (const auto& f : files) {
            const auto h = provinces::sha256_file_hex(f);
            if (!h) return {};
            all += f.filename().string() + " " + *h + "\n";
        }
        return files.size() == 1 ? all.substr(all.find(' ') + 1, 64) : provinces::sha256_hex(all);
    };
    const std::array<std::vector<std::filesystem::path>, kSourceCount> files{
        std::vector<std::filesystem::path>{in.etopo},
        files_matching(in.glo90_dir, "Copernicus_DSM_COG_30_", "_DEM.tif"),
        files_matching(in.worldcover_dir, "ESA_WorldCover_10m_2021_v200_", "_Map.tif"),
        std::vector<std::filesystem::path>{in.koppen, in.koppen_confidence},
        std::vector<std::filesystem::path>{in.rivers},
        std::vector<std::filesystem::path>{in.grwl, std::filesystem::path(in.grwl).replace_extension(".dbf")},
    };
    std::uint64_t h = fnv(14695981039346656037ull, kImporterVersion);
    h = fnv(h, hex64(map.fingerprint));
    h = fnv(h, std::to_string(options.worldcover_level) + "/" + std::to_string(options.border_step_m));
    for (std::size_t s = 0; s < kSourceCount; ++s) {
        world::SourceRecord r;
        meta(kSourceIds[s], r);
        bool all_exist = !files[s].empty();
        for (const auto& f : files[s]) all_exist = all_exist && std::filesystem::exists(f);
        r.present = all_exist;
        if (all_exist) r.identity = file_identity(files[s]);
        if (r.identity.empty()) r.present = false;
        h = fnv(h, r.id + "=" + (r.present ? r.identity : "absent"));
        id.sources.push_back(std::move(r));
    }
    id.fingerprint = h;
    return id;
}

EnvironmentIdentity identify_climate(const EnvironmentIdentity& environment, const EnvironmentInputs& in, const ClimateGrid& grid) {
    EnvironmentIdentity id;
    std::uint64_t h = fnv(environment.fingerprint, "climate-1");
    world::SourceRecord chelsa;
    chelsa.id = "chelsa_monthly";
    chelsa.version = "unknown (no manifest entry)";
    chelsa.licence = "unknown";
    {
        std::ifstream f(in.manifest);
        if (f) {
            try {
                const nlohmann::json manifest = nlohmann::json::parse(f);
                for (const auto& d : manifest.at("datasets"))
                    if (d.value("id", "") == chelsa.id) {
                        chelsa.version = d.value("version", chelsa.version);
                        chelsa.licence = d.value("licence", chelsa.licence);
                    }
            } catch (...) {
            }
        }
    }
    const std::vector<std::string> names = chelsa_file_names(grid);
    chelsa.present = true;
    for (const std::string& name : names)
        if (!std::filesystem::exists(in.chelsa_dir / name)) chelsa.present = false;
    if (chelsa.present) {
        std::vector<std::optional<std::string>> hashes(names.size());
        parallel_for(names.size(), [&](std::size_t i) { hashes[i] = provinces::sha256_file_hex(in.chelsa_dir / names[i]); });
        std::string all;
        for (std::size_t i = 0; i < names.size(); ++i) {
            if (!hashes[i]) chelsa.present = false;
            else all += names[i] + " " + *hashes[i] + "\n";
        }
        if (chelsa.present) chelsa.identity = provinces::sha256_hex(all);
    }
    h = fnv(h, chelsa.present ? chelsa.identity : "absent");
    id.sources.push_back(chelsa);
    for (const auto& file : {in.passes, in.zones, in.palette}) {
        const auto sha = provinces::sha256_file_hex(file);
        h = fnv(h, sha ? *sha : "absent");
    }
    id.fingerprint = h;
    return id;
}

// ================================================================== the build

EnvironmentBuild build_environment(const world::WorldMap& map, const EnvironmentInputs& in, const EnvironmentOptions& options) {
    EnvironmentBuild out;
    const auto started = std::chrono::steady_clock::now();
    std::ostringstream log;  // details for the report
    auto fail = [&](const std::string& message) {
        out.errors.push_back(message);
        return out;
    };
    const geo::MapLayer* layer = map.layer("provinces");
    if (layer == nullptr || map.provinces.empty()) return fail("the world map has no provinces");
    if (map.provinces.size() >= kNone) return fail("too many provinces for 16-bit indices");
    const std::size_t np = map.provinces.size();

    const EnvironmentIdentity identity = identify_environment(map, in, options);
    world::EnvironmentDb& db = out.db;
    db.fingerprint = identity.fingerprint;
    db.world_fingerprint = map.fingerprint;
    db.sources = identity.sources;
    auto present = [&](SourceIndex s) { return db.sources[s].present; };
    if (!present(kEtopo)) return fail("ETOPO 2022 30\" is missing (" + in.etopo.generic_string() + "): run scripts/fetch_environment first");

    // ----------------------------------------------------------- links and borders
    std::vector<std::pair<std::uint16_t, std::uint16_t>> pairs;
    for (std::size_t a = 0; a < np; ++a)
        for (const std::uint32_t b : map.provinces[a].neighbors) {
            if (b >= np) return fail("neighbour index out of range in the world map");
            if (a < b) pairs.push_back({static_cast<std::uint16_t>(a), static_cast<std::uint16_t>(b)});
        }
    std::sort(pairs.begin(), pairs.end());
    pairs.erase(std::unique(pairs.begin(), pairs.end()), pairs.end());

    // Vertex -> provinces, on the exact float coordinates of the partition.
    auto vkey = [](float lon, float lat) {
        std::uint32_t a = 0, b = 0;
        std::memcpy(&a, &lon, 4);
        std::memcpy(&b, &lat, 4);
        return (static_cast<std::uint64_t>(a) << 32) | b;
    };
    std::unordered_map<std::uint64_t, std::vector<std::uint16_t>> owners_of;
    for (std::size_t p = 0; p < np; ++p) {
        const geo::MapFeature& f = layer->features[map.provinces[p].feature];
        for (std::uint32_t r = f.ring_first; r < f.ring_first + f.ring_count; ++r) {
            const geo::RingRange& ring = layer->rings[r];
            for (std::uint32_t k = 0; k < ring.count; ++k) {
                const std::uint32_t v = ring.first + k;
                auto& list = owners_of[vkey(layer->coords[2 * static_cast<std::size_t>(v)], layer->coords[2 * static_cast<std::size_t>(v) + 1])];
                if (list.empty() || list.back() != p) list.push_back(static_cast<std::uint16_t>(p));
            }
        }
    }
    auto has = [&](std::uint64_t key, std::uint16_t p) {
        const auto it = owners_of.find(key);
        return it != owners_of.end() && std::find(it->second.begin(), it->second.end(), p) != it->second.end();
    };
    std::vector<Sample> samples;
    std::vector<std::pair<std::uint32_t, std::uint32_t>> link_samples(pairs.size(), {0, 0});  // first, count
    std::vector<std::uint32_t> link_length(pairs.size(), 0);
    std::size_t links_without_border = 0;
    for (std::size_t l = 0; l < pairs.size(); ++l) {
        const auto [a, b] = pairs[l];
        const geo::MapFeature& f = layer->features[map.provinces[a].feature];
        std::vector<std::array<double, 4>> shared;
        double length_km = 0;
        for (std::uint32_t r = f.ring_first; r < f.ring_first + f.ring_count; ++r) {
            const geo::RingRange& ring = layer->rings[r];
            for (std::uint32_t k = 0; k < ring.count; ++k) {
                const std::uint32_t v1 = ring.first + k, v2 = ring.first + (k + 1) % ring.count;
                const float x1 = layer->coords[2 * static_cast<std::size_t>(v1)], y1 = layer->coords[2 * static_cast<std::size_t>(v1) + 1];
                const float x2 = layer->coords[2 * static_cast<std::size_t>(v2)], y2 = layer->coords[2 * static_cast<std::size_t>(v2) + 1];
                if (has(vkey(x1, y1), b) && has(vkey(x2, y2), b)) {
                    shared.push_back({x1, y1, x2, y2});
                    length_km += km_between(x1, y1, x2, y2);
                }
            }
        }
        link_length[l] = static_cast<std::uint32_t>(std::llround(length_km * 1000));
        if (shared.empty()) {
            ++links_without_border;
            continue;
        }
        const double step_km = std::max(options.border_step_m / 1000.0, length_km / 60000.0);
        link_samples[l].first = static_cast<std::uint32_t>(samples.size());
        for (const auto& s : shared) {
            const double len = km_between(s[0], s[1], s[2], s[3]);
            const int n = std::max(1, static_cast<int>(std::ceil(len / step_km)));
            for (int k = 0; k < n; ++k) {
                const double t = static_cast<double>(k) / n;
                Sample smp;
                smp.lon = static_cast<float>(s[0] + (s[2] - s[0]) * t);
                smp.lat = static_cast<float>(s[1] + (s[3] - s[1]) * t);
                smp.link = static_cast<std::uint32_t>(l);
                samples.push_back(smp);
            }
        }
        link_samples[l].second = static_cast<std::uint32_t>(samples.size()) - link_samples[l].first;
    }
    owners_of.clear();
    log << "links: " << pairs.size() << " land links from the world map, " << samples.size() << " border samples, " << links_without_border
        << " links without a shared border segment\n";

    // ------------------------------------------------------------- ETOPO pass
    std::string error;
    auto etopo = geodata::GeoTiff::open(in.etopo, error);
    if (!etopo) return fail("ETOPO: " + error);
    const Grid g = grid_of(*etopo, 0);
    if (!(g.px > 0) || g.width < 2 || g.height < 2) return fail("ETOPO: bad grid");
    std::optional<geodata::GeoTiff> kg, kgc;
    Grid gk;
    if (present(kKoppen)) {
        kg = geodata::GeoTiff::open(in.koppen, error);
        if (kg) kgc = geodata::GeoTiff::open(in.koppen_confidence, error);
        if (!kg || !kgc) {
            out.warnings.push_back("Koppen-Geiger unreadable, climate left missing: " + error);
            kg.reset();
            kgc.reset();
            db.sources[kKoppen].present = false;
        } else {
            gk = grid_of(*kg, 0);
        }
    }
    const std::vector<Edge> edges = province_edges(map);
    // Settings and physical map accumulators (E3).
    const ZoneSettings zone_settings = load_zone_settings(in.zones, out.warnings);
    const PhysicalPalette palette = load_physical_palette(in.palette, out.warnings);
    const int phys_w = options.physical_width, phys_h = phys_w / 2;
    std::vector<PhysicalPixel> phys(static_cast<std::size_t>(phys_w) * static_cast<std::size_t>(phys_h));
    auto phys_index = [&](double lon, double lat) -> std::size_t {
        int px = static_cast<int>(std::floor((lon + 180.0) / 360.0 * phys_w));
        px = (px % phys_w + phys_w) % phys_w;
        const int py = std::clamp(static_cast<int>(std::floor((90.0 - lat) / 180.0 * phys_h)), 0, phys_h - 1);
        return static_cast<std::size_t>(py) * static_cast<std::size_t>(phys_w) + static_cast<std::size_t>(px);
    };
    // Permanent ice, cell by cell on the ETOPO grid: WorldCover pixels counted, then the majority.
    const std::size_t grid_cells = static_cast<std::size_t>(g.width) * static_cast<std::size_t>(g.height);
    std::vector<std::uint64_t> ice_mask((grid_cells + 63) / 64, 0);
    auto is_ice = [&](int i, int j) {
        const std::size_t k = static_cast<std::size_t>(j) * static_cast<std::size_t>(g.width) + static_cast<std::size_t>(i);
        return (ice_mask[k / 64] >> (k % 64)) & 1u;
    };

    // ------------------------------------------------------------- WorldCover
    const std::set<std::string> wc_absent = absent_list(in.worldcover_dir);
    {
        // 3-degree tiles holding province land: a 0.1-degree rasterization, plus
        // every province vertex (islands smaller than 0.1 degree).
        std::set<std::string> needed;
        auto tile_of = [](double lat, double lon) {
            return worldcover_tile_name(static_cast<int>(std::floor(lat / 3)) * 3, static_cast<int>(std::floor(lon / 3)) * 3);
        };
        const Grid coarse{3600, 1800, -180.0, 90.0, 0.1, 0.1, true};
        RowRasterizer cr(edges, coarse);
        std::vector<std::uint16_t> owner;
        for (int j = 0; j < coarse.height; ++j) {
            cr.fill(j, owner);
            for (int i = 0; i < coarse.width; ++i)
                if (owner[static_cast<std::size_t>(i)] != kNone) needed.insert(tile_of(coarse.lat(j), coarse.lon(i)));
        }
        for (std::size_t v = 0; v < layer->vertex_count(); ++v) {
            const geo::LonLat x = layer->vertex(static_cast<std::uint32_t>(v));
            if (x.lat > -90 && x.lat < 90 && x.lon >= -180 && x.lon < 180) needed.insert(tile_of(x.lat, x.lon));
        }
        out.worldcover_needed.assign(needed.begin(), needed.end());
    }
    std::vector<double> wc_area(np, 0.0);
    std::vector<std::array<double, 4>> wc_class(np, {0, 0, 0, 0});
    std::size_t wc_read = 0;
    for (const std::string& name : out.worldcover_needed) {
        const std::filesystem::path file = in.worldcover_dir / name;
        if (!std::filesystem::exists(file)) {
            if (!wc_absent.count(name)) out.worldcover_missing.push_back(name);
            continue;
        }
        auto t = geodata::GeoTiff::open(file, error);
        if (!t || static_cast<int>(t->levels().size()) <= options.worldcover_level) {
            out.warnings.push_back("WorldCover tile unreadable or without overview " + std::to_string(options.worldcover_level) + ": " +
                                   (t ? name : error));
            continue;
        }
        const Grid tg = grid_of(*t, options.worldcover_level);
        auto pixels = t->read_rows(options.worldcover_level, 0, tg.height, error);
        if (!pixels) {
            out.warnings.push_back("WorldCover tile incomplete: " + error);
            continue;
        }
        ++wc_read;
        std::vector<Edge> local;
        // Every edge of the provinces that reach the tile, on the tile's rows: an
        // edge east or west of the tile still decides which side of a crossing is inside.
        const double e = tg.west + tg.px * tg.width, s = tg.north - tg.py * tg.height;
        for (const Edge& x : edges) {
            const geo::Bounds& pb = layer->features[map.provinces[x.province].feature].bounds;
            if (pb.max_lon >= tg.west && pb.min_lon <= e && std::max(x.y1, x.y2) >= s && std::min(x.y1, x.y2) <= tg.north) local.push_back(x);
        }
        RowRasterizer tr(local, tg);
        std::vector<std::uint16_t> owner;
        const double cell_km2 = radians(tg.px) * radians(tg.py) * kEarthRadiusM * kEarthRadiusM / 1e6;
        std::map<std::uint16_t, std::array<std::uint64_t, 5>> tile_sum;  // covered, snow, bare, water, wetland (weights)
        std::unordered_map<std::size_t, std::pair<std::uint16_t, std::uint16_t>> cell_ice;  // ETOPO cell: ice pixels, all pixels
        for (int r = 0; r < tg.height; ++r) {
            tr.fill(r, owner);
            const std::uint64_t w = row_weight(tg.lat(r));
            for (int c = 0; c < tg.width; ++c) {
                const std::uint16_t p = owner[static_cast<std::size_t>(c)];
                if (p == kNone) continue;
                const int v = static_cast<int>((*pixels)[static_cast<std::size_t>(r) * static_cast<std::size_t>(tg.width) + static_cast<std::size_t>(c)]);
                if (v == 0) continue;  // no data (outside the land mask of the product)
                {
                    const int ci = g.col(tg.lon(c)), cj = g.row(tg.lat(r));
                    if (ci >= 0 && ci < g.width && cj >= 0 && cj < g.height) {
                        auto& counts = cell_ice[static_cast<std::size_t>(cj) * static_cast<std::size_t>(g.width) + static_cast<std::size_t>(ci)];
                        counts.first = static_cast<std::uint16_t>(counts.first + (v == 70 ? 1 : 0));
                        counts.second = static_cast<std::uint16_t>(counts.second + 1);
                    }
                    if (phys_w > 0) {
                        PhysicalPixel& px = phys[phys_index(tg.lon(c), tg.lat(r))];
                        px.wc_total = static_cast<std::uint16_t>(px.wc_total + 1);
                        px.wc_ice = static_cast<std::uint16_t>(px.wc_ice + (v == 70 ? 1 : 0));
                        px.wc_wetland = static_cast<std::uint16_t>(px.wc_wetland + ((v == 90 || v == 95) ? 1 : 0));
                    }
                }
                auto& sum = tile_sum[p];
                sum[0] += w;
                if (v == 70) sum[1] += w;
                if (v == 60) sum[2] += w;
                if (v == 80) sum[3] += w;
                if (v == 90 || v == 95) sum[4] += w;
            }
        }
        for (const auto& [k, counts] : cell_ice)
            if (counts.first * 2 > counts.second) ice_mask[k / 64] |= std::uint64_t{1} << (k % 64);
        for (const auto& [p, sum] : tile_sum) {
            wc_area[p] += static_cast<double>(sum[0]) / 1000.0 * cell_km2;
            for (std::size_t k = 0; k < 4; ++k) wc_class[p][k] += static_cast<double>(sum[k + 1]) / 1000.0 * cell_km2;
        }
    }
    db.sources[kWorldCover].present = db.sources[kWorldCover].present && wc_read > 0;
    RowRasterizer raster(edges, g);
    std::vector<ProvinceAcc> acc(np);
    // Border samples by row.
    std::vector<std::uint32_t> by_row(samples.size());
    std::iota(by_row.begin(), by_row.end(), 0u);
    std::vector<int> sample_row(samples.size()), sample_col(samples.size());
    for (std::size_t s = 0; s < samples.size(); ++s) {
        sample_row[s] = g.row(samples[s].lat);
        int c = g.col(samples[s].lon);
        if (g.wraps) c = (c % g.width + g.width) % g.width;
        sample_col[s] = c;
    }
    std::stable_sort(by_row.begin(), by_row.end(), [&](std::uint32_t x, std::uint32_t y) { return sample_row[x] < sample_row[y]; });
    std::size_t next_sample = 0;
    // The finer relief: land elevation by pixel, at its own resolution.
    const int rel_w = options.relief_width, rel_h = rel_w / 2;
    std::vector<std::int32_t> rel_sum(static_cast<std::size_t>(rel_w) * static_cast<std::size_t>(rel_h), 0);
    std::vector<std::uint8_t> rel_count(rel_sum.size(), 0);
    std::vector<std::size_t> rel_col(rel_w > 0 ? static_cast<std::size_t>(g.width) : 0, 0);
    if (rel_w > 0)
        for (int i = 0; i < g.width; ++i) {
            const int c = static_cast<int>(std::floor((g.lon(i) + 180.0) / 360.0 * rel_w));
            rel_col[static_cast<std::size_t>(i)] = static_cast<std::size_t>((c % rel_w + rel_w) % rel_w);
        }
    std::vector<std::size_t> phys_col(static_cast<std::size_t>(g.width), 0);
    if (phys_w > 0)
        for (int i = 0; i < g.width; ++i) {
            const int c = static_cast<int>(std::floor((g.lon(i) + 180.0) / 360.0 * phys_w));
            phys_col[static_cast<std::size_t>(i)] = static_cast<std::size_t>((c % phys_w + phys_w) % phys_w);
        }
    std::map<std::tuple<std::uint32_t, std::uint16_t, std::uint8_t>, std::uint32_t> era_row;  // sorted: the output never depends on hashing
    std::vector<ClimateBinWeight> out_bin_weights;
    std::map<std::tuple<std::uint32_t, std::uint16_t, std::uint8_t>, std::uint32_t> bin_row;
    std::vector<ClimateWeight> out_weights;
    std::vector<std::uint8_t> ice_sheet_province(np, 0);
    for (std::size_t p = 0; p < np; ++p) ice_sheet_province[p] = map.provinces[p].continent == "antarctica" ? 1 : 0;
    int era_current = -1;

    const double cell_h_km = radians(g.py) * kEarthRadiusM / 1000.0;
    const int dmax = static_cast<int>(std::floor(kReliefRadiusKm / cell_h_km));
    struct Row {
        std::vector<std::int16_t> e;
        std::vector<std::uint16_t> owner;
        std::vector<std::vector<std::int16_t>> hmax, hmin;  // by |dy|
    };
    std::map<int, Row> rows;
    std::vector<float> kg_row, kgc_row;
    int kg_row_index = -1;
    const std::optional<double> nodata = etopo->nodata();
    auto load_row = [&](int r) -> bool {
        Row row;
        auto v = etopo->read_rows(0, r, 1, error);
        if (!v) return false;
        row.e.resize(static_cast<std::size_t>(g.width));
        for (std::size_t i = 0; i < row.e.size(); ++i) {
            const float x = (*v)[i];
            row.e[i] = (!std::isfinite(x) || (nodata && x == static_cast<float>(*nodata))) ? kNoValue : clamp_to<std::int16_t>(std::round(std::clamp<double>(x, -11000, 9000)));
        }
        raster.fill(r, row.owner);
        std::vector<std::int16_t> mx(row.e.size()), mn(row.e.size());
        for (std::size_t i = 0; i < row.e.size(); ++i) {
            const bool land = row.owner[i] != kNone && row.e[i] != kNoValue;
            mx[i] = land ? row.e[i] : std::numeric_limits<std::int16_t>::min();
            mn[i] = land ? row.e[i] : std::numeric_limits<std::int16_t>::max();
        }
        const double cell_w_km = std::max(1e-6, cell_h_km * (g.px / g.py) * std::cos(radians(g.lat(r))));
        for (int d = 0; d <= dmax; ++d) {
            const double chord = std::sqrt(std::max(0.0, kReliefRadiusKm * kReliefRadiusKm - (d * cell_h_km) * (d * cell_h_km)));
            const int h = static_cast<int>(std::min<double>(std::round(chord / cell_w_km), g.width));
            row.hmax.emplace_back();
            row.hmin.emplace_back();
            window_extreme(mx, h, g.wraps, true, row.hmax.back());
            window_extreme(mn, h, g.wraps, false, row.hmin.back());
        }
        rows.emplace(r, std::move(row));
        return true;
    };
    for (int j = 0; j < g.height; ++j) {
        for (int r = std::max(0, j - dmax); r <= std::min(g.height - 1, j + dmax); ++r)
            if (!rows.count(r) && !load_row(r)) return fail("ETOPO: " + error);
        while (!rows.empty() && rows.begin()->first < j - dmax) rows.erase(rows.begin());
        const Row& row = rows.at(j);
        const double lat = g.lat(j);
        const std::uint64_t w = row_weight(lat);
        const double dx_m = std::max(1e-3, radians(g.px) * kEarthRadiusM * std::cos(radians(lat))), dy_m = radians(g.py) * kEarthRadiusM;
        if (kg) {
            const int kr = gk.row(lat);
            if (kr >= 0 && kr < gk.height && kr != kg_row_index) {
                auto a = kg->read_rows(0, kr, 1, error);
                auto b = a ? kgc->read_rows(0, kr, 1, error) : std::nullopt;
                if (!a || !b) return fail("Koppen-Geiger: " + error);
                kg_row = std::move(*a);
                kgc_row = std::move(*b);
                kg_row_index = kr;
            } else if (kr < 0 || kr >= gk.height) {
                kg_row.clear();
                kg_row_index = -1;
            }
        }
        const Row* up = rows.count(j - 1) ? &rows.at(j - 1) : nullptr;
        const Row* down = rows.count(j + 1) ? &rows.at(j + 1) : nullptr;
        auto land = [&](const Row* rr, int i) { return rr != nullptr && rr->owner[static_cast<std::size_t>(i)] != kNone && rr->e[static_cast<std::size_t>(i)] != kNoValue; };
        std::vector<std::uint8_t> cls(static_cast<std::size_t>(g.width), world::kUnclassified);
        const std::size_t rel_row = rel_w > 0 ? static_cast<std::size_t>(std::clamp(static_cast<int>(std::floor((90.0 - lat) / 180.0 * rel_h)), 0, rel_h - 1)) : 0;
        const std::size_t phys_row = phys_w > 0 ? static_cast<std::size_t>(std::clamp(static_cast<int>(std::floor((90.0 - lat) / 180.0 * phys_h)), 0, phys_h - 1)) : 0;
        for (int i = 0; i < g.width; ++i) {
            const std::uint16_t p = row.owner[static_cast<std::size_t>(i)];
            PhysicalPixel* px = phys_w > 0 ? &phys[phys_row * static_cast<std::size_t>(phys_w) + phys_col[static_cast<std::size_t>(i)]] : nullptr;
            if (p == kNone) {
                if (px != nullptr && row.e[static_cast<std::size_t>(i)] != kNoValue) {
                    px->sea = static_cast<std::uint8_t>(px->sea + 1);
                    px->sea_sum += row.e[static_cast<std::size_t>(i)];
                }
                continue;
            }
            ProvinceAcc& a = acc[p];
            a.w_total += w;
            ++a.cells;
            const std::int16_t e = row.e[static_cast<std::size_t>(i)];
            if (e == kNoValue) {
                a.classes[world::kUnclassified] += w;
                if (px != nullptr) px->classes[world::kUnclassified] = static_cast<std::uint8_t>(px->classes[world::kUnclassified] + 1);
                continue;
            }
            // Slope from the land neighbours (central differences where both exist).
            const int il = g.wraps ? (i + g.width - 1) % g.width : i - 1, ir = g.wraps ? (i + 1) % g.width : i + 1;
            double dzx = 0, dzy = 0;
            const bool hl = il >= 0 && land(&row, il), hr = ir < g.width && land(&row, ir);
            if (hl && hr) dzx = (row.e[static_cast<std::size_t>(ir)] - row.e[static_cast<std::size_t>(il)]) / (2 * dx_m);
            else if (hr) dzx = (row.e[static_cast<std::size_t>(ir)] - e) / dx_m;
            else if (hl) dzx = (e - row.e[static_cast<std::size_t>(il)]) / dx_m;
            const bool hu = land(up, i), hd = land(down, i);
            if (hu && hd) dzy = (up->e[static_cast<std::size_t>(i)] - down->e[static_cast<std::size_t>(i)]) / (2 * dy_m);
            else if (hu) dzy = (up->e[static_cast<std::size_t>(i)] - e) / dy_m;
            else if (hd) dzy = (e - down->e[static_cast<std::size_t>(i)]) / dy_m;
            const double slope = std::atan(std::sqrt(dzx * dzx + dzy * dzy)) * 180.0 / kPi;
            // Elevation range within 7 km, land cells only (the sea floor is not relief).
            int hi = std::numeric_limits<int>::min(), lo = std::numeric_limits<int>::max();
            for (int d = -dmax; d <= dmax; ++d) {
                const auto it = rows.find(j + d);
                if (it == rows.end()) continue;
                const std::size_t ad = static_cast<std::size_t>(std::abs(d));
                hi = std::max<int>(hi, it->second.hmax[ad][static_cast<std::size_t>(i)]);
                lo = std::min<int>(lo, it->second.hmin[ad][static_cast<std::size_t>(i)]);
            }
            const int relief = std::max(0, hi - lo);
            const bool ice = is_ice(i, j) != 0;
            const TerrainClass c = classify_cell(e, slope, relief, ice);
            cls[static_cast<std::size_t>(i)] = c;
            if (ice) a.ice += w;
            if (ice && c == world::kUnclassified) a.ice_surface += w;
            if (relief > zone_settings.valley_min_relief_m && e - lo <= zone_settings.valley_margin_m) a.valley += w;
            a.w_valid += w;
            a.sum_e += static_cast<std::int64_t>(e) * static_cast<std::int64_t>(w);
            a.sum_relief += static_cast<std::uint64_t>(relief) * w;
            a.sum_slope += static_cast<std::uint64_t>(std::llround(slope * 100)) * w;
            a.min = std::min<int>(a.min, e);
            a.max = std::max<int>(a.max, e);
            if (a.hist.empty()) a.hist.assign(static_cast<std::size_t>(kHistMax - kHistMin + 1), 0);
            a.hist[static_cast<std::size_t>(std::clamp<int>(e, kHistMin, kHistMax) - kHistMin)] += w;
            std::size_t band = 0;
            while (band < world::kElevationBandLimits.size() && e >= world::kElevationBandLimits[band]) ++band;
            a.bands[band] += w;
            a.classes[c] += w;
            {
                // The climate cell of this ETOPO cell, by province and terrain group.
                const std::uint8_t group = c == world::kUnclassified ? std::uint8_t{0} : static_cast<std::uint8_t>(c + 1);
                era_row[{options.climate_grid.cell(g.lon(i), lat), p, group}] += static_cast<std::uint32_t>(w);
                std::uint8_t elevation_bin = 0;
                while (elevation_bin + 1u < world::kElevationBinEdges.size() && e >= world::kElevationBinEdges[elevation_bin + 1u]) ++elevation_bin;
                bin_row[{options.climate_grid.cell(g.lon(i), lat), p, elevation_bin}] += static_cast<std::uint32_t>(w);
            }
            int koppen_class = 0;
            if (!kg_row.empty()) {
                int kc = gk.col(g.lon(i));
                if (gk.wraps) kc = (kc % gk.width + gk.width) % gk.width;
                if (kc >= 0 && kc < gk.width) {
                    const int k = static_cast<int>(kg_row[static_cast<std::size_t>(kc)]);
                    koppen_class = k;
                    if (k >= 1 && k <= 30) {
                        a.kg[static_cast<std::size_t>(k)] += w;
                        a.kg_w += w;
                        a.conf_w += static_cast<std::uint64_t>(std::clamp<float>(kgc_row[static_cast<std::size_t>(kc)], 0, 100)) * w;
                    }
                }
            }
            if (rel_w > 0) {
                const std::size_t k = rel_row * static_cast<std::size_t>(rel_w) + rel_col[static_cast<std::size_t>(i)];
                rel_sum[k] += e;
                if (rel_count[k] < 255) rel_count[k] = static_cast<std::uint8_t>(rel_count[k] + 1);
            }
            if (px != nullptr) {
                px->classes[c] = static_cast<std::uint8_t>(px->classes[c] + 1);
                px->land_sum += e;
                if (c == world::kMountain && e >= palette.high_mountain_m) px->high = static_cast<std::uint8_t>(px->high + 1);
                // Desert is a climate over the ground: mountains keep their rock.
                if ((koppen_class == 4 || koppen_class == 5) && c != world::kMountain && c != world::kUnclassified) px->desert = static_cast<std::uint8_t>(px->desert + 1);
                if (ice_sheet_province[p]) px->ice_sheet = static_cast<std::uint8_t>(px->ice_sheet + 1);
            }
        }
        // Flush the climate weights when the row of climate cells changes.
        {
            const int era_r = options.climate_grid.row(lat);
            if (era_r != era_current) {
                for (const auto& [key, weight] : era_row) out_weights.push_back({std::get<0>(key), std::get<1>(key), std::get<2>(key), weight});
                for (const auto& [key, weight] : bin_row) out_bin_weights.push_back({std::get<0>(key), std::get<1>(key), std::get<2>(key), weight});
                era_row.clear();
                bin_row.clear();
                era_current = era_r;
            }
        }
        for (; next_sample < by_row.size() && sample_row[by_row[next_sample]] <= j; ++next_sample) {
            const std::uint32_t s = by_row[next_sample];
            if (sample_row[s] != j) continue;
            const int c = sample_col[s];
            if (c < 0 || c >= g.width) continue;
            samples[s].etopo = row.e[static_cast<std::size_t>(c)];
            samples[s].cls = cls[static_cast<std::size_t>(c)];
        }
        if (options.progress && j % 2000 == 0) std::fprintf(stderr, "environment: elevation row %d / %d\n", j, g.height);
    }
    for (const auto& [key, weight] : era_row) out_weights.push_back({std::get<0>(key), std::get<1>(key), std::get<2>(key), weight});
    for (const auto& [key, weight] : bin_row) out_bin_weights.push_back({std::get<0>(key), std::get<1>(key), std::get<2>(key), weight});
    era_row.clear();
    bin_row.clear();
    log << "raster: " << raster.overlaps() << " cells claimed by two provinces (first kept), " << raster.odd() << " unpaired ring crossings\n";

    // Provinces without any cell centre: the cell under the label point.
    std::vector<std::uint16_t> tiny;
    for (std::size_t p = 0; p < np; ++p)
        if (acc[p].cells == 0) tiny.push_back(static_cast<std::uint16_t>(p));
    for (const std::uint16_t p : tiny) {
        const geo::LonLat at = map.provinces[p].label_point;
        const int r = g.row(at.lat), c = g.wraps ? ((g.col(at.lon) % g.width) + g.width) % g.width : g.col(at.lon);
        if (r < 0 || r >= g.height || c < 0 || c >= g.width) continue;
        auto v = etopo->read_rows(0, r, 1, error);
        if (!v) return fail("ETOPO: " + error);
        const float x = (*v)[static_cast<std::size_t>(c)];
        acc[p].has_fallback_cell = true;
        if (std::isfinite(x) && !(nodata && x == static_cast<float>(*nodata))) acc[p].fallback_e = clamp_to<std::int16_t>(std::round(x));
    }

    // Koppen-Geiger for provinces with no classified cell: a land cell within 3 km of the label point.
    auto koppen_near = [&](geo::LonLat at, std::uint8_t& k, std::uint8_t& conf) -> bool {
        if (!kg) return false;
        const int r0 = gk.row(at.lat), c0 = gk.col(at.lon);
        const double cell_km = radians(gk.py) * kEarthRadiusM / 1000.0;
        const int reach = static_cast<int>(std::ceil(kClimateNearbyKm / std::max(1e-6, cell_km * std::cos(radians(at.lat))))) + 1;
        double best = kClimateNearbyKm + 1e-9;
        bool found = false;
        for (int r = std::max(0, r0 - reach); r <= std::min(gk.height - 1, r0 + reach); ++r) {
            auto a = kg->read_rows(0, r, 1, error);
            auto b = a ? kgc->read_rows(0, r, 1, error) : std::nullopt;
            if (!a || !b) return false;
            for (int c = c0 - reach; c <= c0 + reach; ++c) {
                const int cc = gk.wraps ? (c % gk.width + gk.width) % gk.width : c;
                if (cc < 0 || cc >= gk.width) continue;
                const int v = static_cast<int>((*a)[static_cast<std::size_t>(cc)]);
                if (v < 1 || v > 30) continue;
                const double d = km_between(at.lon, at.lat, gk.lon(c), gk.lat(r));
                if (d < best) {
                    best = d;
                    k = static_cast<std::uint8_t>(v);
                    conf = static_cast<std::uint8_t>(std::clamp<float>((*b)[static_cast<std::size_t>(cc)], 0, 100));
                    found = true;
                }
            }
        }
        return found;
    };

    // ------------------------------------------------------------- provinces
    std::size_t antarctic = 0, climate_nearby = 0, climate_missing = 0, tiny_elev = 0;
    db.provinces.resize(np);
    for (std::size_t p = 0; p < np; ++p) {
        world::ProvinceEnvironment& pe = db.provinces[p];
        const ProvinceAcc& a = acc[p];
        pe.id = map.provinces[p].id;
        const bool ice_sheet = map.provinces[p].continent == "antarctica";
        world::ElevationStats& es = pe.elevation;
        es.source = kEtopo;
        es.cells = a.cells;
        if (a.w_valid > 0) {
            es.status = DataStatus::Measured;
            es.coverage = static_cast<std::uint16_t>(a.w_valid * 1000 / a.w_total);
            const double mean = static_cast<double>(a.sum_e) / static_cast<double>(a.w_valid);
            es.mean = clamp_to<std::int16_t>(std::round(mean));
            es.min = static_cast<std::int16_t>(a.min);
            es.max = static_cast<std::int16_t>(a.max);
            const std::array<std::pair<std::int16_t*, double>, 5> qs{{{&es.p10, 0.10}, {&es.p25, 0.25}, {&es.p50, 0.50}, {&es.p75, 0.75}, {&es.p90, 0.90}}};
            for (const auto& [target, q] : qs) {
                const std::uint64_t want = static_cast<std::uint64_t>(std::ceil(q * static_cast<double>(a.w_valid)));
                std::uint64_t cum = 0;
                for (std::size_t b = 0; b < a.hist.size(); ++b) {
                    cum += a.hist[b];
                    if (cum >= want && cum > 0) {
                        *target = static_cast<std::int16_t>(static_cast<int>(b) + kHistMin);
                        break;
                    }
                }
            }
            // The histogram starts at kHistMin: a province on cells below it (a reef
            // unit over the sea floor) keeps its exact minimum and maximum, and its
            // percentiles are held between them.
            for (std::int16_t* v : {&es.p10, &es.p25, &es.p50, &es.p75, &es.p90}) *v = std::clamp(*v, es.min, es.max);
            const auto bands = thousandths(std::vector<std::uint64_t>(a.bands.begin(), a.bands.end()), a.w_valid);
            std::copy(bands.begin(), bands.end(), es.bands.begin());
            es.relief_mean = clamp_to<std::uint16_t>(static_cast<double>(a.sum_relief) / static_cast<double>(a.w_valid));
            es.slope_mean = clamp_to<std::uint16_t>(std::round(static_cast<double>(a.sum_slope) / static_cast<double>(a.w_valid)));
        } else if (a.has_fallback_cell && a.fallback_e != kNoValue && a.fallback_e > 0) {
            // The cell overlaps the province: its value is a derived elevation. A
            // cell at or below sea level says nothing about a tiny island: missing.
            es.status = DataStatus::Derived;
            es.mean = es.min = es.max = es.p10 = es.p25 = es.p50 = es.p75 = es.p90 = a.fallback_e;
            std::size_t band = 0;
            while (band < world::kElevationBandLimits.size() && a.fallback_e >= world::kElevationBandLimits[band]) ++band;
            es.bands[band] = 1000;
            pe.note |= world::kNoteNoCellInside;
            ++tiny_elev;
        } else {
            es.status = DataStatus::Missing;
            if (a.cells == 0) pe.note |= world::kNoteNoCellInside;
        }
        world::TerrainShares& ts = pe.terrain;
        ts.source = kEtopo;
        if (ice_sheet) {
            // Ice-sheet surface, not ground: no terrain class is invented (docs/environment.md).
            ts.status = DataStatus::Missing;
            ts.share = {0, 0, 0, 0, 1000};
            pe.note |= world::kNoteIceSheet;
            ++antarctic;
        } else if (a.w_total > 0) {
            ts.status = DataStatus::Derived;
            const auto s = thousandths(std::vector<std::uint64_t>(a.classes.begin(), a.classes.end()), a.w_total);
            std::copy(s.begin(), s.end(), ts.share.begin());
        } else {
            ts.status = DataStatus::Missing;  // smaller than a cell: relief undefined
            ts.share = {0, 0, 0, 0, 1000};
        }
        world::ClimateClasses& cc = pe.climate;
        cc.source = kKoppen;
        if (!kg) {
            cc.status = DataStatus::Missing;
            cc.source = world::kNoSource;
        } else if (a.kg_w > 0) {
            cc.status = DataStatus::Measured;
            cc.coverage = static_cast<std::uint16_t>(std::min<std::uint64_t>(1000, a.kg_w * 1000 / std::max<std::uint64_t>(1, a.w_total)));
            std::vector<std::pair<std::uint64_t, std::uint8_t>> order;
            for (std::size_t k = 1; k <= 30; ++k)
                if (a.kg[k] > 0) order.push_back({a.kg[k], static_cast<std::uint8_t>(k)});
            std::stable_sort(order.begin(), order.end(), [](const auto& x, const auto& y) { return x.first > y.first; });
            for (std::size_t k = 0; k < 3 && k < order.size(); ++k) {
                cc.kg[k] = order[k].second;
                cc.share[k] = static_cast<std::uint16_t>(order[k].first * 1000 / a.kg_w);
            }
            for (const auto& o : order) cc.classes_over_10 = static_cast<std::uint8_t>(cc.classes_over_10 + (o.first * 10 >= a.kg_w ? 1 : 0));
            cc.confidence = static_cast<std::uint8_t>(std::llround(static_cast<double>(a.conf_w) / static_cast<double>(a.kg_w)));
        } else {
            std::uint8_t k = 0, conf = 0;
            if (koppen_near(map.provinces[p].label_point, k, conf)) {
                cc.status = DataStatus::Derived;
                cc.kg[0] = k;
                cc.share[0] = 1000;
                cc.classes_over_10 = 1;
                cc.confidence = conf;
                pe.note |= world::kNoteClimateNearby;
                ++climate_nearby;
            } else {
                cc.status = DataStatus::Missing;
                ++climate_missing;
            }
        }
    }
    // E3: elevation distribution, valley floor, permanent ice.
    world::ClimateDb& climate = out.climate;
    climate.environment_fingerprint = db.fingerprint;
    climate.provinces.resize(np);
    std::size_t ice_surfaces = 0;
    for (std::size_t p = 0; p < np; ++p) {
        world::ProvinceExtra& x = climate.provinces[p];
        const ProvinceAcc& a = acc[p];
        x.id = map.provinces[p].id;
        if (a.ice_surface > 0 && !ice_sheet_province[p]) {
            db.provinces[p].note |= world::kNoteIceSurface;
            ++ice_surfaces;
        }
        if (a.w_valid == 0) continue;
        std::vector<std::uint64_t> bins(world::kElevationBinEdges.size(), 0);
        for (std::size_t b = 0; b < a.hist.size(); ++b) {
            if (a.hist[b] == 0) continue;
            const int e = static_cast<int>(b) + kHistMin;
            std::size_t k = 0;
            while (k + 1 < bins.size() && e >= world::kElevationBinEdges[k + 1]) ++k;
            bins[k] += a.hist[b];
        }
        const auto shares = thousandths(bins, a.w_valid);
        std::copy(shares.begin(), shares.end(), x.elevation.bins.begin());
        x.elevation.status = world::DataStatus::Measured;
        x.elevation.valley_floor = static_cast<std::uint16_t>(a.valley * 1000 / a.w_valid);
        x.elevation.ice_cells = static_cast<std::uint16_t>(a.ice * 1000 / a.w_valid);
    }
    log << "permanent ice: " << ice_surfaces << " provinces with an ice surface left without morphology (Greenland, Arctic ice caps)\n";
    log << "provinces: " << np << "; smaller than a 30\" cell: " << tiny.size() << " (" << tiny_elev << " with a derived elevation); "
        << "ice sheet (terrain not classified): " << antarctic << "; climate from a nearby cell: " << climate_nearby
        << "; climate missing: " << climate_missing << "\n";

    std::size_t wc_measured = 0;
    for (std::size_t p = 0; p < np; ++p) {
        world::SurfaceShares& ss = db.provinces[p].surface;
        if (wc_area[p] <= 0) {
            ss.status = DataStatus::Missing;  // not covered: the shares are unknown, not zero
            continue;
        }
        ss.status = DataStatus::Measured;
        ss.source = kWorldCover;
        ss.coverage = static_cast<std::uint16_t>(std::min(1000.0, std::round(wc_area[p] / std::max(1e-9, map.provinces[p].area_km2) * 1000.0)));
        std::array<std::uint16_t*, 4> f{&ss.snow_ice, &ss.bare, &ss.water, &ss.wetland};
        for (std::size_t k = 0; k < 4; ++k) *f[k] = static_cast<std::uint16_t>(std::floor(wc_class[p][k] / wc_area[p] * 1000.0));
        ++wc_measured;
    }
    log << "WorldCover: " << out.worldcover_needed.size() << " tiles of the provinces' extent, " << wc_read << " read, "
        << out.worldcover_missing.size() << " not downloaded, " << wc_absent.size() << " known absent; " << wc_measured << " provinces measured\n";


    // ------------------------------------------------------------- GLO-90 on mountain borders
    std::vector<bool> mountain_link(pairs.size(), false);
    // A mountain link: the lowest passage the 30" cells see is itself a mountain
    // cell. Only there can a narrow saddle be missed; a valley crossing is
    // already measured. GLO-90 then covers the rough part (mountain and hill
    // cells) of its border, where the saddles are.
    for (std::size_t l = 0; l < pairs.size(); ++l) {
        const auto [first, count] = link_samples[l];
        int best = std::numeric_limits<int>::max();
        std::uint8_t best_class = world::kUnclassified;
        std::vector<std::uint32_t> valid;
        for (std::uint32_t k = first; k < first + count; ++k)
            if (samples[k].etopo != kNoValue) valid.push_back(k);
        for (std::size_t k = 0; k < valid.size(); ++k) {
            std::array<int, 3> win{samples[valid[k > 0 ? k - 1 : k]].etopo, samples[valid[k]].etopo, samples[valid[k + 1 < valid.size() ? k + 1 : k]].etopo};
            std::sort(win.begin(), win.end());
            if (win[1] < best) {
                best = win[1];
                best_class = samples[valid[k]].cls;
            }
        }
        mountain_link[l] = best_class == world::kMountain;
    }
    std::map<std::string, std::vector<std::uint32_t>> by_tile;
    for (std::size_t s = 0; s < samples.size(); ++s)
        if (mountain_link[samples[s].link] && (samples[s].cls == world::kMountain || samples[s].cls == world::kHill))
            by_tile[glo90_tile_name(static_cast<int>(std::floor(samples[s].lat)), static_cast<int>(std::floor(samples[s].lon)))].push_back(static_cast<std::uint32_t>(s));
    const std::set<std::string> glo_absent = absent_list(in.glo90_dir);
    std::size_t glo_read = 0;
    for (const auto& [name, list] : by_tile) {
        out.glo90_needed.push_back(name);
        const std::filesystem::path file = in.glo90_dir / name;
        if (!std::filesystem::exists(file)) {
            if (!glo_absent.count(name)) out.glo90_missing.push_back(name);
            continue;
        }
        auto t = geodata::GeoTiff::open(file, error);
        if (!t) {
            out.warnings.push_back("GLO-90 tile unreadable, ETOPO kept there: " + error);
            continue;
        }
        const Grid tg = grid_of(*t, 0);
        auto values = t->read_rows(0, 0, tg.height, error);
        if (!values) {
            out.warnings.push_back("GLO-90 tile unreadable, ETOPO kept there: " + error);
            continue;
        }
        ++glo_read;
        const std::optional<double> nd = t->nodata();
        for (const std::uint32_t s : list) {
            // A point exactly on the south or east edge of its tile belongs to the last pixel.
            const int c = std::min(tg.col(samples[s].lon), tg.width - 1), r = std::min(tg.row(samples[s].lat), tg.height - 1);
            if (c < 0 || r < 0) continue;
            const float v = (*values)[static_cast<std::size_t>(r) * static_cast<std::size_t>(tg.width) + static_cast<std::size_t>(c)];
            if (std::isfinite(v) && !(nd && v == static_cast<float>(*nd)) && v > -1000 && v < 9000) samples[s].fine = clamp_to<std::int16_t>(std::round(v));
        }
    }
    db.sources[kGlo90].present = db.sources[kGlo90].present && glo_read > 0;
    log << "GLO-90: " << std::count(mountain_link.begin(), mountain_link.end(), true) << " mountain links (lowest 30\" passage in a mountain cell); "
        << out.glo90_needed.size() << " tiles needed, " << glo_read << " read, " << out.glo90_missing.size() << " not downloaded, "
        << glo_absent.size() << " known absent\n";

    // ------------------------------------------------------------- rivers
    std::vector<std::uint16_t> river_of_feature;
    RiverIndex rivers;
    bool rivers_ok = false;
    if (present(kRivers)) {
        geo::IssueLog issues;
        geo::GeoJsonOptions o;
        o.keep_properties = {"name", "scalerank", "featurecla"};
        const auto doc = geo::read_geojson_file(in.rivers, o, issues);
        if (!doc) {
            out.warnings.push_back("Natural Earth rivers unreadable: rivers left missing");
        } else {
            std::map<std::string, std::uint16_t> index;
            for (const geo::Feature& f : doc->features) {
                if (f.property("featurecla") != "River" || f.lines.empty()) continue;
                const std::string name = f.property("name");
                int rank = 99;
                try {
                    rank = std::stoi(f.property("scalerank", "99"));
                } catch (...) {
                }
                auto it = index.find(name);
                if (it == index.end()) {
                    it = index.emplace(name, static_cast<std::uint16_t>(db.rivers.size())).first;
                    db.rivers.push_back({name, static_cast<std::uint8_t>(std::clamp(rank, 0, 255))});
                } else {
                    db.rivers[it->second].scalerank = static_cast<std::uint8_t>(std::min<int>(db.rivers[it->second].scalerank, std::clamp(rank, 0, 255)));
                }
                for (const geo::LineString& line : f.lines)
                    for (std::size_t k = 1; k < line.size(); ++k) rivers.add(line[k - 1].lon, line[k - 1].lat, line[k].lon, line[k].lat, it->second);
            }
            rivers_ok = true;
        }
    }
    WidthIndex widths;
    bool widths_ok = false;
    if (present(kGrwl)) {
        auto shp = geodata::read_shapefile(in.grwl, error);
        if (!shp) {
            out.warnings.push_back("GRWL unreadable: widths left missing (" + error + ")");
        } else {
            for (const geodata::ShapeRecord& r : shp->records) {
                const auto lake = r.fields.find("lakeFlag");
                const auto wid = r.fields.find("width_med_");
                if (lake == r.fields.end() || wid == r.fields.end()) continue;
                double lake_flag = 1, width = 0;
                try {
                    lake_flag = std::stod(lake->second);
                    width = std::stod(wid->second);
                } catch (...) {
                    continue;
                }
                if (lake_flag != 0 || !(width > 0)) continue;  // rivers only (GRWL lakeFlag 0)
                const std::uint16_t w16 = clamp_to<std::uint16_t>(std::round(std::min(width, 65000.0)));
                for (const geo::Ring& line : r.lines)
                    for (const geo::LonLat& v : line) {
                        const std::uint32_t id = static_cast<std::uint32_t>(widths.points.size());
                        widths.points.push_back({static_cast<float>(v.lon), static_cast<float>(v.lat), w16});
                        widths.grid[WidthIndex::key(WidthIndex::cell(v.lon), WidthIndex::cell(v.lat))].push_back(id);
                    }
            }
            widths_ok = !widths.points.empty();
            if (!widths_ok) out.warnings.push_back("GRWL has no river centreline: widths left missing");
        }
    }

    // ------------------------------------------------------------- links
    std::vector<std::int16_t> province_median(np, kNoValue);
    for (std::size_t p = 0; p < np; ++p)
        if (db.provinces[p].elevation.status != DataStatus::Missing) province_median[p] = db.provinces[p].elevation.p50;
    std::size_t ranges = 0, crossing_skipped = 0;
    db.links.resize(pairs.size());
    std::vector<int> values;
    std::vector<bool> fine_used;
    for (std::size_t l = 0; l < pairs.size(); ++l) {
        world::LinkEnvironment& le = db.links[l];
        le.a = pairs[l].first;
        le.b = pairs[l].second;
        world::BorderProfile& bp = le.border;
        bp.length_m = link_length[l];
        const auto [first, count] = link_samples[l];
        bp.samples = static_cast<std::uint16_t>(std::min<std::uint32_t>(count, 65535));
        values.clear();
        fine_used.clear();
        std::vector<std::uint32_t> idx;
        std::size_t fine = 0;
        for (std::uint32_t k = first; k < first + count; ++k) {
            const Sample& s = samples[k];
            const bool use_fine = mountain_link[l] && s.fine != kNoValue;
            const int v = use_fine ? s.fine : s.etopo;
            if (v == kNoValue) continue;
            values.push_back(v);
            fine_used.push_back(use_fine);
            idx.push_back(k);
            fine += use_fine ? 1u : 0u;
        }
        if (!values.empty()) {
            // Lowest plausible passage: the minimum of a running median of 3,
            // so one stray pixel (a hole in the surface model) is not a pass.
            int best = std::numeric_limits<int>::max();
            std::size_t at = 0;
            for (std::size_t k = 0; k < values.size(); ++k) {
                std::array<int, 3> win{values[k > 0 ? k - 1 : k], values[k], values[k + 1 < values.size() ? k + 1 : k]};
                std::sort(win.begin(), win.end());
                if (win[1] < best) {
                    best = win[1];
                    at = k;
                }
            }
            std::vector<int> sorted = values;
            std::sort(sorted.begin(), sorted.end());
            bp.low = static_cast<std::int16_t>(best);
            bp.median = static_cast<std::int16_t>(sorted[(sorted.size() - 1) / 2]);
            bp.high = static_cast<std::int16_t>(sorted.back());
            bp.fine_coverage = static_cast<std::uint16_t>(fine * 1000 / count);
            bp.source = fine_used[at] ? kGlo90 : kEtopo;
            bp.status = fine_used[at] ? DataStatus::Measured : DataStatus::Derived;
            const Sample& s = samples[idx[at]];
            bp.low_lon_e6 = static_cast<std::int32_t>(std::llround(static_cast<double>(s.lon) * 1e6));
            bp.low_lat_e6 = static_cast<std::int32_t>(std::llround(static_cast<double>(s.lat) * 1e6));
            if (province_median[le.a] != kNoValue) bp.climb_a = clamp_to<std::int16_t>(best - province_median[le.a]);
            if (province_median[le.b] != kNoValue) bp.climb_b = clamp_to<std::int16_t>(best - province_median[le.b]);
            // Relief of the border, from the terrain class of the ETOPO cells.
            std::size_t mountain = 0, hill = 0;
            for (std::uint32_t k = first; k < first + count; ++k) {
                mountain += samples[k].cls == world::kMountain ? 1u : 0u;
                hill += samples[k].cls == world::kHill ? 1u : 0u;
            }
            le.relief.status = DataStatus::Derived;
            le.relief.mountain = static_cast<std::uint16_t>(mountain * 1000 / count);
            le.relief.hill = static_cast<std::uint16_t>(hill * 1000 / count);
            le.relief.low_class = s.cls;
            le.relief.crosses_range = le.relief.mountain >= 500 && s.cls == world::kMountain;
            ranges += le.relief.crosses_range ? 1u : 0u;
        }
        // Rivers across the line between the two label points (the leg of an army).
        if (rivers_ok) {
            const geo::LonLat A = map.provinces[le.a].label_point, B = map.provinces[le.b].label_point;
            if (std::abs(B.lon - A.lon) > 180) {
                ++crossing_skipped;  // the leg crosses the antimeridian: not evaluated
            } else {
                le.crossing.presence = DataStatus::Derived;
                std::map<std::uint16_t, std::pair<double, double>> hits;  // river -> a crossing point
                std::set<std::uint32_t> seen;
                const int n = static_cast<int>(std::ceil(std::max(std::abs(B.lon - A.lon), std::abs(B.lat - A.lat)) * 4)) + 1;
                for (int k = 0; k <= n; ++k) {
                    const double x = A.lon + (B.lon - A.lon) * k / n, y = A.lat + (B.lat - A.lat) * k / n;
                    for (int dx = -1; dx <= 1; ++dx)
                        for (int dy = -1; dy <= 1; ++dy) {
                            const auto it = rivers.grid.find(RiverIndex::key(RiverIndex::cell(x) + dx, RiverIndex::cell(y) + dy));
                            if (it == rivers.grid.end()) continue;
                            for (const std::uint32_t id : it->second) {
                                if (!seen.insert(id).second) continue;
                                const RiverIndex::Segment& sg = rivers.segments[id];
                                double t = 0;
                                if (segments_cross(A.lon, A.lat, B.lon, B.lat, sg.x1, sg.y1, sg.x2, sg.y2, t) && !hits.count(sg.river))
                                    hits[sg.river] = {A.lon + (B.lon - A.lon) * t, A.lat + (B.lat - A.lat) * t};
                            }
                        }
                }
                le.crossing.count = static_cast<std::uint8_t>(std::min<std::size_t>(hits.size(), 255));
                std::uint16_t best_rank = 0xFFFF;
                for (const auto& [river, point] : hits) {
                    const std::uint16_t wdt = widths_ok ? widths.near(point.first, point.second, kWidthMatchKm) : kNone;
                    if (wdt != kNone && (le.crossing.width_status != DataStatus::Measured || wdt > le.crossing.width_m)) {
                        le.crossing.river = river;
                        le.crossing.width_m = wdt;
                        le.crossing.width_status = DataStatus::Measured;
                    } else if (le.crossing.width_status != DataStatus::Measured && db.rivers[river].scalerank < best_rank) {
                        best_rank = db.rivers[river].scalerank;  // no width: the most important on maps, width missing
                        le.crossing.river = river;
                    }
                }
            }
            // A river following the shared border.
            le.along.presence = count > 0 ? DataStatus::Derived : DataStatus::Missing;
            std::map<std::uint16_t, std::size_t> near_count;
            std::vector<std::pair<std::uint16_t, std::uint32_t>> assigned;
            for (std::uint32_t k = first; k < first + count; ++k) {
                const Sample& s = samples[k];
                double best = kAlongRiverKm;
                std::uint16_t river = kNone;
                for (int dx = -1; dx <= 1; ++dx)
                    for (int dy = -1; dy <= 1; ++dy) {
                        const auto it = rivers.grid.find(RiverIndex::key(RiverIndex::cell(s.lon) + dx, RiverIndex::cell(s.lat) + dy));
                        if (it == rivers.grid.end()) continue;
                        for (const std::uint32_t id : it->second) {
                            const double d = point_segment_km(s.lon, s.lat, rivers.segments[id]);
                            if (d < best || (d == best && rivers.segments[id].river < river)) {
                                best = d;
                                river = rivers.segments[id].river;
                            }
                        }
                    }
                if (river != kNone) {
                    ++near_count[river];
                    assigned.push_back({river, k});
                }
            }
            if (!near_count.empty()) {
                const auto top = std::max_element(near_count.begin(), near_count.end(), [](const auto& x, const auto& y) { return x.second < y.second; });
                le.along.river = top->first;
                le.along.count = 1;
                le.along.share = static_cast<std::uint16_t>(top->second * 1000 / count);
                if (widths_ok) {
                    std::vector<std::uint16_t> ws;
                    for (const auto& [river, k] : assigned)
                        if (river == top->first) {
                            const std::uint16_t wdt = widths.near(samples[k].lon, samples[k].lat, kWidthMatchKm);
                            if (wdt != kNone) ws.push_back(wdt);
                        }
                    if (!ws.empty()) {
                        std::sort(ws.begin(), ws.end());
                        le.along.width_m = ws[(ws.size() - 1) / 2];
                        le.along.width_status = DataStatus::Measured;
                    }
                }
            }
        }
    }
    // Documented passes: the file names the provinces; here they are only checked.
    climate.passes = load_mountain_passes(in.passes, map, out.warnings);
    std::size_t passes_prevailing = 0;
    for (world::MountainPass& pass : climate.passes) {
        const auto it = std::lower_bound(pairs.begin(), pairs.end(), std::make_pair(pass.a, pass.b));
        if (it == pairs.end() || *it != std::make_pair(pass.a, pass.b)) {
            out.warnings.push_back(pass.id + ": its provinces are not adjacent; recorded, not pertinent");
            continue;
        }
        pass.link = static_cast<std::int32_t>(it - pairs.begin());
        const auto [first, count] = link_samples[static_cast<std::size_t>(pass.link)];
        double nearest = std::numeric_limits<double>::max();
        for (std::uint32_t k = first; k < first + count; ++k) nearest = std::min(nearest, km_between(pass.lon, pass.lat, samples[k].lon, samples[k].lat));
        if (count > 0) pass.border_distance_m = static_cast<std::int32_t>(std::llround(nearest * 1000));
        const std::filesystem::path tile = in.glo90_dir / glo90_tile_name(static_cast<int>(std::floor(pass.lat)), static_cast<int>(std::floor(pass.lon)));
        if (std::filesystem::exists(tile)) {
            std::string tile_error;
            auto t = geodata::GeoTiff::open(tile, tile_error);
            if (t) {
                const Grid tg = grid_of(*t, 0);
                const int c = std::min(tg.col(pass.lon), tg.width - 1), j = std::min(tg.row(pass.lat), tg.height - 1);
                if (c >= 0 && j >= 0) {
                    auto heights = t->read_rows(0, j, 1, tile_error);
                    if (heights) pass.dem_height_m = clamp_to<std::int16_t>(std::round((*heights)[static_cast<std::size_t>(c)]));
                }
            }
        }
        pass.pertinent = count > 0 && nearest <= kPassBorderKm;
        const bool dem_agrees = pass.dem_height_m == world::kNoClimateValue || std::abs(pass.dem_height_m - pass.height_m) <= kPassDemAgreementM;
        pass.prevails = pass.pertinent && dem_agrees && pass.role == world::PassRole::LowestCrossing && pass.confidence != world::PassConfidence::Low;
        passes_prevailing += pass.prevails ? 1u : 0u;
    }
    log << "passes: " << climate.passes.size() << " documented, " << passes_prevailing << " replace the automatic lowest passage\n";
    samples.clear();
    samples.shrink_to_fit();
    log << "links: " << ranges << " cross a mountain range (border mostly mountain and its lowest passage a mountain cell); "
        << crossing_skipped << " legs across the antimeridian not checked for rivers\n";

    // ------------------------------------------------------------- E3: coast, climatology, images
    fill_coast_distance(map, out_weights, options.climate_grid, climate.provinces);
    {
        const EnvironmentIdentity climate_id = identify_climate(identity, in, options.climate_grid);
        climate.fingerprint = climate_id.fingerprint;
        climate.sources = climate_id.sources;
        std::vector<std::string> problems;
        std::string climate_log;
        out.climate_ok = climate_id.sources[0].present && fill_climatology(in.chelsa_dir, options.climate_grid, out_weights, out_bin_weights, map, climate.provinces, problems, climate_log);
        if (!climate_id.sources[0].present) problems.push_back("CHELSA is not downloaded (scripts/fetch_chelsa): the climatology is left missing");
        for (const auto& p : problems) out.warnings.push_back(p);
        if (!out.climate_ok) {
            climate.sources[0].present = false;
            for (auto& x : climate.provinces) x.climate = world::ProvinceClimate{};
        }
        log << climate_log;
    }
    if (phys_w > 0) compose_physical_images(phys, phys_w, phys_h, palette, out.physical_land, out.physical_sea);
    if (rel_w > 0) compose_relief_image(rel_sum, rel_count, rel_w, rel_h, palette.fine_relief_exaggeration, out.physical_relief);
    {
        std::string decode_error;
        if (!world::decode_climate(world::encode_climate(climate), decode_error)) out.errors.push_back("climate database fails its own checks: " + decode_error);
    }

    // ------------------------------------------------------------- validation
    if (db.provinces.size() != np) out.errors.push_back("province count changed");
    for (const auto& pe : db.provinces) {
        int sum = 0;
        for (const auto v : pe.terrain.share) sum += v;
        if (sum != 1000) out.errors.push_back(pe.id + ": terrain shares add up to " + std::to_string(sum));
    }
    {
        std::string decode_error;
        if (!world::decode_environment(world::encode_environment(db), decode_error)) out.errors.push_back("database fails its own checks: " + decode_error);
    }

    // ------------------------------------------------------------- report
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count();
    std::ostringstream r;
    r << "AETERNUM environment import (" << kImporterVersion << ")\n\nSources\n";
    for (const auto& s : db.sources)
        r << "  " << s.id << ": " << (s.present ? "present" : "MISSING") << ", " << s.version << ", licence " << s.licence
          << (s.identity.empty() ? "" : ", sha256 " + s.identity) << "\n";
    r << "\nWorld map fingerprint " << hex64(map.fingerprint) << ", import fingerprint " << hex64(db.fingerprint) << "\n\n" << log.str();
    auto status_line = [&](const char* what, auto get) {
        std::array<std::size_t, 4> n{};
        for (std::size_t i = 0; i < db.provinces.size(); ++i) ++n[static_cast<std::size_t>(get(db.provinces[i]))];
        r << "  " << what << ": measured " << n[3] << ", derived " << n[2] << ", estimated " << n[1] << ", missing " << n[0] << "\n";
    };
    r << "\nProvince status\n";
    status_line("elevation", [](const auto& p) { return p.elevation.status; });
    status_line("terrain", [](const auto& p) { return p.terrain.status; });
    status_line("surface (WorldCover)", [](const auto& p) { return p.surface.status; });
    status_line("climate (Koppen)", [](const auto& p) { return p.climate.status; });
    {
        std::array<std::size_t, 4> b{}, c{}, a{};
        for (const auto& l : db.links) {
            ++b[static_cast<std::size_t>(l.border.status)];
            ++c[static_cast<std::size_t>(l.crossing.width_status)];
            ++a[static_cast<std::size_t>(l.along.width_status)];
        }
        r << "\nLink status (" << db.links.size() << " links)\n  lowest passage: measured (GLO-90) " << b[3] << ", derived (ETOPO 30\") " << b[2]
          << ", missing " << b[0] << "\n  width of the river crossed: measured " << c[3] << ", missing " << c[0]
          << "\n  width of the river along the border: measured " << a[3] << ", missing " << a[0] << "\n";
    }
    r << "\nExceptions (documented in docs/environment.md)\n";
    for (std::size_t p = 0; p < db.provinces.size(); ++p) {
        const auto& pe = db.provinces[p];
        if (pe.note == 0) continue;
        r << "  " << pe.id << ":";
        if (pe.note & world::kNoteNoCellInside) r << " smaller than a 30\" cell (elevation " << world::to_string(pe.elevation.status) << ")";
        if (pe.note & world::kNoteIceSheet) r << " ice sheet, terrain not classified";
        if (pe.note & world::kNoteClimateNearby) r << " climate " << koppen_code(pe.climate.kg[0]) << " from a land cell within 3 km";
        r << "\n";
    }
    r << "\nSample provinces (terrain shares: plain, hill, plateau, mountain, unclassified)\n";
    for (const char* id : {"esp_soria", "esp_valladolid", "esp_madrid", "aut_tirol", "che_valais", "bgr_kyustendil", "dza_boumerdes", "dza_setif",
                           "bgr_veliko_tarnovo", "nld_flevoland", "deu_bayern", "chn_xizang", "bol_la_paz", "eth_amhara", "prt_lisboa", "rus_moskva"}) {
        for (std::size_t p = 0; p < db.provinces.size(); ++p) {
            const auto& pe = db.provinces[p];
            if (pe.id != id) continue;
            r << "  " << pe.id << ": mean " << pe.elevation.mean << " m, p10/p50/p90 " << pe.elevation.p10 << "/" << pe.elevation.p50 << "/" << pe.elevation.p90
              << ", relief " << pe.elevation.relief_mean << " m; terrain";
            for (std::size_t c = 0; c < 5; ++c) r << " " << class_name(c) << " " << pe.terrain.share[c];
            r << "; climate";
            for (std::size_t k = 0; k < 3 && pe.climate.kg[k] != 0; ++k) r << " " << koppen_code(pe.climate.kg[k]) << " " << pe.climate.share[k];
            if (pe.surface.status != DataStatus::Missing)
                r << "; snow/ice " << pe.surface.snow_ice << " bare " << pe.surface.bare << " water " << pe.surface.water << " wetland " << pe.surface.wetland;
            r << "\n";
        }
    }
    const std::vector<std::uint8_t> bytes = world::encode_environment(db);
    r << "\nDocumented passes (height, GLO-90 at the point, distance from the border)\n";
    for (const auto& pass : climate.passes) {
        r << "  " << pass.id << ": " << pass.height_m << " m, ";
        if (pass.dem_height_m != world::kNoClimateValue) r << "GLO-90 " << pass.dem_height_m << " m, "; else r << "GLO-90 not available, ";
        if (pass.border_distance_m >= 0) r << pass.border_distance_m << " m from the border"; else r << "no border";
        r << (pass.pertinent ? ", pertinent" : ", NOT pertinent") << (pass.prevails ? ", prevails" : "");
        if (pass.link >= 0) r << " (automatic estimate " << db.links[static_cast<std::size_t>(pass.link)].border.low << " m)";
        r << "\n";
    }
    r << "\nDistance from the sea (nearest, median km) and elevation zones of some provinces\n";
    {
        const std::vector<world::ElevationZone> zones = zone_settings.zones;
        for (const char* id : {"prt_lisboa", "rus_moskva", "aut_tirol", "chn_xizang", "esp_soria", "kaz_atyrau", "grl_qaasuitsup_kommunia", "nor_svalbard"})
            for (const auto& x : climate.provinces) {
                if (x.id != id) continue;
                r << "  " << x.id << ": ocean " << x.coast.ocean.nearest_km << "/" << x.coast.ocean.median_km << " km, open water " << x.coast.open_water.nearest_km << "/" << x.coast.open_water.median_km
                  << " km, closed sea " << x.coast.closed_sea.nearest_km << "/" << x.coast.closed_sea.median_km << " km" << (x.coast.on_closed_sea ? " (on a closed sea)" : "") << (x.coast.island ? " island parts" : "") << "; zones";
                const auto shares = world::zone_shares(x.elevation, zones);
                for (std::size_t z = 0; z < zones.size(); ++z) r << " " << zones[z].id << " " << shares[z];
                r << "; valley floor " << x.elevation.valley_floor << "; ice cells " << x.elevation.ice_cells << "\n";
            }
    }
    r << "\nClimate database: " << world::encode_climate(climate).size() << " bytes; CHELSA V2.1 climatology " << (out.climate_ok ? "built" : "MISSING") << "\n";
    r << "\nDatabase: " << bytes.size() << " bytes (" << db.provinces.size() << " provinces, " << db.links.size() << " links, " << db.rivers.size()
      << " rivers); built in " << ms << " ms\n";
    if (!out.glo90_missing.empty() || !out.worldcover_missing.empty())
        r << "\nIncomplete: " << out.glo90_missing.size() << " GLO-90 and " << out.worldcover_missing.size()
          << " WorldCover tiles of the plan are not downloaded (scripts/fetch_environment, then import again)\n";
    for (const auto& w : out.warnings) r << "warning: " << w << "\n";
    for (const auto& e : out.errors) r << "ERROR: " << e << "\n";
    out.report = r.str();
    out.ok = out.errors.empty();
    return out;
}

}  // namespace aeternum::importer

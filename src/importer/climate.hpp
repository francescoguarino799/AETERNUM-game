#pragma once
// The E3 steps of `aeternum_import environment` (docs/environment.md): the
// CHELSA V2.1 climatology, the distance from the sea, the documented passes and
// the images of the physical map. Called by build_environment, which owns the
// single pass over ETOPO that feeds them.

#include <array>
#include <cstdint>
#include <array>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "geodata/raster.hpp"
#include "world/climate.hpp"
#include "world/world_map.hpp"

namespace aeternum::importer {

// ------------------------------------------------------------------ climatology
// The CHELSA V2.1 grid the climatology is read on: by default the 2' overview of
// the monthly files (about 3.7 km), level 2 below the 30" of the full image. Every
// value here is a parameter so that tests can use a small grid and few years.
inline constexpr std::uint32_t kNoCell = 0xFFFFFFFFu;  // outside the grid: CHELSA stops at 84 N
// South of this, the pr files of 2013-09, 2013-10, 2016-02, 2016-03 and 2016-05 hold a
// band of 44564 at full resolution (docs/environment.md). Not read, for any variable.
inline constexpr double kChelsaPolarLimit = -89.9;
struct ClimateGrid {
    int ni = 10800, nj = 5220;
    double west = -180.00013888885, north = 83.99986041515, step = 1.0 / 30.0;
    int level = 2;
    int first_year = 1991, last_year = 2020;
    [[nodiscard]] std::uint32_t cell(double lon, double lat) const;  // kNoCell when outside
    [[nodiscard]] int row(double lat) const;                         // may fall outside [0, nj)
    [[nodiscard]] double lon_of(std::uint32_t cell) const;           // centre of a cell
    [[nodiscard]] double lat_of(std::uint32_t cell) const;
};

// How much of a terrain group of a province lies on a climate cell.
struct ClimateWeight {
    std::uint32_t cell = 0;
    std::uint16_t province = 0;
    std::uint8_t group = 0;  // 1-4 plain, hill, plateau, mountain; 0 not classified; kClimateLabel
    std::uint32_t weight = 0;
};
// The same cells by elevation bin (world::kElevationBinEdges) of the ETOPO cell over them.
struct ClimateBinWeight {
    std::uint32_t cell = 0;
    std::uint16_t province = 0;
    std::uint8_t bin = 0;
    std::uint32_t weight = 0;
};
inline constexpr std::uint8_t kClimateLabel = 255;  // the cell under the label point, for a province with no cell of its own

// The four variables, in the order of the arrays below.
inline constexpr std::array<const char*, 4> kChelsaVariables{"tas", "tasmin", "tasmax", "pr"};
// tas, tasmin, tasmax: stored in tenths of a kelvin. pr: kg m-2 month-1, one to one
// with millimetres per month.
[[nodiscard]] inline double chelsa_celsius(double raw) { return raw * 0.1 - 273.15; }
[[nodiscard]] inline double chelsa_millimetres(double raw) { return raw; }
// Relative path of a file below the CHELSA folder, as in the official bucket.
[[nodiscard]] std::string chelsa_file_name(const char* variable, int year, int month);
[[nodiscard]] std::vector<std::string> chelsa_file_names(const ClimateGrid& grid);

// Each cell of the grid whose centre is in a province, with its area; a province with none
// has the cell under its label point. Nothing else is read for it: no raster, no terrain.
[[nodiscard]] std::vector<ClimateWeight> province_grid_cells(const world::WorldMap& map, const ClimateGrid& grid);

// Runs body(0..n-1) on a few threads. Results must be stored by index, so that the
// output never depends on the order.
void parallel_for(std::size_t n, const std::function<void(std::size_t)>& body);

// Reads the files of `dir`. All or nothing: a missing, damaged or unexpected file
// leaves the whole climatology missing, with the reason in `problems`. A province
// never takes the value of another: without a value it stays missing. Returns true
// when the provinces were filled.
bool fill_climatology(const std::filesystem::path& dir, const ClimateGrid& grid, std::vector<ClimateWeight> weights, const std::vector<ClimateBinWeight>& bin_weights,
                      const world::WorldMap& map, std::vector<world::ProvinceExtra>& provinces, std::vector<std::string>& problems, std::string& log);

// The check of the CHELSA download (aeternum_import verify-chelsa): every file, its
// SHA-256 (against the lock when there is one), every tile of the level read, the
// dataset's own metadata (variable, unit, scale, date, version), the grid, and the
// ranges that prove the units.
struct ChelsaCheck {
    bool complete = false;  // all the files are there and every check passed
    std::vector<std::string> problems;
    std::string summary;  // by variable
    std::string report;   // summary, then file by file
    std::uint64_t bytes = 0;
    std::uint64_t polar_values = 0;  // values south of kChelsaPolarLimit that do not fit their unit: reported, ignored
    std::vector<std::pair<std::string, std::string>> hashes;  // file name, SHA-256
};
[[nodiscard]] ChelsaCheck verify_chelsa(const std::filesystem::path& dir, const ClimateGrid& grid, const std::filesystem::path& lock);
// The climate database against what is physically possible and against places
// whose climate is not in doubt. Empty when the climatology is coherent.
[[nodiscard]] std::vector<std::string> check_climate_results(const world::ClimateDb& db);

// ------------------------------------------------------------------ coast
// Distance from the water, along the sea zones of the map, in three separate
// measures (world::CoastDistance): the zones the map calls ocean; the ocean and
// every sea connected to it; the seas it declares isolated (the Caspian, which
// stays in the geography and on the map). Nothing happens without that layer.
void fill_coast_distance(const world::WorldMap& map, const std::vector<ClimateWeight>& cells, const ClimateGrid& grid, std::vector<world::ProvinceExtra>& provinces);

// ------------------------------------------------------------------ passes
// data/geo/mountain_passes.json: the file names the provinces of each pass, the
// import checks them and never assigns a pass by proximity.
[[nodiscard]] std::vector<world::MountainPass> load_mountain_passes(const std::filesystem::path& file, const world::WorldMap& map, std::vector<std::string>& problems);

// ------------------------------------------------------------------ elevation zones
struct ZoneSettings {
    std::vector<world::ElevationZone> zones = world::default_elevation_zones();
    int valley_margin_m = 100;  // height above the lowest point within 7 km that is still valley floor
    int valley_min_relief_m = 300;  // below this relief there is no valley to speak of (Kapos' test of rough ground)
};
// data/geo/elevation_zones.json; the defaults when absent or wrong (with the reason in `problems`).
[[nodiscard]] ZoneSettings load_zone_settings(const std::filesystem::path& file, std::vector<std::string>& problems);

// ------------------------------------------------------------------ physical map
struct Colour {
    std::uint8_t r = 0, g = 0, b = 0;
};
struct PhysicalPalette {
    Colour plain{163, 190, 124}, hill{112, 146, 88}, plateau{197, 168, 104}, mountain{128, 100, 78}, high_mountain{178, 174, 168};
    Colour desert{226, 200, 146}, ice{232, 241, 248}, wetland{62, 104, 84}, unclassified{190, 186, 170};
    int high_mountain_m = 3000;
    double relief_exaggeration = 9.0;
    double fine_relief_exaggeration = 6.0;  // of the finer relief image: shorter baselines see steeper slopes
};
[[nodiscard]] PhysicalPalette load_physical_palette(const std::filesystem::path& file, std::vector<std::string>& problems);
// Smallest colour distance between two categories, to keep the palette readable.
[[nodiscard]] double smallest_palette_distance(const PhysicalPalette& p);

// One pixel of the images, filled while the rasters are read.
struct PhysicalPixel {
    std::array<std::uint8_t, 5> classes{};  // cells of plain, hill, plateau, mountain, not classified
    std::uint8_t high = 0;     // of the mountain cells, those above high_mountain_m
    std::uint8_t desert = 0;   // cells in a desert climate (Koppen BW), mountains excepted
    std::uint8_t ice_sheet = 0;  // cells of a province under an ice sheet (no WorldCover there)
    std::uint8_t sea = 0;      // cells with no province
    std::int32_t land_sum = 0, sea_sum = 0;  // elevation sums (m)
    std::uint16_t wc_total = 0, wc_ice = 0, wc_wetland = 0;  // WorldCover pixels
};
// land: RGB colours of the categories in their shares, alpha the shaded relief
// (206 on flat ground, as the shader expects). sea: R depth (255 shallow, 0
// deepest), G distance from the coast, B water mask.
void compose_physical_images(const std::vector<PhysicalPixel>& pixels, int width, int height, const PhysicalPalette& palette, geodata::Raster& land, geodata::Raster& sea);
// Shaded relief alone, one channel, at its own resolution (physical_relief.aetimg):
// the eye reads detail from brightness, so the relief can be finer than the colours
// for a fraction of the memory. sum and count are land elevation sums and cells.
void compose_relief_image(const std::vector<std::int32_t>& sum, const std::vector<std::uint8_t>& count, int width, int height, double exaggeration, geodata::Raster& relief);

}  // namespace aeternum::importer

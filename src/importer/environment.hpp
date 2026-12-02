#pragma once
// `aeternum_import environment`: the static geographic environment of the
// provinces and of their land links (docs/environment.md), from
//   ETOPO 2022 30" (elevation, relief, terrain classes, border heights),
//   Copernicus GLO-90 (height of the passages on mountain borders only),
//   ESA WorldCover 2021 (snow and ice, bare ground, water, wetland only),
//   Koppen-Geiger 1980-2016 (reference climate classes),
//   Natural Earth rivers and GRWL widths (rivers on and across the links).
// Rasters are read by windows (geodata/geotiff.hpp): a global grid is never
// held in memory. Every value gets a status; nothing missing becomes a zero.

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "geodata/raster.hpp"
#include "importer/climate.hpp"
#include "world/climate.hpp"
#include "world/environment.hpp"
#include "world/world_map.hpp"

namespace aeternum::importer {

struct EnvironmentInputs {
    std::filesystem::path manifest;           // data/geo/environment_sources.json (versions, licences)
    std::filesystem::path etopo;              // ETOPO 2022 30" surface GeoTIFF
    std::filesystem::path koppen, koppen_confidence;  // Beck et al. 2018, present, 0.0083 degree
    std::filesystem::path glo90_dir;          // Copernicus_DSM_COG_30_*_DEM.tif (only the tiles of the plan)
    std::filesystem::path worldcover_dir;     // ESA_WorldCover_10m_2021_v200_*_Map.tif (prefixes holding the overview)
    std::filesystem::path rivers;             // ne_10m_rivers_lake_centerlines.geojson
    std::filesystem::path grwl;               // GRWL_summaryStats.shp
    std::filesystem::path chelsa_dir;         // VAR/YEAR/CHELSA_VAR_MM_YEAR_V.2.1.tif (CHELSA V2.1 monthly, E3.1)
    std::filesystem::path passes;             // data/geo/mountain_passes.json
    std::filesystem::path zones;              // data/geo/elevation_zones.json
    std::filesystem::path palette;            // data/geo/physical_palette.json
};
[[nodiscard]] EnvironmentInputs default_environment_inputs(const std::filesystem::path& root);
[[nodiscard]] std::filesystem::path environment_output(const std::filesystem::path& root);  // data/geo/build/environment.aeenv
[[nodiscard]] std::filesystem::path environment_report_path(const std::filesystem::path& root);
[[nodiscard]] std::filesystem::path environment_plan_path(const std::filesystem::path& root);
[[nodiscard]] std::filesystem::path climate_output(const std::filesystem::path& root);  // data/geo/build/climate.aeclim
[[nodiscard]] std::filesystem::path physical_land_path(const std::filesystem::path& root);  // data/geo/build/terrain/physical_land.aetimg
[[nodiscard]] std::filesystem::path physical_sea_path(const std::filesystem::path& root);
[[nodiscard]] std::filesystem::path physical_relief_path(const std::filesystem::path& root);
[[nodiscard]] std::filesystem::path chelsa_lock_path(const std::filesystem::path& root);  // data/geo/chelsa_monthly.lock
[[nodiscard]] std::filesystem::path chelsa_report_path(const std::filesystem::path& root);

struct EnvironmentOptions {
    int worldcover_level = 4;      // internal overview read: 1/16 of 10 m, about 150 m (docs/environment.md)
    double border_step_m = 100.0;  // spacing of the samples along a shared border
    bool progress = false;         // rows done, on stderr
    int physical_width = 0;        // width of the physical map images; 0 builds none
    int relief_width = 0;          // width of the finer relief image (twice physical_width in the game); 0 builds none
    ClimateGrid climate_grid;      // the CHELSA overview and period
};

struct EnvironmentBuild {
    bool ok = false;
    std::vector<std::string> errors;    // fatal: the database must not be written
    std::vector<std::string> warnings;
    world::EnvironmentDb db;
    world::ClimateDb climate;              // climate.aeclim
    bool climate_ok = false;               // the CHELSA climatology was built
    geodata::Raster physical_land, physical_sea, physical_relief;  // the images of the physical map, when asked for
    std::string report;
    // Tiles the import uses, as file names: what the plan asks the fetch script for.
    std::vector<std::string> glo90_needed, worldcover_needed;
    std::vector<std::string> glo90_missing, worldcover_missing;  // needed, not downloaded, not known absent
};

// SHA-256 identities of the inputs and the fingerprint of an import (the
// header of environment.aeenv), without building: the up-to-date check.
struct EnvironmentIdentity {
    std::vector<world::SourceRecord> sources;
    std::uint64_t fingerprint = 0;
};
[[nodiscard]] EnvironmentIdentity identify_environment(const world::WorldMap& map, const EnvironmentInputs& in, const EnvironmentOptions& options);
// The same for climate.aeclim: the environment's fingerprint, CHELSA and the settings files.
[[nodiscard]] EnvironmentIdentity identify_climate(const EnvironmentIdentity& environment, const EnvironmentInputs& in, const ClimateGrid& grid);

[[nodiscard]] EnvironmentBuild build_environment(const world::WorldMap& map, const EnvironmentInputs& in, const EnvironmentOptions& options);

// Terrain class of one 30" cell (docs/environment.md, "Classificazione"):
// Kapos et al. 2000 classes 4-6 with their slope and 7 km relief tests, the
// same relief test above 2500 m, and Meybeck's 500 m for plateaus. On permanent
// ice (WorldCover) the surface is not the ground: without rough relief the
// morphology stays unclassified, whatever its height.
[[nodiscard]] world::TerrainClass classify_cell(int elevation_m, double slope_deg, int relief_m, bool ice = false);

// Thousandths of `parts` over `total`, summing exactly to 1000 when the parts
// add up to the total (largest remainders, ties to the lower index).
[[nodiscard]] std::vector<std::uint16_t> thousandths(const std::vector<std::uint64_t>& parts, std::uint64_t total);

// Tile names (lower-left corner) of the two tiled sources.
[[nodiscard]] std::string glo90_tile_name(int lat_floor, int lon_floor);
[[nodiscard]] std::string worldcover_tile_name(int lat_floor3, int lon_floor3);

}  // namespace aeternum::importer

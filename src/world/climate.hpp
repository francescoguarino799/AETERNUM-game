#pragma once
// Seasonal climate and extended geography of the provinces (E3.1 and E3.2,
// docs/environment.md): the monthly CHELSA V2.1 climatology 1991-2020, the
// distance from the sea, the elevation distribution and the documented mountain
// passes. Built by `aeternum_import environment` beside environment.aeenv and
// kept in its own file, climate.aeclim: the climatology is its largest part, its
// sources change on their own schedule, and most uses of the geography need none
// of it. In the simulation only the march reads it (sim/movement_environment.hpp).
//
// A modern climatology, not the climate of 1444-1821. Every value has a status;
// a missing value is never a zero.

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "world/environment.hpp"

namespace aeternum::world {

inline constexpr std::uint32_t kClimateFormatVersion = 4;
inline constexpr std::int16_t kNoClimateValue = -32768;

// Lower edge (metres) of each elevation bin; bin 0 also holds what is below sea level.
inline constexpr std::array<int, 16> kElevationBinEdges{0, 200, 400, 600, 800, 1000, 1250, 1500, 1750, 2000, 2500, 3000, 3500, 4000, 5000, 6000};

// One month of one terrain class, or of the whole province.
struct MonthClimate {
    std::int16_t mean = kNoClimateValue;  // mean temperature of the month (tas), tenths of a degree C
    std::int16_t low = kNoClimateValue;   // mean of the daily minimums of the month (tasmin; not an absolute extreme), tenths of a degree C
    std::int16_t high = kNoClimateValue;  // mean of the daily maximums of the month (tasmax; not an absolute extreme), tenths of a degree C
    std::int16_t rain = kNoClimateValue;  // precipitation of the month (pr), tenths of a millimetre per month
};

// Group: 0 the whole province; 1-4 its cells of plain, hill, plateau, mountain.
inline constexpr int kClimateGroups = 5;
struct ClimateGroup {
    std::uint16_t share = 0;  // thousandths of the province's classified cells in this group (1000 for group 0)
    std::array<MonthClimate, 12> months{};
};

// The same CHELSA cells, stratified by the elevation of the ETOPO cells over them: no
// lapse rate is applied. Values from a 2' cell, so relief inside it is not resolved.
struct ElevationBinClimate {
    std::uint8_t bin = 0;  // index in kElevationBinEdges
    std::array<MonthClimate, 12> months{};
};

struct ProvinceClimate {
    DataStatus status = DataStatus::Missing;  // Measured: cells inside; Derived: too small for a cell, the one under its label point
    std::uint16_t coverage = 0;               // thousandths of the province's cells with a value, in its least covered field
    std::array<ClimateGroup, kClimateGroups> groups{};
    std::vector<ElevationBinClimate> by_elevation;  // ascending bins with a value; empty when Derived or Missing
    [[nodiscard]] bool has_group(int g) const { return status != DataStatus::Missing && groups[static_cast<std::size_t>(g)].share > 0; }
};

// Distance to one kind of water, along the sea zones of the map.
struct WaterReach {
    DataStatus status = DataStatus::Missing;  // Derived: geometry of the map; Missing: no such water in the map
    std::uint16_t nearest_km = 0;  // from the province's nearest point (0 when it touches that water)
    std::uint16_t median_km = 0;   // half of its area is closer than this
};
// Three separate measures, for continentality: an enclosed sea is not the ocean.
struct CoastDistance {
    bool island = false;           // at least one part of it is an island
    bool on_ocean = false;         // touches an ocean zone
    bool on_open_sea = false;      // touches water connected to the ocean (the ocean included)
    bool on_closed_sea = false;    // touches a sea with no way to the ocean (the Caspian)
    WaterReach ocean;              // ocean zones of the map only
    WaterReach open_water;         // the ocean and every sea connected to it (Mediterranean, Baltic, Black Sea...)
    WaterReach closed_sea;         // seas declared isolated
    [[nodiscard]] bool coastal() const { return on_open_sea || on_closed_sea; }
};

struct ElevationDistribution {
    DataStatus status = DataStatus::Missing;
    std::array<std::uint16_t, kElevationBinEdges.size()> bins{};  // thousandths of the area, by kElevationBinEdges
    // Thousandths of the area on a valley floor: within the margin of the lowest
    // point within 7 km, where the relief is rough. Relative, unlike the bins.
    std::uint16_t valley_floor = 0;
    std::uint16_t ice_cells = 0;  // thousandths of the area in permanent ice (WorldCover, cell by cell); not morphology
};

struct ProvinceExtra {
    std::string id;
    ProvinceClimate climate;
    CoastDistance coast;
    ElevationDistribution elevation;
};

// How a documented pass relates to its link.
enum class PassRole : std::uint8_t {
    LowestCrossing = 0,  // verified as the lowest natural crossing of that border: its height prevails
    HistoricRoute = 1,   // a route across the border, not its lowest point: recorded, the automatic estimate stays
};
enum class PassConfidence : std::uint8_t { Low = 0, Medium = 1, High = 2 };

struct MountainPass {
    std::string id;
    std::string name;
    double lon = 0, lat = 0;
    std::int16_t height_m = 0;      // documented summit height
    PassRole role = PassRole::HistoricRoute;
    PassConfidence confidence = PassConfidence::Low;
    std::string source;             // where the height and coordinates were read
    std::string note;
    std::int32_t link = -1;         // index in EnvironmentDb::links; -1 when the provinces are not adjacent
    std::uint16_t a = 0, b = 0;     // province indices
    // Checks of the import, not assignments: the file names the provinces.
    std::int32_t border_distance_m = -1;  // from the coordinates to the shared border; -1 not evaluated
    std::int16_t dem_height_m = kNoClimateValue;  // Copernicus GLO-90 at the coordinates, when the tile is there
    bool pertinent = false;         // on the link and near its border
    bool prevails = false;          // its height replaces the automatic lowest passage of the link
};

struct ClimateDb {
    std::uint64_t fingerprint = 0;
    std::uint64_t environment_fingerprint = 0;  // of the environment.aeenv built beside it
    std::vector<SourceRecord> sources;
    std::vector<ProvinceExtra> provinces;
    std::vector<MountainPass> passes;
};

// The named zones of a distribution: each covers the bins from the previous
// limit up to `upper_m`. Limits must fall on a bin edge: they live in
// data/geo/elevation_zones.json and can change without a new import.
struct ElevationZone {
    std::string id;
    int upper_m = 0;  // the last zone has no upper limit (use a very large value)
};
[[nodiscard]] std::vector<ElevationZone> default_elevation_zones();
// Empty string when the limits are increasing and on bin edges.
[[nodiscard]] std::string check_elevation_zones(const std::vector<ElevationZone>& zones);
[[nodiscard]] std::vector<std::uint16_t> zone_shares(const ElevationDistribution& d, const std::vector<ElevationZone>& zones);

// The height a link is crossed at: the documented pass that prevails, or the automatic estimate.
struct LinkPassage {
    DataStatus status = DataStatus::Missing;
    std::int16_t height_m = 0;
    const MountainPass* pass = nullptr;  // set when a documented pass prevails
};
[[nodiscard]] LinkPassage link_passage(const EnvironmentDb& environment, const ClimateDb& climate, std::size_t link);

[[nodiscard]] std::vector<std::uint8_t> encode_climate(const ClimateDb& db);
[[nodiscard]] std::optional<ClimateDb> decode_climate(const std::vector<std::uint8_t>& bytes, std::string& error);
[[nodiscard]] std::string write_climate(const std::filesystem::path& path, const ClimateDb& db);
[[nodiscard]] std::optional<ClimateDb> read_climate(const std::filesystem::path& path, std::string& error);

}  // namespace aeternum::world

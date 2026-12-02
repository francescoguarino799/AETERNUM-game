#pragma once
// Static geographic environment of the provinces and of their land links
// (docs/environment.md): elevation, relief, the four terrain classes, physical
// land cover, reference climate class, border heights and rivers. Built once
// by `aeternum_import environment` from ETOPO 2022, Copernicus GLO-90, ESA
// WorldCover, Koppen-Geiger 2018, Natural Earth rivers and GRWL widths; the
// game only reads the file (no raster, no GIS library at run time).
//
// In the simulation only the march reads these data (sim/movement_environment.hpp).
// Every value carries a status, and a missing
// value is never a zero: the status says it is missing.

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace aeternum::world {

inline constexpr std::uint32_t kEnvironmentFormatVersion = 1;

// Provenance of a value (docs/environment.md, "Provenienza").
enum class DataStatus : std::uint8_t {
    Missing = 0,    // no usable data: the fields of the group are not meaningful
    Estimated = 1,  // an assumption, not a measurement (unused so far)
    Derived = 2,    // computed by a documented rule or from a cell next to the province
    Measured = 3,   // statistics of the source values inside the province or on the border
};
[[nodiscard]] const char* to_string(DataStatus s);

// Index of a source in EnvironmentDb::sources; kNoSource when none.
inline constexpr std::uint8_t kNoSource = 0xFF;

struct SourceRecord {
    std::string id;       // e.g. "etopo_2022_30s"
    std::string version;  // e.g. "ETOPO 2022 v1, 30 arc-second surface"
    std::string licence;  // e.g. "CC0-1.0"
    std::string identity; // SHA-256 of the file, or of the sorted list of tile hashes
    bool present = false; // false: the source was not available to this import
};

// Shares in thousandths of the province area (area-weighted cells).
struct ElevationStats {
    DataStatus status = DataStatus::Missing;
    std::uint8_t source = kNoSource;
    std::uint16_t coverage = 0;  // thousandths of the province's cells with a valid value
    std::uint32_t cells = 0;     // 30" cells whose centre is inside the province
    std::int16_t mean = 0, min = 0, max = 0;
    std::int16_t p10 = 0, p25 = 0, p50 = 0, p75 = 0, p90 = 0;  // metres
    // Area in elevation bands (thousandths): <200, 200-500, 500-1000, 1000-1500,
    // 1500-2500, 2500-3500, 3500-4500, >=4500 m (Meybeck 2001 and Kapos 2000 limits).
    std::array<std::uint16_t, 8> bands{};
    std::uint16_t relief_mean = 0;  // mean elevation range within 7 km (m)
    std::uint16_t slope_mean = 0;   // mean slope, hundredths of a degree
};
inline constexpr std::array<int, 7> kElevationBandLimits{200, 500, 1000, 1500, 2500, 3500, 4500};

enum TerrainClass : std::uint8_t { kPlain = 0, kHill = 1, kPlateau = 2, kMountain = 3, kUnclassified = 4 };
struct TerrainShares {
    DataStatus status = DataStatus::Missing;
    std::uint8_t source = kNoSource;
    std::array<std::uint16_t, 5> share{};  // thousandths by TerrainClass, summing to 1000 when present
};

// ESA WorldCover 2021: only the approved physical classes (modern data, 2021).
struct SurfaceShares {
    DataStatus status = DataStatus::Missing;
    std::uint8_t source = kNoSource;
    std::uint16_t coverage = 0;  // thousandths of the province area with a WorldCover value
    // Thousandths of the covered area: snow and ice (70), bare or sparse
    // vegetation (60, rock and desert), permanent water (80), wetland (90 and 95).
    std::uint16_t snow_ice = 0, bare = 0, water = 0, wetland = 0;
};

// Koppen-Geiger 1980-2016 (Beck et al. 2018): the modern reference climate.
struct ClimateClasses {
    DataStatus status = DataStatus::Missing;
    std::uint8_t source = kNoSource;
    std::uint16_t coverage = 0;          // thousandths of the province's cells with a class
    std::array<std::uint8_t, 3> kg{};    // class codes 1-30 (legend of Beck 2018), 0 = none
    std::array<std::uint16_t, 3> share{};  // thousandths of the classified area
    std::uint8_t classes_over_10 = 0;    // number of classes covering at least 10 %
    std::uint8_t confidence = 0;         // mean confidence of the map, percent
};

struct ProvinceEnvironment {
    std::string id;  // province id, in the order of WorldMap::provinces
    ElevationStats elevation;
    TerrainShares terrain;
    SurfaceShares surface;
    ClimateClasses climate;
    std::uint32_t note = 0;  // ProvinceNote flags: documented exceptions
};
enum ProvinceNote : std::uint32_t {
    kNoteNoCellInside = 1u << 0,  // smaller than a 30" cell: values from the cell under its label point
    kNoteIceSheet = 1u << 1,      // ice-sheet surface: terrain not classified (Antarctica)
    kNoteClimateNearby = 1u << 2, // climate class from a land cell within 3 km of the province
    kNoteIceSurface = 1u << 3,    // part of its area is permanent ice with no morphology to classify (Greenland)
};

struct BorderProfile {
    DataStatus status = DataStatus::Missing;
    std::uint8_t source = kNoSource;   // the source of the lowest point
    std::uint16_t samples = 0;         // points sampled along the shared border (~100 m apart, at most 65535)
    std::uint16_t fine_coverage = 0;   // thousandths of the samples with a GLO-90 value
    std::uint32_t length_m = 0;        // length of the shared border
    std::int16_t low = 0;              // lowest plausible passage (running median of 3 samples)
    std::int16_t median = 0, high = 0; // typical and highest point of the border
    std::int32_t low_lon_e6 = 0, low_lat_e6 = 0;  // where the lowest passage is (microdegrees)
    std::int16_t climb_a = 0, climb_b = 0;  // low - median elevation of province a / b
};

struct LinkRelief {
    DataStatus status = DataStatus::Missing;
    std::uint16_t mountain = 0, hill = 0;  // thousandths of the border in mountain / hill cells
    std::uint8_t low_class = kUnclassified; // terrain class of the cell of the lowest passage
    // The border runs through mountains and even its lowest passage is a
    // mountain cell: a range separates the two provinces (docs/environment.md).
    bool crosses_range = false;
};

struct RiverCrossing {
    DataStatus presence = DataStatus::Missing;  // Derived: river lines intersected; Missing: not evaluated
    std::uint8_t count = 0;            // rivers crossed (crossing) or 1 (along the border)
    std::uint16_t river = 0xFFFF;      // index in EnvironmentDb::rivers of the widest (or nearest) river
    std::uint16_t share = 0;           // along the border: thousandths of the border within 3 km of the river
    DataStatus width_status = DataStatus::Missing;  // Measured: GRWL width matched; Missing: none
    std::uint16_t width_m = 0;         // GRWL median width (only when width_status is Measured)
};

struct LinkEnvironment {
    std::uint16_t a = 0, b = 0;  // province indices, a < b
    BorderProfile border;
    LinkRelief relief;
    RiverCrossing crossing;  // rivers cut by the line between the two label points
    RiverCrossing along;     // a river following the shared border
};

struct RiverRecord {
    std::string name;            // Natural Earth name (may be empty)
    std::uint8_t scalerank = 0;  // Natural Earth cartographic rank: importance on maps, not a size
};

struct EnvironmentDb {
    std::uint64_t fingerprint = 0;        // inputs of the import (sources, world map, importer version)
    std::uint64_t world_fingerprint = 0;  // fingerprint of the world.aegeo it was built for
    std::vector<SourceRecord> sources;
    std::vector<ProvinceEnvironment> provinces;
    std::vector<LinkEnvironment> links;
    std::vector<RiverRecord> rivers;
};

// Writes atomically; returns an empty string on success, otherwise the error.
[[nodiscard]] std::string write_environment(const std::filesystem::path& path, const EnvironmentDb& db);
// Byte image of the file (what write_environment writes), for checksums and tests.
[[nodiscard]] std::vector<std::uint8_t> encode_environment(const EnvironmentDb& db);
// Rejects a wrong magic or version, a bad checksum, truncation, counts larger
// than the file, out-of-range indices and shares that do not add up.
[[nodiscard]] std::optional<EnvironmentDb> decode_environment(const std::vector<std::uint8_t>& bytes, std::string& error);
[[nodiscard]] std::optional<EnvironmentDb> read_environment(const std::filesystem::path& path, std::string& error);

}  // namespace aeternum::world

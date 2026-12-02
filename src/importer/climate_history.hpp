#pragma once
// The bridge from ModE-RA to the provinces (E3.4, docs/environment.md): checks of the
// download, the tie to CHELSA over the common period 1991-2008, the transfer from a grid
// of 1.8 degrees to the provinces. Writes climate_history.aehist; never touches the modern data.

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "importer/climate.hpp"
#include "world/climate.hpp"
#include "world/climate_history.hpp"
#include "world/environment.hpp"
#include "world/world_map.hpp"

namespace aeternum::importer {

struct ModeRaFile {
    const char* name;
    const char* variable;  // in the NetCDF file
    const char* units;
};
// Ensemble mean and spread of ModE-RA, and the spread of ModE-Sim, its prior.
inline constexpr std::array<ModeRaFile, 6> kModeRaFiles{{
    {"ModE-RA_ensmean_temp2_anom_wrt_1901-2000_1421-2008_mon.nc", "temp2", "K"},
    {"ModE-RA_ensmean_totprec_anom_wrt_1901-2000_1421-2008_mon.nc", "totprec", "kg m-2 s-1"},
    {"ModE-RA_ensstd_temp2_anom_wrt_1901-2000_1421-2008_mon.nc", "temp2", "K"},
    {"ModE-RA_ensstd_totprec_anom_wrt_1901-2000_1421-2008_mon.nc", "totprec", "kg m-2 s-1"},
    {"ModE-Sim_ensstd_temp2_anom_wrt_1901-2000_1421-2008_mon.nc", "temp2", "K"},
    {"ModE-Sim_ensstd_totprec_anom_wrt_1901-2000_1421-2008_mon.nc", "totprec", "kg m-2 s-1"},
}};
inline constexpr int kModeRaFirstYear = 1421, kModeRaLastYear = 2008;

[[nodiscard]] std::filesystem::path modera_dir(const std::filesystem::path& root);        // data/geo/raw/environment/modera
[[nodiscard]] std::filesystem::path modera_lock_path(const std::filesystem::path& root);  // data/geo/modera.lock
[[nodiscard]] std::filesystem::path climate_history_output(const std::filesystem::path& root);  // data/geo/build/climate_history.aehist
[[nodiscard]] std::filesystem::path climate_history_report(const std::filesystem::path& root);

// Grid of a file: longitudes and latitudes as stored; values by [latitude][longitude].
struct SourceGrid {
    std::vector<double> lon, lat;
    [[nodiscard]] std::size_t cells() const { return lon.size() * lat.size(); }
};

// aeternum_import verify-modera: every file, SHA-256 (against the lock when there is one),
// grid, units, calendar month by month, finite values, and the anomalies average to
// nothing over 1901-2000, which proves the reference the files declare.
struct ModeRaCheck {
    bool complete = false;
    std::vector<std::string> problems;
    std::string report;
    std::uint64_t bytes = 0;
    std::vector<std::pair<std::string, std::string>> hashes;
    double baseline_temperature_c = 0, baseline_rain_mm = 0;  // cell means of 1901-2000 by calendar month: 99% are within this
};
[[nodiscard]] ModeRaCheck verify_modera(const std::filesystem::path& dir, const std::filesystem::path& lock);

// Settings of the bridge: the "history" section of data/geo/climate_model.json.
struct HistorySettings {
    double rain_floor_mm = 10.0;      // of the monthly reference: rain below it does not set the scale of a ratio
    double rain_factor_max = 5.0;
    double high_support_below = 0.68, no_reduction_from = 0.99;
};
[[nodiscard]] std::optional<HistorySettings> load_history_settings(const std::filesystem::path& file, std::string& error);

// How much of a province falls on each cell of the source grid, by bilinear shares of
// its 2' cells: the anomaly is a smooth field, a province takes it where it lies. `blocks`:
// each 2' cell on its nearest source cell instead, kept only to measure the difference.
struct SourceWeight {
    std::uint32_t cell = 0;
    std::uint16_t province = 0;
    float weight = 0;  // shares of the province, adding up to 1
};
[[nodiscard]] std::vector<SourceWeight> source_weights(const std::vector<ClimateWeight>& province_cells, const ClimateGrid& grid, const SourceGrid& source, std::size_t provinces, bool blocks);

// One month of a source cell into the anomalies against CHELSA 1991-2020. All in one
// place so that the formulas are the ones the tests see.
struct CellBridge {
    double temperature_shift = 0;  // mean of the anomaly 1991-2008 (K) minus the CHELSA 2009-2020 effect, removed
    double rain_shift = 0;         // mean of the anomaly 1991-2008, mm per month
    double rain_scale = 1;         // CHELSA 1991-2008 over the floor, mm per month: the denominator
    double rain_level = 1;         // CHELSA 1991-2008 / 1991-2020
};
[[nodiscard]] double bridged_temperature(double anomaly_k, const CellBridge& b);
[[nodiscard]] double bridged_rain_factor(double anomaly_mm, const CellBridge& b, double factor_max);

struct RegionFit {
    std::string region;
    std::size_t cell_months = 0;
    double temperature_correlation = 0, temperature_rmse = 0;
    double rain_correlation = 0;
    double additive_rmse = 0, multiplicative_rmse = 0;  // mm per month against CHELSA, per cell-month
    std::size_t additive_negative = 0;                  // cell-months below zero if added
};

// The transfer to a province over 1991-2008, against CHELSA in that province. "Perfect":
// the anomaly of the coarse cells is CHELSA's own, so only the transfer itself can be wrong.
struct TransferFit {
    std::string label;
    std::size_t province_months = 0;
    double added_rmse = 0, multiplied_rmse = 0;                  // mm per month, with the ModE-RA anomaly
    double perfect_added_rmse = 0, perfect_multiplied_rmse = 0;  // with the CHELSA anomaly of the same cells
    std::size_t added_negative = 0;                              // province-months below zero before clipping, ModE-RA
    double temperature_rmse = 0, temperature_correlation = 0;    // ModE-RA anomaly against CHELSA's in the province
};

struct EraQuality {
    std::string label;
    double temperature_spread_c = 0, temperature_remaining = 0, rain_remaining = 0;
    double share_high = 0, share_model = 0;
};
struct RegionEra {
    std::string region;
    std::vector<EraQuality> eras;
};
struct HistoricEvent {
    std::string name;
    double temperature_c = 0, rain_factor = 1, spread_c = 0, remaining = 1;
};

struct HistoryBuild {
    bool written = false;
    std::vector<std::string> problems;
    std::string report;
    world::ClimateHistory history;
    std::vector<RegionFit> fits;
    std::vector<TransferFit> transfers;
    double spread_before_1851 = 0, spread_after_1851 = 0;     // mean ensemble spread, 1841-1850 and 1851-1860, K
    std::vector<RegionEra> quality;
    std::vector<HistoricEvent> events;
    double temperature_shift_mean = 0, level_shift_mean = 0;  // land, K: mean anomaly 1991-2008; CHELSA 1991-2008 minus 1991-2020
    double junction_1850 = 0, junction_typical = 0;           // land, absolute change of 20-year means across 1850/51, and typical across other years
    double link_p99_bilinear = 0, link_p99_blocks = 0;        // adjacent provinces: largest temperature anomaly difference, July 1816
    std::uint64_t rain_clamped = 0, rain_months = 0, spread_saturated = 0;
};

// `climate` is the database the anomalies refer to; it is read, never written.
[[nodiscard]] HistoryBuild build_climate_history(const world::WorldMap& map, const world::EnvironmentDb& environment, const world::ClimateDb& climate, const std::filesystem::path& modera, const std::filesystem::path& chelsa,
                                                 const ClimateGrid& grid, const HistorySettings& settings, const std::string& source_identity);

}  // namespace aeternum::importer

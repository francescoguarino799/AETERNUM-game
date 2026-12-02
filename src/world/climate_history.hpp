#pragma once
// Historical monthly anomalies of the provinces (E3.4, docs/environment.md), kept apart
// from the modern climatology in climate_history.aehist. They are differences from the
// CHELSA 1991-2020 values of climate.aeclim, from the ModE-RA paleo-reanalysis, and never
// absolute values: temperature = reference + temperature_c, rain = reference x rain_factor,
// for the province and alike for its terrain groups and elevation bins. Each is a large-scale
// signal on a grid of about 1.8 degrees: a province takes its region's anomaly, no local one.
// In the simulation only the march reads it, in the Constrained mode (sim/movement_environment.hpp).

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "world/climate.hpp"
#include "world/environment.hpp"
#include "world/seasonal_climate.hpp"

namespace aeternum::world {

inline constexpr std::uint32_t kClimateHistoryFormatVersion = 2;
inline constexpr std::int16_t kNoHistoryValue = -32768;
inline constexpr std::uint8_t kNoHistoryRatio = 255;

// One province in one month. Eight bytes: the file holds 7056 months of 2934 provinces.
struct HistoryMonth {
    std::int16_t temperature = kNoHistoryValue;  // hundredths of a degree C, from CHELSA 1991-2020
    std::int16_t rain = kNoHistoryValue;         // factor on CHELSA 1991-2020, thousandths
    std::uint8_t temperature_spread = 0;         // ensemble standard deviation, twentieths of a degree C
    std::uint8_t rain_spread = 0;                // ensemble standard deviation over the reference rain, hundredths
    std::uint8_t temperature_remaining = kNoHistoryRatio;  // ModE-RA spread / ModE-Sim spread, hundredths; 100 no information added
    std::uint8_t rain_remaining = kNoHistoryRatio;
};

// A reading of the spread left by the assimilation, not a probability of error. The authors
// give no classes: where they end is a documented convention (docs/environment.md).
enum class HistorySupport : std::uint8_t {
    Missing = 0,
    ModelDominated = 1,  // no reduction of the spread to be seen: essentially the model
    Mixed = 2,
    RelativelyHigh = 3,  // a clear reduction of the spread
};
[[nodiscard]] const char* to_string(HistorySupport s);

// The network the reanalysis was built on (Valler et al. 2024).
enum class HistoryEra : std::uint8_t {
    ProxyAndDocumentary = 0,  // 1421-1657: no instruments
    EarlyInstrumental = 1,    // 1658-1850: first series, model set 1420-3
    Instrumental = 2,         // 1851-2008: model set 1850-1
};
[[nodiscard]] HistoryEra history_era(int year);
// The authors warn of a trend in the rain of the 19th century in arid regions and tropical oceans.
[[nodiscard]] bool rain_trend_warning(int year);

struct HistoryProvince {
    std::string id;
    std::uint16_t source_cells = 0;  // cells of the source grid that reach this province
};

struct ClimateHistory {
    std::uint64_t fingerprint = 0;
    std::uint64_t climate_fingerprint = 0;  // of the climate.aeclim the anomalies are relative to
    std::vector<SourceRecord> sources;
    std::string baseline;      // how it was tied to the reference
    std::string resolution;    // of the source
    std::string citation;
    int first_year = 0, last_year = 0;
    double high_support_below = 0.68, no_reduction_from = 0.99;  // of the remaining spread
    std::vector<HistoryProvince> provinces;
    std::vector<HistoryMonth> months;  // provinces x months, in order
    [[nodiscard]] std::size_t month_count() const { return static_cast<std::size_t>(last_year - first_year + 1) * 12; }
    // month 1-12. Null outside the period or for an unknown province.
    [[nodiscard]] const HistoryMonth* at(std::size_t province, int year, int month) const;
    [[nodiscard]] HistorySupport temperature_support(const HistoryMonth& m) const;
    [[nodiscard]] HistorySupport rain_support(const HistoryMonth& m) const;
};

// The anomaly of a year for the seasonal model: only the months and variables with at least
// `least` support. The others stay without one, and the modern reference applies to them.
// The default is the Constrained mode; the file keeps every value whichever mode reads it.
inline constexpr HistorySupport kConstrainedMode = HistorySupport::RelativelyHigh;
[[nodiscard]] ClimateAnomaly year_anomaly(const ClimateHistory& history, std::size_t province, int year, HistorySupport least = kConstrainedMode);

[[nodiscard]] std::string write_climate_history(const std::filesystem::path& path, const ClimateHistory& history);
[[nodiscard]] std::optional<ClimateHistory> decode_climate_history(const std::vector<std::uint8_t>& bytes, std::string& error);
[[nodiscard]] std::optional<ClimateHistory> read_climate_history(const std::filesystem::path& path, std::string& error);

}  // namespace aeternum::world

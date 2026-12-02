#pragma once
// Not used by the import since the climatology moved to CHELSA V2.1 (docs/environment.md).
// GRIB reader for the ERA5-Land climatology (docs/environment.md): one message
// at a time, so a file of hundreds of fields is never held in memory. Reads what
// the Copernicus Climate Data Store delivers for ERA5-Land: GRIB edition 1 or 2,
// regular latitude-longitude grid, simple packing, with or without a bitmap.
// Anything else is refused with the reason. Everything is checked against the
// bytes in the file: a truncated or damaged message is an error, not a crash.

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

namespace aeternum::geodata {

struct GribField {
    int edition = 0;
    // Edition 1: table and parameter number; edition 2: discipline, category and number.
    int table_or_discipline = 0, parameter = 0, category = 0;
    int year = 0, month = 0, day = 0, hour = 0;
    int ni = 0, nj = 0;
    double first_lat = 0, first_lon = 0, step_lat = 0, step_lon = 0;  // step_lat is negative when rows go south
    std::vector<float> values;  // row by row from the first point; missing points hold kGribMissing
    // ECMWF parameter number when the message says it (edition 1), else from the WMO codes.
    [[nodiscard]] bool is_2m_temperature() const;
    [[nodiscard]] bool is_total_precipitation() const;
};
inline constexpr float kGribMissing = -1.0e30f;

class GribReader {
public:
    static std::optional<GribReader> open(const std::filesystem::path& file, std::string& error);
    // The next message; nullopt at the end of the file (`error` empty) or on damage (`error` set).
    [[nodiscard]] std::optional<GribField> next(std::string& error);

private:
    std::string name_;
    std::ifstream in_;
    std::uint64_t size_ = 0, at_ = 0;
};

}  // namespace aeternum::geodata

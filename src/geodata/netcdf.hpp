#pragma once
// Reader of classic NetCDF files (CDF-1 and CDF-2), enough for the ModE-RA statistics
// (docs/environment.md): dimensions, attributes, one-dimensional coordinates and whole
// records of a variable. No library: HDF5-based NetCDF-4 files are refused with the reason.

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace aeternum::geodata {

class NetCdf {
public:
    struct Variable {
        std::string name;
        std::vector<std::string> dimensions;
        int type = 0;  // NetCDF external type: 5 float, 6 double
        std::uint64_t record_bytes = 0, begin = 0;
        bool is_record = false;
        std::map<std::string, std::string> text;  // character attributes
    };

    [[nodiscard]] static std::optional<NetCdf> open(const std::filesystem::path& path, std::string& error);

    [[nodiscard]] std::uint64_t records() const { return records_; }
    [[nodiscard]] std::uint64_t dimension(const std::string& name) const;  // 0 when absent
    [[nodiscard]] const Variable* variable(const std::string& name) const;
    [[nodiscard]] const std::map<std::string, std::string>& global_text() const { return global_; }
    // All the values of a variable that is not a record variable, or of a one-dimensional record variable.
    [[nodiscard]] std::optional<std::vector<double>> read_all(const std::string& name, std::string& error);
    // One record of a float variable: rows x columns values, in file order.
    [[nodiscard]] bool read_record(const std::string& name, std::uint64_t record, std::vector<float>& out, std::string& error);

private:
    NetCdf() = default;
    std::ifstream in_;
    std::uint64_t records_ = 0, record_size_ = 0, file_size_ = 0;
    std::map<std::string, std::uint64_t> dimensions_;
    std::vector<Variable> variables_;
    std::map<std::string, std::string> global_;
    std::filesystem::path path_;
    std::vector<char> buffer_;
};

}  // namespace aeternum::geodata

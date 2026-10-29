#pragma once
// Small helpers shared by the tests.

#include <filesystem>
#include <fstream>
#include <string>

#include "geo/types.hpp"

namespace aeternum::test {

inline geo::Polygon square(double lon, double lat, double size) {
    geo::Polygon p;
    p.outer = {{lon, lat}, {lon + size, lat}, {lon + size, lat + size}, {lon, lat + size}};
    return p;
}

inline geo::Polygon square_with_hole(double lon, double lat, double size, double hole) {
    geo::Polygon p = square(lon, lat, size);
    const double inset = (size - hole) / 2.0;
    // Hole stored clockwise.
    p.holes.push_back({{lon + inset, lat + inset},
                       {lon + inset, lat + inset + hole},
                       {lon + inset + hole, lat + inset + hole},
                       {lon + inset + hole, lat + inset}});
    return p;
}

inline std::filesystem::path temp_dir(const std::string& name) {
    const auto dir = std::filesystem::temp_directory_path() / ("aeternum_tests_" + name);
    std::filesystem::create_directories(dir);
    return dir;
}

inline void write_file(const std::filesystem::path& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
}

inline std::filesystem::path source_dir() { return std::filesystem::path(AETERNUM_SOURCE_DIR); }

}  // namespace aeternum::test

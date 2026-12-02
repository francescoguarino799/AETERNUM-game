#pragma once
// GeoTIFF reader for the environment import (docs/environment.md): the
// elevation, climate and land-cover rasters (ETOPO 2022, Copernicus GLO-90,
// Koppen-Geiger, ESA WorldCover). Unlike read_tiff (raster.hpp), it reads
// compressed, tiled, 32-bit and multi-resolution files, and it reads them by
// windows: a 1.6 GB global grid is never held in memory.
//
// Supported: classic and BigTIFF, little-endian; one sample per pixel; 8-bit unsigned,
// 16-bit signed or unsigned, 32-bit float; tiles or strips; no compression,
// DEFLATE (8, 32946) or PackBits (32773); predictor 1, 2 (integers) or 3
// (floating point); every IFD of the chain (internal overviews). The
// georeferencing is ModelPixelScale + ModelTiepoint of the first IFD; an
// overview shares its extent. Anything else is refused with the reason.
//
// A file may be a prefix of a larger one (a Cloud Optimized GeoTIFF downloaded
// only up to the overview the import uses): reading a block that lies past the
// end is an error naming the block, not a crash.

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace aeternum::geodata {

struct GeoTiffLevel {
    int width = 0, height = 0;
    int bits = 0;            // 8, 16 or 32
    int sample_format = 1;   // 1 unsigned, 2 signed, 3 float
    int compression = 1;
    int predictor = 1;
    int block_width = 0, block_height = 0;  // tile size, or width x rows per strip
    bool tiled = false;
    std::vector<std::uint64_t> offsets, byte_counts;
    // Byte just past the last block of this level (to download a prefix that holds it).
    [[nodiscard]] std::uint64_t data_end() const;
};

class GeoTiff {
public:
    // Reads the header and every IFD; nullopt with `error` on anything unsupported.
    static std::optional<GeoTiff> open(const std::filesystem::path& file, std::string& error);

    [[nodiscard]] const std::vector<GeoTiffLevel>& levels() const { return levels_; }
    [[nodiscard]] std::uint64_t file_size() const { return size_; }
    // Georeferencing of level 0: west and north edges of the image, pixel size in degrees.
    [[nodiscard]] double west() const { return west_; }
    [[nodiscard]] double north() const { return north_; }
    [[nodiscard]] double pixel_x(int level = 0) const;
    [[nodiscard]] double pixel_y(int level = 0) const;
    [[nodiscard]] std::optional<double> nodata() const { return nodata_; }
    // The GDAL metadata of level 0 (TIFF tag 42112): XML text, empty when absent.
    [[nodiscard]] const std::string& metadata() const { return metadata_; }

    // Rows [row, row + count) of a level, row-major, as float (exact for the
    // supported 8- and 16-bit types). nullopt with `error` on a damaged or
    // missing block.
    [[nodiscard]] std::optional<std::vector<float>> read_rows(int level, int row, int count, std::string& error);

private:
    std::filesystem::path path_;
    std::uint64_t size_ = 0;
    std::vector<GeoTiffLevel> levels_;
    double west_ = 0, north_ = 0, scale_x_ = 0, scale_y_ = 0;
    std::optional<double> nodata_;
    std::string metadata_;
    std::ifstream in_;
    // Decoded blocks of the last block row read, per level (rows are read in order).
    std::map<std::pair<int, std::size_t>, std::vector<float>> cache_;
    int cache_level_ = -1, cache_block_row_ = -1;

    bool decode_block(int level, std::size_t index, std::vector<float>& out, std::string& error);
};

// Inflates a zlib stream into exactly `out.size()` bytes (stb's decoder; no new
// dependency). False when the stream is damaged or does not fill `out`.
[[nodiscard]] bool inflate_zlib(const std::uint8_t* data, std::size_t size, std::vector<std::uint8_t>& out);

}  // namespace aeternum::geodata

#pragma once
// Natural Earth rasters for the physical map (docs/cartography.md): a reader for
// the baseline TIFF files Natural Earth distributes, a box filter that brings
// them to a texture size, and the small image format the game loads. No GL.
//
// The rasters are pictures made by Natural Earth from real data (shaded relief
// from SRTM Plus elevations, ocean bottom from bathymetry): the game uses them
// as shading. It reads no elevation or depth as numbers.

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace aeternum::geodata {

struct Raster {
    int width = 0, height = 0, channels = 0;  // channels 1 (grey), 3 (RGB) or 4 (RGBA)
    std::vector<std::uint8_t> pixels;         // row by row from the top, channels interleaved
    [[nodiscard]] std::uint8_t at(int x, int y, int c) const {
        return pixels[(static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)) * static_cast<std::size_t>(channels) +
                      static_cast<std::size_t>(c)];
    }
};

// Baseline TIFF: uncompressed, 8 bits per sample, 1 or 3 samples per pixel,
// interleaved, in strips; either byte order. Anything else is refused with the reason.
[[nodiscard]] std::optional<Raster> read_tiff(const std::vector<std::uint8_t>& bytes, std::string& error);
[[nodiscard]] std::optional<Raster> read_tiff_file(const std::filesystem::path& file, std::string& error);

// Mean of the source pixels under each target pixel (box filter; the target is
// at most as large as the source).
[[nodiscard]] Raster downsample(const Raster& source, int width, int height);

// Georeferencing of a world file (.tfw): pixel size and centre of the top-left pixel.
struct WorldFile {
    double pixel_x = 0, pixel_y = 0, left = 0, top = 0;  // pixel_y is negative (rows go south)
};
[[nodiscard]] std::optional<WorldFile> read_world_file(const std::filesystem::path& file, std::string& error);
// True when a raster of this size, so georeferenced, covers -180..180 x -90..90.
[[nodiscard]] bool covers_the_world(const WorldFile& wf, int width, int height);

// The game's image file: magic "AETIMG01", width, height, channels (little
// endian 32 bit), then the pixels. Written by `aeternum_import terrain`.
[[nodiscard]] std::vector<std::uint8_t> encode_image(const Raster& raster);
[[nodiscard]] std::optional<Raster> decode_image(const std::vector<std::uint8_t>& bytes, std::string& error);
bool write_image_file(const std::filesystem::path& file, const Raster& raster, std::string& error);
[[nodiscard]] std::optional<Raster> read_image_file(const std::filesystem::path& file, std::string& error);

// Water in the Natural Earth II raster: one flat near-white tint.
[[nodiscard]] bool is_water_colour(std::uint8_t r, std::uint8_t g, std::uint8_t b);
// Distance of every water pixel from the nearest land pixel, in pixels (at most
// 255; land is 0), wrapping east-west. `water` holds 1 for water, 0 for land.
[[nodiscard]] std::vector<std::uint8_t> coast_distance(const std::vector<std::uint8_t>& water, int width, int height);

// The physical map's two images, from the three Natural Earth rasters:
//   land.aetimg   RGBA: Natural Earth II colours (vegetation and dry lands as the
//                 raster shows them), alpha = grey shaded relief (SR_50M)
//   sea.aetimg    RGB: R = brightness of the ocean bottom raster (OB_50M: shading of
//                 the ocean basins; shelves and enclosed seas are one flat tint
//                 there, so it is not a depth), G = distance from the coast in
//                 pixels (a geometric fact used for a stylised coastal band, not
//                 bathymetry), B = 255 where the colour raster shows water
struct TerrainSources {
    std::filesystem::path relief, land_colour, ocean_bottom;  // .tif, each with its .tfw next to it
};
[[nodiscard]] TerrainSources default_terrain_sources(const std::filesystem::path& raw_dir);
[[nodiscard]] std::filesystem::path terrain_dir(const std::filesystem::path& root);
struct TerrainBuild {
    bool ok = false;
    std::string error;
    int width = 0, height = 0;
};
TerrainBuild build_terrain(const TerrainSources& sources, const std::filesystem::path& out_dir, int width);

}  // namespace aeternum::geodata

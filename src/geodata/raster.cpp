#include "geodata/raster.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <map>

namespace aeternum::geodata {

namespace {

constexpr char kMagic[8] = {'A', 'E', 'T', 'I', 'M', 'G', '0', '1'};

std::optional<std::vector<std::uint8_t>> read_bytes(const std::filesystem::path& file, std::string& error) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        error = "cannot open " + file.generic_string();
        return std::nullopt;
    }
    in.seekg(0, std::ios::end);
    const std::streamoff size = in.tellg();
    in.seekg(0, std::ios::beg);
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(std::max<std::streamoff>(size, 0)));
    if (!bytes.empty()) in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!in) {
        error = "cannot read " + file.generic_string();
        return std::nullopt;
    }
    return bytes;
}

// One IFD entry: its type, count and where its values are (inline or at an offset).
struct Entry {
    std::uint16_t type = 0;
    std::uint32_t count = 0;
    std::size_t at = 0;  // byte position of the first value
};

}  // namespace

std::optional<Raster> read_tiff(const std::vector<std::uint8_t>& b, std::string& error) {
    auto fail = [&](const std::string& why) -> std::optional<Raster> {
        error = "TIFF: " + why;
        return std::nullopt;
    };
    if (b.size() < 8) return fail("file too short");
    const bool le = b[0] == 'I' && b[1] == 'I';
    if (!le && !(b[0] == 'M' && b[1] == 'M')) return fail("not a TIFF file");
    auto u16 = [&](std::size_t o) -> std::uint32_t {
        return le ? static_cast<std::uint32_t>(b[o] | (b[o + 1] << 8)) : static_cast<std::uint32_t>((b[o] << 8) | b[o + 1]);
    };
    auto u32 = [&](std::size_t o) -> std::uint32_t {
        return le ? (static_cast<std::uint32_t>(b[o]) | (static_cast<std::uint32_t>(b[o + 1]) << 8) | (static_cast<std::uint32_t>(b[o + 2]) << 16) |
                     (static_cast<std::uint32_t>(b[o + 3]) << 24))
                  : ((static_cast<std::uint32_t>(b[o]) << 24) | (static_cast<std::uint32_t>(b[o + 1]) << 16) | (static_cast<std::uint32_t>(b[o + 2]) << 8) |
                     static_cast<std::uint32_t>(b[o + 3]));
    };
    if (u16(2) != 42) return fail("not a classic TIFF (BigTIFF is not read)");
    const std::size_t ifd = u32(4);
    if (ifd + 2 > b.size()) return fail("directory outside the file");
    const std::uint32_t n = u16(ifd);
    if (ifd + 2 + static_cast<std::size_t>(n) * 12 > b.size()) return fail("directory truncated");
    std::map<std::uint32_t, Entry> tags;
    for (std::uint32_t i = 0; i < n; ++i) {
        const std::size_t e = ifd + 2 + static_cast<std::size_t>(i) * 12;
        Entry entry{static_cast<std::uint16_t>(u16(e + 2)), u32(e + 4), e + 8};
        const std::size_t unit = entry.type == 3 ? 2 : (entry.type == 4 ? 4 : 1);
        if (static_cast<std::size_t>(entry.count) * unit > 4) entry.at = u32(e + 8);
        tags[u16(e)] = entry;
    }
    // The i-th value of a SHORT or LONG tag, checked against the file.
    auto value = [&](std::uint32_t tag, std::uint32_t i, std::uint32_t fallback) -> std::optional<std::uint32_t> {
        const auto it = tags.find(tag);
        if (it == tags.end()) return fallback;
        const Entry& e = it->second;
        if (i >= e.count) return std::nullopt;
        const std::size_t unit = e.type == 3 ? 2 : 4;
        if (e.type != 3 && e.type != 4) return std::nullopt;
        const std::size_t o = e.at + static_cast<std::size_t>(i) * unit;
        if (o + unit > b.size()) return std::nullopt;
        return unit == 2 ? u16(o) : u32(o);
    };
    const auto width = value(256, 0, 0), height = value(257, 0, 0), compression = value(259, 0, 1), samples = value(277, 0, 1),
               planar = value(284, 0, 1), rows_per_strip = value(278, 0, 0xFFFFFFFFu);
    if (!width || !height || *width == 0 || *height == 0) return fail("no image size");
    if (*width > 65536 || *height > 65536) return fail("image too large");
    if (!compression || *compression != 1) return fail("compressed images are not read (compression " + std::to_string(compression.value_or(0)) + ")");
    if (!samples || (*samples != 1 && *samples != 3)) return fail("only 1 or 3 samples per pixel are read");
    if (!planar || *planar != 1) return fail("only interleaved samples are read");
    for (std::uint32_t s = 0; s < *samples; ++s) {
        const auto bits = value(258, s, 1);
        if (!bits || *bits != 8) return fail("only 8 bits per sample are read");
    }
    if (tags.count(273) == 0 || tags.count(279) == 0) return fail("no strips (tiled images are not read)");
    if (!rows_per_strip || *rows_per_strip == 0) return fail("bad rows per strip");
    Raster out;
    out.width = static_cast<int>(*width);
    out.height = static_cast<int>(*height);
    out.channels = static_cast<int>(*samples);
    const std::size_t row_bytes = static_cast<std::size_t>(*width) * *samples;
    out.pixels.assign(row_bytes * *height, 0);
    const std::uint32_t strips = tags[273].count;
    const std::size_t rows_each = std::min<std::size_t>(*rows_per_strip, *height);
    if (static_cast<std::size_t>(strips) * rows_each < *height) return fail("strips do not cover the image");
    std::size_t row = 0;
    for (std::uint32_t s = 0; s < strips && row < *height; ++s) {
        const auto offset = value(273, s, 0), count = value(279, s, 0);
        if (!offset || !count) return fail("bad strip table");
        const std::size_t rows = std::min<std::size_t>(rows_each, *height - row);
        const std::size_t need = rows * row_bytes;
        if (*count < need || static_cast<std::size_t>(*offset) + need > b.size()) return fail("strip " + std::to_string(s) + " outside the file");
        std::memcpy(out.pixels.data() + row * row_bytes, b.data() + *offset, need);
        row += rows;
    }
    return out;
}

std::optional<Raster> read_tiff_file(const std::filesystem::path& file, std::string& error) {
    const auto bytes = read_bytes(file, error);
    if (!bytes) return std::nullopt;
    auto r = read_tiff(*bytes, error);
    if (!r) error = file.filename().generic_string() + ": " + error;
    return r;
}

Raster downsample(const Raster& src, int width, int height) {
    Raster out;
    out.width = std::clamp(width, 1, std::max(1, src.width));
    out.height = std::clamp(height, 1, std::max(1, src.height));
    out.channels = src.channels;
    out.pixels.assign(static_cast<std::size_t>(out.width) * static_cast<std::size_t>(out.height) * static_cast<std::size_t>(out.channels), 0);
    if (src.pixels.empty()) return out;
    std::vector<std::uint64_t> sum(static_cast<std::size_t>(out.channels));
    for (int y = 0; y < out.height; ++y) {
        const int y0 = static_cast<int>(static_cast<std::int64_t>(y) * src.height / out.height);
        const int y1 = std::max(y0 + 1, static_cast<int>(static_cast<std::int64_t>(y + 1) * src.height / out.height));
        for (int x = 0; x < out.width; ++x) {
            const int x0 = static_cast<int>(static_cast<std::int64_t>(x) * src.width / out.width);
            const int x1 = std::max(x0 + 1, static_cast<int>(static_cast<std::int64_t>(x + 1) * src.width / out.width));
            std::fill(sum.begin(), sum.end(), 0);
            for (int sy = y0; sy < y1; ++sy)
                for (int sx = x0; sx < x1; ++sx)
                    for (int c = 0; c < out.channels; ++c) sum[static_cast<std::size_t>(c)] += src.at(sx, sy, c);
            const auto area = static_cast<std::uint64_t>(y1 - y0) * static_cast<std::uint64_t>(x1 - x0);
            for (int c = 0; c < out.channels; ++c)
                out.pixels[(static_cast<std::size_t>(y) * static_cast<std::size_t>(out.width) + static_cast<std::size_t>(x)) * static_cast<std::size_t>(out.channels) +
                           static_cast<std::size_t>(c)] = static_cast<std::uint8_t>((sum[static_cast<std::size_t>(c)] + area / 2) / area);
        }
    }
    return out;
}

std::optional<WorldFile> read_world_file(const std::filesystem::path& file, std::string& error) {
    std::ifstream in(file);
    if (!in) {
        error = "cannot open " + file.generic_string();
        return std::nullopt;
    }
    double v[6] = {};
    for (double& x : v)
        if (!(in >> x)) {
            error = file.filename().generic_string() + ": a world file has six numbers";
            return std::nullopt;
        }
    return WorldFile{v[0], v[3], v[4], v[5]};
}

bool covers_the_world(const WorldFile& wf, int width, int height) {
    // Edges = centre of the corner pixel minus half a pixel; a tenth of a pixel of tolerance.
    const double left = wf.left - wf.pixel_x / 2, top = wf.top - wf.pixel_y / 2;
    const double right = left + wf.pixel_x * width, bottom = top + wf.pixel_y * height;
    const double tol = std::abs(wf.pixel_x) * 0.1 + 1e-9;
    return wf.pixel_x > 0 && wf.pixel_y < 0 && std::abs(left + 180) < tol && std::abs(right - 180) < tol && std::abs(top - 90) < tol &&
           std::abs(bottom + 90) < tol;
}

std::vector<std::uint8_t> encode_image(const Raster& r) {
    std::vector<std::uint8_t> out(sizeof kMagic + 12);
    std::memcpy(out.data(), kMagic, sizeof kMagic);
    const std::uint32_t head[3] = {static_cast<std::uint32_t>(r.width), static_cast<std::uint32_t>(r.height), static_cast<std::uint32_t>(r.channels)};
    for (int k = 0; k < 3; ++k)
        for (int byte = 0; byte < 4; ++byte) out[sizeof kMagic + static_cast<std::size_t>(k * 4 + byte)] = static_cast<std::uint8_t>(head[k] >> (8 * byte));
    out.insert(out.end(), r.pixels.begin(), r.pixels.end());
    return out;
}

std::optional<Raster> decode_image(const std::vector<std::uint8_t>& b, std::string& error) {
    if (b.size() < sizeof kMagic + 12 || std::memcmp(b.data(), kMagic, sizeof kMagic) != 0) {
        error = "not an AETERNUM image";
        return std::nullopt;
    }
    std::uint32_t head[3] = {};
    for (int k = 0; k < 3; ++k)
        for (int byte = 0; byte < 4; ++byte) head[k] |= static_cast<std::uint32_t>(b[sizeof kMagic + static_cast<std::size_t>(k * 4 + byte)]) << (8 * byte);
    if (head[0] == 0 || head[1] == 0 || head[0] > 16384 || head[1] > 16384 || (head[2] != 1 && head[2] != 3 && head[2] != 4)) {
        error = "bad image size or channels";
        return std::nullopt;
    }
    const std::size_t need = static_cast<std::size_t>(head[0]) * head[1] * head[2];
    if (b.size() - (sizeof kMagic + 12) != need) {
        error = "image truncated or too long (" + std::to_string(b.size() - (sizeof kMagic + 12)) + " bytes of pixels, " + std::to_string(need) + " expected)";
        return std::nullopt;
    }
    Raster r{static_cast<int>(head[0]), static_cast<int>(head[1]), static_cast<int>(head[2]), {}};
    r.pixels.assign(b.begin() + static_cast<std::ptrdiff_t>(sizeof kMagic + 12), b.end());
    return r;
}

bool write_image_file(const std::filesystem::path& file, const Raster& raster, std::string& error) {
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(), ec);
    const std::filesystem::path tmp = file.string() + ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary);
        const std::vector<std::uint8_t> bytes = encode_image(raster);
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (!out) {
            error = "cannot write " + tmp.generic_string();
            return false;
        }
    }
    std::filesystem::rename(tmp, file, ec);
    if (ec) {
        error = "cannot rename " + tmp.generic_string() + ": " + ec.message();
        return false;
    }
    return true;
}

std::optional<Raster> read_image_file(const std::filesystem::path& file, std::string& error) {
    const auto bytes = read_bytes(file, error);
    if (!bytes) return std::nullopt;
    auto r = decode_image(*bytes, error);
    if (!r) error = file.filename().generic_string() + ": " + error;
    return r;
}

TerrainSources default_terrain_sources(const std::filesystem::path& raw_dir) {
    // The zip files of Natural Earth unpack to NAME/NAME.tif or NAME/NAME/NAME.tif.
    auto find = [&](const std::string& name) {
        const std::filesystem::path base = raw_dir / "raster" / name;
        const std::filesystem::path nested = base / name / (name + ".tif");
        return std::filesystem::exists(nested) ? nested : base / (name + ".tif");
    };
    return {find("SR_50M"), find("NE2_50M_SR"), find("OB_50M")};
}

bool is_water_colour(std::uint8_t r, std::uint8_t g, std::uint8_t b) { return r >= 249 && g >= 249 && b >= 249; }

std::vector<std::uint8_t> coast_distance(const std::vector<std::uint8_t>& water, int width, int height) {
    // Two-pass chamfer distance (3 straight, 4 diagonal), wrapping east-west like the map.
    const std::size_t count = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    constexpr int kFar = 1 << 20;
    std::vector<int> d(count, kFar);
    for (std::size_t i = 0; i < count && i < water.size(); ++i)
        if (!water[i]) d[i] = 0;
    auto idx = [&](int x, int y) { return static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>((x % width + width) % width); };
    auto relax = [&](std::size_t i, int x, int y, int cost) {
        if (y < 0 || y >= height) return;
        d[i] = std::min(d[i], d[idx(x, y)] + cost);
    };
    for (int pass = 0; pass < 2; ++pass) {  // twice: the wrap needs the other side's values
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x) {
                const std::size_t i = idx(x, y);
                relax(i, x - 1, y, 3);
                relax(i, x - 1, y - 1, 4);
                relax(i, x, y - 1, 3);
                relax(i, x + 1, y - 1, 4);
            }
        for (int y = height - 1; y >= 0; --y)
            for (int x = width - 1; x >= 0; --x) {
                const std::size_t i = idx(x, y);
                relax(i, x + 1, y, 3);
                relax(i, x + 1, y + 1, 4);
                relax(i, x, y + 1, 3);
                relax(i, x - 1, y + 1, 4);
            }
    }
    std::vector<std::uint8_t> out(count);
    for (std::size_t i = 0; i < count; ++i) out[i] = static_cast<std::uint8_t>(std::min(255, (d[i] + 1) / 3));
    return out;
}

std::filesystem::path terrain_dir(const std::filesystem::path& root) { return root / "data" / "geo" / "build" / "terrain"; }

TerrainBuild build_terrain(const TerrainSources& sources, const std::filesystem::path& out_dir, int width) {
    TerrainBuild out;
    const int height = width / 2;
    auto load = [&](const std::filesystem::path& tif, int channels) -> std::optional<Raster> {
        std::string error;
        auto r = read_tiff_file(tif, error);
        if (!r) {
            out.error = error;
            return std::nullopt;
        }
        if (r->channels != channels) {
            out.error = tif.filename().generic_string() + ": " + std::to_string(r->channels) + " channels, " + std::to_string(channels) + " expected";
            return std::nullopt;
        }
        std::filesystem::path tfw = tif;
        tfw.replace_extension(".tfw");
        const auto wf = read_world_file(tfw, error);
        if (!wf) {
            out.error = error;
            return std::nullopt;
        }
        if (!covers_the_world(*wf, r->width, r->height)) {
            out.error = tif.filename().generic_string() + ": the raster does not cover the whole world in geographic coordinates";
            return std::nullopt;
        }
        return downsample(*r, width, height);
    };
    const auto relief = load(sources.relief, 1);
    if (!relief) return out;
    const auto colour = load(sources.land_colour, 3);
    if (!colour) return out;
    const auto bottom = load(sources.ocean_bottom, 3);
    if (!bottom) return out;
    Raster land{width, height, 4, {}};
    Raster sea{width, height, 3, {}};
    const std::size_t count = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    land.pixels.resize(count * 4);
    sea.pixels.resize(count * 3);
    std::vector<std::uint8_t> water(count, 0);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            const std::size_t i = static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x);
            for (int c = 0; c < 3; ++c) land.pixels[i * 4 + static_cast<std::size_t>(c)] = colour->at(x, y, c);
            land.pixels[i * 4 + 3] = relief->at(x, y, 0);
            water[i] = is_water_colour(colour->at(x, y, 0), colour->at(x, y, 1), colour->at(x, y, 2)) ? 1 : 0;
            // Rec. 601 luma of the ocean bottom colours.
            sea.pixels[i * 3] = static_cast<std::uint8_t>((299 * bottom->at(x, y, 0) + 587 * bottom->at(x, y, 1) + 114 * bottom->at(x, y, 2) + 500) / 1000);
            sea.pixels[i * 3 + 2] = water[i] ? 255 : 0;
        }
    const std::vector<std::uint8_t> distance = coast_distance(water, width, height);
    for (std::size_t i = 0; i < count; ++i) sea.pixels[i * 3 + 1] = distance[i];
    std::string error;
    if (!write_image_file(out_dir / "land.aetimg", land, error) || !write_image_file(out_dir / "sea.aetimg", sea, error)) {
        out.error = error;
        return out;
    }
    out.ok = true;
    out.width = width;
    out.height = height;
    return out;
}

}  // namespace aeternum::geodata

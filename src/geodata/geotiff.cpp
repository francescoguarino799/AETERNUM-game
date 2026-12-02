#include "geodata/geotiff.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <limits>

namespace aeternum::geodata {

namespace {

constexpr std::uint64_t kMaxBlocks = 50'000'000;  // more promises a damaged file
constexpr int kMaxLevels = 32;

enum : std::uint16_t {
    kWidth = 256, kHeight = 257, kBits = 258, kCompression = 259, kStripOffsets = 273, kSamples = 277, kRowsPerStrip = 278,
    kStripByteCounts = 279, kPlanar = 284, kPredictor = 317, kTileWidth = 322, kTileHeight = 323, kTileOffsets = 324,
    kTileByteCounts = 325, kSampleFormat = 339, kPixelScale = 33550, kTiepoint = 33922, kGeoKeys = 34735, kGdalMetadata = 42112, kNoData = 42113,
};

struct Entry {
    std::uint16_t type = 0;
    std::uint64_t count = 0;
    std::uint64_t at = 0;  // file offset of the first value
};

std::uint64_t type_size(std::uint16_t type) {
    switch (type) {
        case 1: case 2: case 6: case 7: return 1;
        case 3: case 8: return 2;
        case 4: case 9: case 11: return 4;
        case 5: case 10: case 12: case 16: case 17: return 8;
        default: return 0;
    }
}

// PackBits (TIFF compression 32773) into exactly out.size() bytes.
bool unpack_bits(const std::uint8_t* data, std::size_t size, std::vector<std::uint8_t>& out) {
    std::size_t i = 0, o = 0;
    while (i < size && o < out.size()) {
        const int n = static_cast<std::int8_t>(data[i++]);
        if (n >= 0) {
            const std::size_t len = static_cast<std::size_t>(n) + 1;
            if (i + len > size || o + len > out.size()) return false;
            std::memcpy(out.data() + o, data + i, len);
            i += len;
            o += len;
        } else if (n != -128) {
            const std::size_t len = static_cast<std::size_t>(1 - n);
            if (i >= size || o + len > out.size()) return false;
            std::memset(out.data() + o, data[i++], len);
            o += len;
        }
    }
    return o == out.size();
}

}  // namespace

std::uint64_t GeoTiffLevel::data_end() const {
    std::uint64_t end = 0;
    for (std::size_t i = 0; i < offsets.size(); ++i) end = std::max(end, offsets[i] + byte_counts[i]);
    return end;
}

double GeoTiff::pixel_x(int level) const {
    return scale_x_ * static_cast<double>(levels_[0].width) / static_cast<double>(levels_[static_cast<std::size_t>(level)].width);
}
double GeoTiff::pixel_y(int level) const {
    return scale_y_ * static_cast<double>(levels_[0].height) / static_cast<double>(levels_[static_cast<std::size_t>(level)].height);
}

std::optional<GeoTiff> GeoTiff::open(const std::filesystem::path& file, std::string& error) {
    GeoTiff t;
    t.path_ = file;
    auto fail = [&](const std::string& why) -> std::optional<GeoTiff> {
        error = file.filename().generic_string() + ": " + why;
        return std::nullopt;
    };
    t.in_.open(file, std::ios::binary);
    if (!t.in_) return fail("cannot open");
    t.in_.seekg(0, std::ios::end);
    t.size_ = static_cast<std::uint64_t>(t.in_.tellg());
    auto bytes = [&](std::uint64_t at, std::uint64_t n, std::vector<std::uint8_t>& out) {
        if (at > t.size_ || n > t.size_ - at) return false;
        out.resize(static_cast<std::size_t>(n));
        t.in_.seekg(static_cast<std::streamoff>(at));
        if (n > 0) t.in_.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(n));
        return static_cast<bool>(t.in_);
    };
    std::vector<std::uint8_t> head;
    if (!bytes(0, 8, head)) return fail("file too short for a TIFF header");
    if (head[0] == 'M' && head[1] == 'M') return fail("big-endian TIFF is not read");
    if (head[0] != 'I' || head[1] != 'I') return fail("not a TIFF file");
    auto u16 = [](const std::uint8_t* p) { return static_cast<std::uint16_t>(p[0] | (p[1] << 8)); };
    auto u32 = [](const std::uint8_t* p) {
        return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) | (static_cast<std::uint32_t>(p[2]) << 16) |
               (static_cast<std::uint32_t>(p[3]) << 24);
    };
    auto u64 = [&](const std::uint8_t* p) { return static_cast<std::uint64_t>(u32(p)) | (static_cast<std::uint64_t>(u32(p + 4)) << 32); };
    const std::uint16_t magic = u16(head.data() + 2);
    if (magic != 42 && magic != 43) return fail("not a TIFF file");
    const bool big = magic == 43;
    if (big && !bytes(0, 16, head)) return fail("file too short for a BigTIFF header");
    if (big && (u16(head.data() + 4) != 8 || u16(head.data() + 6) != 0)) return fail("unexpected BigTIFF offset size");

    // Reads the values of an entry as unsigned integers (types 3, 4) or doubles (12).
    auto values = [&](const Entry& e, std::vector<double>& out) {
        const std::uint64_t size = type_size(e.type);
        if (size == 0 || e.count > kMaxBlocks || e.count * size > t.size_) return false;
        std::vector<std::uint8_t> raw;
        if (!bytes(e.at, e.count * size, raw)) return false;
        out.resize(static_cast<std::size_t>(e.count));
        for (std::size_t i = 0; i < out.size(); ++i) {
            const std::uint8_t* p = raw.data() + i * size;
            switch (e.type) {
                case 1: out[i] = p[0]; break;
                case 3: out[i] = u16(p); break;
                case 4: out[i] = u32(p); break;
                case 16: out[i] = static_cast<double>(u64(p)); break;
                case 12: {
                    double d = 0;
                    std::memcpy(&d, p, 8);
                    out[i] = d;
                    break;
                }
                default: return false;
            }
        }
        return true;
    };

    // The two layouts differ only in the sizes of their fields.
    const std::uint64_t count_size = big ? 8 : 2, entry_size = big ? 20 : 12, link_size = big ? 8 : 4, inline_size = big ? 8 : 4;
    std::uint64_t ifd = big ? u64(head.data() + 8) : u32(head.data() + 4);
    std::vector<std::uint64_t> seen;
    while (ifd != 0) {
        if (static_cast<int>(t.levels_.size()) >= kMaxLevels || std::find(seen.begin(), seen.end(), ifd) != seen.end())
            return fail("too many or looping image directories");
        seen.push_back(ifd);
        std::vector<std::uint8_t> raw;
        if (!bytes(ifd, count_size, raw)) return fail("image directory past the end of the file");
        const std::uint64_t n = big ? u64(raw.data()) : u16(raw.data());
        if (n > 4096 || !bytes(ifd, count_size + entry_size * n + link_size, raw)) return fail("image directory past the end of the file");
        std::map<std::uint16_t, Entry> tags;
        for (std::uint64_t i = 0; i < n; ++i) {
            const std::uint8_t* e = raw.data() + count_size + entry_size * i;
            Entry entry;
            entry.type = u16(e + 2);
            entry.count = big ? u64(e + 4) : u32(e + 4);
            const std::uint64_t size = type_size(entry.type) * entry.count;
            const std::uint8_t* value = e + (big ? 12 : 8);
            entry.at = size <= inline_size ? ifd + count_size + entry_size * i + (big ? 12 : 8) : (big ? u64(value) : u32(value));
            tags[u16(e)] = entry;
        }
        const std::uint8_t* link = raw.data() + count_size + entry_size * n;
        ifd = big ? u64(link) : u32(link);

        auto one = [&](std::uint16_t tag, double fallback) -> std::optional<double> {
            const auto it = tags.find(tag);
            if (it == tags.end()) return fallback;
            std::vector<double> v;
            if (!values(it->second, v) || v.empty()) return std::nullopt;
            return v[0];
        };
        GeoTiffLevel level;
        const auto width = one(kWidth, -1), height = one(kHeight, -1), bits = one(kBits, 1), compression = one(kCompression, 1),
                   samples = one(kSamples, 1), planar = one(kPlanar, 1), format = one(kSampleFormat, 1), predictor = one(kPredictor, 1);
        if (!width || !height || !bits || !compression || !samples || !planar || !format || !predictor || *width <= 0 || *height <= 0)
            return fail("unreadable image size or sample description");
        if (*samples != 1) return fail("only one sample per pixel is read");
        if (*width > 2'000'000 || *height > 2'000'000) return fail("image size out of range");
        level.width = static_cast<int>(*width);
        level.height = static_cast<int>(*height);
        level.bits = static_cast<int>(*bits);
        level.sample_format = static_cast<int>(*format);
        level.compression = static_cast<int>(*compression);
        level.predictor = static_cast<int>(*predictor);
        const bool type_ok = (level.bits == 8 && level.sample_format == 1) || (level.bits == 16 && (level.sample_format == 1 || level.sample_format == 2)) ||
                             (level.bits == 32 && level.sample_format == 3);
        if (!type_ok)
            return fail("unsupported sample type (" + std::to_string(level.bits) + " bits, format " + std::to_string(level.sample_format) + ")");
        if (level.compression != 1 && level.compression != 8 && level.compression != 32946 && level.compression != 32773)
            return fail("unsupported compression " + std::to_string(level.compression));
        if (level.predictor < 1 || level.predictor > 3 || (level.predictor == 3 && level.sample_format != 3) || (level.predictor == 2 && level.sample_format == 3))
            return fail("unsupported predictor " + std::to_string(level.predictor));
        level.tiled = tags.count(kTileWidth) != 0;
        std::vector<double> offsets, counts;
        if (level.tiled) {
            const auto tw = one(kTileWidth, 0), th = one(kTileHeight, 0);
            if (!tw || !th || *tw <= 0 || *th <= 0 || *tw > 65536 || *th > 65536) return fail("bad tile size");
            level.block_width = static_cast<int>(*tw);
            level.block_height = static_cast<int>(*th);
            if (!tags.count(kTileOffsets) || !tags.count(kTileByteCounts) || !values(tags[kTileOffsets], offsets) || !values(tags[kTileByteCounts], counts))
                return fail("missing tile offsets");
        } else {
            const auto rows = one(kRowsPerStrip, *height);
            if (!rows || *rows <= 0) return fail("bad rows per strip");
            level.block_width = level.width;
            level.block_height = static_cast<int>(std::min(*rows, *height));
            if (!tags.count(kStripOffsets) || !tags.count(kStripByteCounts) || !values(tags[kStripOffsets], offsets) || !values(tags[kStripByteCounts], counts))
                return fail("missing strip offsets");
        }
        const std::uint64_t across = static_cast<std::uint64_t>((level.width + level.block_width - 1) / level.block_width);
        const std::uint64_t down = static_cast<std::uint64_t>((level.height + level.block_height - 1) / level.block_height);
        if (offsets.size() != counts.size() || offsets.size() != across * down) return fail("block table does not match the image size");
        for (std::size_t i = 0; i < offsets.size(); ++i) {
            level.offsets.push_back(static_cast<std::uint64_t>(offsets[i]));
            level.byte_counts.push_back(static_cast<std::uint64_t>(counts[i]));
        }
        if (t.levels_.empty()) {
            std::vector<double> scale, tie, keys;
            if (!tags.count(kPixelScale) || !tags.count(kTiepoint) || !values(tags[kPixelScale], scale) || !values(tags[kTiepoint], tie) ||
                scale.size() < 2 || tie.size() < 6)
                return fail("no georeferencing (ModelPixelScale and ModelTiepoint)");
            t.scale_x_ = scale[0];
            t.scale_y_ = scale[1];
            if (!(t.scale_x_ > 0) || !(t.scale_y_ > 0)) return fail("bad pixel scale");
            t.west_ = tie[3] - tie[0] * t.scale_x_;
            t.north_ = tie[4] + tie[1] * t.scale_y_;
            // GTRasterTypeGeoKey (1025) = 2: the tie point is a pixel centre.
            if (tags.count(kGeoKeys) && values(tags[kGeoKeys], keys) && keys.size() >= 4) {
                for (std::size_t k = 4; k + 3 < keys.size(); k += 4) {
                    if (keys[k] == 1025 && keys[k + 1] == 0 && keys[k + 3] == 2) {
                        t.west_ -= t.scale_x_ / 2;
                        t.north_ += t.scale_y_ / 2;
                    }
                }
            }
            if (tags.count(kGdalMetadata)) {
                std::vector<std::uint8_t> text;
                const Entry& e = tags[kGdalMetadata];
                if (e.count > 0 && e.count < 65536 && bytes(e.at, e.count, text)) t.metadata_.assign(text.begin(), std::find(text.begin(), text.end(), std::uint8_t{0}));
            }
            if (tags.count(kNoData)) {
                std::vector<std::uint8_t> text;
                const Entry& e = tags[kNoData];
                if (e.count > 0 && e.count < 64 && bytes(e.at, e.count, text)) {
                    const std::string s(text.begin(), text.end());
                    try {
                        t.nodata_ = std::stod(s);
                    } catch (...) {
                        return fail("unreadable nodata value");
                    }
                }
            }
        }
        t.levels_.push_back(std::move(level));
    }
    if (t.levels_.empty()) return fail("no image");
    return t;
}

bool GeoTiff::decode_block(int level_index, std::size_t index, std::vector<float>& out, std::string& error) {
    const GeoTiffLevel& level = levels_[static_cast<std::size_t>(level_index)];
    const std::size_t bw = static_cast<std::size_t>(level.block_width), bh = static_cast<std::size_t>(level.block_height);
    const std::size_t sample = static_cast<std::size_t>(level.bits / 8);
    // A strip at the bottom may hold fewer rows; tiles are always full size.
    std::size_t rows = bh;
    if (!level.tiled) {
        const std::size_t first = index * bh;
        rows = std::min(bh, static_cast<std::size_t>(level.height) - first);
    }
    const std::size_t need = bw * rows * sample;
    out.assign(bw * bh, nodata_ ? static_cast<float>(*nodata_) : 0.0f);
    const std::uint64_t at = level.offsets[index], count = level.byte_counts[index];
    auto fail = [&](const std::string& why) {
        error = path_.filename().generic_string() + ": level " + std::to_string(level_index) + " block " + std::to_string(index) + ": " + why;
        return false;
    };
    if (at == 0 && count == 0) return true;  // sparse block: no data
    if (at > size_ || count > size_ - at) return fail("lies past the end of the file (incomplete download?)");
    std::vector<std::uint8_t> packed(static_cast<std::size_t>(count));
    in_.clear();
    in_.seekg(static_cast<std::streamoff>(at));
    in_.read(reinterpret_cast<char*>(packed.data()), static_cast<std::streamsize>(count));
    if (!in_) return fail("cannot be read");
    std::vector<std::uint8_t> raw(need);
    if (level.compression == 1) {
        if (packed.size() < need) return fail("shorter than its size");
        std::memcpy(raw.data(), packed.data(), need);
    } else if (level.compression == 32773) {
        if (!unpack_bits(packed.data(), packed.size(), raw)) return fail("damaged PackBits data");
    } else if (!inflate_zlib(packed.data(), packed.size(), raw)) {
        return fail("damaged DEFLATE data");
    }
    const std::size_t row_bytes = bw * sample;
    if (level.predictor == 3) {
        std::vector<std::uint8_t> row(row_bytes);
        for (std::size_t r = 0; r < rows; ++r) {
            std::uint8_t* p = raw.data() + r * row_bytes;
            for (std::size_t k = 1; k < row_bytes; ++k) p[k] = static_cast<std::uint8_t>(p[k] + p[k - 1]);
            // Byte planes, most significant first: regroup into little-endian floats.
            for (std::size_t c = 0; c < bw; ++c)
                for (std::size_t b = 0; b < sample; ++b) row[c * sample + b] = p[(sample - 1 - b) * bw + c];
            std::memcpy(p, row.data(), row_bytes);
        }
    }
    for (std::size_t r = 0; r < rows; ++r) {
        const std::uint8_t* p = raw.data() + r * row_bytes;
        float* o = out.data() + r * bw;
        if (level.bits == 8) {
            std::uint8_t acc = 0;
            for (std::size_t c = 0; c < bw; ++c) {
                acc = level.predictor == 2 ? static_cast<std::uint8_t>(acc + p[c]) : p[c];
                o[c] = acc;
            }
        } else if (level.bits == 16) {
            std::uint16_t acc = 0;
            for (std::size_t c = 0; c < bw; ++c) {
                const std::uint16_t v = static_cast<std::uint16_t>(p[2 * c] | (p[2 * c + 1] << 8));
                acc = level.predictor == 2 ? static_cast<std::uint16_t>(acc + v) : v;
                o[c] = level.sample_format == 2 ? static_cast<float>(static_cast<std::int16_t>(acc)) : static_cast<float>(acc);
            }
        } else {
            for (std::size_t c = 0; c < bw; ++c) std::memcpy(&o[c], p + 4 * c, 4);
        }
    }
    return true;
}

std::optional<std::vector<float>> GeoTiff::read_rows(int level_index, int row, int count, std::string& error) {
    if (level_index < 0 || level_index >= static_cast<int>(levels_.size())) {
        error = "no such level";
        return std::nullopt;
    }
    const GeoTiffLevel& level = levels_[static_cast<std::size_t>(level_index)];
    if (row < 0 || count < 0 || row + count > level.height) {
        error = "rows out of range";
        return std::nullopt;
    }
    const std::size_t width = static_cast<std::size_t>(level.width);
    std::vector<float> out(width * static_cast<std::size_t>(count));
    const int across = (level.width + level.block_width - 1) / level.block_width;
    const int first_block_row = row / level.block_height;
    if (cache_level_ != level_index) {
        cache_.clear();
        cache_level_ = level_index;
    }
    for (auto it = cache_.begin(); it != cache_.end();) {
        it = static_cast<int>(it->first.second / static_cast<std::size_t>(across)) < first_block_row ? cache_.erase(it) : std::next(it);
    }
    for (int r = row; r < row + count; ++r) {
        const int block_row = r / level.block_height, in_block = r % level.block_height;
        for (int bx = 0; bx < across; ++bx) {
            const std::size_t index = static_cast<std::size_t>(block_row) * static_cast<std::size_t>(across) + static_cast<std::size_t>(bx);
            auto it = cache_.find({level_index, index});
            if (it == cache_.end()) {
                std::vector<float> block;
                if (!decode_block(level_index, index, block, error)) return std::nullopt;
                it = cache_.emplace(std::make_pair(level_index, index), std::move(block)).first;
            }
            const std::size_t x0 = static_cast<std::size_t>(bx) * static_cast<std::size_t>(level.block_width);
            const std::size_t n = std::min(static_cast<std::size_t>(level.block_width), width - x0);
            std::memcpy(out.data() + static_cast<std::size_t>(r - row) * width + x0,
                        it->second.data() + static_cast<std::size_t>(in_block) * static_cast<std::size_t>(level.block_width), n * sizeof(float));
        }
    }
    cache_block_row_ = (row + count - 1) / level.block_height;
    return out;
}

}  // namespace aeternum::geodata

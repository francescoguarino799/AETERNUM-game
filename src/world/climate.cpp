#include "world/climate.hpp"

#include <algorithm>
#include <bit>
#include <cstring>
#include <fstream>
#include <iterator>
#include <limits>
#include <set>
#include <stdexcept>
#include <type_traits>

namespace aeternum::world {

namespace {

constexpr std::array<char, 8> kMagic{'A', 'E', 'C', 'L', 'M', '\0', '\r', '\n'};
constexpr std::uint32_t kMaxString = 1 << 16;
constexpr std::uint64_t kMaxRecords = 1'000'000;

static_assert(std::endian::native == std::endian::little, "the .aeclim format assumes a little-endian host");

std::uint64_t fnv1a(const std::uint8_t* data, std::size_t size) {
    std::uint64_t h = 1469598103934665603ull;
    for (std::size_t i = 0; i < size; ++i) {
        h ^= data[i];
        h *= 1099511628211ull;
    }
    return h;
}

class Out {
public:
    std::vector<std::uint8_t> bytes;
    template <typename T>
    void pod(T v) {
        static_assert(std::is_trivially_copyable_v<T>);
        const auto* p = reinterpret_cast<const std::uint8_t*>(&v);
        bytes.insert(bytes.end(), p, p + sizeof(T));
    }
    void str(const std::string& s) {
        pod(static_cast<std::uint32_t>(s.size()));
        bytes.insert(bytes.end(), s.begin(), s.end());
    }
};

class In {
public:
    In(const std::uint8_t* data, std::size_t size) : data_(data), size_(size) {}
    template <typename T>
    T pod() {
        static_assert(std::is_trivially_copyable_v<T>);
        if (sizeof(T) > size_ - at_) throw std::runtime_error("unexpected end of file");
        T v{};
        std::memcpy(&v, data_ + at_, sizeof(T));
        at_ += sizeof(T);
        return v;
    }
    std::string str() {
        const auto n = pod<std::uint32_t>();
        if (n > kMaxString || n > size_ - at_) throw std::runtime_error("string too long");
        std::string s(reinterpret_cast<const char*>(data_ + at_), n);
        at_ += n;
        return s;
    }
    DataStatus status() {
        const auto v = pod<std::uint8_t>();
        if (v > 3) throw std::runtime_error("unknown data status");
        return static_cast<DataStatus>(v);
    }
    std::uint64_t count(std::size_t min_record) {
        const auto n = pod<std::uint64_t>();
        if (n > kMaxRecords || n * min_record > size_ - at_) throw std::runtime_error("record count larger than the file");
        return n;
    }
    [[nodiscard]] std::size_t at() const { return at_; }

private:
    const std::uint8_t* data_;
    std::size_t size_;
    std::size_t at_ = 0;
};

void check_share(std::uint16_t v, const char* what) {
    if (v > 1000) throw std::runtime_error(std::string(what) + ": share above 1000");
}

}  // namespace

std::vector<ElevationZone> default_elevation_zones() {
    return {{"fondovalle", 800}, {"quote_intermedie", 1500}, {"alte_quote", 2500}, {"alta_montagna", std::numeric_limits<int>::max()}};
}

std::string check_elevation_zones(const std::vector<ElevationZone>& zones) {
    if (zones.empty()) return "no elevation zones";
    int previous = 0;
    for (std::size_t z = 0; z < zones.size(); ++z) {
        const ElevationZone& e = zones[z];
        if (e.id.empty()) return "a zone has no id";
        if (e.upper_m <= previous) return "zone '" + e.id + "': limits must increase";
        const bool last = z + 1 == zones.size();
        if (last) {
            if (e.upper_m != std::numeric_limits<int>::max()) return "the last zone must have no upper limit";
        } else if (std::find(kElevationBinEdges.begin(), kElevationBinEdges.end(), e.upper_m) == kElevationBinEdges.end()) {
            return "zone '" + e.id + "': " + std::to_string(e.upper_m) + " m is not a bin edge";
        }
        previous = e.upper_m;
    }
    return {};
}

std::vector<std::uint16_t> zone_shares(const ElevationDistribution& d, const std::vector<ElevationZone>& zones) {
    std::vector<std::uint16_t> out(zones.size(), 0);
    std::size_t z = 0;
    for (std::size_t b = 0; b < d.bins.size(); ++b) {
        while (z + 1 < zones.size() && kElevationBinEdges[b] >= zones[z].upper_m) ++z;
        out[z] = static_cast<std::uint16_t>(out[z] + d.bins[b]);
    }
    return out;
}

LinkPassage link_passage(const EnvironmentDb& environment, const ClimateDb& climate, std::size_t link) {
    LinkPassage out;
    for (const MountainPass& p : climate.passes)
        if (p.prevails && p.link == static_cast<std::int32_t>(link)) {
            out.status = DataStatus::Measured;
            out.height_m = p.height_m;
            out.pass = &p;
            return out;
        }
    if (link < environment.links.size()) {
        const BorderProfile& b = environment.links[link].border;
        out.status = b.status;
        out.height_m = b.low;
    }
    return out;
}

std::vector<std::uint8_t> encode_climate(const ClimateDb& db) {
    Out o;
    o.bytes.insert(o.bytes.end(), kMagic.begin(), kMagic.end());
    o.pod(kClimateFormatVersion);
    o.pod(db.fingerprint);
    o.pod(db.environment_fingerprint);
    o.pod(static_cast<std::uint64_t>(db.sources.size()));
    for (const SourceRecord& s : db.sources) {
        o.str(s.id);
        o.str(s.version);
        o.str(s.licence);
        o.str(s.identity);
        o.pod(static_cast<std::uint8_t>(s.present ? 1 : 0));
    }
    o.pod(static_cast<std::uint64_t>(db.provinces.size()));
    for (const ProvinceExtra& p : db.provinces) {
        o.str(p.id);
        o.pod(static_cast<std::uint8_t>(p.climate.status));
        o.pod(p.climate.coverage);
        if (p.climate.status != DataStatus::Missing) {
            for (const ClimateGroup& g : p.climate.groups) {
                o.pod(g.share);
                if (g.share == 0) continue;  // a class the province does not have takes no room
                for (const MonthClimate& m : g.months) {
                    o.pod(m.mean);
                    o.pod(m.low);
                    o.pod(m.high);
                    o.pod(m.rain);
                }
            }
            o.pod(static_cast<std::uint8_t>(p.climate.by_elevation.size()));
            for (const ElevationBinClimate& b : p.climate.by_elevation) {
                o.pod(b.bin);
                for (const MonthClimate& m : b.months) {
                    o.pod(m.mean);
                    o.pod(m.low);
                    o.pod(m.high);
                    o.pod(m.rain);
                }
            }
        }
        o.pod(static_cast<std::uint8_t>((p.coast.island ? 1 : 0) | (p.coast.on_ocean ? 2 : 0) | (p.coast.on_open_sea ? 4 : 0) | (p.coast.on_closed_sea ? 8 : 0)));
        for (const WaterReach* w : {&p.coast.ocean, &p.coast.open_water, &p.coast.closed_sea}) {
            o.pod(static_cast<std::uint8_t>(w->status));
            o.pod(w->nearest_km);
            o.pod(w->median_km);
        }
        o.pod(static_cast<std::uint8_t>(p.elevation.status));
        for (const std::uint16_t b : p.elevation.bins) o.pod(b);
        o.pod(p.elevation.valley_floor);
        o.pod(p.elevation.ice_cells);
    }
    o.pod(static_cast<std::uint64_t>(db.passes.size()));
    for (const MountainPass& p : db.passes) {
        o.str(p.id);
        o.str(p.name);
        o.pod(p.lon);
        o.pod(p.lat);
        o.pod(p.height_m);
        o.pod(static_cast<std::uint8_t>(p.role));
        o.pod(static_cast<std::uint8_t>(p.confidence));
        o.str(p.source);
        o.str(p.note);
        o.pod(p.link);
        o.pod(p.a);
        o.pod(p.b);
        o.pod(p.border_distance_m);
        o.pod(p.dem_height_m);
        o.pod(static_cast<std::uint8_t>((p.pertinent ? 1 : 0) | (p.prevails ? 2 : 0)));
    }
    o.pod(fnv1a(o.bytes.data(), o.bytes.size()));
    return o.bytes;
}

std::optional<ClimateDb> decode_climate(const std::vector<std::uint8_t>& bytes, std::string& error) {
    try {
        if (bytes.size() < kMagic.size() + 4 + 8) throw std::runtime_error("file too short");
        if (!std::equal(kMagic.begin(), kMagic.end(), bytes.begin())) throw std::runtime_error("not a climate file");
        std::uint64_t stored = 0;
        std::memcpy(&stored, bytes.data() + bytes.size() - 8, 8);
        In in(bytes.data(), bytes.size() - 8);
        for (std::size_t i = 0; i < kMagic.size(); ++i) in.pod<char>();
        const auto version = in.pod<std::uint32_t>();
        if (version != kClimateFormatVersion)
            throw std::runtime_error("format version " + std::to_string(version) + " (expected " + std::to_string(kClimateFormatVersion) + ")");
        if (stored != fnv1a(bytes.data(), bytes.size() - 8)) throw std::runtime_error("checksum mismatch (damaged file)");
        ClimateDb db;
        db.fingerprint = in.pod<std::uint64_t>();
        db.environment_fingerprint = in.pod<std::uint64_t>();
        const std::uint64_t ns = in.count(17);
        for (std::uint64_t i = 0; i < ns; ++i) {
            SourceRecord s;
            s.id = in.str();
            s.version = in.str();
            s.licence = in.str();
            s.identity = in.str();
            s.present = in.pod<std::uint8_t>() != 0;
            db.sources.push_back(std::move(s));
        }
        const std::uint64_t np = in.count(50);
        std::set<std::string> ids;
        for (std::uint64_t i = 0; i < np; ++i) {
            ProvinceExtra p;
            p.id = in.str();
            if (p.id.empty() || !ids.insert(p.id).second) throw std::runtime_error("empty or duplicate province id '" + p.id + "'");
            p.climate.status = in.status();
            p.climate.coverage = in.pod<std::uint16_t>();
            check_share(p.climate.coverage, "climate coverage");
            if (p.climate.status != DataStatus::Missing) {
                for (ClimateGroup& g : p.climate.groups) {
                    g.share = in.pod<std::uint16_t>();
                    check_share(g.share, "climate group");
                    if (g.share == 0) continue;
                    for (MonthClimate& m : g.months) {
                        m.mean = in.pod<std::int16_t>();
                        m.low = in.pod<std::int16_t>();
                        m.high = in.pod<std::int16_t>();
                        m.rain = in.pod<std::int16_t>();
                        if (m.mean != kNoClimateValue && (m.mean < -1000 || m.mean > 600)) throw std::runtime_error(p.id + ": mean temperature out of range");
                        if (m.low != kNoClimateValue && m.high != kNoClimateValue && m.low > m.high) throw std::runtime_error(p.id + ": low above high");
                        if (m.rain != kNoClimateValue && m.rain < 0) throw std::runtime_error(p.id + ": negative precipitation");
                    }
                }
                const auto nbins = in.pod<std::uint8_t>();
                if (nbins > kElevationBinEdges.size()) throw std::runtime_error(p.id + ": too many elevation bins");
                int previous = -1;
                for (int k = 0; k < nbins; ++k) {
                    ElevationBinClimate b;
                    b.bin = in.pod<std::uint8_t>();
                    if (b.bin >= kElevationBinEdges.size() || b.bin <= previous) throw std::runtime_error(p.id + ": elevation bins out of order");
                    previous = b.bin;
                    for (MonthClimate& m : b.months) {
                        m.mean = in.pod<std::int16_t>();
                        m.low = in.pod<std::int16_t>();
                        m.high = in.pod<std::int16_t>();
                        m.rain = in.pod<std::int16_t>();
                        if (m.mean < -1000 || m.mean > 600) throw std::runtime_error(p.id + ": mean temperature of a bin out of range");
                        if (m.low > m.high) throw std::runtime_error(p.id + ": low above high in a bin");
                        if (m.rain < 0) throw std::runtime_error(p.id + ": negative precipitation in a bin");
                    }
                    p.climate.by_elevation.push_back(b);
                }
            }
            const auto flags = in.pod<std::uint8_t>();
            p.coast.island = (flags & 1) != 0;
            p.coast.on_ocean = (flags & 2) != 0;
            p.coast.on_open_sea = (flags & 4) != 0;
            p.coast.on_closed_sea = (flags & 8) != 0;
            if (p.coast.on_ocean && !p.coast.on_open_sea) throw std::runtime_error(p.id + ": on the ocean but not on open water");
            for (WaterReach* w : {&p.coast.ocean, &p.coast.open_water, &p.coast.closed_sea}) {
                w->status = in.status();
                w->nearest_km = in.pod<std::uint16_t>();
                w->median_km = in.pod<std::uint16_t>();
            }
            p.elevation.status = in.status();
            int sum = 0;
            for (std::uint16_t& b : p.elevation.bins) sum += (b = in.pod<std::uint16_t>());
            if (p.elevation.status != DataStatus::Missing && sum != 1000) throw std::runtime_error(p.id + ": elevation bins add up to " + std::to_string(sum));
            p.elevation.valley_floor = in.pod<std::uint16_t>();
            p.elevation.ice_cells = in.pod<std::uint16_t>();
            check_share(p.elevation.valley_floor, "valley floor");
            check_share(p.elevation.ice_cells, "ice");
            db.provinces.push_back(std::move(p));
        }
        const std::uint64_t npass = in.count(40);
        for (std::uint64_t i = 0; i < npass; ++i) {
            MountainPass p;
            p.id = in.str();
            p.name = in.str();
            p.lon = in.pod<double>();
            p.lat = in.pod<double>();
            p.height_m = in.pod<std::int16_t>();
            const auto role = in.pod<std::uint8_t>(), confidence = in.pod<std::uint8_t>();
            if (role > 1 || confidence > 2) throw std::runtime_error(p.id + ": unknown role or confidence");
            p.role = static_cast<PassRole>(role);
            p.confidence = static_cast<PassConfidence>(confidence);
            p.source = in.str();
            p.note = in.str();
            p.link = in.pod<std::int32_t>();
            p.a = in.pod<std::uint16_t>();
            p.b = in.pod<std::uint16_t>();
            p.border_distance_m = in.pod<std::int32_t>();
            p.dem_height_m = in.pod<std::int16_t>();
            const auto flags = in.pod<std::uint8_t>();
            p.pertinent = (flags & 1) != 0;
            p.prevails = (flags & 2) != 0;
            if (p.a >= db.provinces.size() || p.b >= db.provinces.size()) throw std::runtime_error(p.id + ": province index out of range");
            if (p.prevails && !p.pertinent) throw std::runtime_error(p.id + ": prevails but is not pertinent to its link");
            db.passes.push_back(std::move(p));
        }
        if (in.at() != bytes.size() - 8) throw std::runtime_error("trailing bytes");
        return db;
    } catch (const std::exception& e) {
        error = e.what();
        return std::nullopt;
    }
}

std::string write_climate(const std::filesystem::path& path, const ClimateDb& db) {
    const std::vector<std::uint8_t> bytes = encode_climate(db);
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    const std::filesystem::path tmp = path.string() + ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return "cannot write " + tmp.generic_string();
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (!out) return "cannot write " + tmp.generic_string();
    }
    std::filesystem::rename(tmp, path, ec);
    if (ec) return "cannot replace " + path.generic_string() + ": " + ec.message();
    return {};
}

std::optional<ClimateDb> read_climate(const std::filesystem::path& path, std::string& error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        error = "cannot open " + path.generic_string();
        return std::nullopt;
    }
    const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    auto db = decode_climate(bytes, error);
    if (!db) error = path.filename().generic_string() + ": " + error;
    return db;
}

}  // namespace aeternum::world

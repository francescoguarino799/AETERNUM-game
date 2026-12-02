#include "world/environment.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstring>
#include <fstream>
#include <set>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace aeternum::world {

namespace {

// "AEENV", then the same CR/LF guard as .aegeo against text-mode transfers.
constexpr std::array<char, 8> kMagic{'A', 'E', 'E', 'N', 'V', '\0', '\r', '\n'};
constexpr std::uint64_t kMaxRecords = 1'000'000;
constexpr std::uint32_t kMaxString = 1 << 16;

static_assert(std::endian::native == std::endian::little, "the .aeenv format assumes a little-endian host");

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
    void status(DataStatus s) { pod(static_cast<std::uint8_t>(s)); }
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
        if (v > 3) throw std::runtime_error("unknown data status " + std::to_string(v));
        return static_cast<DataStatus>(v);
    }
    std::uint64_t count(std::size_t min_record_bytes) {
        const auto n = pod<std::uint64_t>();
        if (n > kMaxRecords || n * min_record_bytes > size_ - at_) throw std::runtime_error("record count larger than the file");
        return n;
    }
    [[nodiscard]] std::size_t at() const { return at_; }

private:
    const std::uint8_t* data_;
    std::size_t size_;
    std::size_t at_ = 0;
};

void put(Out& o, const ElevationStats& e) {
    o.status(e.status);
    o.pod(e.source);
    o.pod(e.coverage);
    o.pod(e.cells);
    for (const std::int16_t v : {e.mean, e.min, e.max, e.p10, e.p25, e.p50, e.p75, e.p90}) o.pod(v);
    for (const std::uint16_t v : e.bands) o.pod(v);
    o.pod(e.relief_mean);
    o.pod(e.slope_mean);
}
void get(In& in, ElevationStats& e) {
    e.status = in.status();
    e.source = in.pod<std::uint8_t>();
    e.coverage = in.pod<std::uint16_t>();
    e.cells = in.pod<std::uint32_t>();
    for (std::int16_t* v : {&e.mean, &e.min, &e.max, &e.p10, &e.p25, &e.p50, &e.p75, &e.p90}) *v = in.pod<std::int16_t>();
    for (std::uint16_t& v : e.bands) v = in.pod<std::uint16_t>();
    e.relief_mean = in.pod<std::uint16_t>();
    e.slope_mean = in.pod<std::uint16_t>();
}
void put(Out& o, const BorderProfile& b) {
    o.status(b.status);
    o.pod(b.source);
    o.pod(b.samples);
    o.pod(b.fine_coverage);
    o.pod(b.length_m);
    for (const std::int16_t v : {b.low, b.median, b.high}) o.pod(v);
    o.pod(b.low_lon_e6);
    o.pod(b.low_lat_e6);
    o.pod(b.climb_a);
    o.pod(b.climb_b);
}
void get(In& in, BorderProfile& b) {
    b.status = in.status();
    b.source = in.pod<std::uint8_t>();
    b.samples = in.pod<std::uint16_t>();
    b.fine_coverage = in.pod<std::uint16_t>();
    b.length_m = in.pod<std::uint32_t>();
    for (std::int16_t* v : {&b.low, &b.median, &b.high}) *v = in.pod<std::int16_t>();
    b.low_lon_e6 = in.pod<std::int32_t>();
    b.low_lat_e6 = in.pod<std::int32_t>();
    b.climb_a = in.pod<std::int16_t>();
    b.climb_b = in.pod<std::int16_t>();
}
void put(Out& o, const RiverCrossing& r) {
    o.status(r.presence);
    o.pod(r.count);
    o.pod(r.river);
    o.pod(r.share);
    o.status(r.width_status);
    o.pod(r.width_m);
}
void get(In& in, RiverCrossing& r) {
    r.presence = in.status();
    r.count = in.pod<std::uint8_t>();
    r.river = in.pod<std::uint16_t>();
    r.share = in.pod<std::uint16_t>();
    r.width_status = in.status();
    r.width_m = in.pod<std::uint16_t>();
}

void check_source(std::uint8_t s, std::size_t sources, const char* what) {
    if (s != kNoSource && s >= sources) throw std::runtime_error(std::string(what) + ": source index out of range");
}
void check_share(std::uint16_t v, const char* what) {
    if (v > 1000) throw std::runtime_error(std::string(what) + ": share above 1000");
}

}  // namespace

const char* to_string(DataStatus s) {
    switch (s) {
        case DataStatus::Missing: return "missing";
        case DataStatus::Estimated: return "estimated";
        case DataStatus::Derived: return "derived";
        case DataStatus::Measured: return "measured";
    }
    return "?";
}

std::vector<std::uint8_t> encode_environment(const EnvironmentDb& db) {
    Out o;
    o.bytes.insert(o.bytes.end(), kMagic.begin(), kMagic.end());
    o.pod(kEnvironmentFormatVersion);
    o.pod(db.fingerprint);
    o.pod(db.world_fingerprint);
    o.pod(static_cast<std::uint64_t>(db.sources.size()));
    for (const SourceRecord& s : db.sources) {
        o.str(s.id);
        o.str(s.version);
        o.str(s.licence);
        o.str(s.identity);
        o.pod(static_cast<std::uint8_t>(s.present ? 1 : 0));
    }
    o.pod(static_cast<std::uint64_t>(db.rivers.size()));
    for (const RiverRecord& r : db.rivers) {
        o.str(r.name);
        o.pod(r.scalerank);
    }
    o.pod(static_cast<std::uint64_t>(db.provinces.size()));
    for (const ProvinceEnvironment& p : db.provinces) {
        o.str(p.id);
        put(o, p.elevation);
        o.status(p.terrain.status);
        o.pod(p.terrain.source);
        for (const std::uint16_t v : p.terrain.share) o.pod(v);
        o.status(p.surface.status);
        o.pod(p.surface.source);
        for (const std::uint16_t v : {p.surface.coverage, p.surface.snow_ice, p.surface.bare, p.surface.water, p.surface.wetland}) o.pod(v);
        o.status(p.climate.status);
        o.pod(p.climate.source);
        o.pod(p.climate.coverage);
        for (const std::uint8_t v : p.climate.kg) o.pod(v);
        for (const std::uint16_t v : p.climate.share) o.pod(v);
        o.pod(p.climate.classes_over_10);
        o.pod(p.climate.confidence);
        o.pod(p.note);
    }
    o.pod(static_cast<std::uint64_t>(db.links.size()));
    for (const LinkEnvironment& l : db.links) {
        o.pod(l.a);
        o.pod(l.b);
        put(o, l.border);
        o.status(l.relief.status);
        o.pod(l.relief.mountain);
        o.pod(l.relief.hill);
        o.pod(l.relief.low_class);
        o.pod(static_cast<std::uint8_t>(l.relief.crosses_range ? 1 : 0));
        put(o, l.crossing);
        put(o, l.along);
    }
    o.pod(fnv1a(o.bytes.data(), o.bytes.size()));
    return o.bytes;
}

std::optional<EnvironmentDb> decode_environment(const std::vector<std::uint8_t>& bytes, std::string& error) {
    try {
        if (bytes.size() < kMagic.size() + 4 + 8) throw std::runtime_error("file too short");
        if (!std::equal(kMagic.begin(), kMagic.end(), bytes.begin())) throw std::runtime_error("not an environment file");
        std::uint64_t stored = 0;
        std::memcpy(&stored, bytes.data() + bytes.size() - 8, 8);
        In in(bytes.data(), bytes.size() - 8);
        for (std::size_t i = 0; i < kMagic.size(); ++i) in.pod<char>();
        const auto version = in.pod<std::uint32_t>();
        if (version != kEnvironmentFormatVersion)
            throw std::runtime_error("format version " + std::to_string(version) + " (expected " + std::to_string(kEnvironmentFormatVersion) + ")");
        if (stored != fnv1a(bytes.data(), bytes.size() - 8)) throw std::runtime_error("checksum mismatch (damaged file)");
        EnvironmentDb db;
        db.fingerprint = in.pod<std::uint64_t>();
        db.world_fingerprint = in.pod<std::uint64_t>();
        const std::uint64_t ns = in.count(17);
        if (ns >= kNoSource) throw std::runtime_error("too many sources");
        for (std::uint64_t i = 0; i < ns; ++i) {
            SourceRecord s;
            s.id = in.str();
            s.version = in.str();
            s.licence = in.str();
            s.identity = in.str();
            s.present = in.pod<std::uint8_t>() != 0;
            db.sources.push_back(std::move(s));
        }
        const std::uint64_t nr = in.count(5);
        if (nr >= 0xFFFF) throw std::runtime_error("too many rivers");
        for (std::uint64_t i = 0; i < nr; ++i) {
            RiverRecord r;
            r.name = in.str();
            r.scalerank = in.pod<std::uint8_t>();
            db.rivers.push_back(std::move(r));
        }
        const std::size_t sources = db.sources.size();
        const std::uint64_t np = in.count(80);
        std::set<std::string> ids;
        for (std::uint64_t i = 0; i < np; ++i) {
            ProvinceEnvironment p;
            p.id = in.str();
            if (p.id.empty() || !ids.insert(p.id).second) throw std::runtime_error("empty or duplicate province id '" + p.id + "'");
            get(in, p.elevation);
            check_source(p.elevation.source, sources, "elevation");
            check_share(p.elevation.coverage, "elevation coverage");
            p.terrain.status = in.status();
            p.terrain.source = in.pod<std::uint8_t>();
            check_source(p.terrain.source, sources, "terrain");
            int terrain_sum = 0;
            for (std::uint16_t& v : p.terrain.share) terrain_sum += (v = in.pod<std::uint16_t>());
            if (p.terrain.status != DataStatus::Missing && terrain_sum != 1000)
                throw std::runtime_error(p.id + ": terrain shares add up to " + std::to_string(terrain_sum));
            p.surface.status = in.status();
            p.surface.source = in.pod<std::uint8_t>();
            check_source(p.surface.source, sources, "surface");
            for (std::uint16_t* v : {&p.surface.coverage, &p.surface.snow_ice, &p.surface.bare, &p.surface.water, &p.surface.wetland}) {
                *v = in.pod<std::uint16_t>();
                check_share(*v, "surface");
            }
            if (p.surface.snow_ice + p.surface.bare + p.surface.water + p.surface.wetland > 1000) throw std::runtime_error(p.id + ": surface shares above 1000");
            p.climate.status = in.status();
            p.climate.source = in.pod<std::uint8_t>();
            check_source(p.climate.source, sources, "climate");
            p.climate.coverage = in.pod<std::uint16_t>();
            check_share(p.climate.coverage, "climate coverage");
            int climate_sum = 0;
            for (std::uint8_t& v : p.climate.kg) {
                v = in.pod<std::uint8_t>();
                if (v > 30) throw std::runtime_error(p.id + ": unknown Koppen class");
            }
            for (std::uint16_t& v : p.climate.share) climate_sum += (v = in.pod<std::uint16_t>());
            if (climate_sum > 1000) throw std::runtime_error(p.id + ": climate shares above 1000");
            p.climate.classes_over_10 = in.pod<std::uint8_t>();
            p.climate.confidence = in.pod<std::uint8_t>();
            if (p.climate.confidence > 100) throw std::runtime_error(p.id + ": confidence above 100");
            p.note = in.pod<std::uint32_t>();
            db.provinces.push_back(std::move(p));
        }
        const std::uint64_t nl = in.count(57);  // the fixed size of a link record
        std::set<std::pair<std::uint16_t, std::uint16_t>> pairs;
        for (std::uint64_t i = 0; i < nl; ++i) {
            LinkEnvironment l;
            l.a = in.pod<std::uint16_t>();
            l.b = in.pod<std::uint16_t>();
            if (l.a >= l.b || l.b >= db.provinces.size()) throw std::runtime_error("link with bad province indices");
            if (!pairs.insert({l.a, l.b}).second) throw std::runtime_error("duplicate link");
            get(in, l.border);
            check_source(l.border.source, sources, "border");
            check_share(l.border.fine_coverage, "border coverage");
            l.relief.status = in.status();
            l.relief.mountain = in.pod<std::uint16_t>();
            l.relief.hill = in.pod<std::uint16_t>();
            check_share(l.relief.mountain, "relief");
            check_share(l.relief.hill, "relief");
            if (l.relief.mountain + l.relief.hill > 1000) throw std::runtime_error("relief shares above 1000");
            l.relief.low_class = in.pod<std::uint8_t>();
            if (l.relief.low_class > kUnclassified) throw std::runtime_error("unknown terrain class");
            l.relief.crosses_range = in.pod<std::uint8_t>() != 0;
            for (RiverCrossing* r : {&l.crossing, &l.along}) {
                get(in, *r);
                check_share(r->share, "river");
                if (r->river != 0xFFFF && r->river >= db.rivers.size()) throw std::runtime_error("river index out of range");
            }
            db.links.push_back(l);
        }
        if (in.at() != bytes.size() - 8) throw std::runtime_error("trailing bytes");
        return db;
    } catch (const std::exception& e) {
        error = e.what();
        return std::nullopt;
    }
}

std::string write_environment(const std::filesystem::path& path, const EnvironmentDb& db) {
    const std::vector<std::uint8_t> bytes = encode_environment(db);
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

std::optional<EnvironmentDb> read_environment(const std::filesystem::path& path, std::string& error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        error = "cannot open " + path.generic_string();
        return std::nullopt;
    }
    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    auto db = decode_environment(bytes, error);
    if (!db) error = path.filename().generic_string() + ": " + error;
    return db;
}

}  // namespace aeternum::world

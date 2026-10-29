#include "world/world_map_io.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <type_traits>
#include <unordered_set>

namespace aeternum::world {

namespace {

constexpr std::array<char, 8> kMagic{'A', 'E', 'G', 'E', 'O', '\0', '\r', '\n'};
// Upper bounds that reject corrupt or hostile files before allocating.
constexpr std::uint64_t kMaxElements = 200'000'000;
constexpr std::uint64_t kMaxString = 1 << 20;

static_assert(std::endian::native == std::endian::little,
              "the .aegeo writer/reader assumes a little-endian host; add byte swapping for big-endian targets");

class Writer {
public:
    explicit Writer(std::ofstream& out) : out_(out) {}

    template <typename T>
    void pod(const T& value) {
        static_assert(std::is_trivially_copyable_v<T>);
        out_.write(reinterpret_cast<const char*>(&value), sizeof(T));
    }
    void u32(std::uint32_t v) { pod(v); }
    void u64(std::uint64_t v) { pod(v); }
    void f64(double v) { pod(v); }
    void str(const std::string& s) {
        u32(static_cast<std::uint32_t>(s.size()));
        out_.write(s.data(), static_cast<std::streamsize>(s.size()));
    }
    template <typename T>
    void vec(const std::vector<T>& v) {
        static_assert(std::is_trivially_copyable_v<T>);
        u64(v.size());
        if (!v.empty()) out_.write(reinterpret_cast<const char*>(v.data()), static_cast<std::streamsize>(v.size() * sizeof(T)));
    }

private:
    std::ofstream& out_;
};

class Reader {
public:
    explicit Reader(std::ifstream& in) : in_(in) {
        const std::streampos here = in_.tellg();
        in_.seekg(0, std::ios::end);
        size_ = static_cast<std::uint64_t>(in_.tellg());
        in_.seekg(here);
    }

    // Bytes left in the file: no count may promise more data than this.
    [[nodiscard]] std::uint64_t remaining() {
        return size_ - static_cast<std::uint64_t>(in_.tellg());
    }

    template <typename T>
    T pod() {
        static_assert(std::is_trivially_copyable_v<T>);
        T value{};
        in_.read(reinterpret_cast<char*>(&value), sizeof(T));
        if (!in_) throw std::runtime_error("unexpected end of file");
        return value;
    }
    std::uint32_t u32() { return pod<std::uint32_t>(); }
    std::uint64_t u64() { return pod<std::uint64_t>(); }
    double f64() { return pod<double>(); }
    std::string str() {
        const std::uint32_t size = u32();
        if (size > kMaxString || size > remaining()) throw std::runtime_error("string too long");
        std::string s(size, '\0');
        in_.read(s.data(), static_cast<std::streamsize>(size));
        if (!in_) throw std::runtime_error("unexpected end of file");
        return s;
    }
    std::uint64_t count() {
        const std::uint64_t n = u64();
        if (n > kMaxElements) throw std::runtime_error("element count out of range");
        return n;
    }
    template <typename T>
    std::vector<T> vec() {
        const std::uint64_t n = count();
        if (n * sizeof(T) > remaining()) throw std::runtime_error("array larger than the file");
        std::vector<T> v(static_cast<std::size_t>(n));
        if (n > 0) in_.read(reinterpret_cast<char*>(v.data()), static_cast<std::streamsize>(n * sizeof(T)));
        if (!in_) throw std::runtime_error("unexpected end of file");
        return v;
    }

private:
    std::ifstream& in_;
    std::uint64_t size_ = 0;
};

struct RingRecord {
    std::uint32_t first;
    std::uint32_t count;
    std::uint32_t hole;
};

void write_bounds(Writer& w, const geo::Bounds& b) {
    w.f64(b.min_lon);
    w.f64(b.min_lat);
    w.f64(b.max_lon);
    w.f64(b.max_lat);
}

geo::Bounds read_bounds(Reader& r) {
    geo::Bounds b;
    b.min_lon = r.f64();
    b.min_lat = r.f64();
    b.max_lon = r.f64();
    b.max_lat = r.f64();
    return b;
}

void check_range(std::uint64_t first, std::uint64_t count, std::uint64_t size, const char* what) {
    if (first > size || count > size - first) throw std::runtime_error(std::string(what) + " range out of bounds");
}

void validate_layer(const geo::MapLayer& layer) {
    const std::uint32_t vertices = layer.vertex_count();
    for (const geo::RingRange& ring : layer.rings) check_range(ring.first, ring.count, vertices, "ring");
    for (const std::uint32_t i : layer.fill_indices) {
        if (i >= vertices) throw std::runtime_error("fill index out of bounds");
    }
    for (const std::uint32_t i : layer.outline_indices) {
        if (i >= vertices) throw std::runtime_error("outline index out of bounds");
    }
    if (layer.fill_indices.size() % 3 != 0) throw std::runtime_error("fill indices are not triangles");
    if (layer.outline_indices.size() % 2 != 0) throw std::runtime_error("outline indices are not segments");
    for (const float c : layer.coords) {
        if (!std::isfinite(c)) throw std::runtime_error("layer '" + layer.id + "' has a coordinate that is not finite");
    }
    for (const geo::MapFeature& f : layer.features) {
        check_range(f.ring_first, f.ring_count, layer.rings.size(), "feature ring");
        check_range(f.fill_first, f.fill_count, layer.fill_indices.size(), "feature fill");
        check_range(f.outline_first, f.outline_count, layer.outline_indices.size(), "feature outline");
    }
}

}  // namespace

std::vector<std::string> world_map_warnings(const WorldMap& map) {
    std::vector<std::string> out;
    const geo::MapLayer* layer = map.layer(layer_id::kProvinces);
    std::size_t asymmetric = 0;
    for (std::size_t i = 0; i < map.provinces.size(); ++i) {
        const ProvinceRecord& p = map.provinces[i];
        for (const std::uint32_t n : p.neighbors) {
            const auto& back = map.provinces[n].neighbors;
            if (std::find(back.begin(), back.end(), static_cast<std::uint32_t>(i)) == back.end()) ++asymmetric;
        }
        if (!(p.area_km2 > 0.0)) out.push_back("province '" + p.id + "' has no area");
        if (layer != nullptr && !layer->features[p.feature].bounds.expanded(0.01).contains(p.label_point)) {
            out.push_back("province '" + p.id + "' has its label point outside its bounds");
        }
    }
    if (asymmetric > 0) out.push_back(std::to_string(asymmetric) + " neighbour links are not mutual");
    std::size_t sea_asymmetric = 0, coast_asymmetric = 0;
    for (std::size_t i = 0; i < map.sea_zones.size(); ++i) {
        for (const SeaLink& l : map.sea_zones[i].links) {
            const auto& back = map.sea_zones[l.zone].links;
            if (std::none_of(back.begin(), back.end(), [&](const SeaLink& b) { return b.zone == i; })) ++sea_asymmetric;
        }
        for (const std::uint32_t c : map.sea_zones[i].coasts) {
            const auto& zs = map.provinces[c].sea_zones;
            if (std::find(zs.begin(), zs.end(), static_cast<std::uint32_t>(i)) == zs.end()) ++coast_asymmetric;
        }
        if (map.sea_zones[i].links.empty() && !map.sea_zones[i].isolated) out.push_back("sea zone '" + map.sea_zones[i].id + "' has no navigable link");
    }
    if (sea_asymmetric > 0) out.push_back(std::to_string(sea_asymmetric) + " sea links are not mutual");
    if (coast_asymmetric > 0) out.push_back(std::to_string(coast_asymmetric) + " coast links are not mutual");
    return out;
}

std::string write_world_map(const std::filesystem::path& path, const WorldMap& map) {
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    const std::filesystem::path temp = path.string() + ".tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out) return "cannot write " + temp.generic_string();
        Writer w(out);
        out.write(kMagic.data(), kMagic.size());
        w.u32(kWorldMapFormatVersion);
        w.u64(map.fingerprint);
        w.str(map.source_summary);

        w.u64(map.layers.size());
        for (const geo::MapLayer& layer : map.layers) {
            w.str(layer.id);
            w.u32(static_cast<std::uint32_t>(layer.kind));
            w.vec(layer.coords);
            std::vector<RingRecord> rings;
            rings.reserve(layer.rings.size());
            for (const geo::RingRange& r : layer.rings) rings.push_back({r.first, r.count, r.hole ? 1u : 0u});
            w.vec(rings);
            w.vec(layer.fill_indices);
            w.vec(layer.outline_indices);
            w.u64(layer.features.size());
            for (const geo::MapFeature& f : layer.features) {
                w.str(f.key);
                w.str(f.name);
                w.str(f.category);
                write_bounds(w, f.bounds);
                w.f64(f.area_km2);
                for (const std::uint32_t v : {f.ring_first, f.ring_count, f.fill_first, f.fill_count, f.outline_first,
                                               f.outline_count}) {
                    w.u32(v);
                }
            }
        }

        w.u64(map.provinces.size());
        for (const ProvinceRecord& p : map.provinces) {
            w.str(p.id);
            w.str(p.name);
            w.str(p.set_id);
            w.str(p.region);
            w.str(p.continent);
            w.str(p.boundary_status);
            w.str(p.generation_method);
            w.str(p.geometry_source);
            w.str(p.kind);
            w.str(p.created_at);
            w.str(p.modified_at);
            w.f64(p.seed.lon);
            w.f64(p.seed.lat);
            w.f64(p.label_point.lon);
            w.f64(p.label_point.lat);
            w.f64(p.area_km2);
            w.u32(p.feature);
            w.vec(p.neighbors);
            w.vec(p.sea_zones);
            w.u32(p.island_parts);
        }
        w.u64(map.labels.size());
        for (const MapLabel& l : map.labels) {
            w.str(l.text);
            w.str(l.kind);
            w.f64(l.at.lon);
            w.f64(l.at.lat);
            w.u32(static_cast<std::uint32_t>(l.rank));
            w.f64(l.area_km2);
        }
        w.u64(map.sea_zones.size());
        for (const SeaZoneRecord& z : map.sea_zones) {
            w.str(z.id);
            w.str(z.name);
            w.str(z.category);
            w.str(z.basin);
            w.str(z.boundary_status);
            w.u32(z.isolated ? 1u : 0u);
            w.f64(z.label_point.lon);
            w.f64(z.label_point.lat);
            w.f64(z.area_km2);
            w.u32(z.feature);
            w.u64(z.links.size());
            for (const SeaLink& l : z.links) {
                w.u32(l.zone);
                w.str(l.type);
                w.f64(l.passage_km);
                w.f64(l.at.lon);
                w.f64(l.at.lat);
                w.str(l.strait);
            }
            w.vec(z.coasts);
        }
        w.u64(map.straits.size());
        for (const StraitRecord& s : map.straits) {
            w.str(s.id);
            w.str(s.name);
            w.f64(s.at.lon);
            w.f64(s.at.lat);
            w.u32(s.zone_a);
            w.u32(s.zone_b);
            w.f64(s.width_km);
            w.str(s.position_source);
            w.vec(s.shores);
        }
        if (!out) return "write failed for " + temp.generic_string();
    }
    std::filesystem::rename(temp, path, ec);
    if (ec) {
        std::filesystem::remove(path, ec);
        std::filesystem::rename(temp, path, ec);
        if (ec) return "cannot replace " + path.generic_string() + ": " + ec.message();
    }
    return {};
}

std::optional<std::uint64_t> read_world_map_fingerprint(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return std::nullopt;
    std::array<char, 8> magic{};
    in.read(magic.data(), magic.size());
    if (!in || magic != kMagic) return std::nullopt;
    try {
        Reader r(in);
        if (r.u32() != kWorldMapFormatVersion) return std::nullopt;
        return r.u64();
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

std::optional<WorldMap> read_world_map(const std::filesystem::path& path, std::string& error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        error = path.generic_string() + ": file not found (run the importer, see README)";
        return std::nullopt;
    }
    try {
        std::array<char, 8> magic{};
        in.read(magic.data(), magic.size());
        if (!in || magic != kMagic) throw std::runtime_error("not an AETERNUM world map (bad magic)");
        Reader r(in);
        const std::uint32_t version = r.u32();
        if (version != kWorldMapFormatVersion) {
            throw std::runtime_error("format version " + std::to_string(version) + ", this build reads " +
                                     std::to_string(kWorldMapFormatVersion) + " (re-run the importer)");
        }
        WorldMap map;
        map.fingerprint = r.u64();
        map.source_summary = r.str();

        const std::uint64_t layer_count = r.count();
        for (std::uint64_t l = 0; l < layer_count; ++l) {
            geo::MapLayer layer;
            layer.id = r.str();
            const std::uint32_t kind = r.u32();
            if (kind > 1) throw std::runtime_error("unknown layer kind");
            layer.kind = static_cast<geo::LayerKind>(kind);
            layer.coords = r.vec<float>();
            if (layer.coords.size() % 2 != 0) throw std::runtime_error("odd coordinate count");
            for (const RingRecord& rec : r.vec<RingRecord>()) layer.rings.push_back({rec.first, rec.count, rec.hole != 0});
            layer.fill_indices = r.vec<std::uint32_t>();
            layer.outline_indices = r.vec<std::uint32_t>();
            const std::uint64_t feature_count = r.count();
            // Each feature record takes at least 76 bytes on disk.
            if (feature_count * 76 > r.remaining()) throw std::runtime_error("feature count larger than the file");
            layer.features.reserve(static_cast<std::size_t>(feature_count));
            for (std::uint64_t f = 0; f < feature_count; ++f) {
                geo::MapFeature feature;
                feature.key = r.str();
                feature.name = r.str();
                feature.category = r.str();
                feature.bounds = read_bounds(r);
                feature.area_km2 = r.f64();
                feature.ring_first = r.u32();
                feature.ring_count = r.u32();
                feature.fill_first = r.u32();
                feature.fill_count = r.u32();
                feature.outline_first = r.u32();
                feature.outline_count = r.u32();
                layer.features.push_back(std::move(feature));
            }
            validate_layer(layer);
            map.layers.push_back(std::move(layer));
        }

        const std::uint64_t province_count = r.count();
        if (province_count * 96 > r.remaining()) throw std::runtime_error("province count larger than the file");
        const geo::MapLayer* province_layer = map.layer(layer_id::kProvinces);
        for (std::uint64_t i = 0; i < province_count; ++i) {
            ProvinceRecord p;
            p.id = r.str();
            p.name = r.str();
            p.set_id = r.str();
            p.region = r.str();
            p.continent = r.str();
            p.boundary_status = r.str();
            p.generation_method = r.str();
            p.geometry_source = r.str();
            p.kind = r.str();
            p.created_at = r.str();
            p.modified_at = r.str();
            p.seed = {r.f64(), r.f64()};
            p.label_point = {r.f64(), r.f64()};
            p.area_km2 = r.f64();
            p.feature = r.u32();
            p.neighbors = r.vec<std::uint32_t>();
            p.sea_zones = r.vec<std::uint32_t>();
            p.island_parts = r.u32();
            if (province_layer == nullptr || p.feature >= province_layer->features.size()) {
                throw std::runtime_error("province '" + p.id + "' references a missing feature");
            }
            map.provinces.push_back(std::move(p));
        }
        std::unordered_set<std::string_view> ids;
        for (std::size_t i = 0; i < map.provinces.size(); ++i) {
            const ProvinceRecord& p = map.provinces[i];
            if (!ids.insert(p.id).second) throw std::runtime_error("duplicate province id '" + p.id + "'");
            for (const std::uint32_t n : p.neighbors) {
                if (n >= map.provinces.size()) throw std::runtime_error("province neighbor out of range");
                if (n == i) throw std::runtime_error("province '" + p.id + "' is listed as its own neighbour");
            }
        }
        const std::uint64_t label_count = r.count();
        if (label_count * 36 > r.remaining() + 1) throw std::runtime_error("label count larger than the file");
        for (std::uint64_t i = 0; i < label_count; ++i) {
            MapLabel l;
            l.text = r.str();
            l.kind = r.str();
            l.at = {r.f64(), r.f64()};
            l.rank = static_cast<int>(r.u32());
            l.area_km2 = r.f64();
            map.labels.push_back(std::move(l));
        }
        const geo::MapLayer* sea_layer = map.layer(layer_id::kSeaZones);
        const std::uint64_t zone_count = r.count();
        if (zone_count * 64 > r.remaining() + 1) throw std::runtime_error("sea zone count larger than the file");
        for (std::uint64_t i = 0; i < zone_count; ++i) {
            SeaZoneRecord z;
            z.id = r.str();
            z.name = r.str();
            z.category = r.str();
            z.basin = r.str();
            z.boundary_status = r.str();
            z.isolated = r.u32() != 0;
            z.label_point = {r.f64(), r.f64()};
            z.area_km2 = r.f64();
            z.feature = r.u32();
            if (sea_layer == nullptr || z.feature >= sea_layer->features.size()) {
                throw std::runtime_error("sea zone '" + z.id + "' references a missing feature");
            }
            const std::uint64_t links = r.count();
            if (links * 40 > r.remaining() + 1) throw std::runtime_error("sea link count larger than the file");
            for (std::uint64_t k = 0; k < links; ++k) {
                SeaLink l;
                l.zone = r.u32();
                l.type = r.str();
                l.passage_km = r.f64();
                l.at = {r.f64(), r.f64()};
                l.strait = r.str();
                z.links.push_back(std::move(l));
            }
            z.coasts = r.vec<std::uint32_t>();
            map.sea_zones.push_back(std::move(z));
        }
        const std::uint64_t strait_count = r.count();
        if (strait_count * 56 > r.remaining() + 1) throw std::runtime_error("strait count larger than the file");
        for (std::uint64_t i = 0; i < strait_count; ++i) {
            StraitRecord s;
            s.id = r.str();
            s.name = r.str();
            s.at = {r.f64(), r.f64()};
            s.zone_a = r.u32();
            s.zone_b = r.u32();
            s.width_km = r.f64();
            s.position_source = r.str();
            s.shores = r.vec<std::uint32_t>();
            map.straits.push_back(std::move(s));
        }
        // Critical: every reference between provinces, zones and straits.
        std::unordered_set<std::string_view> zone_ids;
        for (std::size_t i = 0; i < map.sea_zones.size(); ++i) {
            const SeaZoneRecord& z = map.sea_zones[i];
            if (!zone_ids.insert(z.id).second || ids.contains(z.id)) throw std::runtime_error("duplicate zone id '" + z.id + "'");
            for (const SeaLink& l : z.links) {
                if (l.zone >= map.sea_zones.size() || l.zone == i) throw std::runtime_error("sea zone '" + z.id + "' has an invalid link");
            }
            for (const std::uint32_t c : z.coasts) {
                if (c >= map.provinces.size()) throw std::runtime_error("sea zone '" + z.id + "' lists a missing coastal province");
            }
        }
        for (const ProvinceRecord& p : map.provinces) {
            for (const std::uint32_t z : p.sea_zones) {
                if (z >= map.sea_zones.size()) throw std::runtime_error("province '" + p.id + "' lists a missing sea zone");
            }
        }
        for (const StraitRecord& s : map.straits) {
            if (s.zone_a >= map.sea_zones.size() || s.zone_b >= map.sea_zones.size()) {
                throw std::runtime_error("strait '" + s.id + "' refers to a missing sea zone");
            }
            for (const std::uint32_t c : s.shores) {
                if (c >= map.provinces.size()) throw std::runtime_error("strait '" + s.id + "' lists a missing province");
            }
        }
        return map;
    } catch (const std::exception& e) {
        error = path.generic_string() + ": " + e.what();
        return std::nullopt;
    }
}

}  // namespace aeternum::world

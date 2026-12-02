// Static geographic environment (docs/environment.md): the GeoTIFF reader, the
// .aeenv format, the terrain rules and the import pipeline on a small synthetic
// world whose rasters, rivers and widths are written by the test; then the
// checks on the real database, skipped when it has not been imported.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <functional>
#include <map>
#include <optional>
#include <set>

#include "geodata/grib.hpp"
#include "geodata/geotiff.hpp"
#include "importer/environment.hpp"
#include "test_support.hpp"
#include "world/climate.hpp"
#include "world/environment.hpp"
#include "world/world_map_io.hpp"

using namespace aeternum;

namespace {

// ------------------------------------------------------------------ writers
void put16(std::vector<std::uint8_t>& b, std::uint16_t v) {
    b.push_back(static_cast<std::uint8_t>(v & 0xFF));
    b.push_back(static_cast<std::uint8_t>(v >> 8));
}
void put32(std::vector<std::uint8_t>& b, std::uint32_t v) {
    for (int k = 0; k < 4; ++k) b.push_back(static_cast<std::uint8_t>((v >> (8 * k)) & 0xFF));
}
void set32(std::vector<std::uint8_t>& b, std::size_t at, std::uint32_t v) {
    for (int k = 0; k < 4; ++k) b[at + static_cast<std::size_t>(k)] = static_cast<std::uint8_t>((v >> (8 * k)) & 0xFF);
}

// A zlib stream of "stored" blocks: valid DEFLATE without a compressor.
std::vector<std::uint8_t> zlib_stored(const std::vector<std::uint8_t>& data) {
    std::vector<std::uint8_t> z{0x78, 0x01};
    std::size_t at = 0;
    do {
        const std::size_t n = std::min<std::size_t>(65535, data.size() - at);
        z.push_back(at + n == data.size() ? 1 : 0);
        put16(z, static_cast<std::uint16_t>(n));
        put16(z, static_cast<std::uint16_t>(~n & 0xFFFF));
        z.insert(z.end(), data.begin() + static_cast<std::ptrdiff_t>(at), data.begin() + static_cast<std::ptrdiff_t>(at + n));
        at += n;
    } while (at < data.size());
    std::uint32_t a = 1, b = 0;
    for (const std::uint8_t c : data) {
        a = (a + c) % 65521;
        b = (b + a) % 65521;
    }
    const std::uint32_t adler = (b << 16) | a;
    for (int k = 3; k >= 0; --k) z.push_back(static_cast<std::uint8_t>((adler >> (8 * k)) & 0xFF));
    return z;
}

std::vector<std::uint8_t> packbits_literal(const std::vector<std::uint8_t>& data) {
    std::vector<std::uint8_t> out;
    for (std::size_t at = 0; at < data.size(); at += 128) {
        const std::size_t n = std::min<std::size_t>(128, data.size() - at);
        out.push_back(static_cast<std::uint8_t>(n - 1));
        out.insert(out.end(), data.begin() + static_cast<std::ptrdiff_t>(at), data.begin() + static_cast<std::ptrdiff_t>(at + n));
    }
    return out;
}

struct TiffOptions {
    int bits = 32;            // 32 float, 16 or 8 unsigned
    int compression = 8;      // 1, 8 (stored DEFLATE) or 32773 (PackBits)
    int predictor = 1;        // 1, 2 (8 bit) or 3 (float)
    int tile = 0;             // 0: one strip per 16 rows
    std::optional<double> nodata;
    bool pixel_is_point = false;
    std::string metadata;     // GDAL metadata (tag 42112)
};
struct Level {
    int width, height;
    std::vector<float> values;
};

// Classic little-endian GeoTIFF: blocks of each level, then its IFD.
std::vector<std::uint8_t> geotiff(const std::vector<Level>& levels, double west, double north, double px, double py, const TiffOptions& o) {
    std::vector<std::uint8_t> f{'I', 'I', 42, 0, 0, 0, 0, 0};
    std::size_t next_pointer = 4;
    const std::size_t sample = static_cast<std::size_t>(o.bits / 8);
    for (std::size_t li = 0; li < levels.size(); ++li) {
        const Level& lv = levels[li];
        const int bw = o.tile > 0 ? o.tile : lv.width, bh = o.tile > 0 ? o.tile : 16;
        const int across = (lv.width + bw - 1) / bw, down = (lv.height + bh - 1) / bh;
        std::vector<std::uint32_t> offsets, counts;
        for (int by = 0; by < down; ++by)
            for (int bx = 0; bx < across; ++bx) {
                const int rows = o.tile > 0 ? bh : std::min(bh, lv.height - by * bh);
                std::vector<std::uint8_t> raw;
                for (int r = 0; r < rows; ++r) {
                    std::vector<std::uint8_t> row;
                    for (int c = 0; c < bw; ++c) {
                        const int x = bx * bw + c, y = by * bh + r;
                        const float v = (x < lv.width && y < lv.height) ? lv.values[static_cast<std::size_t>(y) * static_cast<std::size_t>(lv.width) + static_cast<std::size_t>(x)] : 0.0f;
                        if (o.bits == 8) {
                            row.push_back(static_cast<std::uint8_t>(v));
                        } else if (o.bits == 16) {
                            put16(row, static_cast<std::uint16_t>(v));
                        } else {
                            std::uint8_t b[4];
                            std::memcpy(b, &v, 4);
                            row.insert(row.end(), b, b + 4);
                        }
                    }
                    if (o.predictor == 2) {
                        for (std::size_t c = row.size() - 1; c > 0; --c) row[c] = static_cast<std::uint8_t>(row[c] - row[c - 1]);
                    } else if (o.predictor == 3) {
                        std::vector<std::uint8_t> planes(row.size());
                        for (std::size_t c = 0; c < static_cast<std::size_t>(bw); ++c)
                            for (std::size_t k = 0; k < sample; ++k) planes[(sample - 1 - k) * static_cast<std::size_t>(bw) + c] = row[c * sample + k];
                        for (std::size_t c = planes.size() - 1; c > 0; --c) planes[c] = static_cast<std::uint8_t>(planes[c] - planes[c - 1]);
                        row = planes;
                    }
                    raw.insert(raw.end(), row.begin(), row.end());
                }
                const std::vector<std::uint8_t> packed = o.compression == 8 ? zlib_stored(raw) : o.compression == 32773 ? packbits_literal(raw) : raw;
                offsets.push_back(static_cast<std::uint32_t>(f.size()));
                counts.push_back(static_cast<std::uint32_t>(packed.size()));
                f.insert(f.end(), packed.begin(), packed.end());
            }
        struct E {
            std::uint16_t tag, type;
            std::uint32_t count;
            std::vector<std::uint8_t> bytes;
        };
        std::vector<E> e;
        auto shorts = [](std::initializer_list<std::uint16_t> v) {
            std::vector<std::uint8_t> b;
            for (auto x : v) put16(b, x);
            return b;
        };
        auto longs = [](const std::vector<std::uint32_t>& v) {
            std::vector<std::uint8_t> b;
            for (auto x : v) put32(b, x);
            return b;
        };
        auto doubles = [](std::initializer_list<double> v) {
            std::vector<std::uint8_t> b;
            for (double x : v) {
                std::uint8_t d[8];
                std::memcpy(d, &x, 8);
                b.insert(b.end(), d, d + 8);
            }
            return b;
        };
        e.push_back({256, 4, 1, longs({static_cast<std::uint32_t>(lv.width)})});
        e.push_back({257, 4, 1, longs({static_cast<std::uint32_t>(lv.height)})});
        e.push_back({258, 3, 1, shorts({static_cast<std::uint16_t>(o.bits)})});
        e.push_back({259, 3, 1, shorts({static_cast<std::uint16_t>(o.compression)})});
        e.push_back({262, 3, 1, shorts({1})});
        if (o.tile == 0) e.push_back({273, 4, static_cast<std::uint32_t>(offsets.size()), longs(offsets)});
        e.push_back({277, 3, 1, shorts({1})});
        if (o.tile == 0) e.push_back({278, 4, 1, longs({static_cast<std::uint32_t>(bh)})});
        if (o.tile == 0) e.push_back({279, 4, static_cast<std::uint32_t>(counts.size()), longs(counts)});
        e.push_back({284, 3, 1, shorts({1})});
        if (o.predictor != 1) e.push_back({317, 3, 1, shorts({static_cast<std::uint16_t>(o.predictor)})});
        if (o.tile > 0) {
            e.push_back({322, 3, 1, shorts({static_cast<std::uint16_t>(bw)})});
            e.push_back({323, 3, 1, shorts({static_cast<std::uint16_t>(bh)})});
            e.push_back({324, 4, static_cast<std::uint32_t>(offsets.size()), longs(offsets)});
            e.push_back({325, 4, static_cast<std::uint32_t>(counts.size()), longs(counts)});
        }
        e.push_back({339, 3, 1, shorts({static_cast<std::uint16_t>(o.bits == 32 ? 3 : 1)})});
        if (li == 0) {
            const double shift = o.pixel_is_point ? 0.5 : 0.0;
            e.push_back({33550, 12, 3, doubles({px, py, 0})});
            e.push_back({33922, 12, 6, doubles({0, 0, 0, west + shift * px, north - shift * py, 0})});
            e.push_back({34735, 3, 8, shorts({1, 1, 0, 1, 1025, 0, 1, static_cast<std::uint16_t>(o.pixel_is_point ? 2 : 1)})});
            if (!o.metadata.empty()) {
                std::vector<std::uint8_t> b(o.metadata.begin(), o.metadata.end());
                b.push_back(0);
                e.push_back({42112, 2, static_cast<std::uint32_t>(b.size()), b});
            }
            if (o.nodata) {
                std::string s = std::to_string(*o.nodata);
                std::vector<std::uint8_t> b(s.begin(), s.end());
                b.push_back(0);
                e.push_back({42113, 2, static_cast<std::uint32_t>(b.size()), b});
            }
        }
        while (f.size() % 2) f.push_back(0);
        const std::size_t ifd = f.size();
        set32(f, next_pointer, static_cast<std::uint32_t>(ifd));
        std::size_t data = ifd + 2 + 12 * e.size() + 4;
        std::vector<std::uint8_t> area;
        put16(f, static_cast<std::uint16_t>(e.size()));
        for (const E& x : e) {
            put16(f, x.tag);
            put16(f, x.type);
            put32(f, x.count);
            if (x.bytes.size() <= 4) {
                std::vector<std::uint8_t> v = x.bytes;
                v.resize(4, 0);
                f.insert(f.end(), v.begin(), v.end());
            } else {
                put32(f, static_cast<std::uint32_t>(data + area.size()));
                area.insert(area.end(), x.bytes.begin(), x.bytes.end());
                if (area.size() % 2) area.push_back(0);
            }
        }
        next_pointer = f.size();
        put32(f, 0);
        f.insert(f.end(), area.begin(), area.end());
    }
    return f;
}

void save(const std::filesystem::path& p, const std::vector<std::uint8_t>& bytes) {
    std::filesystem::create_directories(p.parent_path());
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

// GRWL-like polyline shapefile (.shp, .dbf, .prj) with width_med_ and lakeFlag.
struct Polyline {
    std::vector<geo::LonLat> points;
    double width;
    int lake;
};
void write_grwl(const std::filesystem::path& shp, const std::vector<Polyline>& lines) {
    std::vector<std::uint8_t> s(100, 0);
    auto be32 = [](std::vector<std::uint8_t>& b, std::size_t at, std::uint32_t v) {
        for (int k = 0; k < 4; ++k) b[at + static_cast<std::size_t>(k)] = static_cast<std::uint8_t>((v >> (8 * (3 - k))) & 0xFF);
    };
    be32(s, 0, 9994);
    set32(s, 28, 1000);
    set32(s, 32, 3);
    for (std::size_t i = 0; i < lines.size(); ++i) {
        std::vector<std::uint8_t> c;
        put32(c, 3);
        for (int k = 0; k < 4; ++k) {
            double z = 0;
            std::uint8_t d[8];
            std::memcpy(d, &z, 8);
            c.insert(c.end(), d, d + 8);
        }
        put32(c, 1);
        put32(c, static_cast<std::uint32_t>(lines[i].points.size()));
        put32(c, 0);
        for (const auto& p : lines[i].points)
            for (double v : {p.lon, p.lat}) {
                std::uint8_t d[8];
                std::memcpy(d, &v, 8);
                c.insert(c.end(), d, d + 8);
            }
        std::vector<std::uint8_t> head(8, 0);
        be32(head, 0, static_cast<std::uint32_t>(i + 1));
        be32(head, 4, static_cast<std::uint32_t>(c.size() / 2));
        s.insert(s.end(), head.begin(), head.end());
        s.insert(s.end(), c.begin(), c.end());
    }
    be32(s, 24, static_cast<std::uint32_t>(s.size() / 2));
    save(shp, s);
    // dBASE III with two numeric fields.
    std::vector<std::uint8_t> d{3, 126, 1, 1};
    put32(d, static_cast<std::uint32_t>(lines.size()));
    const std::uint16_t header = 32 + 2 * 32 + 1, record = 1 + 19 + 19;
    put16(d, header);
    put16(d, record);
    d.resize(32, 0);
    for (const char* name : {"width_med_", "lakeFlag"}) {
        std::vector<std::uint8_t> fdesc(32, 0);
        std::memcpy(fdesc.data(), name, std::strlen(name));
        fdesc[11] = 'N';
        fdesc[16] = 19;
        fdesc[17] = 6;
        d.insert(d.end(), fdesc.begin(), fdesc.end());
    }
    d.push_back(0x0D);
    for (const auto& l : lines) {
        d.push_back(' ');
        for (double v : {l.width, static_cast<double>(l.lake)}) {
            char buf[32];
            std::snprintf(buf, sizeof buf, "%19.6f", v);
            d.insert(d.end(), buf, buf + 19);
        }
    }
    d.push_back(0x1A);
    save(std::filesystem::path(shp).replace_extension(".dbf"), d);
    test::write_file(std::filesystem::path(shp).replace_extension(".prj"),
                     "GEOGCS[\"GCS_WGS_1984\",DATUM[\"D_WGS_1984\",SPHEROID[\"WGS_1984\",6378137.0,298.257223563]],PRIMEM[\"Greenwich\",0.0],UNIT[\"Degree\",0.0174532925199433]]");
}

// ---------------------------------------------------------------- the world
// Provinces (lon x lat):
//   plain    0-1 x 0-1   flat 50 m
//   ridge    1-2 x 0-1   1500-2300 m, rough
//   plateau  0-1 x 1-2   flat 900 m
//   ice      1-2 x 1-2   flat 2800 m, continent antarctica
//   coast    2.15-2.4 x 0-1, flat 400 m between seas 3000 m deep (2.0-2.15, 2.4-3)
//   islet    a speck at 2.7, 0.5 on a cell raised to 5 m; islet2 at 2.7, 1.5 on sea
//   edge     2.9-3.1 x 1.2-1.4, 200 m: half outside every raster
//   cap      2.15-2.4 x 1.1-1.9, flat 1200 m under permanent ice
struct SyntheticWorld {
    world::WorldMap map;
    std::filesystem::path dir;
    importer::EnvironmentInputs in;

    std::uint16_t add(const std::string& id, std::vector<geo::LonLat> ring, geo::LonLat label, const std::string& continent = "europe") {
        geo::MapLayer& layer = map.layers.back();
        geo::MapFeature f;
        f.key = id;
        f.ring_first = static_cast<std::uint32_t>(layer.rings.size());
        f.ring_count = 1;
        geo::RingRange r;
        r.first = layer.vertex_count();
        r.count = static_cast<std::uint32_t>(ring.size());
        f.bounds = {ring[0].lon, ring[0].lat, ring[0].lon, ring[0].lat};
        for (const auto& p : ring) {
            layer.coords.push_back(static_cast<float>(p.lon));
            layer.coords.push_back(static_cast<float>(p.lat));
            f.bounds.min_lon = std::min(f.bounds.min_lon, p.lon);
            f.bounds.max_lon = std::max(f.bounds.max_lon, p.lon);
            f.bounds.min_lat = std::min(f.bounds.min_lat, p.lat);
            f.bounds.max_lat = std::max(f.bounds.max_lat, p.lat);
        }
        layer.rings.push_back(r);
        world::ProvinceRecord p;
        p.id = id;
        p.name = id;
        p.continent = continent;
        p.label_point = label;
        p.feature = static_cast<std::uint32_t>(layer.features.size());
        p.area_km2 = std::abs((f.bounds.max_lon - f.bounds.min_lon) * (f.bounds.max_lat - f.bounds.min_lat)) * 111.2 * 111.2 *
                     std::cos((f.bounds.min_lat + f.bounds.max_lat) / 2 * 3.14159265358979 / 180);
        layer.features.push_back(f);
        map.provinces.push_back(p);
        return static_cast<std::uint16_t>(map.provinces.size() - 1);
    }
    void link(std::uint16_t a, std::uint16_t b) {
        map.provinces[a].neighbors.push_back(b);
        map.provinces[b].neighbors.push_back(a);
    }
    static std::vector<geo::LonLat> box(double x0, double y0, double x1, double y1) { return {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}}; }

    // The 30" cell under the islet's label point (2.7, 0.5): centre (2.70417, 0.49583).
    static bool islet_cell(double lon, double lat) { return std::abs(lon - 2.704167) < 0.003 && std::abs(lat - 0.495833) < 0.003; }
    static bool edge_land(double lon, double lat) { return lon >= 2.85 && lat >= 1.2 && lat <= 1.4; }
    static float elevation(double lon, double lat) {
        if (edge_land(lon, lat)) return 200.0f;
        if (lon >= 2.4 || lon < 2.15) {
            if (lon >= 2.0) return islet_cell(lon, lat) ? 5.0f : -3000.0f;
        } else {
            return (lat > 1.1 && lat < 1.9) ? 1200.0f : 400.0f;
        }
        if (lon < 1.0) return lat < 1.0 ? 50.0f : 900.0f;
        if (lat >= 1.0) return 2800.0f;
        return static_cast<float>(1900 + 400 * std::sin(lon * 60) * std::cos(lat * 60));
    }
    static int koppen(double lon, double lat) {
        if (lon >= 2.0) return (std::abs(lon - 2.7) < 0.02 && std::abs(lat - 0.5) < 0.02 && !islet_cell(lon, lat)) ? 9 : 0;
        if (lon < 1.0) return lat < 1.0 ? 15 : 7;
        if (lat >= 1.0) return 30;
        return lat < 0.5 ? 27 : 29;
    }
    static int worldcover(double lon, double lat) {
        if (edge_land(lon, lat)) return 10;
        if (lon < 1.0 && lat < 1.0) return lon < 0.3 ? 80 : 40;
        if (lon < 1.0) return lat > 1.5 ? 90 : 30;
        if (lon < 2.0 && lat < 1.0) return lat > 0.5 ? 70 : 60;
        if (lon < 2.0) return 0;  // the ice province: no data
        if (lon >= 2.15 && lon < 2.4) return (lat > 1.1 && lat < 1.9) ? 70 : 10;
        return 0;
    }

    explicit SyntheticWorld(const std::string& name) {
        dir = test::temp_dir("environment_" + name);
        std::filesystem::remove_all(dir);
        std::filesystem::create_directories(dir);
        map.fingerprint = 42;
        geo::MapLayer layer;
        layer.id = "provinces";
        map.layers.push_back(layer);
        const auto plain = add("plain", box(0, 0, 1, 1), {0.5, 0.5});
        const auto ridge = add("ridge", box(1, 0, 2, 1), {1.5, 0.5});
        const auto plateau = add("plateau", box(0, 1, 1, 2), {0.5, 1.5});
        const auto ice = add("ice", box(1, 1, 2, 2), {1.5, 1.5}, "antarctica");
        add("coast", box(2.15, 0, 2.4, 1), {2.3, 0.5});
        add("islet", box(2.6995, 0.4995, 2.7005, 0.5005), {2.7, 0.5});
        add("islet2", box(2.6995, 1.4995, 2.7005, 1.5005), {2.7, 1.5});
        add("edge", box(2.9, 1.2, 3.1, 1.4), {3.0, 1.3});
        add("cap", box(2.15, 1.1, 2.4, 1.9), {2.3, 1.5});
        link(plain, ridge);
        link(plain, plateau);
        link(ridge, ice);
        link(plateau, ice);

        in.manifest = dir / "missing_manifest.json";
        in.etopo = dir / "etopo.tif";
        in.koppen = dir / "kg.tif";
        in.koppen_confidence = dir / "kgc.tif";
        in.glo90_dir = dir / "glo90";
        in.worldcover_dir = dir / "worldcover";
        in.rivers = dir / "rivers.geojson";
        in.grwl = dir / "grwl" / "GRWL_summaryStats.shp";
        in.chelsa_dir = dir / "chelsa";

        const double cell = 1.0 / 120;
        Level e{360, 240, {}}, k{360, 240, {}}, kc{360, 240, {}};
        for (int j = 0; j < 240; ++j)
            for (int i = 0; i < 360; ++i) {
                const double lon = (i + 0.5) * cell, lat = 2 - (j + 0.5) * cell;
                e.values.push_back(elevation(lon, lat));
                k.values.push_back(static_cast<float>(koppen(lon, lat)));
                kc.values.push_back(80);
            }
        TiffOptions fo;
        fo.predictor = 3;
        fo.tile = 64;
        fo.nodata = -99999;
        save(in.etopo, geotiff({e}, 0, 2, cell, cell, fo));
        TiffOptions ko;
        ko.bits = 8;
        ko.compression = 32773;
        save(in.koppen, geotiff({k}, 0, 2, cell, cell, ko));
        save(in.koppen_confidence, geotiff({kc}, 0, 2, cell, cell, ko));
        // GLO-90 tile 1-2 E x 0-1 N at 9": the ridge, with a notch 3 pixels wide at 0.5 N on its western edge.
        Level t{400, 400, {}};
        for (int j = 0; j < 400; ++j)
            for (int i = 0; i < 400; ++i) {
                const double lon = 1 + (i + 0.5) / 400, lat = 1 - (j + 0.5) / 400;
                t.values.push_back(std::abs(lat - 0.5) < 0.004 && lon < 1.01 ? 1000.0f : elevation(lon, lat));
            }
        TiffOptions go;
        go.predictor = 3;
        go.tile = 128;
        go.pixel_is_point = true;
        save(in.glo90_dir / importer::glo90_tile_name(0, 1), geotiff({t}, 1, 1, 1.0 / 400, 1.0 / 400, go));
        // WorldCover tile 0-3 x 0-3 with four overviews.
        std::vector<Level> wc;
        for (int n = 480; n >= 30; n /= 2) {
            Level lv{n, n, {}};
            for (int j = 0; j < n; ++j)
                for (int i = 0; i < n; ++i) lv.values.push_back(static_cast<float>(worldcover((i + 0.5) * 3.0 / n, 3 - (j + 0.5) * 3.0 / n)));
            wc.push_back(lv);
        }
        TiffOptions wo;
        wo.bits = 8;
        wo.predictor = 2;
        wo.tile = 32;
        save(in.worldcover_dir / importer::worldcover_tile_name(0, 0), geotiff(wc, 0, 3, 3.0 / 480, 3.0 / 480, wo));
        // A river crossing the plain-ridge leg at 0.7 E, one along the plain-plateau border.
        test::write_file(in.rivers, R"({"type":"FeatureCollection","features":[
 {"type":"Feature","properties":{"name":"Crossed","scalerank":5,"featurecla":"River"},"geometry":{"type":"LineString","coordinates":[[0.7,0.1],[0.7,0.9]]}},
 {"type":"Feature","properties":{"name":"Border","scalerank":8,"featurecla":"River"},"geometry":{"type":"LineString","coordinates":[[0.05,1.01],[0.95,1.01]]}},
 {"type":"Feature","properties":{"name":"Lake line","scalerank":3,"featurecla":"Lake Centerline"},"geometry":{"type":"LineString","coordinates":[[0.5,0.2],[0.6,0.8]]}}]})");
        write_grwl(in.grwl, {{{{0.7, 0.1}, {0.7, 0.5}, {0.7, 0.9}}, 250, 0}, {{{0.05, 1.01}, {0.5, 1.01}, {0.95, 1.01}}, 120, 0}, {{{0.4, 0.4}, {0.6, 0.6}}, 900, 1}});
    }
    [[nodiscard]] std::size_t index(const std::string& id) const {
        for (std::size_t i = 0; i < map.provinces.size(); ++i)
            if (map.provinces[i].id == id) return i;
        return static_cast<std::size_t>(-1);
    }
    [[nodiscard]] const world::LinkEnvironment* find_link(const world::EnvironmentDb& db, const std::string& a, const std::string& b) const {
        const auto x = static_cast<std::uint16_t>(std::min(index(a), index(b))), y = static_cast<std::uint16_t>(std::max(index(a), index(b)));
        for (const auto& l : db.links)
            if (l.a == x && l.b == y) return &l;
        return nullptr;
    }
};

}  // namespace

// ================================================================ GeoTIFF reader

TEST(GeoTiff, ReadsTiledDeflateFloatsWithTheFloatingPointPredictor) {
    const auto dir = test::temp_dir("geotiff_float");
    Level lv{70, 50, {}};
    for (int i = 0; i < 70 * 50; ++i) lv.values.push_back(static_cast<float>(i) * 0.5f - 100.0f);
    TiffOptions o;
    o.predictor = 3;
    o.tile = 32;
    save(dir / "f.tif", geotiff({lv}, 10, 50, 0.1, 0.2, o));
    std::string error;
    auto t = geodata::GeoTiff::open(dir / "f.tif", error);
    ASSERT_TRUE(t) << error;
    EXPECT_DOUBLE_EQ(t->west(), 10);
    EXPECT_DOUBLE_EQ(t->north(), 50);
    auto rows = t->read_rows(0, 10, 3, error);
    ASSERT_TRUE(rows) << error;
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 70; ++c) EXPECT_EQ((*rows)[static_cast<std::size_t>(r * 70 + c)], lv.values[static_cast<std::size_t>((10 + r) * 70 + c)]);
}

TEST(GeoTiff, ReadsPackBitsAndHorizontalPredictorStripsAndOverviews) {
    const auto dir = test::temp_dir("geotiff_byte");
    std::vector<Level> levels;
    for (int n : {40, 20, 10}) {
        Level lv{n, n, {}};
        for (int i = 0; i < n * n; ++i) lv.values.push_back(static_cast<float>((i * 7 + n) % 251));
        levels.push_back(lv);
    }
    TiffOptions o;
    o.bits = 8;
    o.compression = 32773;
    save(dir / "p.tif", geotiff(levels, 0, 0, 1, 1, o));
    o.compression = 8;
    o.predictor = 2;
    o.tile = 16;
    save(dir / "d.tif", geotiff(levels, 0, 0, 1, 1, o));
    for (const char* name : {"p.tif", "d.tif"}) {
        std::string error;
        auto t = geodata::GeoTiff::open(dir / name, error);
        ASSERT_TRUE(t) << error;
        ASSERT_EQ(t->levels().size(), 3u);
        EXPECT_DOUBLE_EQ(t->pixel_x(2), 4.0);  // an overview shares the extent of the image
        for (int level = 0; level < 3; ++level) {
            auto all = t->read_rows(level, 0, levels[static_cast<std::size_t>(level)].height, error);
            ASSERT_TRUE(all) << error;
            EXPECT_EQ(*all, levels[static_cast<std::size_t>(level)].values) << name << " level " << level;
        }
    }
}

TEST(GeoTiff, PixelIsPointMovesTheEdgeHalfAPixel) {
    const auto dir = test::temp_dir("geotiff_point");
    TiffOptions o;
    o.pixel_is_point = true;
    save(dir / "pt.tif", geotiff({{4, 4, std::vector<float>(16, 1)}}, 11, 48, 0.25, 0.25, o));
    std::string error;
    auto t = geodata::GeoTiff::open(dir / "pt.tif", error);
    ASSERT_TRUE(t) << error;
    EXPECT_DOUBLE_EQ(t->west(), 11);  // the writer put the tie point on the centre of the first pixel
    EXPECT_DOUBLE_EQ(t->north(), 48);
}

TEST(GeoTiff, ReadsBigTiffWithTilesOf16BitsAndItsMetadata) {
    // 2 x 2 pixels in one 2 x 2 tile, predictor 2, stored DEFLATE: the layout of the CHELSA files.
    const std::vector<std::uint16_t> values{1000, 1003, 65535, 7};
    std::vector<std::uint8_t> raw;
    for (std::size_t row = 0; row < 2; ++row) {
        put16(raw, values[row * 2]);
        put16(raw, static_cast<std::uint16_t>(values[row * 2 + 1] - values[row * 2]));
    }
    const std::vector<std::uint8_t> packed = zlib_stored(raw);
    const std::string meta = "<GDALMetadata><Item name=\"variable\">tas</Item></GDALMetadata>";
    const std::string nodata = "65535";
    std::vector<std::uint8_t> f{'I', 'I', 43, 0, 8, 0, 0, 0};
    const auto put64 = [](std::vector<std::uint8_t>& b, std::uint64_t v) {
        for (int k = 0; k < 8; ++k) b.push_back(static_cast<std::uint8_t>(v >> (8 * k)));
    };
    const std::uint64_t ifd = 16;
    put64(f, ifd);
    struct E {
        std::uint16_t tag, type;
        std::uint64_t count;
        std::vector<std::uint8_t> bytes;
    };
    const auto one16 = [](std::uint16_t v) { std::vector<std::uint8_t> b; put16(b, v); return b; };
    const auto one64 = [&](std::uint64_t v) { std::vector<std::uint8_t> b; put64(b, v); return b; };
    const auto doubles = [](std::initializer_list<double> v) {
        std::vector<std::uint8_t> b;
        for (double x : v) {
            std::uint8_t d[8];
            std::memcpy(d, &x, 8);
            b.insert(b.end(), d, d + 8);
        }
        return b;
    };
    std::vector<E> e{{256, 3, 1, one16(2)}, {257, 3, 1, one16(2)}, {258, 3, 1, one16(16)}, {259, 3, 1, one16(8)}, {277, 3, 1, one16(1)}, {317, 3, 1, one16(2)},
                     {322, 3, 1, one16(2)}, {323, 3, 1, one16(2)}, {324, 16, 1, {}}, {325, 16, 1, one64(packed.size())}, {339, 3, 1, one16(1)},
                     {33550, 12, 3, doubles({0.5, 0.5, 0})}, {33922, 12, 6, doubles({0, 0, 0, -10, 20, 0})},
                     {42112, 2, meta.size() + 1, {}}, {42113, 2, nodata.size() + 1, {}}};
    e[13].bytes.assign(meta.begin(), meta.end());
    e[13].bytes.push_back(0);
    e[14].bytes.assign(nodata.begin(), nodata.end());
    e[14].bytes.push_back(0);
    std::uint64_t area = ifd + 8 + 20 * e.size() + 8;
    std::vector<std::uint8_t> extra;
    for (E& x : e)
        if (x.bytes.size() > 8) {
            extra.insert(extra.end(), x.bytes.begin(), x.bytes.end());
        }
    e[8].bytes = one64(area + extra.size());
    put64(f, e.size());
    std::uint64_t at = area;
    for (const E& x : e) {
        put16(f, x.tag);
        put16(f, x.type);
        put64(f, x.count);
        if (x.bytes.size() <= 8) {
            std::vector<std::uint8_t> v = x.bytes;
            v.resize(8, 0);
            f.insert(f.end(), v.begin(), v.end());
        } else {
            put64(f, at);
            at += x.bytes.size();
        }
    }
    put64(f, 0);
    f.insert(f.end(), extra.begin(), extra.end());
    f.insert(f.end(), packed.begin(), packed.end());
    const auto dir = test::temp_dir("geotiff_big");
    save(dir / "big.tif", f);
    std::string error;
    auto tiff = geodata::GeoTiff::open(dir / "big.tif", error);
    ASSERT_TRUE(tiff.has_value()) << error;
    EXPECT_EQ(tiff->metadata(), meta);
    ASSERT_TRUE(tiff->nodata().has_value());
    EXPECT_EQ(*tiff->nodata(), 65535.0);
    EXPECT_DOUBLE_EQ(tiff->west(), -10.0);
    const auto rows = tiff->read_rows(0, 0, 2, error);
    ASSERT_TRUE(rows.has_value()) << error;
    EXPECT_EQ((*rows)[0], 1000.0f);
    EXPECT_EQ((*rows)[1], 1003.0f);
    EXPECT_EQ((*rows)[2], 65535.0f);
    EXPECT_EQ((*rows)[3], 7.0f);
}

TEST(GeoTiff, RefusesDamagedAndTruncatedFiles) {
    const auto dir = test::temp_dir("geotiff_bad");
    Level lv{16, 16, std::vector<float>(256, 3)};
    auto good = geotiff({lv}, 0, 0, 1, 1, TiffOptions{});
    std::string error;
    // Truncated: the image directory (written last) is gone.
    save(dir / "short.tif", std::vector<std::uint8_t>(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(good.size() / 2)));
    EXPECT_FALSE(geodata::GeoTiff::open(dir / "short.tif", error));
    // Damaged block: the length of the stored DEFLATE block no longer matches its complement.
    auto bad = good;
    bad[11] ^= 0xFF;
    save(dir / "bad.tif", bad);
    auto t = geodata::GeoTiff::open(dir / "bad.tif", error);
    ASSERT_TRUE(t) << error;
    EXPECT_FALSE(t->read_rows(0, 0, 16, error));
    EXPECT_NE(error.find("DEFLATE"), std::string::npos) << error;
    // Not a TIFF.
    test::write_file(dir / "text.tif", "hello, not a raster");
    EXPECT_FALSE(geodata::GeoTiff::open(dir / "text.tif", error));
    EXPECT_FALSE(geodata::GeoTiff::open(dir / "absent.tif", error));
}

TEST(GeoTiff, InflatesStoredZlibAndRejectsTheWrongSize) {
    std::vector<std::uint8_t> data(100000);
    for (std::size_t i = 0; i < data.size(); ++i) data[i] = static_cast<std::uint8_t>(i * 31);
    const auto z = zlib_stored(data);
    std::vector<std::uint8_t> out(data.size());
    EXPECT_TRUE(geodata::inflate_zlib(z.data(), z.size(), out));
    EXPECT_EQ(out, data);
    std::vector<std::uint8_t> small(data.size() - 1);
    EXPECT_FALSE(geodata::inflate_zlib(z.data(), z.size(), small));
}

// ================================================================ rules

TEST(EnvironmentRules, TerrainClassesFollowKaposAndMeybeck) {
    using importer::classify_cell;
    // Above 2500 m only with relief: a high flat surface is a plateau, not a mountain.
    EXPECT_EQ(classify_cell(2600, 1.0, 100), world::kPlateau);
    EXPECT_EQ(classify_cell(2600, 6.0, 100), world::kMountain);
    EXPECT_EQ(classify_cell(2600, 1.0, 400), world::kMountain);
    // Kapos class 4: 1500-2500 m with a slope of 2 degrees.
    EXPECT_EQ(classify_cell(1600, 2.5, 50), world::kMountain);
    EXPECT_EQ(classify_cell(1600, 1.5, 500), world::kPlateau);
    // Kapos class 5: 1000-1500 m with 5 degrees or 300 m within 7 km.
    EXPECT_EQ(classify_cell(1200, 3.0, 350), world::kMountain);
    EXPECT_EQ(classify_cell(1200, 5.0, 100), world::kMountain);
    EXPECT_EQ(classify_cell(1200, 3.0, 200), world::kPlateau);
    // Kapos class 6 (300-1000 m and 300 m within 7 km) is a hill.
    EXPECT_EQ(classify_cell(600, 1.0, 350), world::kHill);
    EXPECT_EQ(classify_cell(400, 1.0, 350), world::kHill);
    // Meybeck: plateaus from 500 m; below, plain.
    EXPECT_EQ(classify_cell(600, 1.0, 200), world::kPlateau);
    EXPECT_EQ(classify_cell(400, 1.0, 200), world::kPlain);
    EXPECT_EQ(classify_cell(250, 10.0, 500), world::kPlain);
    EXPECT_EQ(classify_cell(-20, 0.0, 0), world::kPlain);
}

TEST(EnvironmentRules, ThousandthsAddUpExactly) {
    const auto t = importer::thousandths({1, 1, 1}, 3);
    EXPECT_EQ(t[0] + t[1] + t[2], 1000);
    EXPECT_EQ(t[0], 334);  // the remainder goes to the lowest index on a tie
    EXPECT_EQ(importer::thousandths({0, 7}, 7), (std::vector<std::uint16_t>{0, 1000}));
    EXPECT_EQ(importer::thousandths({2, 2}, 0), (std::vector<std::uint16_t>{0, 0}));
}

TEST(EnvironmentRules, TileNamesFollowTheProviders) {
    EXPECT_EQ(importer::glo90_tile_name(47, 11), "Copernicus_DSM_COG_30_N47_00_E011_00_DEM.tif");
    EXPECT_EQ(importer::glo90_tile_name(-1, -3), "Copernicus_DSM_COG_30_S01_00_W003_00_DEM.tif");
    EXPECT_EQ(importer::worldcover_tile_name(45, 9), "ESA_WorldCover_10m_2021_v200_N45E009_Map.tif");
    EXPECT_EQ(importer::worldcover_tile_name(-3, -60), "ESA_WorldCover_10m_2021_v200_S03W060_Map.tif");
}

// ================================================================ file format

namespace {
world::EnvironmentDb tiny_db() {
    world::EnvironmentDb db;
    db.fingerprint = 7;
    db.world_fingerprint = 9;
    db.sources.push_back({"etopo_2022_30s", "v1", "CC0-1.0", "abc", true});
    db.rivers.push_back({"Po", 6});
    for (const char* id : {"a", "b"}) {
        world::ProvinceEnvironment p;
        p.id = id;
        p.elevation.status = world::DataStatus::Measured;
        p.elevation.source = 0;
        p.elevation.mean = 120;
        p.terrain.status = world::DataStatus::Derived;
        p.terrain.share = {600, 100, 200, 100, 0};
        db.provinces.push_back(p);
    }
    world::LinkEnvironment l;
    l.a = 0;
    l.b = 1;
    l.border.status = world::DataStatus::Derived;
    l.border.source = 0;
    l.border.low = -12;
    l.crossing.presence = world::DataStatus::Derived;
    l.crossing.river = 0;
    l.crossing.width_status = world::DataStatus::Measured;
    l.crossing.width_m = 214;
    db.links.push_back(l);
    return db;
}
}  // namespace

TEST(EnvironmentFormat, RoundTripsAndRejectsDamage) {
    const world::EnvironmentDb db = tiny_db();
    const auto bytes = world::encode_environment(db);
    std::string error;
    const auto back = world::decode_environment(bytes, error);
    ASSERT_TRUE(back) << error;
    EXPECT_EQ(world::encode_environment(*back), bytes);
    EXPECT_EQ(back->links[0].crossing.width_m, 214);
    EXPECT_EQ(back->links[0].border.low, -12);

    auto flipped = bytes;
    flipped[40] ^= 1;
    EXPECT_FALSE(world::decode_environment(flipped, error));
    EXPECT_NE(error.find("checksum"), std::string::npos);
    EXPECT_FALSE(world::decode_environment(std::vector<std::uint8_t>(bytes.begin(), bytes.end() - 9), error));
    auto version = bytes;
    version[8] = 99;
    EXPECT_FALSE(world::decode_environment(version, error));
    EXPECT_NE(error.find("version"), std::string::npos);

    auto shares = db;
    shares.provinces[0].terrain.share = {600, 100, 200, 0, 0};  // 900: rejected
    EXPECT_FALSE(world::decode_environment(world::encode_environment(shares), error));
    auto missing = db;
    missing.provinces[0].terrain.status = world::DataStatus::Missing;  // missing: the shares are not checked
    missing.provinces[0].terrain.share = {0, 0, 0, 0, 0};
    EXPECT_TRUE(world::decode_environment(world::encode_environment(missing), error)) << error;
    auto twice = db;
    twice.links.push_back(twice.links[0]);
    EXPECT_FALSE(world::decode_environment(world::encode_environment(twice), error));
    auto river = db;
    river.links[0].along.river = 5;
    EXPECT_FALSE(world::decode_environment(world::encode_environment(river), error));
    auto same = db;
    same.provinces[1].id = "a";
    EXPECT_FALSE(world::decode_environment(world::encode_environment(same), error));
}

// ================================================================ the pipeline

namespace {
const world::ProvinceEnvironment& province(const world::EnvironmentDb& db, const SyntheticWorld& w, const std::string& id) {
    return db.provinces[w.index(id)];
}
}  // namespace

TEST(EnvironmentImport, ProvincesGetElevationTerrainSurfaceAndClimate) {
    SyntheticWorld w("full");
    const auto b = importer::build_environment(w.map, w.in, {});
    ASSERT_TRUE(b.ok) << b.report;
    const auto& db = b.db;
    ASSERT_EQ(db.provinces.size(), w.map.provinces.size());
    for (std::size_t i = 0; i < db.provinces.size(); ++i) EXPECT_EQ(db.provinces[i].id, w.map.provinces[i].id);

    const auto& plain = province(db, w, "plain");
    EXPECT_EQ(plain.elevation.status, world::DataStatus::Measured);
    EXPECT_EQ(plain.elevation.mean, 50);
    EXPECT_EQ(plain.elevation.coverage, 1000);
    EXPECT_EQ(plain.terrain.share[world::kPlain], 1000);
    EXPECT_EQ(plain.climate.status, world::DataStatus::Measured);
    EXPECT_EQ(plain.climate.kg[0], 15);
    EXPECT_EQ(plain.climate.share[0], 1000);
    EXPECT_EQ(plain.climate.confidence, 80);
    EXPECT_EQ(plain.surface.status, world::DataStatus::Measured);
    EXPECT_NEAR(plain.surface.water, 300, 20);

    const auto& ridge = province(db, w, "ridge");
    EXPECT_GE(ridge.terrain.share[world::kMountain], 900);
    EXPECT_GT(ridge.elevation.p90, ridge.elevation.p10 + 400);
    EXPECT_GT(ridge.elevation.relief_mean, 300);
    EXPECT_EQ(ridge.climate.classes_over_10, 2);
    EXPECT_NEAR(ridge.surface.snow_ice, 500, 20);
    EXPECT_NEAR(ridge.surface.bare, 500, 20);

    const auto& plateau = province(db, w, "plateau");
    // High and flat: a plateau, not a mountain; within 7 km of the plain and of
    // the ice (300 m of relief or more) its edges are hills, as Kapos defines them.
    EXPECT_GE(plateau.terrain.share[world::kPlateau], 850);
    EXPECT_EQ(plateau.terrain.share[world::kMountain], 0);
    EXPECT_GT(plateau.terrain.share[world::kHill], 0);
    EXPECT_NEAR(plateau.surface.wetland, 500, 20);
    EXPECT_EQ(plateau.elevation.bands[2], 1000);  // 500-1000 m

    // Beside a deep sea, a flat 400 m coast stays flat: the sea floor is not relief.
    const auto& coast = province(db, w, "coast");
    EXPECT_EQ(coast.terrain.share[world::kPlain], 1000);
    EXPECT_LT(coast.elevation.relief_mean, 50);
}

TEST(EnvironmentImport, MissingDataIsMarkedAndNeverZero) {
    SyntheticWorld w("missing");
    const auto b = importer::build_environment(w.map, w.in, {});
    ASSERT_TRUE(b.ok) << b.report;
    const auto& db = b.db;
    // Ice sheet: measured surface height, no terrain class invented.
    const auto& ice = province(db, w, "ice");
    EXPECT_EQ(ice.elevation.status, world::DataStatus::Measured);
    EXPECT_EQ(ice.terrain.status, world::DataStatus::Missing);
    EXPECT_TRUE(ice.note & world::kNoteIceSheet);
    EXPECT_EQ(ice.surface.status, world::DataStatus::Missing);  // WorldCover has no data there: missing, not zero
    // A speck on a raised cell: derived elevation; its climate from a land cell within 3 km.
    const auto& islet = province(db, w, "islet");
    EXPECT_TRUE(islet.note & world::kNoteNoCellInside);
    EXPECT_EQ(islet.elevation.status, world::DataStatus::Derived);
    EXPECT_EQ(islet.elevation.mean, 5);
    EXPECT_EQ(islet.terrain.status, world::DataStatus::Missing);
    EXPECT_EQ(islet.climate.status, world::DataStatus::Derived);
    EXPECT_EQ(islet.climate.kg[0], 9);
    EXPECT_TRUE(islet.note & world::kNoteClimateNearby);
    // A speck on a sea cell, far from any classified land: nothing is transferred.
    const auto& islet2 = province(db, w, "islet2");
    EXPECT_EQ(islet2.elevation.status, world::DataStatus::Missing);
    EXPECT_EQ(islet2.climate.status, world::DataStatus::Missing);
    EXPECT_EQ(islet2.terrain.status, world::DataStatus::Missing);
    // Half outside the rasters: measured on the part covered, with its coverage.
    const auto& edge = province(db, w, "edge");
    EXPECT_EQ(edge.elevation.status, world::DataStatus::Measured);
    EXPECT_GT(edge.elevation.cells, 0u);
    EXPECT_EQ(edge.surface.status, world::DataStatus::Measured);
    EXPECT_NEAR(edge.surface.coverage, 500, 60);  // the western half, inside the only tile there is
    EXPECT_TRUE(std::find(b.worldcover_missing.begin(), b.worldcover_missing.end(), importer::worldcover_tile_name(0, 3)) != b.worldcover_missing.end());
}

TEST(EnvironmentImport, LinksGetBorderHeightsRangesAndRivers) {
    SyntheticWorld w("links");
    const auto b = importer::build_environment(w.map, w.in, {});
    ASSERT_TRUE(b.ok) << b.report;
    ASSERT_EQ(b.db.links.size(), 4u);
    // The ridge border: GLO-90 finds the narrow notch that the 30" cells smooth away.
    const auto* ridge = w.find_link(b.db, "plain", "ridge");
    ASSERT_NE(ridge, nullptr);
    EXPECT_EQ(ridge->border.status, world::DataStatus::Measured);
    EXPECT_EQ(ridge->border.low, 1000);
    EXPECT_NEAR(ridge->border.low_lat_e6 / 1e6, 0.5, 0.01);
    EXPECT_GE(ridge->border.fine_coverage, 990);  // the sample on the south edge of the rasters has no value
    EXPECT_GE(ridge->relief.mountain, 900);
    EXPECT_EQ(ridge->border.climb_a, 1000 - 50);
    // The rivers: one crossed by the leg (with its GRWL width), one following the border.
    EXPECT_EQ(ridge->crossing.count, 1);
    EXPECT_EQ(b.db.rivers[ridge->crossing.river].name, "Crossed");
    EXPECT_EQ(ridge->crossing.width_status, world::DataStatus::Measured);
    EXPECT_EQ(ridge->crossing.width_m, 250);
    const auto* flat = w.find_link(b.db, "plain", "plateau");
    ASSERT_NE(flat, nullptr);
    EXPECT_EQ(flat->border.status, world::DataStatus::Derived);  // no mountain cell: ETOPO only
    EXPECT_EQ(flat->border.fine_coverage, 0);
    EXPECT_FALSE(flat->relief.crosses_range);
    EXPECT_EQ(b.db.rivers[flat->along.river].name, "Border");
    EXPECT_GE(flat->along.share, 900);
    EXPECT_EQ(flat->along.width_m, 120);
    EXPECT_EQ(flat->crossing.count, 1);  // its leg also crosses the border river
    EXPECT_EQ(ridge->crossing.count, 1);  // the lake centreline across the ridge leg is not a river
    EXPECT_NEAR(flat->border.length_m, 111'200, 1500);
    // Nothing is attached to a province the ranges do not reach.
    for (const auto& l : b.db.links) EXPECT_LE(l.relief.mountain + l.relief.hill, 1000);
}

TEST(EnvironmentImport, AbsentSourcesLeaveTheirValuesMissing) {
    SyntheticWorld w("absent");
    std::filesystem::remove_all(w.in.glo90_dir);
    std::filesystem::remove_all(w.in.worldcover_dir);
    std::filesystem::remove(w.in.koppen);
    std::filesystem::remove(w.in.grwl);
    const auto b = importer::build_environment(w.map, w.in, {});
    ASSERT_TRUE(b.ok) << b.report;
    const auto* ridge = w.find_link(b.db, "plain", "ridge");
    ASSERT_NE(ridge, nullptr);
    EXPECT_EQ(ridge->border.status, world::DataStatus::Derived);  // ETOPO only: the notch is not seen
    EXPECT_GT(ridge->border.low, 1000);
    EXPECT_EQ(ridge->crossing.width_status, world::DataStatus::Missing);
    EXPECT_EQ(ridge->crossing.presence, world::DataStatus::Derived);  // the river line is still known
    EXPECT_TRUE(std::find(b.glo90_missing.begin(), b.glo90_missing.end(), importer::glo90_tile_name(0, 1)) != b.glo90_missing.end());
    for (const auto& p : b.db.provinces) {
        EXPECT_EQ(p.surface.status, world::DataStatus::Missing) << p.id;
        EXPECT_EQ(p.climate.status, world::DataStatus::Missing) << p.id;
    }
    EXPECT_FALSE(b.db.sources[3].present);
    // Without ETOPO nothing is built.
    std::filesystem::remove(w.in.etopo);
    const auto none = importer::build_environment(w.map, w.in, {});
    EXPECT_FALSE(none.ok);
    EXPECT_FALSE(none.errors.empty());
}

TEST(EnvironmentImport, DamagedFilesAreReportedNotTrusted) {
    SyntheticWorld w("damaged");
    {
        std::ifstream f(w.in.etopo, std::ios::binary);
        std::vector<char> all((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        all[11] = static_cast<char>(all[11] ^ 0x55);  // the header of the first block
        f.close();
        std::ofstream o(w.in.etopo, std::ios::binary | std::ios::trunc);
        o.write(all.data(), static_cast<std::streamsize>(all.size()));
    }
    const auto b = importer::build_environment(w.map, w.in, {});
    EXPECT_FALSE(b.ok);
    SyntheticWorld v("damaged_tile");
    const auto tile = v.in.worldcover_dir / importer::worldcover_tile_name(0, 0);
    std::filesystem::resize_file(tile, 4000);  // a cut download
    const auto c = importer::build_environment(v.map, v.in, {});
    ASSERT_TRUE(c.ok) << c.report;
    EXPECT_FALSE(c.warnings.empty());
    for (const auto& p : c.db.provinces) EXPECT_EQ(p.surface.status, world::DataStatus::Missing) << p.id;
}

TEST(EnvironmentImport, IdenticalInputsGiveIdenticalBytesWhateverTheFileOrder) {
    SyntheticWorld a("det_a");
    const auto first = importer::build_environment(a.map, a.in, {});
    const auto second = importer::build_environment(a.map, a.in, {});
    ASSERT_TRUE(first.ok && second.ok);
    EXPECT_EQ(world::encode_environment(first.db), world::encode_environment(second.db));
    EXPECT_EQ(first.db.fingerprint, importer::identify_environment(a.map, a.in, {}).fingerprint);
    // The same files written in another order, with an unrelated file beside them.
    SyntheticWorld b("det_b");
    test::write_file(b.in.glo90_dir / "notes.txt", "not a tile");
    const auto moved = b.in.worldcover_dir / importer::worldcover_tile_name(0, 0);
    std::filesystem::rename(moved, b.dir / "tmp.tif");
    test::write_file(b.in.worldcover_dir / "absent.txt", "# none\n");
    std::filesystem::rename(b.dir / "tmp.tif", moved);
    const auto third = importer::build_environment(b.map, b.in, {});
    ASSERT_TRUE(third.ok);
    auto x = first.db, y = third.db;
    EXPECT_EQ(x.fingerprint, y.fingerprint);
    EXPECT_EQ(world::encode_environment(x), world::encode_environment(y));
    // A changed input changes the fingerprint.
    SyntheticWorld c("det_c");
    test::write_file(c.in.rivers, R"({"type":"FeatureCollection","features":[]})");
    EXPECT_NE(importer::identify_environment(c.map, c.in, {}).fingerprint, first.db.fingerprint);
}

// ================================================================ the real database

namespace {
struct Real {
    std::optional<world::EnvironmentDb> db;
    std::optional<world::WorldMap> map;
};
const Real& real() {
    static Real r;
    static bool tried = false;
    if (!tried) {
        tried = true;
        std::string error;
        r.map = world::read_world_map(test::source_dir() / "data/geo/build/world.aegeo", error);
        r.db = world::read_environment(test::source_dir() / "data/geo/build/environment.aeenv", error);
    }
    return r;
}
const world::ProvinceEnvironment* by_id(const world::EnvironmentDb& db, const std::string& id) {
    for (const auto& p : db.provinces)
        if (p.id == id) return &p;
    return nullptr;
}
const world::LinkEnvironment* link_of(const world::EnvironmentDb& db, const std::string& a, const std::string& b) {
    std::size_t x = db.provinces.size(), y = db.provinces.size();
    for (std::size_t i = 0; i < db.provinces.size(); ++i) {
        if (db.provinces[i].id == a) x = i;
        if (db.provinces[i].id == b) y = i;
    }
    for (const auto& l : db.links)
        if ((l.a == x && l.b == y) || (l.a == y && l.b == x)) return &l;
    return nullptr;
}
}  // namespace

#define REQUIRE_ENVIRONMENT()                                                                                         \
    const Real& r = real();                                                                                           \
    if (!r.db || !r.map) {                                                                                            \
        GTEST_SKIP() << "environment not imported: run scripts/fetch_environment and aeternum_import environment first"; \
    }                                                                                                                 \
    const world::EnvironmentDb& db = *r.db;

TEST(RealEnvironment, EveryProvinceOnceInTheOrderOfTheMap) {
    REQUIRE_ENVIRONMENT();
    EXPECT_EQ(db.world_fingerprint, r.map->fingerprint) << "environment.aeenv was built for another world map: import it again";
    ASSERT_EQ(db.provinces.size(), 2934u);
    ASSERT_EQ(db.provinces.size(), r.map->provinces.size());
    std::set<std::string> ids;
    for (std::size_t i = 0; i < db.provinces.size(); ++i) {
        EXPECT_EQ(db.provinces[i].id, r.map->provinces[i].id);
        EXPECT_TRUE(ids.insert(db.provinces[i].id).second);
        const auto& p = db.provinces[i];
        if (p.terrain.status != world::DataStatus::Missing) {
            int sum = 0;
            for (auto v : p.terrain.share) sum += v;
            EXPECT_EQ(sum, 1000) << p.id;
        }
        if (p.elevation.status == world::DataStatus::Measured) {
            EXPECT_GT(p.elevation.cells, 0u) << p.id;
            EXPECT_LE(p.elevation.min, p.elevation.p50) << p.id;
            EXPECT_LE(p.elevation.p50, p.elevation.max) << p.id;
        }
        if (p.elevation.status == world::DataStatus::Missing) EXPECT_NE(p.note & world::kNoteNoCellInside, 0u) << p.id;
    }
}

TEST(RealEnvironment, EveryLandLinkOnceWithValidProvinces) {
    REQUIRE_ENVIRONMENT();
    ASSERT_EQ(db.links.size(), 7103u);
    std::set<std::pair<std::uint32_t, std::uint32_t>> expected, got;
    for (std::size_t a = 0; a < r.map->provinces.size(); ++a)
        for (const auto b : r.map->provinces[a].neighbors)
            if (a < b) expected.insert({static_cast<std::uint32_t>(a), b});
    for (const auto& l : db.links) {
        EXPECT_TRUE(got.insert({l.a, l.b}).second);
        EXPECT_LE(l.relief.mountain + l.relief.hill, 1000);
        if (l.relief.crosses_range) {
            EXPECT_GE(l.relief.mountain, 500);
            EXPECT_EQ(l.relief.low_class, world::kMountain);
        }
        if (l.crossing.width_status == world::DataStatus::Measured) EXPECT_NE(l.crossing.river, 0xFFFF);
        if (l.border.status == world::DataStatus::Measured) EXPECT_GT(l.border.fine_coverage, 0);
    }
    EXPECT_EQ(got, expected);
}

TEST(RealEnvironment, TerrainKeepsTheDistinctionsVerifiedInE1) {
    REQUIRE_ENVIRONMENT();
    // E1 (MILITARY_ENVIRONMENT_DATA_AUDIT.md, section 8): Soria 0.58 plateau, 0.36 mountain, 0.06 hill.
    const auto* soria = by_id(db, "esp_soria");
    ASSERT_NE(soria, nullptr);
    EXPECT_GE(soria->terrain.share[world::kPlateau], 450);
    EXPECT_GE(soria->terrain.share[world::kMountain], 200);
    EXPECT_GT(soria->terrain.share[world::kHill], 0);
    EXPECT_GT(soria->terrain.share[world::kPlateau], soria->terrain.share[world::kMountain]);
    // E1: Valladolid 1.00 plateau; Tirol 0.86 mountain; Flevoland 1.00 plain.
    EXPECT_GE(by_id(db, "esp_valladolid")->terrain.share[world::kPlateau], 900);
    EXPECT_GE(by_id(db, "aut_tirol")->terrain.share[world::kMountain], 750);
    EXPECT_EQ(by_id(db, "nld_flevoland")->terrain.share[world::kPlain], 1000);
    // The Algerian coast is not the Atlas: E1 Boumerdes 0.83 plain, 0 mountain.
    const auto* boumerdes = by_id(db, "dza_boumerdes");
    EXPECT_GE(boumerdes->terrain.share[world::kPlain], 700);
    EXPECT_LE(boumerdes->terrain.share[world::kMountain], 50);
    // Mixed provinces keep their shares: E1 Bavaria 0.56 plain, 0.23 plateau, 0.17 hill.
    const auto* bayern = by_id(db, "deu_bayern");
    int classes = 0;
    for (auto v : bayern->terrain.share) classes += v >= 100 ? 1 : 0;
    EXPECT_GE(classes, 3);
    std::size_t mixed = 0;
    for (const auto& p : db.provinces)
        if (p.terrain.status != world::DataStatus::Missing && *std::max_element(p.terrain.share.begin(), p.terrain.share.end()) < 600) ++mixed;
    EXPECT_GT(mixed, 300u);  // E1: 184 of 593 in Europe alone
    // Antarctica: no terrain class invented.
    EXPECT_EQ(by_id(db, "ata_antarctica")->terrain.status, world::DataStatus::Missing);
}

TEST(RealEnvironment, ClimateClassesMatchTheAudit) {
    REQUIRE_ENVIRONMENT();
    // E1 section 11: Lisbon Csb 0.69 / Csa 0.31; Moscow Dfb 1.00; Tirol ET, Dfc, Dfb.
    const auto* lisbon = by_id(db, "prt_lisboa");
    EXPECT_EQ(lisbon->climate.kg[0], 9);   // Csb
    EXPECT_EQ(lisbon->climate.kg[1], 8);   // Csa
    EXPECT_EQ(by_id(db, "rus_moskva")->climate.kg[0], 26);  // Dfb
    const auto* tirol = by_id(db, "aut_tirol");
    std::set<int> top(tirol->climate.kg.begin(), tirol->climate.kg.end());
    EXPECT_TRUE(top.count(29) && top.count(27) && top.count(26));  // ET, Dfc, Dfb
}

TEST(RealEnvironment, BordersAndRiversMatchKnownGeography) {
    REQUIRE_ENVIRONMENT();
    // Tirol-Bavaria: the lowest passage is the Inn valley at Kufstein (about 480-500 m).
    const auto* inn = link_of(db, "aut_tirol", "deu_bayern");
    ASSERT_NE(inn, nullptr);
    EXPECT_GE(inn->border.low, 420);
    EXPECT_LE(inn->border.low, 560);
    // The Rhine follows the whole Baden-Alsace border; GRWL measures it (E1: 203 m median).
    const auto* rhine = link_of(db, "deu_baden_wurttemberg", "fra_bas_rhin");
    ASSERT_NE(rhine, nullptr);
    EXPECT_GE(rhine->along.share, 800);
    EXPECT_EQ(rhine->along.width_status, world::DataStatus::Measured);
    EXPECT_GE(rhine->along.width_m, 100);
}


// ================================================================ E3: GRIB

namespace {

// IBM 32-bit float of GRIB 1, for a non-negative integer reference.
std::array<std::uint8_t, 4> ibm(double v) {
    if (v == 0) return {0, 0, 0, 0};
    const bool negative = v < 0;
    v = std::abs(v);
    int e = 64;
    while (v >= 1) {
        v /= 16;
        ++e;
    }
    while (v < 0.0625) {
        v *= 16;
        --e;
    }
    const auto m = static_cast<std::uint32_t>(v * 16777216.0);
    return {static_cast<std::uint8_t>((negative ? 0x80 : 0) | e), static_cast<std::uint8_t>(m >> 16), static_cast<std::uint8_t>((m >> 8) & 0xFF), static_cast<std::uint8_t>(m & 0xFF)};
}
void be(std::vector<std::uint8_t>& b, std::uint32_t v, int bytes) {
    for (int k = bytes - 1; k >= 0; --k) b.push_back(static_cast<std::uint8_t>((v >> (8 * k)) & 0xFF));
}

// One GRIB 1 message: simple packing on 16 bits, rows from the north, kGribMissing through a bitmap.
struct GribGrid {
    int ni = 0, nj = 0;
    double first_lat = 0, first_lon = 0, step = 1;
};
std::vector<std::uint8_t> grib1(int parameter, int year, int month, int hour, const GribGrid& g, const std::vector<float>& values, int binary_scale, double reference) {
    std::vector<std::uint8_t> pds;
    be(pds, 28, 3);
    pds.insert(pds.end(), {128, 98, 0, 255, 0xC0, static_cast<std::uint8_t>(parameter), 1, 0, 0});
    pds.insert(pds.end(), {static_cast<std::uint8_t>(((year - 1) % 100) + 1), static_cast<std::uint8_t>(month), 1, static_cast<std::uint8_t>(hour), 0, 1, 0, 0, 0, 0, 0, 0});
    pds.push_back(static_cast<std::uint8_t>((year - 1) / 100 + 1));
    pds.push_back(0);
    be(pds, 0, 2);
    std::vector<std::uint8_t> gds;
    be(gds, 32, 3);
    gds.insert(gds.end(), {0, 255, 0});
    be(gds, static_cast<std::uint32_t>(g.ni), 2);
    be(gds, static_cast<std::uint32_t>(g.nj), 2);
    auto signed24 = [](std::vector<std::uint8_t>& b, double deg) {
        const int v = static_cast<int>(std::lround(deg * 1000));
        be(b, v < 0 ? (0x800000u | static_cast<std::uint32_t>(-v)) : static_cast<std::uint32_t>(v), 3);
    };
    signed24(gds, g.first_lat);
    signed24(gds, g.first_lon);
    gds.push_back(0x80);
    signed24(gds, g.first_lat - (g.nj - 1) * g.step);
    signed24(gds, g.first_lon + (g.ni - 1) * g.step);
    be(gds, static_cast<std::uint32_t>(std::lround(g.step * 1000)), 2);
    be(gds, static_cast<std::uint32_t>(std::lround(g.step * 1000)), 2);
    gds.push_back(0);
    be(gds, 0, 4);
    std::vector<std::uint8_t> map((values.size() + 7) / 8, 0), packed;
    const double scale = std::pow(2.0, binary_scale);
    for (std::size_t i = 0; i < values.size(); ++i) {
        if (values[i] == geodata::kGribMissing) continue;
        map[i / 8] = static_cast<std::uint8_t>(map[i / 8] | (0x80 >> (i % 8)));
        be(packed, static_cast<std::uint32_t>(std::lround((static_cast<double>(values[i]) - reference) / scale)), 2);
    }
    std::vector<std::uint8_t> bms;
    be(bms, static_cast<std::uint32_t>(6 + map.size()), 3);
    bms.push_back(0);
    be(bms, 0, 2);
    bms.insert(bms.end(), map.begin(), map.end());
    std::vector<std::uint8_t> bds;
    be(bds, static_cast<std::uint32_t>(11 + packed.size()), 3);
    bds.push_back(0);
    be(bds, binary_scale < 0 ? (0x8000u | static_cast<std::uint32_t>(-binary_scale)) : static_cast<std::uint32_t>(binary_scale), 2);
    const auto refb = ibm(reference);
    bds.insert(bds.end(), refb.begin(), refb.end());
    bds.push_back(16);
    bds.insert(bds.end(), packed.begin(), packed.end());
    std::vector<std::uint8_t> m{'G', 'R', 'I', 'B'};
    be(m, static_cast<std::uint32_t>(8 + pds.size() + gds.size() + bms.size() + bds.size() + 4), 3);
    m.push_back(1);
    for (const auto* s : {&pds, &gds, &bms, &bds}) m.insert(m.end(), s->begin(), s->end());
    m.insert(m.end(), {'7', '7', '7', '7'});
    return m;
}

// A small grid over the synthetic world, two years, read at level 0.
importer::ClimateGrid test_grid() {
    importer::ClimateGrid g;
    g.ni = 16;
    g.nj = 12;
    g.west = -2;
    g.north = 4;
    g.step = 0.5;
    g.level = 0;
    g.first_year = 2000;
    g.last_year = 2001;
    return g;
}

std::string chelsa_metadata(const std::string& variable, int year, int month) {
    char date[16];
    std::snprintf(date, sizeof date, "%04d-%02d-15", year, month);
    const bool rain = variable == "pr";
    return "<GDALMetadata><Item name=\"datetime\">" + std::string(date) + "</Item><Item name=\"source_id\">CHELSA_V2.1</Item><Item name=\"variable\">" + variable +
           "</Item><Item name=\"variable_unit\">" + (rain ? "kg m-2 month-1" : "K") + "</Item>" + (rain ? "" : "<Item name=\"SCALE\" sample=\"0\" role=\"scale\">0.1</Item>") + "</GDALMetadata>";
}

// Stored values by construction: tas in tenths of a kelvin, 2 K below and above for
// tasmin and tasmax; pr in millimetres per month.
float chelsa_raw(const std::string& variable, double lon, double lat, int month) {
    if (variable == "pr") return static_cast<float>(40 + 10 * month);
    const double kelvin = 280.0 + month + lat * 0.5 + lon * 0.25;
    return static_cast<float>(std::lround((kelvin + (variable == "tasmin" ? -2.0 : variable == "tasmax" ? 2.0 : 0.0)) * 10.0));
}

using ChelsaHole = std::function<bool(const std::string&, double, double, int, int)>;

void write_chelsa_file(const importer::ClimateGrid& g, const std::filesystem::path& dir, const std::string& variable, int year, int month, const ChelsaHole& hole = {}) {
    Level level{g.ni, g.nj, std::vector<float>(static_cast<std::size_t>(g.ni) * static_cast<std::size_t>(g.nj))};
    for (int r = 0; r < g.nj; ++r)
        for (int c = 0; c < g.ni; ++c) {
            const double lon = g.west + (c + 0.5) * g.step, lat = g.north - (r + 0.5) * g.step;
            level.values[static_cast<std::size_t>(r) * static_cast<std::size_t>(g.ni) + static_cast<std::size_t>(c)] = (hole && hole(variable, lon, lat, year, month)) ? 65535.0f : chelsa_raw(variable, lon, lat, month);
        }
    TiffOptions o;
    o.bits = 16;
    o.nodata = 65535;
    o.metadata = chelsa_metadata(variable, year, month);
    save(dir / importer::chelsa_file_name(variable.c_str(), year, month), geotiff({level}, g.west, g.north, g.step, g.step, o));
}

void write_chelsa(const importer::ClimateGrid& g, const std::filesystem::path& dir, const ChelsaHole& hole = {}) {
    for (const char* v : importer::kChelsaVariables)
        for (int y = g.first_year; y <= g.last_year; ++y)
            for (int m = 1; m <= 12; ++m) write_chelsa_file(g, dir, v, y, m, hole);
}

importer::EnvironmentOptions chelsa_options() {
    importer::EnvironmentOptions o;
    o.climate_grid = test_grid();
    return o;
}

}  // namespace

TEST(Grib, ReadsSimplePackingWithABitmapAndChecksTheMessage) {
    const auto dir = test::temp_dir("grib");
    GribGrid g;
    g.ni = 4;
    g.nj = 3;
    g.first_lat = 10;
    g.first_lon = 20;
    g.step = 0.5;
    std::vector<float> v{270.5f, geodata::kGribMissing, 280.25f, 281, 282, 283, geodata::kGribMissing, 285, 286, 287, 288, 289};
    auto m = grib1(167, 1991, 7, 12, g, v, -6, 200);
    save(dir / "a.grib", m);
    std::string error;
    auto reader = geodata::GribReader::open(dir / "a.grib", error);
    ASSERT_TRUE(reader) << error;
    auto f = reader->next(error);
    ASSERT_TRUE(f) << error;
    EXPECT_TRUE(f->is_2m_temperature());
    EXPECT_FALSE(f->is_total_precipitation());
    EXPECT_EQ(f->year, 1991);
    EXPECT_EQ(f->month, 7);
    EXPECT_EQ(f->hour, 12);
    EXPECT_EQ(f->ni, 4);
    EXPECT_EQ(f->nj, 3);
    EXPECT_DOUBLE_EQ(f->first_lat, 10);
    EXPECT_DOUBLE_EQ(f->step_lat, -0.5);
    ASSERT_EQ(f->values.size(), v.size());
    for (std::size_t i = 0; i < v.size(); ++i) EXPECT_NEAR(f->values[i], v[i], 0.02f) << i;
    EXPECT_FALSE(reader->next(error));
    EXPECT_TRUE(error.empty());
    // Damage: cut in the middle, no end marker, not GRIB.
    save(dir / "cut.grib", std::vector<std::uint8_t>(m.begin(), m.begin() + static_cast<std::ptrdiff_t>(m.size() / 2)));
    reader = geodata::GribReader::open(dir / "cut.grib", error);
    ASSERT_TRUE(reader);
    EXPECT_FALSE(reader->next(error));
    EXPECT_FALSE(error.empty());
    auto bad = m;
    bad[bad.size() - 1] = 'X';
    save(dir / "bad.grib", bad);
    reader = geodata::GribReader::open(dir / "bad.grib", error);
    ASSERT_TRUE(reader);
    EXPECT_FALSE(reader->next(error));
    EXPECT_NE(error.find("end marker"), std::string::npos) << error;
    test::write_file(dir / "text.grib", "this is not a GRIB file");
    reader = geodata::GribReader::open(dir / "text.grib", error);
    ASSERT_TRUE(reader);
    EXPECT_FALSE(reader->next(error));
    EXPECT_FALSE(error.empty());
}

// A real ERA5 file (ecmwf/cfgrib tests/sample-data/era5-levels-members.grib), when
// AETERNUM_GRIB_SAMPLE points to it: the writer above could share a mistake with the reader.
TEST(Grib, ReadsARealEra5FileWhenOneIsGiven) {
    const char* path = std::getenv("AETERNUM_GRIB_SAMPLE");
    if (path == nullptr) GTEST_SKIP() << "AETERNUM_GRIB_SAMPLE not set";
    std::string error;
    auto reader = geodata::GribReader::open(path, error);
    ASSERT_TRUE(reader) << error;
    int messages = 0;
    while (auto f = reader->next(error)) {
        ++messages;
        EXPECT_EQ(f->ni, 120);
        EXPECT_EQ(f->nj, 61);
        EXPECT_EQ(f->year, 2017);
        EXPECT_DOUBLE_EQ(f->first_lat, 90);
        EXPECT_DOUBLE_EQ(f->step_lat, -3);
        // Temperature (130) in kelvin, geopotential (129) much larger: both physically plausible.
        for (const float v : f->values) {
            if (f->parameter == 130) {
                EXPECT_GT(v, 170.0f);
                EXPECT_LT(v, 330.0f);
            }
        }
    }
    EXPECT_TRUE(error.empty()) << error;
    EXPECT_EQ(messages, 160);
}

// ================================================================ E3: format and zones

namespace {
world::ClimateDb tiny_climate() {
    world::ClimateDb db;
    db.fingerprint = 3;
    db.sources.push_back({"chelsa_monthly", "v", "CC0-1.0", "abc", true});
    for (const char* id : {"a", "b"}) {
        world::ProvinceExtra p;
        p.id = id;
        p.climate.status = world::DataStatus::Measured;
        p.climate.coverage = 1000;
        p.climate.groups[0].share = 1000;
        p.climate.groups[0].months[0] = {-50, -80, -20, 30};
        p.elevation.status = world::DataStatus::Measured;
        p.elevation.bins[0] = 400;
        p.elevation.bins[3] = 600;
        p.coast.on_ocean = p.coast.on_open_sea = true;
        p.coast.ocean = {world::DataStatus::Derived, 0, 30};
        p.coast.open_water = {world::DataStatus::Derived, 0, 20};
        p.coast.closed_sea = {world::DataStatus::Derived, 900, 950};
        db.provinces.push_back(p);
    }
    world::MountainPass pass;
    pass.id = "x";
    pass.name = "X";
    pass.a = 0;
    pass.b = 1;
    pass.height_m = 2000;
    pass.link = 0;
    pass.pertinent = true;
    pass.prevails = true;
    db.passes.push_back(pass);
    return db;
}
}  // namespace

TEST(ClimateFormat, RoundTripsKeepsMissingAndRejectsDamage) {
    const auto db = tiny_climate();
    const auto bytes = world::encode_climate(db);
    std::string error;
    const auto back = world::decode_climate(bytes, error);
    ASSERT_TRUE(back) << error;
    EXPECT_EQ(world::encode_climate(*back), bytes);
    EXPECT_EQ(back->provinces[0].climate.groups[0].months[0].mean, -50);
    // A class the province does not have stays absent, its months not zero.
    EXPECT_FALSE(back->provinces[0].climate.has_group(4));
    EXPECT_EQ(back->provinces[0].climate.groups[4].months[0].mean, world::kNoClimateValue);
    EXPECT_EQ(back->provinces[0].climate.groups[0].months[5].mean, world::kNoClimateValue);

    auto flipped = bytes;
    flipped[30] ^= 1;
    EXPECT_FALSE(world::decode_climate(flipped, error));
    EXPECT_FALSE(world::decode_climate(std::vector<std::uint8_t>(bytes.begin(), bytes.end() - 5), error));
    auto hot = db;
    hot.provinces[0].climate.groups[0].months[0].mean = 900;  // 90 degrees: not a temperature
    EXPECT_FALSE(world::decode_climate(world::encode_climate(hot), error));
    auto inverted = db;
    inverted.provinces[0].climate.groups[0].months[0].low = 10;
    inverted.provinces[0].climate.groups[0].months[0].high = 5;
    EXPECT_FALSE(world::decode_climate(world::encode_climate(inverted), error));
    auto rain = db;
    rain.provinces[0].climate.groups[0].months[0].rain = -1;
    EXPECT_FALSE(world::decode_climate(world::encode_climate(rain), error));
    auto bins = db;
    bins.provinces[0].elevation.bins[0] = 100;
    EXPECT_FALSE(world::decode_climate(world::encode_climate(bins), error));
    auto not_pertinent = db;
    not_pertinent.passes[0].pertinent = false;
    EXPECT_FALSE(world::decode_climate(world::encode_climate(not_pertinent), error));
}

TEST(ElevationZones, SumToTheBinsAndChangeWithTheirLimits) {
    world::ElevationDistribution d;
    d.bins = {100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 0, 0, 0, 0, 0, 0};
    const auto zones = world::default_elevation_zones();
    EXPECT_EQ(world::check_elevation_zones(zones), "");
    const auto s = world::zone_shares(d, zones);
    ASSERT_EQ(s.size(), 4u);
    EXPECT_EQ(s[0], 400);  // up to 800 m
    EXPECT_EQ(s[1], 300);  // 800-1500 m
    EXPECT_EQ(s[2], 300);  // 1500-2500 m
    EXPECT_EQ(s[3], 0);
    auto other = zones;
    other[0].upper_m = 400;
    EXPECT_EQ(world::zone_shares(d, other)[0], 200);
    auto off_edge = zones;
    off_edge[0].upper_m = 777;
    EXPECT_NE(world::check_elevation_zones(off_edge), "");
    auto no_top = zones;
    no_top.back().upper_m = 9000;
    EXPECT_NE(world::check_elevation_zones(no_top), "");
}

TEST(LinkPassage, TheDocumentedPassPrevailsOnlyOnItsLink) {
    world::EnvironmentDb env;
    env.links.resize(2);
    env.links[0].border.status = world::DataStatus::Measured;
    env.links[0].border.low = 1500;
    env.links[1].border.status = world::DataStatus::Derived;
    env.links[1].border.low = 700;
    auto climate = tiny_climate();
    auto a = world::link_passage(env, climate, 0);
    EXPECT_EQ(a.height_m, 2000);
    ASSERT_NE(a.pass, nullptr);
    auto b = world::link_passage(env, climate, 1);
    EXPECT_EQ(b.height_m, 700);
    EXPECT_EQ(b.pass, nullptr);
    climate.passes[0].prevails = false;
    EXPECT_EQ(world::link_passage(env, climate, 0).height_m, 1500);
}

// ================================================================ E3: the pipeline

TEST(ClimateImport, UnitsAreConverted) {
    EXPECT_NEAR(importer::chelsa_celsius(2731.5), 0.0, 1e-9);
    EXPECT_NEAR(importer::chelsa_celsius(2931.5), 20.0, 1e-9);
    EXPECT_DOUBLE_EQ(importer::chelsa_millimetres(236.0), 236.0);  // 1 kg of water on 1 m2 is 1 mm
}

TEST(ClimateImport, MonthlyValuesKeepTheirUnitsAndDistinguishTheTerrain) {
    SyntheticWorld w("clim");
    auto o = chelsa_options();
    write_chelsa(o.climate_grid, w.in.chelsa_dir);
    const auto b = importer::build_environment(w.map, w.in, o);
    ASSERT_TRUE(b.ok) << b.report;
    ASSERT_TRUE(b.climate_ok) << b.report;
    const auto& plain = b.climate.provinces[w.index("plain")].climate;
    EXPECT_EQ(plain.status, world::DataStatus::Measured);
    EXPECT_EQ(plain.coverage, 1000);
    // January on 0-1 E and 0-1 N: 280 + 1 + 0.5 * 0.5 + 0.5 * 0.25 K.
    const auto& jan = plain.groups[0].months[0];
    EXPECT_NEAR(jan.mean, (281.375 - 273.15) * 10, 1);
    // tasmin and tasmax are their own fields, 2 K from the mean in these data.
    EXPECT_NEAR(jan.mean - jan.low, 20, 1);
    EXPECT_NEAR(jan.high - jan.mean, 20, 1);
    // Precipitation: 50 kg/m2 in January is 50 mm, in tenths; a total of the month, not per day.
    EXPECT_NEAR(jan.rain, 500, 1);
    EXPECT_NEAR(plain.groups[0].months[11].rain, 1600, 1);
    // July is warmer by construction, by exactly the 6 of the months.
    EXPECT_NEAR(plain.groups[0].months[6].mean - jan.mean, 60, 1);
    // Only the classes the province has.
    EXPECT_TRUE(plain.has_group(1));
    EXPECT_FALSE(plain.has_group(4));
    const auto& plateau = b.climate.provinces[w.index("plateau")].climate;
    EXPECT_TRUE(plateau.has_group(3));   // plateau
    EXPECT_TRUE(plateau.has_group(2));   // its edges are hills
    EXPECT_FALSE(plateau.has_group(4));  // no mountain
    EXPECT_GT(plateau.groups[3].share, plateau.groups[2].share);
}

TEST(ClimateImport, TheMeanIsOverTheYearsOfThePeriodOnly) {
    SyntheticWorld w("clim_years");
    auto o = chelsa_options();
    write_chelsa(o.climate_grid, w.in.chelsa_dir);
    // 2000 and 2001 differ by 2 K in every July of the plain: the mean falls between.
    Level warm{o.climate_grid.ni, o.climate_grid.nj, std::vector<float>(static_cast<std::size_t>(o.climate_grid.ni) * static_cast<std::size_t>(o.climate_grid.nj), 2951.5f)}, cold = warm;
    std::fill(cold.values.begin(), cold.values.end(), 2931.5f);
    TiffOptions opt;
    opt.bits = 16;
    opt.nodata = 65535;
    opt.metadata = chelsa_metadata("tas", 2000, 7);
    save(w.in.chelsa_dir / importer::chelsa_file_name("tas", 2000, 7), geotiff({warm}, o.climate_grid.west, o.climate_grid.north, o.climate_grid.step, o.climate_grid.step, opt));
    opt.metadata = chelsa_metadata("tas", 2001, 7);
    save(w.in.chelsa_dir / importer::chelsa_file_name("tas", 2001, 7), geotiff({cold}, o.climate_grid.west, o.climate_grid.north, o.climate_grid.step, o.climate_grid.step, opt));
    // A year outside the period changes nothing.
    write_chelsa_file(o.climate_grid, w.in.chelsa_dir, "tas", 1999, 7, [](const std::string&, double, double, int, int) { return true; });
    const auto b = importer::build_environment(w.map, w.in, o);
    ASSERT_TRUE(b.climate_ok) << b.report;
    EXPECT_EQ(b.climate.provinces[w.index("plain")].climate.groups[0].months[6].mean, 210);  // 21.0 C
}

TEST(ClimateImport, IncompleteOrDamagedFilesLeaveTheClimatologyMissing) {
    SyntheticWorld w("clim_bad");
    auto o = chelsa_options();
    const auto& g = o.climate_grid;
    write_chelsa(g, w.in.chelsa_dir);
    const auto expect_missing = [&](const char* what) {
        const auto b = importer::build_environment(w.map, w.in, o);
        ASSERT_TRUE(b.ok) << what << ": the rest of the import must still work";
        EXPECT_FALSE(b.climate_ok) << what;
        EXPECT_FALSE(b.warnings.empty()) << what;
        EXPECT_FALSE(b.climate.sources[0].present) << what;
        for (const auto& p : b.climate.provinces) EXPECT_EQ(p.climate.status, world::DataStatus::Missing) << what;
        EXPECT_EQ(b.climate.provinces[0].coast.ocean.status, world::DataStatus::Missing);  // no sea zones in this world
        EXPECT_EQ(b.climate.provinces[w.index("plain")].elevation.status, world::DataStatus::Measured) << what;
    };
    const auto file = w.in.chelsa_dir / importer::chelsa_file_name("tasmax", 2001, 3);
    const auto keep = w.dir / "keep.tif";
    std::filesystem::copy_file(file, keep);
    // Cut before the blocks end.
    std::filesystem::resize_file(file, std::filesystem::file_size(file) / 2);
    expect_missing("truncated");
    // Absent.
    std::filesystem::remove(file);
    expect_missing("absent");
    const auto rewrite = [&](const std::string& metadata, float value, int ni, int nj, double step) {
        Level level{ni, nj, std::vector<float>(static_cast<std::size_t>(ni) * static_cast<std::size_t>(nj), value)};
        TiffOptions t;
        t.bits = 16;
        t.nodata = 65535;
        t.metadata = metadata;
        save(file, geotiff({level}, g.west, g.north, step, step, t));
    };
    rewrite(chelsa_metadata("tasmax", 2001, 3), 150.0f, g.ni, g.nj, g.step);
    expect_missing("degrees where tenths of a kelvin are due");
    rewrite(chelsa_metadata("tasmax", 2001, 4), 2900.0f, g.ni, g.nj, g.step);
    expect_missing("another month");
    rewrite(chelsa_metadata("tas", 2001, 3), 2900.0f, g.ni, g.nj, g.step);
    expect_missing("another variable");
    rewrite("", 2900.0f, g.ni, g.nj, g.step);
    expect_missing("no metadata");
    rewrite(chelsa_metadata("tasmax", 2001, 3), 2900.0f, g.ni / 2, g.nj / 2, g.step * 2);
    expect_missing("another grid");
    {
        std::string changed = chelsa_metadata("tasmax", 2001, 3);
        changed.replace(changed.find(">0.1<"), 5, ">0.01<");
        rewrite(changed, 2900.0f, g.ni, g.nj, g.step);
        expect_missing("another scale");
    }
    std::filesystem::remove(file);
    std::filesystem::rename(keep, file);
    const auto restored = importer::build_environment(w.map, w.in, o);
    EXPECT_TRUE(restored.climate_ok) << restored.report;
}

TEST(ClimateImport, NoProvinceTakesTheValueOfAnother) {
    SyntheticWorld w("clim_near");
    auto o = chelsa_options();
    // No value in a single field of a single year where islet2 is, and half of the plain without values.
    write_chelsa(o.climate_grid, w.in.chelsa_dir, [](const std::string& v, double lon, double lat, int y, int m) {
        if (v == "tas" && y == 2000 && m == 1 && std::abs(lon - 2.75) < 0.1 && std::abs(lat - 1.25) < 0.3) return true;
        return lon < 0.5 && lat > 0.0 && lat < 1.0;
    });
    const auto b = importer::build_environment(w.map, w.in, o);
    ASSERT_TRUE(b.climate_ok) << b.report;
    const auto& plain = b.climate.provinces[w.index("plain")].climate;
    EXPECT_EQ(plain.status, world::DataStatus::Measured);
    EXPECT_GT(plain.coverage, 400);  // in part, and it says so
    EXPECT_LT(plain.coverage, 600);
    // The mean uses only the cells with a value: at 0.75 E.
    EXPECT_NEAR(plain.groups[0].months[0].mean, (281.0 + 0.25 + 0.75 * 0.25 - 273.15) * 10, 1);
    // A month without a value means no climate at all, and its neighbours lend nothing.
    EXPECT_EQ(b.climate.provinces[w.index("islet2")].climate.status, world::DataStatus::Missing);
    EXPECT_NE(b.climate.provinces[w.index("islet")].climate.status, world::DataStatus::Missing);
}

TEST(ClimateImport, TooSmallForACellMeansTheCellWhereItIs) {
    SyntheticWorld w("clim_small");
    auto o = chelsa_options();
    write_chelsa(o.climate_grid, w.in.chelsa_dir);
    const auto b = importer::build_environment(w.map, w.in, o);
    ASSERT_TRUE(b.climate_ok) << b.report;
    // Whatever way the province got there, it reads the cell under its own label point.
    for (const char* id : {"islet", "islet2"}) {
        const auto& islet = b.climate.provinces[w.index(id)].climate;
        ASSERT_NE(islet.status, world::DataStatus::Missing) << id;
        const auto at = w.map.provinces[w.index(id)].label_point;
        const auto cell = o.climate_grid.cell(at.lon, at.lat);
        const double raw = static_cast<double>(chelsa_raw("tas", o.climate_grid.lon_of(cell), o.climate_grid.lat_of(cell), 1));
        EXPECT_NEAR(islet.groups[0].months[0].mean, importer::chelsa_celsius(raw) * 10, 1) << id;
    }
}

TEST(ClimateImport, BeyondTheGridIsMissingNotExtrapolated) {
    SyntheticWorld w("clim_north");
    auto o = chelsa_options();
    // CHELSA ends at 84 N; here the grid ends at 1 N.
    o.climate_grid.north = 1.0;
    o.climate_grid.nj = 6;
    write_chelsa(o.climate_grid, w.in.chelsa_dir);
    const auto b = importer::build_environment(w.map, w.in, o);
    ASSERT_TRUE(b.climate_ok) << b.report;
    EXPECT_EQ(b.climate.provinces[w.index("plain")].climate.status, world::DataStatus::Measured);
    EXPECT_EQ(b.climate.provinces[w.index("plateau")].climate.status, world::DataStatus::Missing);  // 1 to 2 N
    EXPECT_EQ(b.climate.provinces[w.index("ice")].climate.status, world::DataStatus::Missing);
}

namespace {
// Sea zones around the synthetic world: an ocean far to the west, a sea connected
// to it just to the east, an enclosed sea to the south, nearer than either.
void add_sea_zones(SyntheticWorld& w, bool with_closed = true) {
    geo::MapLayer seas;
    seas.id = std::string(world::layer_id::kSeaZones);
    const auto zone = [&](const char* id, const char* category, bool isolated, double x0, double y0, double x1, double y1) {
        geo::MapFeature feature;
        feature.key = id;
        feature.ring_first = static_cast<std::uint32_t>(seas.rings.size());
        feature.ring_count = 1;
        geo::RingRange ring;
        ring.first = seas.vertex_count();
        const auto edge = [&](double ax, double ay, double bx, double by) {
            for (int k = 0; k < 100; ++k) {
                seas.coords.push_back(static_cast<float>(ax + (bx - ax) * k / 100.0));
                seas.coords.push_back(static_cast<float>(ay + (by - ay) * k / 100.0));
            }
        };
        edge(x0, y0, x1, y0);
        edge(x1, y0, x1, y1);
        edge(x1, y1, x0, y1);
        edge(x0, y1, x0, y0);
        ring.count = seas.vertex_count() - ring.first;
        seas.rings.push_back(ring);
        world::SeaZoneRecord record;
        record.id = id;
        record.category = category;
        record.isolated = isolated;
        record.feature = static_cast<std::uint32_t>(seas.features.size());
        seas.features.push_back(feature);
        w.map.sea_zones.push_back(record);
    };
    zone("outer_ocean", "ocean", false, -12, -5, -8, 5);
    zone("connected_sea", "sea", false, 3, -5, 5, 5);
    if (with_closed) zone("enclosed_sea", "inland_sea", true, 0, -2, 3, -0.5);
    w.map.layers.push_back(seas);
}
}  // namespace

TEST(CoastDistance, ThreeSeparateMeasuresAndAnEnclosedSeaIsNotTheOcean) {
    SyntheticWorld w("coast");
    add_sea_zones(w);
    w.map.provinces[w.index("plain")].sea_zones = {0};
    w.map.provinces[w.index("cap")].sea_zones = {1};
    w.map.provinces[w.index("coast")].sea_zones = {2};
    w.map.provinces[w.index("islet")].sea_zones = {1};
    w.map.provinces[w.index("islet")].island_parts = 1;
    const auto b = importer::build_environment(w.map, w.in, {});
    ASSERT_TRUE(b.ok) << b.report;

    // Touching the ocean is touching open water too.
    const auto& plain = b.climate.provinces[w.index("plain")].coast;
    EXPECT_TRUE(plain.on_ocean);
    EXPECT_TRUE(plain.on_open_sea);
    EXPECT_FALSE(plain.on_closed_sea);
    EXPECT_TRUE(plain.coastal());
    EXPECT_EQ(plain.ocean.status, world::DataStatus::Derived);
    EXPECT_EQ(plain.ocean.nearest_km, 0);
    EXPECT_EQ(plain.open_water.nearest_km, 0);

    // A connected sea is open water, not the ocean.
    const auto& cap = b.climate.provinces[w.index("cap")].coast;
    EXPECT_FALSE(cap.on_ocean);
    EXPECT_TRUE(cap.on_open_sea);
    EXPECT_EQ(cap.open_water.nearest_km, 0);
    EXPECT_GT(cap.ocean.nearest_km, 1000);

    // On an enclosed sea only: coastal for the map, yet far from any open water.
    const auto& shore = b.climate.provinces[w.index("coast")].coast;
    EXPECT_TRUE(shore.on_closed_sea);
    EXPECT_FALSE(shore.on_open_sea);
    EXPECT_FALSE(shore.on_ocean);
    EXPECT_TRUE(shore.coastal());
    EXPECT_EQ(shore.closed_sea.nearest_km, 0);
    EXPECT_GT(shore.open_water.nearest_km, 50);
    EXPECT_GT(shore.ocean.nearest_km, 1000);

    // Inland: the three distances differ and each one has its own water.
    const auto& ridge = b.climate.provinces[w.index("ridge")].coast;
    EXPECT_FALSE(ridge.coastal());
    EXPECT_NEAR(ridge.ocean.nearest_km, 1001, 5);       // west edge at 1 E, the ocean at 8 W
    EXPECT_NEAR(ridge.open_water.nearest_km, 111, 3);   // east edge at 2 E, the sea at 3 E
    EXPECT_NEAR(ridge.closed_sea.nearest_km, 56, 3);    // south edge on the equator, the sea at 0.5 S
    EXPECT_GE(ridge.ocean.median_km, ridge.ocean.nearest_km);

    EXPECT_TRUE(b.climate.provinces[w.index("islet")].coast.island);
}

TEST(CoastDistance, TheEnclosedSeaChangesNoOtherMeasure) {
    SyntheticWorld with("coast_with"), without("coast_without");
    add_sea_zones(with, true);
    add_sea_zones(without, false);
    const auto a = importer::build_environment(with.map, with.in, {});
    const auto b = importer::build_environment(without.map, without.in, {});
    ASSERT_TRUE(a.ok && b.ok);
    for (std::size_t i = 0; i < a.climate.provinces.size(); ++i) {
        const auto& x = a.climate.provinces[i].coast;
        const auto& y = b.climate.provinces[i].coast;
        EXPECT_EQ(x.ocean.nearest_km, y.ocean.nearest_km) << i;
        EXPECT_EQ(x.ocean.median_km, y.ocean.median_km) << i;
        EXPECT_EQ(x.open_water.nearest_km, y.open_water.nearest_km) << i;
        EXPECT_EQ(x.open_water.median_km, y.open_water.median_km) << i;
        EXPECT_EQ(x.closed_sea.status, world::DataStatus::Derived) << i;
        EXPECT_EQ(y.closed_sea.status, world::DataStatus::Missing) << i;  // a water the map lacks: missing, never zero
    }
}

TEST(CoastDistance, WithoutSeaZonesEveryMeasureIsMissing) {
    SyntheticWorld w("coast_none");
    const auto b = importer::build_environment(w.map, w.in, {});
    ASSERT_TRUE(b.ok);
    for (const auto& p : b.climate.provinces) {
        EXPECT_EQ(p.coast.ocean.status, world::DataStatus::Missing);
        EXPECT_EQ(p.coast.open_water.status, world::DataStatus::Missing);
        EXPECT_EQ(p.coast.closed_sea.status, world::DataStatus::Missing);
        EXPECT_FALSE(p.coast.coastal());
    }
}

// ---------------------------------------------------------------- the check of the ERA5-Land download

TEST(ChelsaVerification, EmptyFolderIsReportedAndNothingIsDeclaredComplete) {
    const auto dir = test::temp_dir("chelsa_verify_empty");
    std::filesystem::remove_all(dir);
    const auto c = importer::verify_chelsa(dir, test_grid(), dir / "lock");
    EXPECT_FALSE(c.complete);
    EXPECT_EQ(c.problems.size(), 96u);  // 4 variables x 2 years x 12 months
    EXPECT_NE(c.report.find("NOT COMPLETE"), std::string::npos);
}

TEST(ChelsaVerification, ACompleteDownloadPassesAndEveryFileHasItsHash) {
    const auto dir = test::temp_dir("chelsa_verify_ok");
    std::filesystem::remove_all(dir);
    write_chelsa(test_grid(), dir);
    const auto c = importer::verify_chelsa(dir, test_grid(), dir / "lock");
    EXPECT_TRUE(c.complete) << c.report;
    ASSERT_EQ(c.hashes.size(), 96u);
    for (const auto& [name, sha] : c.hashes) EXPECT_EQ(sha.size(), 64u) << name;
    EXPECT_GT(c.bytes, 0u);
    EXPECT_EQ(c.report.find("NOT COMPLETE"), std::string::npos);
    // The same files again give the same report.
    EXPECT_EQ(importer::verify_chelsa(dir, test_grid(), dir / "lock").report, c.report);
}

TEST(ChelsaVerification, EveryDefectIsCaught) {
    const auto dir = test::temp_dir("chelsa_verify_bad");
    std::filesystem::remove_all(dir);
    const auto g = test_grid();
    write_chelsa(g, dir);
    const auto file = dir / importer::chelsa_file_name("pr", 2000, 3);
    const auto keep = test::temp_dir("chelsa_verify_keep") / "keep.tif";
    std::filesystem::create_directories(keep.parent_path());
    std::filesystem::copy_file(file, keep, std::filesystem::copy_options::overwrite_existing);
    const auto restore = [&] { std::filesystem::copy_file(keep, file, std::filesystem::copy_options::overwrite_existing); };
    const auto fails = [&](const char* what) {
        const auto c = importer::verify_chelsa(dir, g, dir / "lock");
        EXPECT_FALSE(c.complete) << what;
        EXPECT_EQ(c.problems.size(), 1u) << what << ": " << c.report.substr(0, 400);
        restore();
    };
    const auto rewrite = [&](const std::string& metadata, float value) {
        Level level{g.ni, g.nj, std::vector<float>(static_cast<std::size_t>(g.ni) * static_cast<std::size_t>(g.nj), value)};
        TiffOptions t;
        t.bits = 16;
        t.nodata = 65535;
        t.metadata = metadata;
        save(file, geotiff({level}, g.west, g.north, g.step, g.step, t));
    };
    // The rewritten file is good until a defect is put in it.
    rewrite(chelsa_metadata("pr", 2000, 3), 60.0f);
    EXPECT_TRUE(importer::verify_chelsa(dir, g, dir / "lock").complete);
    std::filesystem::resize_file(file, std::filesystem::file_size(file) / 2);
    fails("truncated");
    std::filesystem::remove(file);
    fails("missing");
    rewrite(chelsa_metadata("pr", 2000, 4), 60.0f);
    fails("another month");
    rewrite(chelsa_metadata("pr", 1999, 3), 60.0f);
    fails("a year outside the period");
    rewrite(chelsa_metadata("tas", 2000, 3), 60.0f);
    fails("another variable");
    {
        std::string changed = chelsa_metadata("pr", 2000, 3);
        changed.replace(changed.find("kg m-2 month-1"), 14, "kg m-2 s-1");
        rewrite(changed, 60.0f);
        fails("another unit");
    }
    {
        std::string changed = chelsa_metadata("pr", 2000, 3);
        changed.replace(changed.find("CHELSA_V2.1"), 11, "CHELSA_V1.2");
        rewrite(changed, 60.0f);
        fails("another version");
    }
    rewrite(chelsa_metadata("pr", 2000, 3), 30000.0f);
    fails("precipitation out of range");
    // A file that changed after the lock was written.
    {
        const auto first = importer::verify_chelsa(dir, g, dir / "lock");
        ASSERT_TRUE(first.complete) << first.report;
        std::ofstream lock(dir / "lock", std::ios::binary);
        const std::string changed = importer::chelsa_file_name("tasmin", 2001, 7);
        for (const auto& [name, sha] : first.hashes) lock << name << " " << (name == changed ? std::string(64, '0') : sha) << "\n";
        lock.close();
        const auto c = importer::verify_chelsa(dir, g, dir / "lock");
        EXPECT_FALSE(c.complete);
        ASSERT_EQ(c.problems.size(), 1u);
        EXPECT_NE(c.problems[0].find(changed), std::string::npos);
    }
}

TEST(ChelsaVerification, TheBandAtTheSouthPoleIsReportedAndIgnoredButNowhereElse) {
    const importer::ClimateGrid real;
    EXPECT_EQ(real.cell(0.0, -89.95), importer::kNoCell);
    EXPECT_NE(real.cell(0.0, -89.85), importer::kNoCell);
    const auto dir = test::temp_dir("chelsa_verify_pole");
    std::filesystem::remove_all(dir);
    auto g = test_grid();
    g.ni = 4;
    g.nj = 20;
    g.west = 0;
    g.north = -89.0;
    g.step = 0.05;
    write_chelsa(g, dir);
    const auto rewrite = [&](int bad_row) {
        Level level{g.ni, g.nj, std::vector<float>(static_cast<std::size_t>(g.ni) * static_cast<std::size_t>(g.nj), 60.0f)};
        for (int c = 0; c < g.ni; ++c) level.values[static_cast<std::size_t>(bad_row) * static_cast<std::size_t>(g.ni) + static_cast<std::size_t>(c)] = 44564.0f;
        TiffOptions t;
        t.bits = 16;
        t.nodata = 65535;
        t.metadata = chelsa_metadata("pr", 2000, 3);
        save(dir / importer::chelsa_file_name("pr", 2000, 3), geotiff({level}, g.west, g.north, g.step, g.step, t));
    };
    rewrite(g.nj - 1);  // -89.975
    const auto pole = importer::verify_chelsa(dir, g, dir / "lock");
    EXPECT_TRUE(pole.complete) << pole.summary;
    EXPECT_EQ(pole.polar_values, 4u);
    EXPECT_NE(pole.summary.find("not read"), std::string::npos);
    rewrite(g.nj - 3);  // -89.875: north of the limit, the same value is an error
    const auto wrong = importer::verify_chelsa(dir, g, dir / "lock");
    EXPECT_FALSE(wrong.complete);
    EXPECT_EQ(wrong.polar_values, 0u);
}

TEST(ChelsaVerification, ProvinceResultsAreCheckedForCoherence) {
    world::ClimateDb db;
    world::ProvinceExtra lisbon, moscow;
    lisbon.id = "prt_lisboa";
    moscow.id = "rus_moskva";
    db.provinces = {lisbon, moscow};
    // No climatology: it is reported as missing, never as coherent.
    auto problems = importer::check_climate_results(db);
    ASSERT_EQ(problems.size(), 1u);
    EXPECT_NE(problems[0].find("missing"), std::string::npos);
    const auto fill = [](world::ProvinceExtra& p, int january, int july) {
        p.climate.status = world::DataStatus::Measured;
        p.climate.groups[0].share = 1000;
        for (int m = 0; m < 12; ++m) {
            const int mean = january + (july - january) * (m <= 6 ? m : 12 - m) / 6;
            p.climate.groups[0].months[static_cast<std::size_t>(m)] = {static_cast<std::int16_t>(mean), static_cast<std::int16_t>(mean - 40), static_cast<std::int16_t>(mean + 40), 20};
        }
    };
    fill(db.provinces[0], 115, 225);
    fill(db.provinces[1], -80, 190);
    EXPECT_TRUE(importer::check_climate_results(db).empty());
    auto warm = db;
    fill(warm.provinces[1], 30, 190);
    EXPECT_FALSE(importer::check_climate_results(warm).empty());
    auto maritime = db;
    fill(maritime.provinces[1], -5, 60);
    EXPECT_FALSE(importer::check_climate_results(maritime).empty());
    auto wet = db;
    wet.provinces[0].climate.groups[0].months[3].rain = -3;
    EXPECT_FALSE(importer::check_climate_results(wet).empty());
    auto crossed = db;
    crossed.provinces[0].climate.groups[0].months[3].low = static_cast<std::int16_t>(crossed.provinces[0].climate.groups[0].months[3].mean + 100);
    EXPECT_FALSE(importer::check_climate_results(crossed).empty());
    auto hole = db;
    hole.provinces[0].climate.groups[0].months[3].mean = world::kNoClimateValue;
    EXPECT_FALSE(importer::check_climate_results(hole).empty());
}

// ---------------------------------------------------------------- the finer relief

TEST(PhysicalRelief, FlatAndSeaAreNeutralAndSlopesFacingTheLightAreBrighter) {
    const int width = 64, height = 32;
    const std::size_t n = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    std::vector<std::int32_t> sum(n, 0);
    std::vector<std::uint8_t> count(n, 0);
    // Land in the middle rows; a ridge running north-south at column 30, on flat ground.
    for (int y = 12; y < 20; ++y)
        for (int x = 10; x < 50; ++x) {
            const std::size_t i = static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x);
            sum[i] = x == 30 ? 80000 : 0;
            count[i] = 2;
        }
    geodata::Raster relief;
    importer::compose_relief_image(sum, count, width, height, 6.0, relief);
    ASSERT_EQ(relief.channels, 1);
    ASSERT_EQ(relief.width, width);
    ASSERT_EQ(relief.pixels.size(), n);
    const auto at = [&](int x, int y) { return relief.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)]; };
    EXPECT_EQ(at(2, 2), 206);    // sea
    EXPECT_EQ(at(15, 15), 206);  // flat land
    EXPECT_GT(at(29, 15), 206);  // faces the light (north-west)
    EXPECT_LT(at(31, 15), 206);  // in shadow
    // One channel goes through the image file unchanged.
    const auto file = test::temp_dir("physical_relief") / "relief.aetimg";
    std::filesystem::create_directories(file.parent_path());
    std::string error;
    ASSERT_TRUE(geodata::write_image_file(file, relief, error)) << error;
    const auto back = geodata::read_image_file(file, error);
    ASSERT_TRUE(back.has_value()) << error;
    EXPECT_EQ(back->channels, 1);
    EXPECT_EQ(back->pixels, relief.pixels);
}

TEST(PhysicalRelief, BuiltOnlyWhenAskedAndIdenticalBetweenRuns) {
    SyntheticWorld w("relief");
    importer::EnvironmentOptions o;
    o.relief_width = 256;
    const auto a = importer::build_environment(w.map, w.in, o);
    const auto b = importer::build_environment(w.map, w.in, o);
    ASSERT_TRUE(a.ok && b.ok) << a.report;
    EXPECT_EQ(a.physical_relief.width, 256);
    EXPECT_EQ(a.physical_relief.height, 128);
    EXPECT_EQ(a.physical_relief.channels, 1);
    EXPECT_EQ(a.physical_relief.pixels, b.physical_relief.pixels);
    const auto none = importer::build_environment(w.map, w.in, {});
    EXPECT_TRUE(none.physical_relief.pixels.empty());
}

TEST(MountainPasses, TheFileNamesTheLinkAndTheImportOnlyChecksIt) {
    SyntheticWorld w("passes");
    w.in.passes = w.dir / "passes.json";
    test::write_file(w.in.passes, R"({"passes":[
      {"id":"good","name":"Good","lon":1.0,"lat":0.5,"height_m":1000,"role":"lowest_crossing","confidence":"medium","province_a":"plain","province_b":"ridge","source":"s"},
      {"id":"route","name":"Route","lon":1.0,"lat":0.3,"height_m":1900,"role":"historic_route","confidence":"high","province_a":"plain","province_b":"ridge","source":"s"},
      {"id":"far","name":"Far","lon":0.5,"lat":0.5,"height_m":50,"role":"lowest_crossing","confidence":"high","province_a":"plain","province_b":"ridge","source":"s"},
      {"id":"apart","name":"Apart","lon":1.0,"lat":0.5,"height_m":1000,"role":"lowest_crossing","confidence":"high","province_a":"plain","province_b":"coast","source":"s"},
      {"id":"weak","name":"Weak","lon":1.0,"lat":0.5,"height_m":1000,"role":"lowest_crossing","confidence":"low","province_a":"plain","province_b":"ridge","source":"s"},
      {"id":"wrong_height","name":"Wrong","lon":1.0,"lat":0.5,"height_m":2600,"role":"lowest_crossing","confidence":"high","province_a":"plain","province_b":"ridge","source":"s"},
      {"id":"no_source","name":"None","lon":1.0,"lat":0.5,"height_m":1000,"role":"lowest_crossing","confidence":"high","province_a":"plain","province_b":"ridge"},
      {"id":"nowhere","name":"Nowhere","lon":1.0,"lat":0.5,"height_m":1000,"role":"lowest_crossing","confidence":"high","province_a":"plain","province_b":"atlantis","source":"s"}
    ]})");
    const auto b = importer::build_environment(w.map, w.in, {});
    ASSERT_TRUE(b.ok) << b.report;
    const auto find = [&](const std::string& id) -> const world::MountainPass* {
        for (const auto& p : b.climate.passes)
            if (p.id == id) return &p;
        return nullptr;
    };
    const auto* good = find("good");
    ASSERT_NE(good, nullptr);
    EXPECT_TRUE(good->pertinent);
    EXPECT_TRUE(good->prevails);
    EXPECT_EQ(good->dem_height_m, 1000);  // GLO-90 at the notch
    EXPECT_LT(good->border_distance_m, 200);
    const auto* route = find("route");
    EXPECT_TRUE(route->pertinent);
    EXPECT_FALSE(route->prevails);  // recorded, the automatic estimate stays
    const auto* far = find("far");
    EXPECT_FALSE(far->pertinent);  // 55 km from the border: named on the link, not on it
    EXPECT_GT(far->border_distance_m, 50000);
    const auto* apart = find("apart");
    EXPECT_EQ(apart->link, -1);  // near a border, but not of the provinces it names: never reassigned
    EXPECT_FALSE(apart->pertinent);
    EXPECT_FALSE(find("weak")->prevails);
    EXPECT_FALSE(find("wrong_height")->prevails);  // GLO-90 disagrees by far more than the 150 m allowed
    EXPECT_EQ(find("no_source"), nullptr);
    EXPECT_EQ(find("nowhere"), nullptr);
    std::size_t index = 0;
    for (; index < b.db.links.size(); ++index)
        if (static_cast<std::int32_t>(index) == good->link) break;
    const auto passage = world::link_passage(b.db, b.climate, index);
    EXPECT_EQ(passage.height_m, 1000);
    EXPECT_EQ(passage.status, world::DataStatus::Measured);
}

TEST(PermanentIce, SurfaceMorphologyAndCoverStaySeparate) {
    // On ice without relief there is no morphology to classify, whatever the height.
    EXPECT_EQ(importer::classify_cell(3000, 1.0, 100, true), world::kUnclassified);
    EXPECT_EQ(importer::classify_cell(1200, 0.5, 50, true), world::kUnclassified);
    EXPECT_EQ(importer::classify_cell(200, 0.5, 50, true), world::kUnclassified);
    // Rock showing through a glaciated range stays a mountain.
    EXPECT_EQ(importer::classify_cell(3000, 10.0, 900, true), world::kMountain);
    // The same flat surface without ice is a plateau.
    EXPECT_EQ(importer::classify_cell(1200, 0.5, 50, false), world::kPlateau);

    SyntheticWorld w("ice");
    importer::EnvironmentOptions o;
    o.worldcover_level = 0;  // finer than the 30" cells, as on the real data
    const auto b = importer::build_environment(w.map, w.in, o);
    ASSERT_TRUE(b.ok) << b.report;
    const auto& cap = b.db.provinces[w.index("cap")];
    EXPECT_EQ(cap.elevation.status, world::DataStatus::Measured);
    EXPECT_EQ(cap.elevation.mean, 1200);                        // the surface height is kept
    EXPECT_GE(cap.surface.snow_ice, 900);                       // the cover is kept
    EXPECT_GE(cap.terrain.share[world::kUnclassified], 900);    // the morphology is not invented
    EXPECT_EQ(cap.terrain.share[world::kPlateau], 0);
    EXPECT_TRUE(cap.note & world::kNoteIceSurface);
    EXPECT_GE(b.climate.provinces[w.index("cap")].elevation.ice_cells, 900);
    EXPECT_FALSE(b.db.provinces[w.index("plain")].note & world::kNoteIceSurface);
}

TEST(PhysicalMap, ThePaletteKeepsTheCategoriesApartAndPixelsShowShares) {
    importer::PhysicalPalette p;
    std::vector<std::string> problems;
    const auto file = importer::load_physical_palette(test::source_dir() / "data/geo/physical_palette.json", problems);
    EXPECT_TRUE(problems.empty());
    EXPECT_EQ(file.plateau.r, p.plateau.r);  // the checked-in file and the defaults agree
    EXPECT_GT(importer::smallest_palette_distance(file), 40.0);
    // Four pixels: all plain; half plain, half mountain; under ice; open deep sea.
    std::vector<importer::PhysicalPixel> px(8 * 4);
    px[0].classes[world::kPlain] = 100;
    px[1].classes[world::kPlain] = 50;
    px[1].classes[world::kMountain] = 50;
    px[2].classes[world::kPlateau] = 100;
    px[2].wc_total = 1000;
    px[2].wc_ice = 1000;
    px[3].classes[world::kPlain] = 100;
    px[3].desert = 100;
    px[4].sea = 100;
    px[4].sea_sum = -500000;
    geodata::Raster land, sea;
    importer::compose_physical_images(px, 8, 4, p, land, sea);
    ASSERT_EQ(land.channels, 4);
    EXPECT_EQ(land.at(0, 0, 0), p.plain.r);
    EXPECT_NEAR(land.at(1, 0, 0), (p.plain.r + p.mountain.r) / 2, 1);  // a mixed pixel, not the minority's colour
    EXPECT_EQ(land.at(2, 0, 2), p.ice.b);
    EXPECT_EQ(land.at(3, 0, 1), p.desert.g);
    EXPECT_EQ(land.at(0, 0, 3), 206);  // flat ground as the shader expects
    EXPECT_LT(sea.at(4, 0, 0), sea.at(0, 0, 0));  // deeper is darker in R
    EXPECT_EQ(sea.at(4, 0, 2), 255);              // water
    EXPECT_EQ(sea.at(0, 0, 2), 0);                // land
}

TEST(PhysicalMap, ReliefShadesTheSideAwayFromTheLight) {
    importer::PhysicalPalette p;
    std::vector<importer::PhysicalPixel> px(1024 * 512);
    for (auto& x : px) {
        x.classes[world::kMountain] = 10;
        x.land_sum = 10 * 500;
    }
    // A hill in the middle of the image.
    px[256 * 1024 + 512].land_sum = 10 * 3000;
    geodata::Raster land, sea;
    importer::compose_physical_images(px, 1024, 512, p, land, sea);
    EXPECT_GT(land.at(511, 256, 3), 206);  // west of the top: faces the light
    EXPECT_LT(land.at(513, 256, 3), 206);  // east of it: in shadow
}

TEST(ClimateImport, BuildsAreIdenticalAndTheSettingsChangeTheFingerprint) {
    SyntheticWorld a("det_clim");
    auto o = chelsa_options();
    o.physical_width = 64;
    write_chelsa(o.climate_grid, a.in.chelsa_dir);
    const auto x = importer::build_environment(a.map, a.in, o), y = importer::build_environment(a.map, a.in, o);
    ASSERT_TRUE(x.climate_ok && y.climate_ok);
    EXPECT_EQ(world::encode_climate(x.climate), world::encode_climate(y.climate));
    EXPECT_EQ(world::encode_environment(x.db), world::encode_environment(y.db));
    EXPECT_EQ(x.physical_land.pixels, y.physical_land.pixels);
    EXPECT_EQ(x.physical_sea.pixels, y.physical_sea.pixels);
    const auto id = importer::identify_environment(a.map, a.in, o);
    const auto before = importer::identify_climate(id, a.in, o.climate_grid).fingerprint;
    EXPECT_EQ(before, x.climate.fingerprint);
    a.in.zones = a.dir / "zones.json";
    test::write_file(a.in.zones, R"({"zones":[{"id":"low","upper_m":1000},{"id":"high"}]})");
    EXPECT_NE(importer::identify_climate(id, a.in, o.climate_grid).fingerprint, before);
}

// ================================================================ E3: the real database

namespace {
const std::optional<world::ClimateDb>& real_climate() {
    static std::optional<world::ClimateDb> c;
    static bool tried = false;
    if (!tried) {
        tried = true;
        std::string error;
        c = world::read_climate(test::source_dir() / "data/geo/build/climate.aeclim", error);
    }
    return c;
}
const world::ProvinceExtra* extra(const world::ClimateDb& c, const std::string& id) {
    for (const auto& p : c.provinces)
        if (p.id == id) return &p;
    return nullptr;
}
}  // namespace

#define REQUIRE_CLIMATE()                                                                 \
    const Real& r = real();                                                               \
    const auto& loaded = real_climate();                                                  \
    if (!r.db || !r.map || !loaded) {                                                     \
        GTEST_SKIP() << "climate database not imported: run aeternum_import environment"; \
    }                                                                                     \
    const world::ClimateDb& climate = *loaded;                                            \
    const world::EnvironmentDb& db = *r.db;                                               \
    (void)climate;                                                                        \
    (void)db;

TEST(RealClimate, EveryProvinceInOrderWithDistributionAndCoast) {
    REQUIRE_CLIMATE();
    ASSERT_EQ(climate.provinces.size(), 2934u);
    EXPECT_EQ(climate.environment_fingerprint, db.fingerprint);
    for (std::size_t i = 0; i < climate.provinces.size(); ++i) {
        const auto& p = climate.provinces[i];
        EXPECT_EQ(p.id, db.provinces[i].id);
        for (const world::WaterReach* w : {&p.coast.ocean, &p.coast.open_water, &p.coast.closed_sea}) {
            EXPECT_EQ(w->status, world::DataStatus::Derived) << p.id;
            EXPECT_LE(w->nearest_km, w->median_km + 15) << p.id;  // the median is on a 0.1 degree grid
        }
        if (p.coast.on_ocean) EXPECT_EQ(p.coast.ocean.nearest_km, 0) << p.id;
        if (p.coast.on_open_sea) EXPECT_EQ(p.coast.open_water.nearest_km, 0) << p.id;
        if (p.coast.on_closed_sea) EXPECT_EQ(p.coast.closed_sea.nearest_km, 0) << p.id;
        // The ocean is a part of the open water: it can never be nearer.
        EXPECT_LE(p.coast.open_water.nearest_km, p.coast.ocean.nearest_km) << p.id;
        EXPECT_LE(p.coast.open_water.median_km, p.coast.ocean.median_km) << p.id;
        EXPECT_EQ(p.coast.coastal(), !r.map->provinces[i].sea_zones.empty()) << p.id;
        if (db.provinces[i].elevation.status == world::DataStatus::Measured) EXPECT_EQ(p.elevation.status, world::DataStatus::Measured) << p.id;
    }
}

TEST(RealClimate, CoastMatchesKnownGeography) {
    REQUIRE_CLIMATE();
    const auto* lisbon = extra(climate, "prt_lisboa");
    const auto* moscow = extra(climate, "rus_moskva");
    const auto* tirol = extra(climate, "aut_tirol");
    const auto* xizang = extra(climate, "chn_xizang");
    ASSERT_TRUE(lisbon && moscow && tirol && xizang);
    EXPECT_TRUE(lisbon->coast.on_ocean);
    EXPECT_FALSE(moscow->coast.coastal());
    EXPECT_FALSE(tirol->coast.coastal());
    EXPECT_GT(moscow->coast.open_water.nearest_km, 400);
    EXPECT_GT(moscow->coast.open_water.nearest_km, tirol->coast.open_water.nearest_km);
    // Tirol is near the Adriatic, far from any ocean: two different measures.
    EXPECT_LT(tirol->coast.open_water.nearest_km, 250);
    EXPECT_GT(tirol->coast.ocean.nearest_km, 500);
    EXPECT_GT(xizang->coast.open_water.median_km, moscow->coast.open_water.median_km);
    EXPECT_TRUE(extra(climate, "nor_svalbard")->coast.island);
}

TEST(RealClimate, TheCaspianIsAClosedSeaNotTheOcean) {
    REQUIRE_CLIMATE();
    // It stays in the geography, the only closed sea of the map, with its shores.
    const world::SeaZoneRecord* caspian = nullptr;
    int closed = 0;
    for (const auto& z : r.map->sea_zones) {
        if (z.isolated) ++closed;
        if (z.id == "mar_caspio") caspian = &z;
    }
    ASSERT_NE(caspian, nullptr);
    EXPECT_TRUE(caspian->isolated);
    EXPECT_EQ(caspian->category, "inland_sea");
    EXPECT_EQ(closed, 1);
    EXPECT_GE(caspian->coasts.size(), 5u);
    // Its shores count as on a closed sea and, when that is all they touch, stay far
    // from the open water: this is where a single distance from the sea would lie.
    int only_caspian = 0;
    for (const std::uint32_t c : caspian->coasts) {
        const auto& coast = climate.provinces[c].coast;
        EXPECT_TRUE(coast.on_closed_sea) << climate.provinces[c].id;
        EXPECT_EQ(coast.closed_sea.nearest_km, 0) << climate.provinces[c].id;
        if (coast.on_open_sea) continue;
        ++only_caspian;
        EXPECT_FALSE(coast.on_ocean) << climate.provinces[c].id;
        EXPECT_GT(coast.open_water.nearest_km, 200) << climate.provinces[c].id;
        EXPECT_GT(coast.ocean.nearest_km, coast.open_water.nearest_km) << climate.provinces[c].id;
    }
    EXPECT_GE(only_caspian, 5);
    // Nothing that is not on its shore claims it.
    int on_closed = 0;
    for (const auto& p : climate.provinces) on_closed += p.coast.on_closed_sea ? 1 : 0;
    EXPECT_EQ(on_closed, static_cast<int>(caspian->coasts.size()));
}

TEST(RealClimate, ElevationZonesSeparateValleysFromHighMountains) {
    REQUIRE_CLIMATE();
    std::vector<std::string> problems;
    const auto settings = importer::load_zone_settings(test::source_dir() / "data/geo/elevation_zones.json", problems);
    EXPECT_TRUE(problems.empty());
    const auto tirol = world::zone_shares(extra(climate, "aut_tirol")->elevation, settings.zones);
    const auto flevoland = world::zone_shares(extra(climate, "nld_flevoland")->elevation, settings.zones);
    int sum = 0;
    for (const auto v : tirol) sum += v;
    EXPECT_EQ(sum, 1000);
    EXPECT_EQ(flevoland[0], 1000);
    for (const auto v : tirol) EXPECT_GT(v, 0);  // valley floors, middle slopes, high ground, peaks
    EXPECT_GT(extra(climate, "aut_tirol")->elevation.valley_floor, 0);
    EXPECT_EQ(extra(climate, "nld_flevoland")->elevation.valley_floor, 0);
}

TEST(RealClimate, DocumentedPassesFitTheirLinks) {
    REQUIRE_CLIMATE();
    std::map<std::string, const world::MountainPass*> by_id;
    for (const auto& p : climate.passes) by_id[p.id] = &p;
    for (const char* id : {"san_gottardo", "gran_san_bernardo", "somport", "brennero"}) ASSERT_TRUE(by_id.count(id)) << id;
    // The three that replace an estimate which came out too low in E2.
    for (const char* id : {"san_gottardo", "gran_san_bernardo", "somport"}) {
        const auto* p = by_id[id];
        EXPECT_TRUE(p->pertinent) << id;
        EXPECT_TRUE(p->prevails) << id;
        const auto passage = world::link_passage(db, climate, static_cast<std::size_t>(p->link));
        EXPECT_EQ(passage.height_m, p->height_m) << id;
        EXPECT_GT(p->height_m, db.links[static_cast<std::size_t>(p->link)].border.low) << id;
    }
    // Their coordinates sit on the documented height.
    for (const char* id : {"san_gottardo", "gran_san_bernardo", "somport"}) {
        const auto* p = by_id[id];
        ASSERT_NE(p->dem_height_m, world::kNoClimateValue) << id;
        EXPECT_NEAR(p->dem_height_m, p->height_m, 60) << id;
    }
    // The Brenner is on its link but is not its lowest point: the estimate stays.
    EXPECT_TRUE(by_id["brennero"]->pertinent);
    EXPECT_FALSE(by_id["brennero"]->prevails);
    const auto brenner = world::link_passage(db, climate, static_cast<std::size_t>(by_id["brennero"]->link));
    EXPECT_EQ(brenner.pass, nullptr);
    // Near the border but a route, not the border's lowest point: the valley crossing stays.
    EXPECT_FALSE(by_id["sempione"]->prevails);
    // The Mont Cenis summit is 7 km from the modern border of its two provinces: not pertinent.
    EXPECT_FALSE(by_id["moncenisio"]->pertinent);
    EXPECT_FALSE(by_id["moncenisio"]->prevails);
    for (const auto& p : climate.passes) {
        if (p.prevails) {
            EXPECT_GE(p.link, 0) << p.id;
            EXPECT_LE(p.border_distance_m, 5000) << p.id;
        }
    }
}

TEST(RealClimate, GreenlandIceIsNotAPlateau) {
    REQUIRE_CLIMATE();
    for (const auto& p : db.provinces) {
        if (p.id.rfind("grl_", 0) != 0 || p.surface.snow_ice < 500) continue;
        EXPECT_GT(p.terrain.share[world::kUnclassified], p.terrain.share[world::kPlateau]) << p.id;
        EXPECT_TRUE(p.note & world::kNoteIceSurface) << p.id;
        EXPECT_EQ(p.elevation.status, world::DataStatus::Measured) << p.id;
    }
    // Antarctica stays without a terrain class, and no WorldCover to say otherwise.
    const auto* antarctica = by_id(db, "ata_antarctica");
    EXPECT_EQ(antarctica->terrain.status, world::DataStatus::Missing);
    EXPECT_EQ(antarctica->surface.status, world::DataStatus::Missing);
}

// With the CHELSA download only. The ranges are wide bands around well known
// climate normals: they catch a wrong unit, month or place, not a tenth of a degree.
namespace {
struct Band {
    const char* id;
    int january_low, january_high;  // mean, tenths of a degree C
    int july_low, july_high;
    int annual_low, annual_high;  // precipitation, mm
};
int annual_mm(const world::ProvinceExtra& p) {
    long sum = 0;
    for (const auto& m : p.climate.groups[0].months) sum += m.rain;
    return static_cast<int>(sum / 10);
}
const std::filesystem::path chelsa_real_dir() { return test::source_dir() / "data/geo/raw/environment/chelsa_monthly"; }
}  // namespace

#define REQUIRE_CHELSA_CLIMATE()                                                                                                      \
    REQUIRE_CLIMATE();                                                                                                                \
    if (extra(climate, "prt_lisboa")->climate.status == world::DataStatus::Missing) {                                                 \
        GTEST_SKIP() << "CHELSA climatology not imported (scripts/fetch_chelsa, then aeternum_import environment)";                   \
    }

TEST(RealClimate, EveryProvinceIsCoveredOrExplainedWithTwelveMonths) {
    REQUIRE_CHELSA_CLIMATE();
    ASSERT_EQ(climate.provinces.size(), 2934u);
    std::size_t measured = 0;
    std::vector<std::string> derived, partial;
    for (std::size_t i = 0; i < climate.provinces.size(); ++i) {
        const auto& p = climate.provinces[i];
        if (p.climate.status == world::DataStatus::Missing) {
            // CHELSA stops at 84 N and has values on land and sea alike: nothing else may be missing.
            EXPECT_GT(r.map->provinces[i].label_point.lat, 84.0) << p.id;
            continue;
        }
        if (p.climate.status == world::DataStatus::Measured) {
            ++measured;
            if (p.climate.coverage < 1000) partial.push_back(p.id);
        } else {
            derived.push_back(p.id);
        }
        EXPECT_EQ(p.climate.groups[0].share, 1000) << p.id;
        for (const auto& m : p.climate.groups[0].months) {
            EXPECT_NE(m.mean, world::kNoClimateValue) << p.id;
            EXPECT_NE(m.low, world::kNoClimateValue) << p.id;
            EXPECT_NE(m.high, world::kNoClimateValue) << p.id;
            EXPECT_NE(m.rain, world::kNoClimateValue) << p.id;
        }
    }
    // A spatial mean and a single sampled cell are not the same quality (docs/environment.md).
    EXPECT_EQ(measured, 2932u);
    std::sort(derived.begin(), derived.end());
    EXPECT_EQ(derived, (std::vector<std::string>{"coral_sea_islands", "vatican"}));
    // Partial, and it says so: not read south of 89.9 S.
    EXPECT_EQ(partial, std::vector<std::string>{"ata_antarctica"});
    const auto& antarctica = extra(climate, "ata_antarctica")->climate;
    EXPECT_EQ(antarctica.status, world::DataStatus::Measured);
    EXPECT_GE(antarctica.coverage, 990);
    EXPECT_LT(antarctica.coverage, 1000);
}

TEST(RealClimate, ResultsAreCoherentEverywhere) {
    REQUIRE_CHELSA_CLIMATE();
    const auto problems = importer::check_climate_results(climate);
    EXPECT_TRUE(problems.empty()) << problems.size() << " problems, first: " << (problems.empty() ? "" : problems[0]);
    int high_not_above = 0;
    for (const auto& p : climate.provinces) {
        if (p.climate.status == world::DataStatus::Missing) continue;
        for (const auto& m : p.climate.groups[0].months) {
            EXPECT_LT(m.low, m.mean) << p.id;  // the mean of daily minimums below the mean
            EXPECT_LT(m.low, m.high) << p.id;
            // tas and tasmax are separate products: on overcast coasts tasmax can fall a
            // little under tas (docs/environment.md). A few cases and small, or it is a defect.
            EXPECT_GE(m.high, m.mean - 5) << p.id;
            high_not_above += m.high <= m.mean ? 1 : 0;
            EXPECT_GE(m.rain, 0) << p.id;
            EXPECT_LT(m.rain, 32000) << p.id;  // not saturated
        }
    }
    EXPECT_LE(high_not_above, 20);
}

TEST(RealClimate, KnownPlacesFallInTheirBands) {
    REQUIRE_CHELSA_CLIMATE();
    const std::vector<Band> bands{
        {"prt_lisboa", 80, 135, 190, 265, 450, 1100},
        {"rus_moskva", -130, -40, 160, 220, 450, 850},
        {"milano", -15, 60, 210, 275, 700, 1400},
        {"padova", -10, 65, 210, 275, 650, 1300},
        {"aut_tirol", -120, -10, 80, 175, 800, 1800},
        {"che_graubunden", -120, -20, 60, 165, 800, 1800},
        {"rus_sakha_yakutia", -450, -280, 100, 220, 150, 500},
        {"sau_ar_riyad", 90, 190, 310, 390, 0, 200},
    };
    for (const Band& b : bands) {
        const auto* p = extra(climate, b.id);
        ASSERT_NE(p, nullptr) << b.id;
        ASSERT_NE(p->climate.status, world::DataStatus::Missing) << b.id;
        const auto& jan = p->climate.groups[0].months[0];
        const auto& jul = p->climate.groups[0].months[6];
        EXPECT_GE(jan.mean, b.january_low) << b.id;
        EXPECT_LE(jan.mean, b.january_high) << b.id;
        EXPECT_GE(jul.mean, b.july_low) << b.id;
        EXPECT_LE(jul.mean, b.july_high) << b.id;
        EXPECT_GE(annual_mm(*p), b.annual_low) << b.id;
        EXPECT_LE(annual_mm(*p), b.annual_high) << b.id;
    }
}

TEST(RealClimate, AProvinceWithMountainsIsNotItsPlain) {
    REQUIRE_CHELSA_CLIMATE();
    // The province of Venice runs up to the Dolomites: a third of it is mountain.
    const auto& c = extra(climate, "venezia")->climate;
    ASSERT_TRUE(c.has_group(1));
    ASSERT_TRUE(c.has_group(4));
    EXPECT_GT(c.groups[4].share, 200);
    EXPECT_GE(c.groups[1].months[6].mean, 220);  // the lagoon's plain, in July
    EXPECT_LE(c.groups[1].months[6].mean, 275);
    EXPECT_LT(c.groups[0].months[6].mean, c.groups[1].months[6].mean - 20);
    EXPECT_LT(c.groups[4].months[6].mean, c.groups[1].months[6].mean - 60);
}

TEST(RealClimate, PrecipitationSeparatesWetAndDryPlaces) {
    REQUIRE_CHELSA_CLIMATE();
    const auto* meghalaya = extra(climate, "ind_meghalaya");
    const auto* antofagasta = extra(climate, "chl_antofagasta");
    const auto* lisbon = extra(climate, "prt_lisboa");
    ASSERT_TRUE(meghalaya && antofagasta && lisbon);
    EXPECT_GT(annual_mm(*meghalaya), 2000);
    EXPECT_GT(meghalaya->climate.groups[0].months[6].rain, 3000);  // monsoon: over 300 mm in July
    EXPECT_LT(meghalaya->climate.groups[0].months[0].rain, 500);   // and little in January
    EXPECT_LT(annual_mm(*antofagasta), 200);                       // the Atacama
    // A Mediterranean summer is dry, its winter is not.
    EXPECT_LT(lisbon->climate.groups[0].months[6].rain, 300);
    EXPECT_GT(lisbon->climate.groups[0].months[11].rain, 700);
}

TEST(RealClimate, ContinentalityAndSeasonsReadAsExpected) {
    REQUIRE_CHELSA_CLIMATE();
    const auto* lisbon = extra(climate, "prt_lisboa");
    const auto* moscow = extra(climate, "rus_moskva");
    const auto jan = [](const world::ProvinceExtra* p) { return p->climate.groups[0].months[0]; };
    const auto jul = [](const world::ProvinceExtra* p) { return p->climate.groups[0].months[6]; };
    EXPECT_GT(jul(moscow).mean - jan(moscow).mean, jul(lisbon).mean - jan(lisbon).mean + 100);
    // The southern hemisphere has its summer in January.
    const auto* antofagasta = extra(climate, "chl_antofagasta");
    EXPECT_GT(jan(antofagasta).mean, jul(antofagasta).mean);
}

TEST(RealClimate, HeightMakesNeighboursDifferent) {
    REQUIRE_CHELSA_CLIMATE();
    const auto july = [&](const char* id, int g = 0) { return extra(climate, id)->climate.groups[static_cast<std::size_t>(g)].months[6].mean; };
    // The Alps against the plain just south of them.
    EXPECT_GT(july("padova"), july("aut_tirol") + 60);
    EXPECT_GT(july("milano"), july("che_graubunden") + 70);
    EXPECT_GT(july("venezia"), july("aut_tirol") + 60);
    // Inside a province the cells of the mountains are colder than those of the hills or plains.
    int compared = 0;
    for (const char* id : {"aut_tirol", "che_graubunden", "bergamo", "aosta"}) {
        const auto& c = extra(climate, id)->climate;
        const int low_ground = c.has_group(1) ? 1 : c.has_group(2) ? 2 : 0;
        if (low_ground == 0 || !c.has_group(4)) continue;
        ++compared;
        EXPECT_LT(c.groups[4].months[6].mean + 10, c.groups[static_cast<std::size_t>(low_ground)].months[6].mean) << id;
    }
    EXPECT_GE(compared, 3);
    // Across the plain and the height of the Alps the rain grows too.
    EXPECT_GT(annual_mm(*extra(climate, "aut_tirol")), annual_mm(*extra(climate, "padova")) - 200);
}

// The values of the database against the real files, read directly at one place.
TEST(RealChelsa, TheProvinceValueAgreesWithTheFilesRead) {
    REQUIRE_CHELSA_CLIMATE();
    const importer::ClimateGrid grid;
    const auto* moscow = extra(climate, "rus_moskva");
    const geo::LonLat at = [&] {
        for (const auto& p : r.map->provinces)
            if (p.id == "rus_moskva") return p.label_point;
        return geo::LonLat{};
    }();
    const std::uint32_t cell = grid.cell(at.lon, at.lat);
    const int row = static_cast<int>(cell / static_cast<std::uint32_t>(grid.ni));
    const std::size_t col = cell % static_cast<std::uint32_t>(grid.ni);
    double sum = 0, rain = 0;
    for (int y = grid.first_year; y <= grid.last_year; ++y) {
        const auto read = [&](const char* variable, int month) {
            std::string error;
            auto f = geodata::GeoTiff::open(chelsa_real_dir() / importer::chelsa_file_name(variable, y, month), error);
            EXPECT_TRUE(f.has_value()) << error;
            const auto v = f->read_rows(grid.level, row, 1, error);
            EXPECT_TRUE(v.has_value()) << error;
            return static_cast<double>((*v)[col]);
        };
        sum += read("tas", 7);
        rain += read("pr", 7);
    }
    const int years = grid.last_year - grid.first_year + 1;
    // A flat province: a single cell is close to its mean.
    EXPECT_NEAR(importer::chelsa_celsius(sum / years) * 10, moscow->climate.groups[0].months[6].mean, 15);
    EXPECT_NEAR(importer::chelsa_millimetres(rain / years) * 10, moscow->climate.groups[0].months[6].rain, 150);
}

TEST(RealChelsa, TheFilesAreTheOnesExpected) {
    const importer::ClimateGrid grid;
    const auto dir = chelsa_real_dir();
    const auto names = importer::chelsa_file_names(grid);
    if (!std::filesystem::exists(dir / names.back())) GTEST_SKIP() << "CHELSA not downloaded (scripts/fetch_chelsa)";
    ASSERT_EQ(names.size(), 1440u);
    for (const auto& name : names) EXPECT_TRUE(std::filesystem::exists(dir / name)) << name;
    // BigTIFF, 2' at level 2, tenths of a kelvin, no scale on the precipitation.
    std::string error;
    auto tas = geodata::GeoTiff::open(dir / importer::chelsa_file_name("tas", 1991, 1), error);
    ASSERT_TRUE(tas.has_value()) << error;
    ASSERT_GT(tas->levels().size(), 2u);
    EXPECT_EQ(tas->levels()[0].width, 43200);
    EXPECT_EQ(tas->levels()[2].width, grid.ni);
    EXPECT_EQ(tas->levels()[2].height, grid.nj);
    EXPECT_NEAR(tas->pixel_x(2), grid.step, 1e-6);
    EXPECT_NE(tas->metadata().find("role=\"scale\">0.1"), std::string::npos);
    auto pr = geodata::GeoTiff::open(dir / importer::chelsa_file_name("pr", 2020, 12), error);
    ASSERT_TRUE(pr.has_value()) << error;
    EXPECT_NE(pr->metadata().find("kg m-2 month-1"), std::string::npos);
    EXPECT_EQ(pr->metadata().find("role=\"scale\""), std::string::npos);
    // The lock pins every file.
    std::ifstream lock(test::source_dir() / "data/geo/chelsa_monthly.lock");
    std::set<std::string> pinned;
    for (std::string name, sha; lock >> name >> sha;) {
        EXPECT_EQ(sha.size(), 64u) << name;
        pinned.insert(name);
    }
    EXPECT_EQ(pinned.size(), names.size());
    for (const auto& name : names) EXPECT_EQ(pinned.count(name), 1u) << name;
}

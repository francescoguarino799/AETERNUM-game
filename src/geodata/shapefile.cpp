#include "geodata/shapefile.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

#include "geo/geometry.hpp"

namespace aeternum::geodata {

namespace {

bool read_all(const std::filesystem::path& path, std::vector<unsigned char>& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return true;
}

std::uint32_t be32(const unsigned char* p) {
    return (std::uint32_t{p[0]} << 24) | (std::uint32_t{p[1]} << 16) | (std::uint32_t{p[2]} << 8) | std::uint32_t{p[3]};
}
std::uint32_t le32(const unsigned char* p) {
    return std::uint32_t{p[0]} | (std::uint32_t{p[1]} << 8) | (std::uint32_t{p[2]} << 16) | (std::uint32_t{p[3]} << 24);
}
std::uint16_t le16(const unsigned char* p) { return static_cast<std::uint16_t>(p[0] | (p[1] << 8)); }
double le_double(const unsigned char* p) {
    std::uint64_t bits = 0;
    for (int i = 7; i >= 0; --i) bits = (bits << 8) | p[i];
    double v = 0;
    std::memcpy(&v, &bits, sizeof v);
    return v;
}

std::string trim(std::string s) {
    while (!s.empty() && (s.back() == ' ' || s.back() == '\0')) s.pop_back();
    std::size_t start = 0;
    while (start < s.size() && s[start] == ' ') ++start;
    return s.substr(start);
}

struct DbfField {
    std::string name;
    char type = 'C';
    std::size_t length = 0;
};

bool read_dbf(const std::filesystem::path& path, std::vector<DbfField>& fields,
              std::vector<std::map<std::string, std::string>>& rows, std::string& error) {
    std::vector<unsigned char> d;
    if (!read_all(path, d)) {
        error = "cannot open " + path.generic_string();
        return false;
    }
    if (d.size() < 32) {
        error = path.generic_string() + ": truncated header";
        return false;
    }
    const std::uint32_t count = le32(&d[4]);
    const std::size_t header = le16(&d[8]);
    const std::size_t record = le16(&d[10]);
    for (std::size_t at = 32; at + 32 <= d.size() && d[at] != 0x0D; at += 32) {
        DbfField f;
        f.name = trim(std::string(reinterpret_cast<const char*>(&d[at]), 11));
        f.type = static_cast<char>(d[at + 11]);
        f.length = d[at + 16];
        fields.push_back(f);
    }
    if (header + std::size_t{count} * record > d.size()) {
        error = path.generic_string() + ": shorter than its record count";
        return false;
    }
    for (std::uint32_t r = 0; r < count; ++r) {
        const std::size_t base = header + std::size_t{r} * record;
        std::map<std::string, std::string> row;
        std::size_t at = base + 1;  // deletion flag
        for (const DbfField& f : fields) {
            row[f.name] = trim(std::string(reinterpret_cast<const char*>(&d[at]), f.length));
            at += f.length;
        }
        rows.push_back(d[base] == '*' ? std::map<std::string, std::string>{} : std::move(row));
    }
    return true;
}

}  // namespace

geo::MultiPolygon assemble_rings(std::vector<geo::Ring> rings) {
    std::vector<geo::Polygon> outers;
    std::vector<geo::Ring> holes;
    for (geo::Ring& ring : rings) {
        if (ring.size() >= 2 && ring.front() == ring.back()) ring.pop_back();
        if (ring.size() < 3) continue;
        const double area = geo::signed_area_deg2(ring);
        if (area == 0.0) continue;
        if (area < 0.0) {  // clockwise in the file: outer ring
            std::reverse(ring.begin(), ring.end());
            outers.push_back(geo::Polygon{std::move(ring), {}});
        } else {
            std::reverse(ring.begin(), ring.end());  // holes are clockwise in the project
            holes.push_back(std::move(ring));
        }
    }
    for (geo::Ring& hole : holes) {
        geo::Polygon* owner = nullptr;
        double owner_area = 0;
        for (geo::Polygon& outer : outers) {
            if (!geo::point_in_ring(hole.front(), outer.outer)) continue;
            const double a = std::abs(geo::signed_area_deg2(outer.outer));
            if (owner == nullptr || a < owner_area) {
                owner = &outer;
                owner_area = a;
            }
        }
        if (owner != nullptr) {
            owner->holes.push_back(std::move(hole));
        } else {
            // A counter-clockwise ring outside every outer ring: the file is
            // wound the other way; keep it as an outer ring.
            std::reverse(hole.begin(), hole.end());
            outers.push_back(geo::Polygon{std::move(hole), {}});
        }
    }
    return outers;
}

std::optional<Shapefile> read_shapefile(const std::filesystem::path& input, std::string& error) {
    std::filesystem::path base = input;
    if (base.extension() == ".shp") base.replace_extension();
    const auto with = [&](const char* ext) { return std::filesystem::path(base.string() + ext); };

    std::ifstream prj_in(with(".prj"), std::ios::binary);
    if (!prj_in) {
        error = "missing " + with(".prj").generic_string() + ": the coordinate system must be known";
        return std::nullopt;
    }
    std::ostringstream prj;
    prj << prj_in.rdbuf();
    const auto cs = geo::parse_prj(prj.str(), error);
    if (!cs) {
        error = with(".prj").generic_string() + ": " + error;
        return std::nullopt;
    }

    Shapefile out;
    out.crs_name = cs->name;
    std::vector<DbfField> fields;
    std::vector<std::map<std::string, std::string>> rows;
    if (!read_dbf(with(".dbf"), fields, rows, error)) return std::nullopt;
    for (const DbfField& f : fields) out.field_names.push_back(f.name);

    std::vector<unsigned char> d;
    if (!read_all(with(".shp"), d)) {
        error = "cannot open " + with(".shp").generic_string();
        return std::nullopt;
    }
    if (d.size() < 100 || be32(&d[0]) != 9994) {
        error = with(".shp").generic_string() + ": not a shapefile";
        return std::nullopt;
    }
    const std::uint32_t type = le32(&d[32]);
    const bool lines = type == 3 || type == 13 || type == 23;
    if (type != 5 && type != 15 && type != 25 && !lines) {
        error = with(".shp").generic_string() + ": shape type " + std::to_string(type) + " is not a polygon or polyline type";
        return std::nullopt;
    }
    const auto convert = [&](double x, double y) {
        return cs->geographic ? geo::LonLat{x, y} : cs->tm.to_lonlat(x, y);
    };
    std::size_t at = 100;
    std::size_t index = 0;
    while (at + 8 <= d.size()) {
        const std::size_t length = std::size_t{be32(&d[at + 4])} * 2;
        const std::size_t content = at + 8;
        if (content + length > d.size() || length < 4) {
            error = with(".shp").generic_string() + ": truncated record " + std::to_string(index + 1);
            return std::nullopt;
        }
        ShapeRecord record;
        if (index < rows.size()) record.fields = rows[index];
        const std::uint32_t shape = le32(&d[content]);
        if (shape == 0) {
            ++out.null_shapes;
        } else {
            if (length < 44) {
                error = with(".shp").generic_string() + ": record " + std::to_string(index + 1) + " too short";
                return std::nullopt;
            }
            const std::uint32_t parts = le32(&d[content + 36]);
            const std::uint32_t points = le32(&d[content + 40]);
            const std::size_t parts_at = content + 44;
            const std::size_t points_at = parts_at + std::size_t{parts} * 4;
            if (points_at + std::size_t{points} * 16 > content + length) {
                error = with(".shp").generic_string() + ": record " + std::to_string(index + 1) + " has bad counts";
                return std::nullopt;
            }
            std::vector<geo::Ring> rings;
            for (std::uint32_t p = 0; p < parts; ++p) {
                const std::uint32_t first = le32(&d[parts_at + std::size_t{p} * 4]);
                const std::uint32_t last = p + 1 < parts ? le32(&d[parts_at + std::size_t{p + 1} * 4]) : points;
                if (first > last || last > points) {
                    error = with(".shp").generic_string() + ": record " + std::to_string(index + 1) + " has bad parts";
                    return std::nullopt;
                }
                geo::Ring ring;
                for (std::uint32_t i = first; i < last; ++i) {
                    const unsigned char* q = &d[points_at + std::size_t{i} * 16];
                    const double x = le_double(q), y = le_double(q + 8);
                    if (!std::isfinite(x) || !std::isfinite(y)) {
                        error = with(".shp").generic_string() + ": non-finite coordinate in record " + std::to_string(index + 1);
                        return std::nullopt;
                    }
                    ring.push_back(convert(x, y));
                }
                rings.push_back(std::move(ring));
            }
            if (lines) {
                record.lines = std::move(rings);
            } else {
                record.polygons = assemble_rings(std::move(rings));
            }
        }
        out.records.push_back(std::move(record));
        at = content + length;
        ++index;
    }
    if (out.records.size() != rows.size()) {
        error = with(".shp").generic_string() + ": " + std::to_string(out.records.size()) + " shapes but " +
                std::to_string(rows.size()) + " attribute rows";
        return std::nullopt;
    }
    return out;
}

}  // namespace aeternum::geodata

namespace aeternum::geodata {

namespace {

std::string fixed7(double v) {
    char buffer[40];
    std::snprintf(buffer, sizeof buffer, "%.7f", v);
    std::string s = buffer;
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    if (s == "-0") s = "0";
    return s;
}

std::string json_string(const std::string& s) {
    std::string out = "\"";
    for (const char c : s) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += c;
        } else if (static_cast<unsigned char>(c) < 0x20) {
            char buffer[8];
            std::snprintf(buffer, sizeof buffer, "\\u%04x", static_cast<unsigned>(static_cast<unsigned char>(c)));
            out += buffer;
        } else {
            out += c;
        }
    }
    return out + "\"";
}

void ring_json(std::ostringstream& out, const geo::Ring& ring) {
    out << "[";
    for (std::size_t i = 0; i <= ring.size(); ++i) {
        const geo::LonLat& p = ring[i % ring.size()];
        out << (i > 0 ? "," : "") << "[" << fixed7(p.lon) << "," << fixed7(p.lat) << "]";
    }
    out << "]";
}

}  // namespace

std::string reference_geojson(const Shapefile& shapefile, const ReferenceInfo& info) {
    std::ostringstream out;
    out << "{\"type\": \"FeatureCollection\",\n\"aeternum_reference\": {"
        << "\"source\": " << json_string(info.source) << ", \"dataset_version\": " << json_string(info.dataset_version)
        << ", \"original\": " << json_string(info.original) << ", \"original_crs\": " << json_string(shapefile.crs_name)
        << ", \"transformation\": \"Transverse Mercator inverse on WGS84 (Krueger series), no datum shift, no simplification, "
           "rings reoriented (outer counter-clockwise)\""
        << ", \"generated_at\": " << json_string(info.generated_at)
        << ", \"note\": \"Derived copy for reference in the editor. The original files are unchanged. Modern data: never a historical border.\"},\n"
        << "\"features\": [\n";
    bool first = true;
    for (const ShapeRecord& r : shapefile.records) {
        if (r.polygons.empty()) continue;
        out << (first ? "" : ",\n") << "{\"type\": \"Feature\", \"properties\": {";
        first = false;
        const auto get = [&](const std::string& key) {
            const auto it = r.fields.find(key);
            return it == r.fields.end() ? std::string() : it->second;
        };
        out << "\"ref_id\": " << json_string(get(info.id_field)) << ", \"ref_name\": " << json_string(get(info.name_field));
        for (const std::string& name : shapefile.field_names) out << ", " << json_string(name) << ": " << json_string(get(name));
        out << "},\n\"geometry\": {\"type\": \"MultiPolygon\", \"coordinates\": [";
        for (std::size_t k = 0; k < r.polygons.size(); ++k) {
            out << (k > 0 ? ",\n" : "\n") << "[";
            ring_json(out, r.polygons[k].outer);
            for (const geo::Ring& hole : r.polygons[k].holes) {
                out << ",";
                ring_json(out, hole);
            }
            out << "]";
        }
        out << "]}}";
    }
    out << "\n]}\n";
    return out.str();
}

}  // namespace aeternum::geodata

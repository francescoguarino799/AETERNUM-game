#include "editor/reference.hpp"

#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>

#include "geo/geojson.hpp"
#include "geo/geometry.hpp"

namespace aeternum::editor {

const ReferenceFeature* ReferenceLayer::at(geo::LonLat point) const {
    for (const ReferenceFeature& f : features) {
        if (f.bounds.contains(point) && geo::point_in_multipolygon(point, f.geometry)) return &f;
    }
    return nullptr;
}

const ReferenceFeature* ReferenceLayer::find(const std::string& id) const {
    for (const ReferenceFeature& f : features) {
        if (f.id == id) return &f;
    }
    return nullptr;
}

std::optional<geo::LonLat> ReferenceLayer::nearest_vertex(geo::LonLat point, double tolerance) const {
    std::optional<geo::LonLat> best;
    double best_d2 = tolerance * tolerance;
    for (const ReferenceFeature& f : features) {
        if (!f.bounds.expanded(tolerance).contains(point)) continue;
        for (const geo::Polygon& polygon : f.geometry) {
            auto scan = [&](const geo::Ring& ring) {
                for (const geo::LonLat& v : ring) {
                    const double dx = v.lon - point.lon, dy = v.lat - point.lat;
                    const double d2 = dx * dx + dy * dy;
                    if (d2 <= best_d2) {
                        best_d2 = d2;
                        best = v;
                    }
                }
            };
            scan(polygon.outer);
            for (const geo::Ring& hole : polygon.holes) scan(hole);
        }
    }
    return best;
}

std::optional<ReferenceLayer> load_reference(const std::filesystem::path& path, std::string& error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        error = "cannot open " + path.generic_string();
        return std::nullopt;
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    const std::string text = buffer.str();
    ReferenceLayer layer;
    layer.name = path.stem().string();
    layer.dataset = path.parent_path().filename().string();
    // The header is at the start of the file: read it without parsing 20 MB twice.
    const std::size_t start = text.find("\"aeternum_reference\"");
    const std::size_t open = start == std::string::npos ? std::string::npos : text.find('{', start);
    const std::size_t close = open == std::string::npos ? std::string::npos : text.find('}', open);
    if (close == std::string::npos) {
        error = path.generic_string() + ": no \"aeternum_reference\" header (write it with aeternum_provinces import-reference)";
        return std::nullopt;
    }
    try {
        const auto header = nlohmann::json::parse(text.substr(open, close - open + 1));
        layer.source = header.value("source", "");
        layer.dataset_version = header.value("dataset_version", "");
    } catch (const std::exception& e) {
        error = path.generic_string() + ": bad header (" + e.what() + ")";
        return std::nullopt;
    }
    if (layer.source.empty()) {
        error = path.generic_string() + ": the header names no source";
        return std::nullopt;
    }
    geo::GeoJsonOptions options;
    options.keep_properties = {"ref_id", "ref_name"};
    geo::IssueLog log;
    const auto document = geo::parse_geojson(text, options, path.generic_string(), log);
    if (!document) {
        error = log.items().empty() ? path.generic_string() + ": unreadable" : log.items().front().message;
        return std::nullopt;
    }
    for (const geo::Feature& f : document->features) {
        ReferenceFeature r;
        r.id = f.property("ref_id");
        r.name = f.property("ref_name");
        r.geometry = f.polygons;
        for (geo::Polygon& p : r.geometry) {
            auto open_ring = [](geo::Ring& ring) {
                if (ring.size() >= 2 && ring.front() == ring.back()) ring.pop_back();
            };
            open_ring(p.outer);
            for (geo::Ring& h : p.holes) open_ring(h);
        }
        r.bounds = geo::bounds_of(r.geometry);
        layer.features.push_back(std::move(r));
    }
    return layer;
}

std::vector<std::filesystem::path> reference_files(const std::filesystem::path& root) {
    std::vector<std::filesystem::path> files;
    std::error_code ec;
    const auto dir = root / "data/reference/build";
    for (const auto& dataset : std::filesystem::directory_iterator(dir, ec)) {
        if (!dataset.is_directory()) continue;
        for (const auto& file : std::filesystem::directory_iterator(dataset.path(), ec)) {
            if (file.path().extension() == ".geojson") files.push_back(file.path());
        }
    }
    // Small layers first: regions, provinces, then municipalities.
    std::sort(files.begin(), files.end(), [](const auto& a, const auto& b) {
        const auto size = [](const std::filesystem::path& p) {
            std::error_code e;
            return std::filesystem::file_size(p, e);
        };
        return size(a) < size(b);
    });
    return files;
}

}  // namespace aeternum::editor

#include "geodata/geodata.hpp"

#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>

#include "geo/antimeridian.hpp"
#include "geo/geometry.hpp"
#include "geo/validation.hpp"

namespace aeternum::geodata {

const Dataset* Manifest::find(const std::string& id) const {
    for (const Dataset& d : datasets) {
        if (d.id == id) return &d;
    }
    return nullptr;
}

std::optional<Manifest> load_manifest(const std::filesystem::path& path, geo::IssueLog& log) {
    try {
        std::ifstream file(path, std::ios::binary);
        std::ostringstream buffer;
        buffer << file.rdbuf();
        const nlohmann::json root = nlohmann::json::parse(buffer.str());
        Manifest manifest;
        manifest.provider = root.at("provider").get<std::string>();
        manifest.version = root.at("version").get<std::string>();
        for (const auto& entry : root.at("datasets")) {
            manifest.datasets.push_back(Dataset{entry.at("id").get<std::string>(), entry.at("file").get<std::string>(),
                                                entry.at("layer").get<std::string>()});
        }
        return manifest;
    } catch (const std::exception& e) {
        log.error("manifest.invalid", path.generic_string() + ": " + e.what());
        return std::nullopt;
    }
}

geo::MultiPolygon clean_polygons(const geo::Feature& feature, const std::string& context, geo::IssueLog& log) {
    geo::MultiPolygon out;
    for (std::size_t i = 0; i < feature.polygons.size(); ++i) {
        const std::string where = context + " polygon " + std::to_string(i);
        for (const geo::Polygon& repaired : geo::repair_polygon(feature.polygons[i], where, log)) {
            for (geo::Polygon& piece : geo::split_polygon_at_antimeridian(repaired, &log)) out.push_back(std::move(piece));
        }
    }
    return out;
}

std::optional<geo::GeoJsonDocument> load_dataset(const Paths& paths, const Manifest& manifest,
                                                 const std::string& dataset_id, std::vector<std::string> keep_properties,
                                                 geo::IssueLog& log) {
    const Dataset* dataset = manifest.find(dataset_id);
    if (dataset == nullptr) {
        log.error("manifest.missing_dataset", "sources.json has no dataset '" + dataset_id + "'");
        return std::nullopt;
    }
    geo::GeoJsonOptions options;
    options.keep_properties = std::move(keep_properties);
    return geo::read_geojson_file(paths.raw_dir() / dataset->file, options, log);
}

std::optional<geo::MultiPolygon> load_fine_land(const Paths& paths, geo::IssueLog& log, const geo::Bounds* within) {
    const auto manifest = load_manifest(paths.manifest(), log);
    if (!manifest) return std::nullopt;
    geo::MultiPolygon land;
    for (const char* id : {"land_10m", "minor_islands_10m"}) {
        const auto document = load_dataset(paths, *manifest, id, {"featurecla"}, log);
        if (!document) return std::nullopt;
        for (const geo::Feature& feature : document->features) {
            // Repairs of the source data are reported by the importer; here only
            // the cleaned geometry is needed.
            geo::IssueLog quiet;
            for (geo::Polygon& polygon : clean_polygons(feature, std::string(id), quiet)) {
                if (within == nullptr || geo::bounds_of(polygon).intersects(*within)) land.push_back(std::move(polygon));
            }
        }
    }
    return land;
}

std::filesystem::path find_root(const std::filesystem::path& start) {
    for (std::filesystem::path dir = std::filesystem::absolute(start); !dir.empty(); dir = dir.parent_path()) {
        if (std::filesystem::exists(dir / "data/geo/sources.json")) return dir;
        if (dir == dir.parent_path()) break;
    }
    return {};
}

}  // namespace aeternum::geodata

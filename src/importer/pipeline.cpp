#include "importer/pipeline.hpp"

#include <algorithm>
#include <cstdlib>
#include <chrono>
#include <cmath>
#include <fstream>
#include <map>
#include <nlohmann/json.hpp>
#include <ostream>
#include <sstream>

#include "geo/antimeridian.hpp"
#include "geo/geojson.hpp"
#include "geo/geometry.hpp"
#include "geo/layer_builder.hpp"
#include "geo/validation.hpp"
#include "provinces/checks.hpp"
#include "provinces/io.hpp"
#include "provinces/maritime.hpp"
#include "provinces/topology.hpp"

namespace aeternum::importer {

namespace {

using geo::IssueLog;
using geo::LayerBuilder;
using geo::LayerKind;
using geo::MultiPolygon;

std::string read_text(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    std::ostringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

void fnv1a(std::uint64_t& hash, std::string_view bytes) {
    for (const char c : bytes) {
        hash ^= static_cast<std::uint8_t>(c);
        hash *= 1099511628211ULL;
    }
}

// Every file the province stage reads: set.json and provinces.geojson of each set.
std::vector<std::filesystem::path> province_files(const Paths& paths) {
    std::vector<std::filesystem::path> files;
    for (const std::filesystem::path& dir : provinces::dataset_dirs(paths.provinces_dir())) {
        for (const char* name : {"set.json", "provinces.geojson", "navigation.json"}) {
            if (std::filesystem::exists(dir / name)) files.push_back(dir / name);
        }
    }
    return files;
}

using geodata::clean_polygons;

std::string first_nonempty(const geo::Feature& feature, std::initializer_list<const char*> keys) {
    for (const char* key : keys) {
        std::string value = feature.property(key);
        if (!value.empty()) return value;
    }
    return {};
}

class Importer {
public:
    Importer(const Paths& paths, const Manifest& manifest, std::ostream& progress, ImportResult& result)
        : paths_(paths), manifest_(manifest), progress_(progress), result_(result) {}

    std::optional<geo::GeoJsonDocument> load(const std::string& dataset_id, std::vector<std::string> keep) {
        const Dataset* dataset = manifest_.find(dataset_id);
        if (dataset == nullptr) {
            result_.log.error("manifest.missing_dataset", "sources.json has no dataset '" + dataset_id + "'");
            return std::nullopt;
        }
        geo::GeoJsonOptions options;
        options.keep_properties = std::move(keep);
        const auto started = std::chrono::steady_clock::now();
        auto document = geo::read_geojson_file(paths_.raw_dir() / dataset->file, options, result_.log);
        if (document) {
            const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started);
            progress_ << "  read " << dataset->file << ": " << document->features.size() << " features (" << ms.count()
                      << " ms)\n";
        }
        return document;
    }

    // Land: one map feature per polygon, so each island or continent can be
    // picked on its own. Also collects the 1:10m polygons for the partition.
    void land_layer(std::string_view layer_id, std::initializer_list<const char*> datasets, MultiPolygon* collect) {
        LayerBuilder builder{std::string(layer_id), LayerKind::Fill};
        for (const char* dataset_id : datasets) {
            const auto document = load(dataset_id, {"featurecla", "scalerank"});
            if (!document) continue;
            for (const geo::Feature& feature : document->features) {
                const std::string context = std::string(dataset_id) + " feature " + std::to_string(feature.index);
                const std::string category = feature.property("featurecla", "Land");
                for (geo::Polygon& polygon : clean_polygons(feature, context, result_.log)) {
                    const std::string key = std::string(layer_id) + ":" + std::to_string(builder.feature_count());
                    builder.add_polygons(key, "", category, {polygon}, result_.log);
                    if (collect != nullptr) collect->push_back(std::move(polygon));
                }
            }
        }
        add_layer(builder.finish());
    }

    // Named polygon features (lakes, seas, modern countries): one map feature
    // per source feature.
    void named_fill_layer(std::string_view layer_id, const char* dataset_id, std::initializer_list<const char*> name_keys,
                          const char* category_key) {
        std::vector<std::string> keep{category_key};
        for (const char* k : name_keys) keep.emplace_back(k);
        const auto document = load(dataset_id, keep);
        LayerBuilder builder{std::string(layer_id), LayerKind::Fill};
        if (document) {
            for (const geo::Feature& feature : document->features) {
                const std::string context = std::string(dataset_id) + " feature " + std::to_string(feature.index);
                const MultiPolygon polygons = clean_polygons(feature, context, result_.log);
                if (polygons.empty()) continue;
                builder.add_polygons(std::string(layer_id) + ":" + std::to_string(feature.index),
                                     first_nonempty(feature, name_keys), feature.property(category_key), polygons,
                                     result_.log);
            }
        }
        add_layer(builder.finish());
    }

    void line_layer(std::string_view layer_id, const char* dataset_id, std::initializer_list<const char*> name_keys,
                    const char* category_key) {
        std::vector<std::string> keep{category_key};
        for (const char* k : name_keys) keep.emplace_back(k);
        const auto document = load(dataset_id, keep);
        LayerBuilder builder{std::string(layer_id), LayerKind::Line};
        if (document) {
            for (const geo::Feature& feature : document->features) {
                std::vector<geo::LineString> lines;
                for (const geo::LineString& line : feature.lines) {
                    geo::LineString clean;
                    for (const geo::LonLat& p : line) {
                        if (std::isfinite(p.lon) && std::isfinite(p.lat)) clean.push_back(p);
                    }
                    for (geo::LineString& part : geo::split_line_at_antimeridian(clean)) lines.push_back(std::move(part));
                }
                if (lines.empty()) continue;
                builder.add_lines(std::string(layer_id) + ":" + std::to_string(feature.index),
                                  first_nonempty(feature, name_keys), feature.property(category_key), lines);
            }
        }
        add_layer(builder.finish());
    }

    // Mountain ranges as a fill layer for the relief shading, and labels of
    // continents, ranges and deserts, from the Natural Earth physical regions.
    // data/geo/label_overrides.json: documented corrections of label names.
    void load_label_overrides() {
        std::ifstream in(paths_.root / "data/geo/label_overrides.json", std::ios::binary);
        if (!in) return;
        try {
            const auto root = nlohmann::json::parse(in);
            for (const auto& o : root.value("overrides", nlohmann::json::array())) {
                overrides_[o.value("dataset", "") + "/" + o.value("name", "")] = o.value("label", "");
            }
        } catch (const std::exception& e) {
            result_.log.error("labels.overrides", std::string("data/geo/label_overrides.json: ") + e.what());
        }
    }

    std::string label_name(const std::string& dataset, const geo::Feature& feature, std::initializer_list<const char*> keys,
                           const char* name_key) {
        const auto it = overrides_.find(dataset + "/" + feature.property(name_key));
        return it != overrides_.end() ? it->second : first_nonempty(feature, keys);
    }

    void physical_regions() {
        load_label_overrides();
        const auto document = load("regions_10m", {"FEATURECLA", "NAME", "NAME_IT", "SCALERANK"});
        LayerBuilder builder{std::string(world::layer_id::kRelief), LayerKind::Fill};
        if (document) {
            for (const geo::Feature& feature : document->features) {
                const std::string cls = feature.property("FEATURECLA");
                const bool range = cls == "Range/mtn";
                const bool label = cls == "Continent" || range || cls == "Desert";
                if (!label) continue;
                const std::string context = "regions_10m feature " + std::to_string(feature.index);
                const MultiPolygon polygons = clean_polygons(feature, context, result_.log);
                if (polygons.empty()) continue;
                if (range) {
                    builder.add_polygons(std::string(world::layer_id::kRelief) + ":" + std::to_string(feature.index),
                                         first_nonempty(feature, {"NAME_IT", "NAME"}), cls, polygons, result_.log);
                }
                add_label(label_name("regions_10m", feature, {"NAME_IT", "NAME"}, "NAME"),
                          cls == "Continent" ? "continent" : (range ? "range" : "desert"), polygons,
                          std::atoi(feature.property("SCALERANK", "9").c_str()));
            }
        }
        add_layer(builder.finish());
    }

    // Oceans and the larger seas, gulfs and bays.
    void marine_labels() {
        const auto document = load("marine_10m", {"featurecla", "name", "name_it", "scalerank"});
        if (!document) return;
        for (const geo::Feature& feature : document->features) {
            const std::string cls = feature.property("featurecla");
            const int rank = std::atoi(feature.property("scalerank", "9").c_str());
            const bool ocean = cls == "ocean";
            if (!ocean && !((cls == "sea" || cls == "gulf" || cls == "bay") && rank <= 3)) continue;
            const std::string context = "marine_10m feature " + std::to_string(feature.index);
            const MultiPolygon polygons = clean_polygons(feature, context, result_.log);
            if (!polygons.empty()) {
                add_label(label_name("marine_10m", feature, {"name_it", "name"}, "name"), ocean ? "ocean" : "sea", polygons, rank);
            }
        }
    }

    // Meridians and parallels every 15 degrees, sampled every degree.
    void graticule() {
        LayerBuilder builder{std::string(world::layer_id::kGraticule), LayerKind::Line};
        std::vector<geo::LineString> lines;
        for (int lon = -180; lon < 180; lon += 15) {
            geo::LineString line;
            for (int lat = -90; lat <= 90; ++lat) line.push_back({static_cast<double>(lon), static_cast<double>(lat)});
            lines.push_back(line);
        }
        for (int lat = -75; lat <= 75; lat += 15) {
            geo::LineString line;
            for (int lon = -180; lon <= 180; ++lon) line.push_back({static_cast<double>(lon), static_cast<double>(lat)});
            lines.push_back(line);
        }
        builder.add_lines(std::string(world::layer_id::kGraticule) + ":0", "", "graticule", lines);
        add_layer(builder.finish());
    }

    void add_label(const std::string& text, const std::string& kind, const MultiPolygon& polygons, int rank) {
        if (text.empty()) return;
        const auto largest = std::max_element(polygons.begin(), polygons.end(), [](const geo::Polygon& a, const geo::Polygon& b) {
            return geo::polygon_area_km2(a) < geo::polygon_area_km2(b);
        });
        labels_.push_back(world::MapLabel{text, kind, geo::interior_point(*largest), rank, geo::area_km2(polygons)});
    }

    std::vector<world::MapLabel> take_labels() { return std::move(labels_); }

    // Official province geometries (data/world/provinces/<set>/provinces.geojson),
    // drawn or generated beforehand with aeternum_provinces. The importer does
    // not invent shapes: it only repairs a copy for rendering and reports it.
    void provinces(const MultiPolygon& land) {
        provinces::Report report;
        std::vector<provinces::Dataset> datasets;
        for (const std::filesystem::path& dir : provinces::dataset_dirs(paths_.provinces_dir())) {
            if (auto d = provinces::load_dataset(dir, report)) datasets.push_back(std::move(*d));
        }
        for (const provinces::Issue& issue : report.issues()) {
            const std::string message = issue.set + "/" + issue.province + ": " + issue.message;
            if (issue.level == provinces::Level::Error) result_.log.error(issue.code, message);
            else result_.log.warn(issue.code, message);
        }
        progress_ << "  province sets: " << datasets.size() << "\n";

        LayerBuilder builder{std::string(world::layer_id::kProvinces), LayerKind::Fill};
        std::vector<world::ProvinceRecord> records;
        std::map<std::string, std::uint32_t> index_of;
        for (const provinces::Dataset& official : datasets) {
            // Land provinces here; sea zones below (sea_zones layer); lake zones are not imported.
            provinces::Dataset d;
            d.dir = official.dir;
            d.set = official.set;
            for (const provinces::Province& p : official.provinces) {
                if (p.kind == provinces::ProvinceKind::Land) {
                    d.provinces.push_back(p);
                } else if (p.kind == provinces::ProvinceKind::Lake) {
                    progress_ << "  skipped " << official.set.id << "/" << p.id << ": lake zones are not imported yet\n";
                }
            }
            for (const provinces::Province& p : d.provinces) {
                MultiPolygon shape;
                for (const geo::Polygon& polygon : p.geometry) {
                    for (geo::Polygon& piece : geo::repair_polygon(polygon, d.set.id + "/" + p.id, result_.log)) {
                        shape.push_back(std::move(piece));
                    }
                }
                world::ProvinceRecord record;
                record.id = p.id;
                record.name = p.name;
                record.set_id = d.set.id;
                record.region = p.region_id;
                for (const provinces::Region& r : d.set.regions) {
                    if (r.id == p.region_id) record.region = r.name;
                }
                record.continent = p.continent_id;
                record.boundary_status = std::string(sources::to_string(p.boundary_status));
                record.generation_method = std::string(provinces::to_string(p.generation_method));
                record.geometry_source = std::string(provinces::to_string(p.geometry_source));
                record.kind = std::string(provinces::to_string(p.kind));
                record.created_at = p.revision.created_at;
                record.modified_at = p.revision.modified_at;
                for (const provinces::Seed& s : d.set.seeds) {
                    if (s.id == p.id) record.seed = s.seed;
                }
                record.area_km2 = geo::area_km2(shape);
                const auto largest = std::max_element(shape.begin(), shape.end(), [](const geo::Polygon& a, const geo::Polygon& b) {
                    return geo::polygon_area_km2(a) < geo::polygon_area_km2(b);
                });
                record.label_point = largest != shape.end() ? geo::interior_point(*largest) : record.seed;
                record.feature = builder.add_polygons(p.id, p.name, record.boundary_status, shape, result_.log);
                index_of[p.id] = static_cast<std::uint32_t>(records.size());
                records.push_back(std::move(record));
            }
            progress_ << "  set " << d.set.id << ": " << d.provinces.size() << " provinces\n";
        }
        // Only true land borders become neighbours in the game map; the graph
        // covers every set at once, so borders between sets are kept too.
        (void)land;
        const provinces::AdjacencyGraph graph = provinces::build_graph(datasets, provinces::TopologyTolerances{});
        for (const provinces::GraphEdge& e : graph.edges) {
            if (e.type != provinces::AdjacencyType::LandBorder) continue;
            const auto a = index_of.find(e.a), b = index_of.find(e.b);
            if (a == index_of.end() || b == index_of.end()) continue;
            records[a->second].neighbors.push_back(b->second);
            records[b->second].neighbors.push_back(a->second);
        }
        progress_ << "  adjacency: " << graph.edges.size() << " edges in the world graph\n";
        add_layer(builder.finish());

        // Sea zones and their navigation network, from navigation.json (the
        // explicit, reviewed links); regenerated from the geometries only when
        // the file is missing.
        LayerBuilder seas{std::string(world::layer_id::kSeaZones), LayerKind::Fill};
        std::vector<world::SeaZoneRecord> zones;
        std::map<std::string, std::uint32_t> zone_index;
        const provinces::Dataset* sea_set = nullptr;
        for (const provinces::Dataset& official : datasets) {
            for (const provinces::Province& p : official.provinces) {
                if (p.kind != provinces::ProvinceKind::Sea) continue;
                if (official.set.generation_method == "sea_zones") sea_set = &official;
                MultiPolygon shape;
                for (const geo::Polygon& polygon : p.geometry) {
                    for (geo::Polygon& piece : geo::repair_polygon(polygon, official.set.id + "/" + p.id, result_.log)) shape.push_back(std::move(piece));
                }
                world::SeaZoneRecord z;
                z.id = p.id;
                z.name = p.name;
                z.category = p.sea ? std::string(provinces::to_string(p.sea->category)) : std::string("sea");
                z.isolated = p.sea && p.sea->isolated;
                for (const provinces::Region& r : official.set.regions) {
                    if (r.id == p.region_id) z.basin = r.name;
                }
                z.boundary_status = std::string(sources::to_string(p.boundary_status));
                z.area_km2 = geo::area_km2(shape);
                const auto largest = std::max_element(shape.begin(), shape.end(), [](const geo::Polygon& a, const geo::Polygon& b) {
                    return geo::polygon_area_km2(a) < geo::polygon_area_km2(b);
                });
                if (largest != shape.end()) z.label_point = geo::interior_point(*largest);
                z.feature = seas.add_polygons(p.id, p.name, z.category, shape, result_.log);
                zone_index[p.id] = static_cast<std::uint32_t>(zones.size());
                zones.push_back(std::move(z));
            }
        }
        if (!zones.empty()) {
            std::optional<provinces::NavigationGraph> navigation;
            if (sea_set != nullptr) {
                std::ifstream in(sea_set->dir / "navigation.json", std::ios::binary);
                if (in) {
                    std::ostringstream text;
                    text << in.rdbuf();
                    std::string error;
                    navigation = provinces::navigation_from_json(text.str(), error);
                    if (!navigation) result_.log.error("sea.navigation", "navigation.json: " + error);
                }
            }
            if (!navigation) {
                result_.log.warn("sea.navigation", "navigation.json missing: links regenerated from the geometries (run aeternum_provinces navigation --write)");
                navigation = provinces::build_navigation(datasets, &land);
            }
            for (const provinces::NavEdge& e : navigation->edges) {
                const auto a = zone_index.find(e.a), b = zone_index.find(e.b);
                if (a == zone_index.end() || b == zone_index.end()) {
                    result_.log.error("sea.unknown_zone", "navigation link " + e.a + " - " + e.b + " refers to a zone not in the map");
                    continue;
                }
                const std::string type(provinces::to_string(e.type));
                zones[a->second].links.push_back({b->second, type, e.passage_km, e.at, e.strait});
                zones[b->second].links.push_back({a->second, type, e.passage_km, e.at, e.strait});
            }
            for (const provinces::LandCoast& c : navigation->coasts) {
                const auto p = index_of.find(c.province);
                if (p == index_of.end()) continue;
                records[p->second].island_parts = static_cast<std::uint32_t>(c.island_parts);
                for (const provinces::CoastContact& z : c.zones) {
                    const auto zi = zone_index.find(z.zone);
                    if (zi == zone_index.end()) continue;
                    records[p->second].sea_zones.push_back(zi->second);
                    zones[zi->second].coasts.push_back(p->second);
                }
            }
            for (const provinces::StraitInfo& info : navigation->straits) {
                const provinces::Strait* def = nullptr;
                for (const provinces::Strait& s : sea_set != nullptr ? sea_set->set.straits : std::vector<provinces::Strait>{}) {
                    if (s.id == info.id) def = &s;
                }
                if (def == nullptr || info.zones.size() != 2) continue;
                const auto a = zone_index.find(info.zones[0]), b = zone_index.find(info.zones[1]);
                if (a == zone_index.end() || b == zone_index.end()) continue;
                world::StraitRecord s;
                s.id = def->id;
                s.name = def->name;
                s.at = def->at;
                s.zone_a = a->second;
                s.zone_b = b->second;
                s.width_km = info.width_km.value_or(-1.0);
                s.position_source = def->position_source;
                for (const std::string& shore : info.shores) {
                    if (const auto it = index_of.find(shore); it != index_of.end()) s.shores.push_back(it->second);
                }
                straits_.push_back(std::move(s));
            }
            std::size_t links = 0;
            for (const world::SeaZoneRecord& z : zones) links += z.links.size();
            progress_ << "  sea zones: " << zones.size() << ", navigable links " << links / 2 << ", coastal provinces "
                      << navigation->coasts.size() << ", straits " << straits_.size() << "\n";
            add_layer(seas.finish());
        }
        sea_zones_ = std::move(zones);
        provinces_ = std::move(records);
    }

    std::vector<world::SeaZoneRecord> take_sea_zones() { return std::move(sea_zones_); }
    std::vector<world::StraitRecord> take_straits() { return std::move(straits_); }

    std::vector<world::ProvinceRecord> take_provinces() { return std::move(provinces_); }
    std::vector<geo::MapLayer> take_layers() { return std::move(layers_); }

private:
    void add_layer(geo::MapLayer layer) {
        LayerStats stats;
        stats.id = layer.id;
        stats.features = layer.features.size();
        stats.vertices = layer.vertex_count();
        stats.triangles = layer.fill_indices.size() / 3;
        for (const geo::MapFeature& f : layer.features) stats.area_km2 += f.area_km2;
        progress_ << "  layer " << stats.id << ": " << stats.features << " features, " << stats.vertices << " vertices, "
                  << stats.triangles << " triangles\n";
        result_.stats.push_back(stats);
        layers_.push_back(std::move(layer));
    }

    const geo::MapLayer* find_layer(std::string_view id) const {
        for (const geo::MapLayer& layer : layers_) {
            if (layer.id == id) return &layer;
        }
        return nullptr;
    }

    const Paths& paths_;
    const Manifest& manifest_;
    std::ostream& progress_;
    ImportResult& result_;
    std::vector<geo::MapLayer> layers_;
    std::vector<world::ProvinceRecord> provinces_;
    std::vector<world::SeaZoneRecord> sea_zones_;
    std::vector<world::StraitRecord> straits_;
    std::vector<world::MapLabel> labels_;
    std::map<std::string, std::string> overrides_;
};

}  // namespace

std::uint64_t compute_fingerprint(const Paths& paths) {
    std::uint64_t hash = 14695981039346656037ULL;
    fnv1a(hash, "aeternum-importer-" + std::to_string(kImporterVersion));
    fnv1a(hash, read_text(paths.manifest()));
    fnv1a(hash, read_text(paths.root / "data/geo/label_overrides.json"));
    IssueLog ignored;
    if (const auto manifest = load_manifest(paths.manifest(), ignored)) {
        for (const Dataset& d : manifest->datasets) {
            std::error_code ec;
            const auto size = std::filesystem::file_size(paths.raw_dir() / d.file, ec);
            fnv1a(hash, d.file + ":" + (ec ? std::string("missing") : std::to_string(size)));
        }
    }
    for (const std::filesystem::path& file : province_files(paths)) {
        fnv1a(hash, file.parent_path().filename().generic_string() + "/" + file.filename().generic_string());
        fnv1a(hash, read_text(file));
    }
    return hash;
}

ImportResult run_import(const Paths& paths, std::ostream& progress) {
    ImportResult result;
    const auto manifest = load_manifest(paths.manifest(), result.log);
    if (!manifest) return result;
    for (const Dataset& d : manifest->datasets) {
        if (!std::filesystem::exists(paths.raw_dir() / d.file)) {
            result.log.error("dataset.missing", (paths.raw_dir() / d.file).generic_string() +
                                                    " is missing: run scripts/fetch_natural_earth first");
        }
    }
    if (result.log.has_errors()) return result;

    Importer importer(paths, *manifest, progress, result);
    progress << "physical geography\n";
    importer.land_layer(world::layer_id::kLand110m, {"land_110m"}, nullptr);
    importer.land_layer(world::layer_id::kLand50m, {"land_50m"}, nullptr);
    MultiPolygon fine_land;
    importer.land_layer(world::layer_id::kLand10m, {"land_10m", "minor_islands_10m"}, &fine_land);
    importer.named_fill_layer(world::layer_id::kLakes50m, "lakes_50m", {"name_it", "name"}, "featurecla");
    importer.named_fill_layer(world::layer_id::kLakes10m, "lakes_10m", {"name_it", "name"}, "featurecla");
    importer.line_layer(world::layer_id::kRivers50m, "rivers_50m", {"name_it", "name"}, "featurecla");
    importer.line_layer(world::layer_id::kRivers10m, "rivers_10m", {"name_it", "name"}, "featurecla");
    importer.named_fill_layer(world::layer_id::kMarine, "marine_10m", {"name_it", "name"}, "featurecla");
    importer.physical_regions();
    importer.marine_labels();
    importer.graticule();
    progress << "modern reference (never used as historical borders)\n";
    importer.line_layer(world::layer_id::kModernBorders, "boundaries_10m", {"NAME"}, "FEATURECLA");
    importer.named_fill_layer(world::layer_id::kModernCountries, "countries_50m", {"NAME_IT", "NAME"}, "CONTINENT");
    progress << "game provinces\n";
    importer.provinces(fine_land);

    world::WorldMap map;
    map.fingerprint = compute_fingerprint(paths);
    map.source_summary = manifest->provider + " " + manifest->version;
    map.layers = importer.take_layers();
    map.provinces = importer.take_provinces();
    map.labels = importer.take_labels();
    map.sea_zones = importer.take_sea_zones();
    map.straits = importer.take_straits();
    result.map = std::move(map);
    return result;
}

void write_report(const std::filesystem::path& path, const ImportResult& result) {
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    std::ofstream out(path, std::ios::trunc);
    out << "AETERNUM import report\n\nLayers\n";
    for (const LayerStats& s : result.stats) {
        out << "  " << s.id << ": " << s.features << " features, " << s.vertices << " vertices, " << s.triangles
            << " triangles, " << static_cast<long long>(s.area_km2) << " km2\n";
    }
    std::map<std::string, std::size_t> by_code;
    for (const geo::Issue& issue : result.log.items()) ++by_code[issue.code];
    out << "\nIssues by code (" << result.log.error_count() << " errors, " << result.log.warning_count()
        << " warnings)\n";
    for (const auto& [code, n] : by_code) out << "  " << code << ": " << n << "\n";
    out << "\nAll issues\n";
    for (const geo::Issue& issue : result.log.items()) {
        out << (issue.severity == geo::Severity::Error ? "  ERROR " : "  warn  ") << issue.code << "  " << issue.message
            << "\n";
    }
}

}  // namespace aeternum::importer

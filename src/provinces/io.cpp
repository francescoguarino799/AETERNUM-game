#include "provinces/io.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <nlohmann/json.hpp>
#include <set>
#include <sstream>

#include "geo/clip.hpp"
#include "geo/geojson.hpp"
#include "geo/geometry.hpp"
#include "geo/validation.hpp"

namespace aeternum::provinces {

namespace {

using nlohmann::json;
using ojson = nlohmann::ordered_json;

std::string read_text(const std::filesystem::path& path, bool& ok) {
    std::ifstream in(path, std::ios::binary);
    ok = static_cast<bool>(in);
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}

// Small helper that records structural problems with a readable context.
struct Fields {
    const json& j;
    std::string set;
    std::string province;
    std::string context;
    Report& report;

    std::string text(const char* key, bool required) const {
        if (!j.contains(key) || j[key].is_null()) {
            if (required) report.add(Level::Error, "schema.required", set, province, context + ": missing '" + key + "'");
            return {};
        }
        if (!j[key].is_string()) {
            report.add(Level::Error, "schema.type", set, province, context + ": '" + key + "' must be a string");
            return {};
        }
        return j[key].get<std::string>();
    }

    template <typename E>
    E choice(const char* key, std::optional<E> (*parse)(std::string_view), E fallback, bool required) const {
        const std::string value = text(key, required);
        if (value.empty()) return fallback;
        if (auto parsed = parse(value)) return *parsed;
        report.add(Level::Error, "schema.enum", set, province, context + ": '" + key + "' has unknown value '" + value + "'");
        return fallback;
    }
};

geo::LonLat read_point(const json& value) {
    if (!value.is_array() || value.size() != 2 || !value[0].is_number() || !value[1].is_number()) {
        throw std::runtime_error("expected [lon, lat]");
    }
    return {value[0].get<double>(), value[1].get<double>()};
}

std::vector<sources::Citation> read_citations(const json& list, const Fields& f) {
    std::vector<sources::Citation> out;
    if (!list.is_array()) {
        f.report.add(Level::Error, "schema.type", f.set, f.province, f.context + ": 'source_refs' must be an array");
        return out;
    }
    for (const json& entry : list) {
        Fields c{entry, f.set, f.province, f.context + " source_refs", f.report};
        if (!entry.is_object()) {
            f.report.add(Level::Error, "schema.type", f.set, f.province, f.context + ": source_refs entries must be objects");
            continue;
        }
        out.push_back(sources::Citation{c.text("source", true), c.text("citation", false), c.text("locator", false),
                                        c.text("accessed_at", false), c.text("dataset_version", false)});
    }
    return out;
}

std::string number(double v) {
    char buffer[40];
    std::snprintf(buffer, sizeof buffer, "%.7f", v);
    std::string s = buffer;
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    if (s == "-0") s = "0";
    return s;
}

void write_ring(std::ostringstream& out, const geo::Ring& ring) {
    out << "[";
    for (std::size_t i = 0; i <= ring.size(); ++i) {
        const geo::LonLat& p = ring[i % ring.size()];  // repeat the first point to close
        out << (i > 0 ? "," : "") << "[" << number(p.lon) << "," << number(p.lat) << "]";
    }
    out << "]";
}

ojson properties_of(const Province& p) {
    ojson props;
    props["id"] = p.id;
    props["name"] = p.name;
    ojson names = ojson::object();
    std::vector<NameVariant> sorted = p.names;
    std::sort(sorted.begin(), sorted.end(), [](const NameVariant& a, const NameVariant& b) { return a.lang < b.lang; });
    for (const NameVariant& n : sorted) names[n.lang] = n.name;
    props["names"] = names;
    props["kind"] = std::string(to_string(p.kind));
    if (p.sea) {
        ojson sea;
        sea["category"] = std::string(to_string(p.sea->category));
        sea["features"] = p.sea->features;
        sea["isolated"] = p.sea->isolated;
        if (!p.sea->isolation_note.empty()) sea["isolation_note"] = p.sea->isolation_note;
        props["sea"] = sea;
    }
    props["region_id"] = p.region_id;
    props["continent_id"] = p.continent_id;
    props["boundary_status"] = std::string(sources::to_string(p.boundary_status));
    props["generation_method"] = std::string(to_string(p.generation_method));
    props["geometry_source"] = std::string(to_string(p.geometry_source));
    ojson refs = ojson::array();
    for (const sources::Citation& c : p.source_refs) {
        ojson r;
        r["source"] = c.source;
        if (!c.citation.empty()) r["citation"] = c.citation;
        if (!c.locator.empty()) r["locator"] = c.locator;
        if (!c.accessed_at.empty()) r["accessed_at"] = c.accessed_at;
        if (!c.dataset_version.empty()) r["dataset_version"] = c.dataset_version;
        refs.push_back(r);
    }
    props["source_refs"] = refs;
    props["notes"] = p.notes;
    props["predecessors"] = p.predecessors;
    if (p.area_km2) props["area_km2"] = std::round(*p.area_km2 * 10.0) / 10.0;
    ojson revision;
    // Always written from the history, so the file cannot disagree with it.
    Province dated = p;
    derive_dates(dated);
    revision["created_at"] = dated.revision.created_at;
    revision["modified_at"] = dated.revision.modified_at;
    revision["geometry_hash"] = p.revision.geometry_hash;
    revision["verified_geometry_hash"] = p.revision.verified_geometry_hash;
    ojson history = ojson::array();
    for (const HistoryEvent& e : p.revision.history) {
        ojson h;
        h["at"] = e.at;
        h["by"] = e.by;
        h["action"] = std::string(to_string(e.action));
        if (e.from) h["from"] = std::string(sources::to_string(*e.from));
        if (e.to) h["to"] = std::string(sources::to_string(*e.to));
        h["note"] = e.note;
        h["geometry_hash"] = e.geometry_hash;
        if (!e.tool.empty()) h["tool"] = e.tool;
        history.push_back(h);
    }
    revision["history"] = history;
    props["revision"] = revision;
    return props;
}

ojson retired_of(const RetiredProvince& r) {
    ojson j;
    j["id"] = r.id;
    j["name"] = r.name;
    j["at"] = r.at;
    j["by"] = r.by;
    j["reason"] = std::string(to_string(r.reason));
    j["successors"] = r.successors;
    j["note"] = r.note;
    j["last_geometry_hash"] = r.last_geometry_hash;
    return j;
}

std::vector<std::string> read_ids(const json& props, const char* key, const Fields& f) {
    std::vector<std::string> out;
    if (!props.contains(key) || props[key].is_null()) return out;
    if (!props[key].is_array()) {
        f.report.add(Level::Error, "schema.type", f.set, f.province, f.context + ": '" + key + "' must be an array of ids");
        return out;
    }
    for (const json& v : props[key]) {
        if (v.is_string()) {
            out.push_back(v.get<std::string>());
        } else {
            f.report.add(Level::Error, "schema.type", f.set, f.province, f.context + ": '" + key + "' entries must be strings");
        }
    }
    return out;
}

RetiredProvince read_retired(const json& j, const std::string& set_id, const std::string& where, Report& report) {
    RetiredProvince r;
    if (!j.is_object()) {
        report.add(Level::Error, "schema.type", set_id, "", where + ": 'retired' entries must be objects");
        return r;
    }
    Fields f{j, set_id, j.value("id", ""), where + " retired", report};
    r.id = f.text("id", true);
    r.name = f.text("name", false);
    r.at = f.text("at", true);
    r.by = f.text("by", true);
    r.reason = f.choice("reason", &parse_retire_reason, RetireReason::Retire, true);
    r.successors = read_ids(j, "successors", f);
    r.note = f.text("note", false);
    r.last_geometry_hash = f.text("last_geometry_hash", false);
    return r;
}

}  // namespace

geo::MultiPolygon open_rings(const geo::MultiPolygon& raw) {
    geo::MultiPolygon out = raw;
    auto open = [](geo::Ring& ring) {
        if (ring.size() >= 2 && ring.front() == ring.back()) ring.pop_back();
    };
    for (geo::Polygon& polygon : out) {
        open(polygon.outer);
        for (geo::Ring& hole : polygon.holes) open(hole);
    }
    return out;
}

geo::MultiPolygon closed_rings(const geo::MultiPolygon& open) {
    geo::MultiPolygon out = open;
    auto close = [](geo::Ring& ring) {
        if (!ring.empty() && ring.front() != ring.back()) ring.push_back(ring.front());
    };
    for (geo::Polygon& polygon : out) {
        close(polygon.outer);
        for (geo::Ring& hole : polygon.holes) close(hole);
    }
    return out;
}

std::optional<ProvinceSetDefinition> parse_set(std::string_view source, std::string_view context, Report& report) {
    json root;
    const std::string where(context);
    try {
        root = json::parse(source.begin(), source.end());
    } catch (const json::parse_error& e) {
        report.add(Level::Error, "schema.syntax", "", "", where + ": invalid JSON (" + e.what() + ")");
        return std::nullopt;
    }
    if (!root.is_object()) {
        report.add(Level::Error, "schema.type", "", "", where + ": must be an object");
        return std::nullopt;
    }
    ProvinceSetDefinition set;
    set.id = root.value("id", "");
    Fields f{root, set.id, "", where, report};
    if (f.text("schema", true) != kSetSchema) {
        report.add(Level::Error, "schema.version", set.id, "", where + ": expected schema '" + std::string(kSetSchema) + "'");
    }
    set.id = f.text("id", true);
    set.name = f.text("name", true);
    set.purpose = f.text("purpose", false);
    set.description = f.text("description", false);
    set.continent_id = f.text("continent_id", false);
    set.coverage = f.choice("coverage", &parse_coverage, Coverage::Partial, true);
    try {
        if (root.contains("extent") && root["extent"].is_string() && root["extent"].get<std::string>() == "provinces") {
            set.extent_mode = ExtentMode::Provinces;  // resolved by load_dataset
        } else if (root.contains("extent") && root["extent"].is_object() && root["extent"].contains("world_except")) {
            set.extent_mode = ExtentMode::WorldExcept;  // resolved by resolve_extents
            for (const json& s : root["extent"]["world_except"]) set.extent_except.push_back(s.get<std::string>());
        } else {
        if (!root.contains("extent") || !root["extent"].is_array()) throw std::runtime_error("missing 'extent' ring");
        geo::Polygon extent;
        for (const json& p : root["extent"]) extent.outer.push_back(read_point(p));
        geo::IssueLog log;
        set.extent = geo::repair_polygon(extent, where + " extent", log);
        if (set.extent.empty()) throw std::runtime_error("'extent' is not a valid polygon");
        }
    } catch (const std::exception& e) {
        report.add(Level::Error, "schema.extent", set.id, "", where + ": " + e.what());
    }
    for (const json& r : root.value("regions", json::array())) {
        Fields rf{r, set.id, "", where + " region", report};
        set.regions.push_back({rf.text("id", true), rf.text("name", true)});
    }
    const std::string adjacency = root.value("adjacency", "sampled");
    if (adjacency == "shared_edges") {
        set.adjacency = AdjacencyMode::SharedEdges;
    } else if (adjacency != "sampled") {
        report.add(Level::Error, "schema.enum", set.id, "", where + ": 'adjacency' must be sampled or shared_edges");
    }
    if (root.contains("generation") && root["generation"].is_object()) {
        const json& g = root["generation"];
        set.generation_method = g.value("method", "voronoi_land");
        if (set.generation_method != "voronoi_land" && set.generation_method != "admin_units" && set.generation_method != "sea_zones") {
            report.add(Level::Error, "schema.enum", set.id, "", where + ": generation.method must be voronoi_land, admin_units or sea_zones");
        }
        if (set.generation_method == "sea_zones") {
            set.marine_dataset = g.value("dataset", "marine_10m");
            for (const json& z : g.value("zones", json::array())) {
                Fields zf{z, set.id, z.value("id", ""), where + " zone", report};
                SeaZoneRule rule;
                rule.id = zf.text("id", true);
                rule.name = zf.text("name", true);
                rule.name_en = zf.text("name_en", false);
                rule.category = zf.choice("category", &parse_sea_category, SeaCategory::Sea, true);
                rule.region_id = zf.text("region", false);
                rule.features = read_ids(z, "features", zf);
                if (rule.features.empty()) report.add(Level::Error, "schema.required", set.id, rule.id, where + ": zone needs 'features'");
                if (z.contains("seed")) {
                    try {
                        rule.seed = read_point(z.at("seed"));
                    } catch (const std::exception& e) {
                        report.add(Level::Error, "schema.seed", set.id, rule.id, where + ": seed: " + e.what());
                    }
                }
                rule.isolated = z.value("isolated", false);
                rule.note = zf.text("note", false);
                set.sea_zones.push_back(std::move(rule));
            }
        }
        set.admin_dataset = g.value("dataset", "admin1_10m");
        if (g.contains("assign") && g["assign"].is_object()) {
            for (const auto& [id, codes] : g["assign"].items()) {
                std::vector<std::string> list;
                for (const json& c : codes) list.push_back(c.get<std::string>());
                set.assign.push_back({id, list});
            }
        }
        if (g.contains("rules") && g["rules"].is_object()) {
            const json& r = g["rules"];
            AdminRules rules;
            rules.small_country_km2 = r.value("small_country_km2", rules.small_country_km2);
            rules.fragmented_median_km2 = r.value("fragmented_median_km2", rules.fragmented_median_km2);
            rules.region_min_median_km2 = r.value("region_min_median_km2", rules.region_min_median_km2);
            rules.region_max_median_km2 = r.value("region_max_median_km2", rules.region_max_median_km2);
            rules.tiny_km2 = r.value("tiny_km2", rules.tiny_km2);
            rules.island_merge_km = r.value("island_merge_km", rules.island_merge_km);
            for (const auto& [country, mode] : r.value("country_mode", json::object()).items()) {
                rules.country_mode.push_back({country, mode.get<std::string>()});
            }
            set.admin_rules = rules;
        }
        for (const json& s : g.value("exclude_units_of", json::array())) set.exclude_units_of.push_back(s.get<std::string>());
    }
    for (const json& s : root.value("straits", json::array())) {
        Fields sf{s, set.id, s.value("id", ""), where + " strait", report};
        Strait strait;
        strait.id = sf.text("id", true);
        strait.name = sf.text("name", true);
        strait.name_en = sf.text("name_en", false);
        strait.position_source = sf.text("position_source", true);
        strait.zones = read_ids(s, "zones", sf);
        strait.crossing = s.value("crossing", "open");
        strait.status = sf.choice("status", &sources::parse_review_status, sources::ReviewStatus::Draft, false);
        strait.note = sf.text("note", false);
        try {
            strait.at = read_point(s.at("at"));
        } catch (const std::exception& e) {
            report.add(Level::Error, "schema.strait", set.id, strait.id, where + ": strait 'at': " + e.what());
            continue;
        }
        if (strait.zones.size() != 2) report.add(Level::Error, "schema.strait", set.id, strait.id, where + ": a strait connects exactly two zones");
        set.straits.push_back(std::move(strait));
    }
    if (root.contains("generation") && root["generation"].is_object()) {
        for (const json& s : root["generation"].value("seeds", json::array())) {
            Fields sf{s, set.id, s.value("id", ""), where + " seed", report};
            Seed seed;
            seed.id = sf.text("id", true);
            seed.seed_source = sf.text("seed_source", false);
            seed.name = sf.text("name", false);
            seed.region_id = sf.text("region_id", false);
            try {
                seed.seed = read_point(s.at("seed"));
            } catch (const std::exception& e) {
                report.add(Level::Error, "schema.seed", set.id, seed.id, where + ": seed: " + e.what());
                continue;
            }
            set.seeds.push_back(std::move(seed));
        }
    }
    for (const json& l : root.value("links", json::array())) {
        Fields lf{l, set.id, "", where + " link", report};
        set.links.push_back({lf.text("a", true), lf.text("b", true),
                             lf.choice("type", &parse_link_type, LinkType::Strait, true), lf.text("note", false)});
    }
    for (const json& e : root.value("exceptions", json::array())) {
        Fields ef{e, set.id, "", where + " exception", report};
        set.exceptions.push_back({ef.text("code", true), ef.text("province", false), ef.text("note", true)});
    }
    return set;
}

std::optional<std::vector<Province>> parse_provinces(std::string_view source, std::string_view context,
                                                     const std::string& set_id, Report& report, ProvincesFileExtras* extras) {
    const std::string where(context);
    geo::IssueLog log;
    geo::GeoJsonOptions options;
    options.keep_raw_properties = true;
    const auto document = geo::parse_geojson(source, options, context, log);
    for (const geo::Issue& issue : log.items()) {
        report.add(issue.severity == geo::Severity::Error ? Level::Error : Level::Warning, issue.code, set_id, "",
                   issue.message);
    }
    if (!document) return std::nullopt;
    std::string schema;
    try {
        const json root = json::parse(source.begin(), source.end());
        schema = root.value("aeternum_schema", "");
        if (schema != kProvincesSchema && schema != kProvincesSchemaV1) {
            report.add(Level::Error, "schema.version", set_id, "",
                       where + ": expected \"aeternum_schema\": \"" + std::string(kProvincesSchema) + "\" (or the older \"" +
                           std::string(kProvincesSchemaV1) + "\"), got \"" + schema + "\"");
        }
        if (root.value("set", "") != set_id) {
            report.add(Level::Error, "schema.set", set_id, "", where + ": \"set\" must be '" + set_id + "'");
        }
        if (extras != nullptr && root.contains("retired")) {
            if (root["retired"].is_array()) {
                for (const json& r : root["retired"]) extras->retired.push_back(read_retired(r, set_id, where, report));
            } else {
                report.add(Level::Error, "schema.type", set_id, "", where + ": 'retired' must be an array");
            }
        }
    } catch (const std::exception&) {
        // Syntax errors were already reported by the GeoJSON reader.
    }
    if (extras != nullptr) extras->schema = schema;
    const bool v1 = schema == kProvincesSchemaV1;

    std::vector<Province> provinces;
    for (const geo::Feature& feature : document->features) {
        json props = json::object();
        try {
            props = json::parse(feature.raw_properties.empty() ? std::string("{}") : feature.raw_properties);
        } catch (const std::exception&) {
        }
        Province p;
        p.feature_index = feature.index;
        p.id = props.value("id", "");
        const std::string ctx = where + " feature " + std::to_string(feature.index);
        Fields f{props, set_id, p.id, ctx, report};
        p.id = f.text("id", true);
        p.name = f.text("name", true);
        if (props.contains("names") && !props["names"].is_null()) {
            if (props["names"].is_object()) {
                for (const auto& [lang, value] : props["names"].items()) {
                    if (value.is_string()) {
                        p.names.push_back({lang, value.get<std::string>()});
                    } else {
                        report.add(Level::Error, "schema.type", set_id, p.id, ctx + ": names." + lang + " must be a string");
                    }
                }
            } else {
                report.add(Level::Error, "schema.type", set_id, p.id, ctx + ": 'names' must be an object {lang: name}");
            }
        }
        // Schema 1 had land provinces only.
        p.kind = f.choice("kind", &parse_province_kind, ProvinceKind::Land, !v1);
        if (props.contains("sea") && props["sea"].is_object()) {
            const json& s = props["sea"];
            Fields sf{s, set_id, p.id, ctx + " sea", report};
            SeaInfo info;
            info.category = sf.choice("category", &parse_sea_category, SeaCategory::Sea, true);
            info.features = read_ids(s, "features", sf);
            info.isolated = s.value("isolated", false);
            info.isolation_note = sf.text("isolation_note", false);
            p.sea = std::move(info);
        }
        p.predecessors = read_ids(props, "predecessors", f);
        p.region_id = f.text("region_id", false);
        p.continent_id = f.text("continent_id", false);
        p.boundary_status =
            f.choice("boundary_status", &sources::parse_review_status, sources::ReviewStatus::Draft, true);
        p.generation_method =
            f.choice("generation_method", &parse_generation_method, GenerationMethod::Automatic, true);
        p.geometry_source = f.choice("geometry_source", &parse_geometry_source, GeometrySource::GeneratedDraft, true);
        p.notes = f.text("notes", false);
        if (props.contains("source_refs")) p.source_refs = read_citations(props["source_refs"], f);
        if (props.contains("area_km2") && props["area_km2"].is_number()) p.area_km2 = props["area_km2"].get<double>();
        if (props.contains("revision") && props["revision"].is_object()) {
            const json& r = props["revision"];
            Fields rf{r, set_id, p.id, ctx + " revision", report};
            p.revision.created_at = rf.text("created_at", !v1);
            p.revision.modified_at = rf.text("modified_at", !v1);
            p.revision.geometry_hash = rf.text("geometry_hash", false);
            p.revision.verified_geometry_hash = rf.text("verified_geometry_hash", false);
            for (const json& e : r.value("history", json::array())) {
                Fields ef{e, set_id, p.id, ctx + " revision.history", report};
                HistoryEvent event;
                event.at = ef.text("at", true);
                event.by = ef.text("by", true);
                event.action = ef.choice("action", &parse_history_action, HistoryAction::Edit, true);
                const std::string from = ef.text("from", false);
                const std::string to = ef.text("to", false);
                if (!from.empty()) event.from = sources::parse_review_status(from);
                if (!to.empty()) event.to = sources::parse_review_status(to);
                if ((!from.empty() && !event.from) || (!to.empty() && !event.to)) {
                    report.add(Level::Error, "schema.enum", set_id, p.id, ctx + ": unknown review status in history");
                }
                event.note = ef.text("note", false);
                event.geometry_hash = ef.text("geometry_hash", false);
                event.tool = ef.text("tool", false);
                p.revision.history.push_back(std::move(event));
            }
            if (v1) derive_dates(p);
        } else {
            report.add(Level::Error, "schema.required", set_id, p.id, ctx + ": missing 'revision'");
        }
        p.geometry_type = feature.geometry_type;
        p.raw_geometry = feature.polygons;
        p.geometry = open_rings(feature.polygons);
        if (!feature.lines.empty() || !feature.points.empty()) {
            report.add(Level::Error, "geometry.type", set_id, p.id, ctx + ": provinces must be Polygon or MultiPolygon");
        }
        provinces.push_back(std::move(p));
    }
    return provinces;
}

std::optional<Dataset> load_dataset(const std::filesystem::path& dir, Report& report) {
    Dataset dataset;
    dataset.dir = dir;
    bool ok = false;
    const std::string set_text = read_text(dataset.set_file(), ok);
    if (!ok) {
        report.add(Level::Error, "schema.missing_file", dir.filename().string(), "",
                   dataset.set_file().generic_string() + ": cannot open set.json");
        return std::nullopt;
    }
    auto set = parse_set(set_text, dataset.set_file().generic_string(), report);
    if (!set) return std::nullopt;
    dataset.set = std::move(*set);
    if (dataset.set.id != dir.filename().string()) {
        report.add(Level::Error, "schema.set", dataset.set.id, "",
                   "set id '" + dataset.set.id + "' must match its directory name '" + dir.filename().string() + "'");
    }
    dataset.file_schema = std::string(kProvincesSchema);
    if (std::filesystem::exists(dataset.provinces_file())) {
        const std::string text = read_text(dataset.provinces_file(), ok);
        ProvincesFileExtras extras;
        auto provinces = parse_provinces(text, dataset.provinces_file().generic_string(), dataset.set.id, report, &extras);
        if (!provinces) return std::nullopt;
        dataset.provinces = std::move(*provinces);
        dataset.retired = std::move(extras.retired);
        dataset.file_schema = extras.schema;
    }
    if (dataset.set.extent_mode == ExtentMode::Provinces) dataset.set.extent = union_of_provinces(dataset);
    return dataset;
}

std::vector<std::filesystem::path> dataset_dirs(const std::filesystem::path& provinces_root) {
    std::vector<std::filesystem::path> dirs;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(provinces_root, ec)) {
        if (entry.is_directory() && std::filesystem::exists(entry.path() / "set.json")) dirs.push_back(entry.path());
    }
    std::sort(dirs.begin(), dirs.end());
    return dirs;
}

std::string provinces_to_geojson(const std::string& set_id, const std::vector<Province>& provinces,
                                 const std::vector<RetiredProvince>& retired) {
    std::ostringstream out;
    out << "{\n\"type\": \"FeatureCollection\",\n\"aeternum_schema\": \"" << kProvincesSchema << "\",\n\"set\": "
        << json(set_id).dump() << ",\n\"retired\": [";
    for (std::size_t i = 0; i < retired.size(); ++i) {
        out << (i > 0 ? "," : "") << "\n" << retired_of(retired[i]).dump();
    }
    out << (retired.empty() ? "" : "\n") << "],\n\"features\": [\n";
    for (std::size_t i = 0; i < provinces.size(); ++i) {
        const Province& p = provinces[i];
        out << "{\"type\": \"Feature\",\n\"properties\": " << properties_of(p).dump(1, '\t') << ",\n";
        out << "\"geometry\": {\"type\": \"MultiPolygon\", \"coordinates\": [\n";
        for (std::size_t k = 0; k < p.geometry.size(); ++k) {
            const geo::Polygon& polygon = p.geometry[k];
            out << " [\n  ";
            write_ring(out, polygon.outer);
            for (const geo::Ring& hole : polygon.holes) {
                out << ",\n  ";
                write_ring(out, hole);
            }
            out << "\n ]" << (k + 1 < p.geometry.size() ? "," : "") << "\n";
        }
        out << "]}}" << (i + 1 < provinces.size() ? "," : "") << "\n";
    }
    out << "]\n}\n";
    return out.str();
}

std::string save_provinces(const Dataset& dataset) {
    if (!dataset.file_schema.empty() && dataset.file_schema != kProvincesSchema) {
        return dataset.provinces_file().generic_string() + " uses schema '" + dataset.file_schema +
               "': run 'aeternum_provinces migrate --set " + dataset.set.id + "' first (it keeps a backup)";
    }
    const std::filesystem::path path = dataset.provinces_file();
    const std::filesystem::path temp = path.string() + ".tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out) return "cannot write " + temp.generic_string();
        out << provinces_to_geojson(dataset.set.id, dataset.provinces, dataset.retired);
        if (!out) return "write failed for " + temp.generic_string();
    }
    std::error_code ec;
    std::filesystem::rename(temp, path, ec);
    if (ec) {
        std::filesystem::remove(path, ec);
        std::filesystem::rename(temp, path, ec);
        if (ec) return "cannot replace " + path.generic_string() + ": " + ec.message();
    }
    return {};
}

geo::MultiPolygon union_of_provinces(const Dataset& dataset) {
    geo::MultiPolygon all;
    for (const Province& p : dataset.provinces) {
        if (p.kind != ProvinceKind::Land) continue;
        for (geo::Polygon polygon : p.geometry) {
            geo::normalize_orientation(polygon);
            all.push_back(std::move(polygon));
        }
    }
    return all.empty() ? all : geo::clip_union(all);
}

void resolve_extents(std::vector<Dataset>& datasets, Report& report) {
    for (Dataset& d : datasets) {
        if (d.set.extent_mode != ExtentMode::WorldExcept) continue;
        geo::MultiPolygon world = geo::rectangle(-180.0, -90.0, 180.0, 90.0);
        for (const std::string& other : d.set.extent_except) {
            const auto it = std::find_if(datasets.begin(), datasets.end(), [&](const Dataset& o) { return o.set.id == other; });
            if (it == datasets.end()) {
                report.add(Level::Error, "schema.extent", d.set.id, "", "extent.world_except names an unknown set '" + other + "'");
                continue;
            }
            if (it->set.extent_mode == ExtentMode::WorldExcept) {
                report.add(Level::Error, "schema.extent", d.set.id, "", "extent.world_except cannot name another world set");
                continue;
            }
            if (!it->set.extent.empty()) world = geo::clip_difference(world, it->set.extent);
        }
        d.set.extent = std::move(world);
    }
}

void derive_dates(Province& p) {
    const auto& history = p.revision.history;
    p.revision.created_at = history.empty() ? "unknown" : history.front().at;
    p.revision.modified_at = history.empty() ? "unknown" : history.back().at;
}

std::string migrate_provinces_file(Dataset& dataset, const std::string& by, const std::string& today) {
    if (dataset.file_schema == kProvincesSchema) return {};
    if (dataset.file_schema != kProvincesSchemaV1) return "cannot migrate from schema '" + dataset.file_schema + "'";
    const std::filesystem::path path = dataset.provinces_file();
    std::string old_schema = dataset.file_schema;
    std::replace(old_schema.begin(), old_schema.end(), '/', '-');
    const std::filesystem::path backup = path.string() + "." + old_schema + ".bak";
    std::error_code ec;
    if (std::filesystem::exists(backup)) return "backup " + backup.generic_string() + " already exists: move it away first";
    std::filesystem::copy_file(path, backup, ec);
    if (ec) return "cannot back up " + path.generic_string() + ": " + ec.message();
    for (Province& p : dataset.provinces) {
        HistoryEvent e;
        e.at = today;
        e.by = by;
        e.action = HistoryAction::Migrated;
        e.note = "file schema " + dataset.file_schema + " -> " + std::string(kProvincesSchema) +
                 "; kind=land, created_at/modified_at from the history; geometry unchanged";
        e.geometry_hash = p.revision.geometry_hash;
        e.tool = "aeternum_provinces migrate";
        p.revision.history.push_back(std::move(e));
        derive_dates(p);
    }
    const std::string old = dataset.file_schema;
    dataset.file_schema = std::string(kProvincesSchema);
    if (std::string error = save_provinces(dataset); !error.empty()) {
        dataset.file_schema = old;
        return error + " (the original is untouched; backup at " + backup.generic_string() + ")";
    }
    return {};
}

}  // namespace aeternum::provinces

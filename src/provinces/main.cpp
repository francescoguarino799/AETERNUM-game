// aeternum_provinces: create, check and review province geometries.
//
//   aeternum_provinces validate        [--set ID] [--report FILE] [--json FILE] [--md FILE] [--diagnostics FILE]
//                                      [--region R] [--provinces A,B] [--github] [--no-land] [--no-map]
//   aeternum_provinces graph           [--out FILE] [--check FILE]   (adjacency graph of the whole world)
//   aeternum_provinces repair          --set ID --by WHO [--apply] [--include-verified --reason TEXT]
//   aeternum_provinces navigation      [--write] [--verify] [--route A,B] [--no-coverage]   (sea zones, docs/seas.md)
// Exit codes: 0 clean, 3 only non-blocking findings (warnings, review), 1 blocking errors, 2 usage.
//   aeternum_provinces check-verified  [--set ID]          (fast; no land data needed)
//   aeternum_provinces adjacency       [--set ID]
//   aeternum_provinces generate         --set ID [--dry-run]
//   aeternum_provinces record-edits     --set ID --by WHO --note TEXT
//   aeternum_provinces review           --set ID --province ID --to STATUS --by WHO [--note TEXT]
//   aeternum_provinces extract          --set ID --province ID --out FILE.geojson
//   aeternum_provinces replace          --set ID --province ID --from FILE.geojson
//   aeternum_provinces diff             --old FILE.geojson --new FILE.geojson [--set ID]
//   aeternum_provinces export-reference --set ID --out DIR
//   aeternum_provinces show             --set ID --province ID   (model, sources, provenance)
//   aeternum_provinces rename           --set ID --province ID --name NAME --by WHO [--note TEXT]
//   aeternum_provinces retire           --set ID --province ID --reason split|merge|replace|retire
//                                       [--successors A,B] --by WHO --note TEXT
//   aeternum_provinces migrate          [--set ID] --by WHO   (older file schema -> current, keeps a .bak)
//   aeternum_provinces coverage-report  [--out FILE.md]          (world coverage by continent and country)
//   aeternum_provinces backups          --set ID                 (copies kept by the editor and by restore)
//   aeternum_provinces restore          --set ID --from FILE.bak  (the current file is backed up first)
//   aeternum_provinces compare-reference --set ID --reference FILE.geojson   (overlap with modern units)
//   aeternum_provinces import-reference --shp FILE.shp --out FILE.geojson --source ID --version TEXT
//                                       --id-field F --name-field F   (derived WGS84 copy of reference data)
// Common: --root DIR, --today YYYY-MM-DD.
// Exit codes: 0 ok, 1 errors found or command failed, 2 usage error.

#include <chrono>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <nlohmann/json.hpp>
#include <sstream>
#include <string>
#include <vector>

#include "geo/clip.hpp"
#include "geo/geojson.hpp"
#include "geo/geometry.hpp"
#include "geodata/geodata.hpp"
#include "geodata/shapefile.hpp"
#include "editor/reference.hpp"
#include "editor/session.hpp"
#include "geo/clip.hpp"
#include "provinces/checks.hpp"
#include "provinces/edit.hpp"
#include "provinces/generate.hpp"
#include "provinces/io.hpp"
#include "provinces/provenance.hpp"
#include "provinces/repair.hpp"
#include "provinces/maritime.hpp"
#include "provinces/seas.hpp"
#include "provinces/topology.hpp"
#include "importer/pipeline.hpp"
#include "world/world_map_io.hpp"
#include "sources/parse.hpp"

namespace {

namespace pv = aeternum::provinces;
namespace geo = aeternum::geo;

struct Args {
    std::string command;
    std::map<std::string, std::string> values;
    std::vector<std::string> flags;
    [[nodiscard]] std::string get(const std::string& key) const {
        const auto it = values.find(key);
        return it == values.end() ? std::string() : it->second;
    }
    [[nodiscard]] bool flag(const std::string& key) const {
        return std::find(flags.begin(), flags.end(), key) != flags.end();
    }
};

std::string today_utc() {
    const std::time_t now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm tm{};
#if defined(_WIN32)
    gmtime_s(&tm, &now);
#else
    gmtime_r(&now, &tm);
#endif
    char buffer[16];
    std::strftime(buffer, sizeof buffer, "%Y-%m-%d", &tm);
    return buffer;
}

int usage(const std::string& error = {}) {
    if (!error.empty()) std::cerr << error << "\n";
    std::cerr << "usage: aeternum_provinces <validate|check-verified|adjacency|generate|record-edits|review|extract|"
                 "replace|diff|export-reference|show|rename|retire|migrate|import-reference|backups|restore|compare-reference|coverage-report|graph|repair|navigation> [options]  (see docs/provinces.md, docs/seas.md)\n";
    return 2;
}

struct Context {
    aeternum::geodata::Paths paths;
    std::string today;
    std::vector<pv::Dataset> datasets;
    std::vector<pv::Dataset> others;  // sets not selected with --set (needed for exclusions)
    pv::Report load_report;
};

bool load(Context& ctx, const std::string& only_set) {
    // Every set is read (world extents depend on the others), then filtered.
    std::vector<pv::Dataset> all;
    for (const auto& dir : pv::dataset_dirs(ctx.paths.provinces_dir())) {
        if (auto d = pv::load_dataset(dir, ctx.load_report)) all.push_back(std::move(*d));
    }
    pv::resolve_extents(all, ctx.load_report);
    for (pv::Dataset& d : all) {
        if (only_set.empty() || d.set.id == only_set) ctx.datasets.push_back(std::move(d));
        else ctx.others.push_back(std::move(d));
    }
    if (!only_set.empty() && ctx.datasets.empty()) {
        std::cerr << "no province set '" << only_set << "' in " << ctx.paths.provinces_dir().generic_string() << "\n";
        return false;
    }
    return true;
}

std::optional<geo::MultiPolygon> load_land(const Context& ctx) {
    geo::Bounds box;
    for (const pv::Dataset& d : ctx.datasets) box.extend(geo::bounds_of(d.set.extent).expanded(1.0));
    geo::IssueLog log;
    auto land = aeternum::geodata::load_fine_land(ctx.paths, log, &box);
    if (!land) {
        for (const auto& issue : log.items()) std::cerr << issue.message << "\n";
        std::cerr << "Natural Earth land is needed: run scripts/fetch_natural_earth first (or pass --no-land)\n";
    }
    return land;
}

void write_file(const std::filesystem::path& path, const std::string& text) {
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
}

void print_and_save(const pv::Report& report, const Args& args) {
    report.write_text(std::cout);
    if (args.flag("--github")) report.write_github(std::cout);
    if (!args.get("--report").empty()) {
        std::ostringstream text;
        report.write_text(text);
        write_file(args.get("--report"), text.str());
        std::cout << "report written to " << args.get("--report") << "\n";
    }
    if (!args.get("--json").empty()) {
        std::ostringstream json;
        report.write_json(json);
        write_file(args.get("--json"), json.str());
    }
}

pv::Report validate_all(Context& ctx, const geo::MultiPolygon* land, std::map<std::string, std::vector<pv::Adjacency>>* adjacency,
                        bool list_gaps = true) {
    pv::Report report = ctx.load_report;
    aeternum::geo::IssueLog log;
    const auto registry = aeternum::sources::load_registry(ctx.paths.registry(), log);
    if (!registry) report.add(pv::Level::Error, "sources.registry", "", "", "cannot load data/sources/registry.json");
    for (const pv::Dataset& d : ctx.datasets) {
        pv::CheckOptions options;
        options.today = ctx.today;
        options.registry = registry ? &*registry : nullptr;
        options.land = land;
        options.tolerances.list_gaps = list_gaps;
        pv::ValidationResult result = pv::validate_dataset(d, options);
        if (adjacency != nullptr) (*adjacency)[d.set.id] = result.adjacency;
        report.append(result.report);
    }
    pv::check_across_sets(ctx.datasets, report);
    return report;
}

pv::Dataset* find_set(Context& ctx, const std::string& id) {
    for (pv::Dataset& d : ctx.datasets) {
        if (d.set.id == id) return &d;
    }
    return nullptr;
}

std::optional<geo::MultiPolygon> read_geometry_file(const std::string& path) {
    geo::IssueLog log;
    const auto document = geo::read_geojson_file(path, {}, log);
    if (!document || document->features.empty()) {
        for (const auto& issue : log.items()) std::cerr << issue.message << "\n";
        return std::nullopt;
    }
    geo::MultiPolygon all;
    for (const auto& f : document->features) all.insert(all.end(), f.polygons.begin(), f.polygons.end());
    return all;
}

int exit_code(const pv::Report& report) {
    if (report.has_errors()) return 1;
    return report.count(pv::Level::Warning) + report.count(pv::Level::Review) > 0 ? 3 : 0;
}

std::vector<pv::Dataset> all_sets(const Context& ctx) {
    std::vector<pv::Dataset> all = ctx.datasets;
    all.insert(all.end(), ctx.others.begin(), ctx.others.end());
    return all;
}

std::optional<geo::MultiPolygon> load_lakes(const Context& ctx) {
    aeternum::geo::IssueLog log;
    const auto manifest = aeternum::geodata::load_manifest(ctx.paths.manifest(), log);
    if (!manifest) return std::nullopt;
    const auto doc = aeternum::geodata::load_dataset(ctx.paths, *manifest, "lakes_10m", {}, log);
    if (!doc) return std::nullopt;
    geo::MultiPolygon lakes;
    for (const auto& f : doc->features) {
        for (auto& p : aeternum::geodata::clean_polygons(f, "lakes", log)) lakes.push_back(std::move(p));
    }
    return lakes;
}

// Saved (world.aegeo), loaded (official files) and drawn geometry must agree.
void compare_with_map(Context& ctx, const std::vector<pv::Dataset>& sets, const pv::AdjacencyGraph& graph, pv::Report& report) {
    const auto path = ctx.paths.output();
    if (!std::filesystem::exists(path)) {
        report.note("no imported map (" + path.generic_string() + "): render comparison skipped");
        return;
    }
    std::string error;
    const auto map = aeternum::world::read_world_map(path, error);
    if (!map) {
        report.add(pv::Level::Error, "render.unreadable", "", "", error);
        return;
    }
    if (map->fingerprint != aeternum::importer::compute_fingerprint(ctx.paths)) {
        report.add(pv::Level::Warning, "render.stale", "", "", "world.aegeo was imported from older data: run aeternum_import");
    }
    std::map<std::string, const aeternum::world::ProvinceRecord*> records;
    for (const auto& r : map->provinces) records[r.id] = &r;
    std::set<std::string> official;
    for (const pv::Dataset& d : sets) {
        for (const pv::Province& p : d.provinces) {
            if (p.kind != pv::ProvinceKind::Land) continue;
            official.insert(p.id);
            const auto it = records.find(p.id);
            if (it == records.end()) {
                report.add(pv::Level::Error, "render.missing", d.set.id, p.id, "not in the imported map");
                continue;
            }
            const double area = geo::area_km2(p.geometry);
            const double drawn = it->second->area_km2;
            if (std::abs(drawn - area) > std::max(0.5, area * 0.005)) {
                pv::Issue& i = report.add(pv::Level::Warning, "render.area_mismatch", d.set.id, p.id,
                                          "drawn area " + std::to_string(static_cast<long long>(drawn)) + " km2, saved " +
                                              std::to_string(static_cast<long long>(area)) + " km2");
                i.value = drawn - area;
                i.unit = "km2";
            }
        }
    }
    for (const auto& [id, r] : records) {
        if (!official.contains(id)) report.add(pv::Level::Error, "render.missing", r->set_id, id, "in the imported map but not in the official files");
    }
    // The engine's land adjacency (neighbours in world.aegeo) against the geometries.
    pv::AdjacencyGraph saved;
    for (std::size_t i = 0; i < map->provinces.size(); ++i) {
        const auto& p = map->provinces[i];
        for (const std::uint32_t n : p.neighbors) {
            const auto& q = map->provinces[n];
            if (std::find(q.neighbors.begin(), q.neighbors.end(), static_cast<std::uint32_t>(i)) == q.neighbors.end()) {
                pv::Issue& issue = report.add(pv::Level::Error, "graph.asymmetric", p.set_id, p.id, "lists '" + q.id + "' as neighbour, not the reverse");
                issue.other = q.id;
            }
            if (p.id < q.id) saved.edges.push_back({p.id, q.id, pv::AdjacencyType::LandBorder, 0.0, 0.0});
        }
    }
    pv::AdjacencyGraph land_only;
    for (const pv::GraphEdge& e : graph.edges) {
        if (e.type == pv::AdjacencyType::LandBorder) land_only.edges.push_back(e);
    }
    pv::compare_graphs(saved, land_only, report, "world.aegeo");
}

const pv::Dataset* sea_set(const std::vector<pv::Dataset>& sets);
std::optional<pv::NavigationGraph> load_saved_navigation(const std::vector<pv::Dataset>& sets, std::string& error);

int cmd_validate(Context& ctx, const Args& args) {
    const auto started = std::chrono::steady_clock::now();
    pv::TopologyOptions topo;
    std::stringstream only(args.get("--provinces"));
    for (std::string id; std::getline(only, id, ',');) {
        if (!id.empty()) topo.only.push_back(id);
    }
    const bool incremental = !topo.only.empty();
    const std::vector<pv::Dataset> sets = all_sets(ctx);
    std::optional<geo::MultiPolygon> land;
    pv::Report report;
    if (incremental) {
        // Incremental: structure of the listed provinces; their topology with
        // the neighbours below. Land coverage needs the whole world (full run).
        const std::size_t known = pv::check_listed_integrity(sets, topo.only, report);
        if (known != topo.only.size()) return usage("--provinces: unknown province id in '" + args.get("--provinces") + "'");
        report.note("incremental: " + args.get("--provinces") + " and their neighbours; coverage and the map comparison need a full run");
    } else {
        if (!args.flag("--no-land")) {
            land = load_land(ctx);
            if (!land) return 1;
        }
        report = validate_all(ctx, land ? &*land : nullptr, nullptr, false);
    }
    // Topology of the whole partition (every set: borders and overlaps cross sets).
    const auto lakes = land ? load_lakes(ctx) : std::nullopt;
    topo.land = land ? &*land : nullptr;
    topo.lakes = lakes ? &*lakes : nullptr;
    pv::Report topology;
    const pv::TopologyResult result = pv::check_topology(sets, topo, topology);
    report.append(topology);
    if (!args.flag("--no-map") && topo.only.empty()) compare_with_map(ctx, sets, result.graph, report);
    // Sea zones and navigation network (docs/seas.md): whole world only.
    if (!incremental && sea_set(sets) != nullptr) {
        const pv::NavigationGraph navigation = pv::build_navigation(sets, land ? &*land : nullptr);
        std::string error;
        const auto saved = load_saved_navigation(sets, error);
        if (!saved) report.add(pv::Level::Warning, "sea.graph_missing", "", "", error);
        pv::MaritimeCheckOptions sea_options;
        sea_options.land = land ? &*land : nullptr;
        sea_options.saved = saved ? &*saved : nullptr;
        (void)pv::check_maritime(sets, navigation, sea_options, report);
    }

    // Regions of the provinces (for the per-region table and --region).
    std::map<std::string, std::string> region_of;
    std::set<std::string> with_land_neighbour;
    for (const pv::GraphEdge& e : result.graph.edges) {
        if (e.type == pv::AdjacencyType::LandBorder) {
            with_land_neighbour.insert(e.a);
            with_land_neighbour.insert(e.b);
        }
    }
    for (const pv::Dataset& d : sets) {
        for (const pv::Province& p : d.provinces) {
            region_of[p.id] = p.kind == pv::ProvinceKind::Sea ? std::string("mari") : pv::region_of(p, with_land_neighbour.contains(p.id));
        }
        for (const pv::Strait& s : d.set.straits) region_of[s.id] = "mari";
    }
    const std::string region = args.get("--region");
    if (!region.empty()) {
        if (std::find(std::begin(pv::kRegions), std::end(pv::kRegions), region) == std::end(pv::kRegions) && region != "antarctica" && region != "mari") {
            return usage("--region must be europe, africa, asia, north_america, central_america, south_america, oceania, islands, antarctica or mari");
        }
        pv::Report filtered;
        for (const pv::Issue& i : report.issues()) {
            const std::string& who = i.province.empty() ? i.other : i.province;
            const auto it = region_of.find(who);
            if (it != region_of.end() && it->second == region) {
                pv::Issue& copy = filtered.add(i.level, i.code, i.set, i.province, i.message);
                copy = i;
            }
        }
        for (const std::string& line : report.lines()) filtered.note(line);
        filtered.note("region " + region + ": findings of the provinces of this region only");
        report = filtered;
    }
    report.sort();
    auto fixed1 = [](double v) {
        char buffer[32];
        std::snprintf(buffer, sizeof buffer, "%.1f", v);
        return std::string(buffer);
    };
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    report.note(incremental ? "validated " + std::to_string(topo.only.size()) + " provinces and their neighbours (" +
                                  std::to_string(result.pairs_checked) + " pairs) in " + fixed1(seconds) + " s"
                            : "validated " + std::to_string(result.provinces) + " land provinces in " + fixed1(seconds) + " s");

    print_and_save(report, args);
    const auto out_dir = ctx.paths.reports_dir() / "provinces";
    // An incremental run never replaces the reports of the full run.
    const std::string stem = incremental ? "validate-incremental" : "validate";
    const std::string md = args.get("--md").empty() ? (out_dir / (stem + ".md")).string() : args.get("--md");
    std::ostringstream text;
    std::vector<std::pair<std::string, std::string>> regions(region_of.begin(), region_of.end());
    report.write_markdown(text, "Validazione delle province (" + ctx.today + ")", regions);
    write_file(md, text.str());
    const std::string json = args.get("--json").empty() ? (out_dir / (stem + ".json")).string() : args.get("--json");
    std::ostringstream json_text;
    report.write_json(json_text);
    write_file(json, json_text.str());
    // Diagnostics layer for the game: one point per located finding.
    nlohmann::ordered_json fc;
    fc["type"] = "FeatureCollection";
    fc["features"] = nlohmann::ordered_json::array();
    for (const pv::Issue& i : report.issues()) {
        nlohmann::ordered_json f;
        f["type"] = "Feature";
        f["properties"] = {{"level", std::string(pv::to_string(i.level))}, {"code", i.code}, {"set", i.set}, {"province", i.province},
                           {"other", i.other}, {"category", std::string(pv::issue_info(i.code).category)}, {"message", i.message}};
        if (i.at) {
            f["geometry"] = {{"type", "Point"}, {"coordinates", {i.at->lon, i.at->lat}}};
        } else {
            f["geometry"] = nullptr;
        }
        fc["features"].push_back(f);
    }
    const std::string diagnostics = args.get("--diagnostics").empty()
                                        ? (out_dir / (incremental ? "diagnostics-incremental.geojson" : "diagnostics.geojson")).string()
                                        : args.get("--diagnostics");
    write_file(diagnostics, fc.dump() + "\n");
    if (!incremental) write_file(out_dir / "adjacency.json", pv::graph_to_json(result.graph));
    std::cout << "reports: " << md << ", " << json << ", " << diagnostics
              << (incremental ? std::string() : ", " + (out_dir / "adjacency.json").string()) << "\n";
    return exit_code(report);
}

// The sea set (generation.method sea_zones) holds navigation.json.
const pv::Dataset* sea_set(const std::vector<pv::Dataset>& sets) {
    for (const pv::Dataset& d : sets) {
        if (d.set.generation_method == "sea_zones") return &d;
    }
    return nullptr;
}

std::optional<pv::NavigationGraph> load_saved_navigation(const std::vector<pv::Dataset>& sets, std::string& error) {
    const pv::Dataset* d = sea_set(sets);
    if (d == nullptr) return std::nullopt;
    std::ifstream in(d->dir / "navigation.json", std::ios::binary);
    if (!in) {
        error = (d->dir / "navigation.json").generic_string() + " not found (run aeternum_provinces navigation --write)";
        return std::nullopt;
    }
    std::ostringstream text;
    text << in.rdbuf();
    return pv::navigation_from_json(text.str(), error);
}

int cmd_navigation(Context& ctx, const Args& args) {
    const std::vector<pv::Dataset> sets = all_sets(ctx);
    const pv::Dataset* sea = sea_set(sets);
    if (sea == nullptr) return usage("no sea set (generation.method sea_zones) in data/world/provinces");
    const auto land = load_land(ctx);
    if (!land) return 1;
    const auto started = std::chrono::steady_clock::now();
    const pv::NavigationGraph graph = pv::build_navigation(sets, &*land);
    const double built = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    pv::Report report;
    std::string error;
    std::optional<pv::NavigationGraph> saved;
    if (args.flag("--verify")) {
        saved = load_saved_navigation(sets, error);
        if (!saved) {
            std::cerr << error << "\n";
            return 1;
        }
    }
    pv::MaritimeCheckOptions options;
    options.land = args.flag("--no-coverage") ? nullptr : &*land;
    options.saved = saved ? &*saved : nullptr;
    (void)pv::check_maritime(sets, graph, options, report);
    report.note("navigation built in " + std::to_string(static_cast<long long>(std::llround(built))) + " s");
    const std::string out = (ctx.paths.reports_dir() / "provinces" / "navigation.json").string();
    write_file(out, pv::navigation_to_json(graph));
    report.note("graph written to " + out);
    if (args.flag("--write")) {
        write_file(sea->dir / "navigation.json", pv::navigation_to_json(graph));
        report.note("saved as " + (sea->dir / "navigation.json").generic_string());
    }
    if (!args.get("--route").empty()) {
        const std::string spec = args.get("--route");
        const auto comma = spec.find(',');
        const auto path = comma == std::string::npos ? std::vector<std::string>{} : graph.route(spec.substr(0, comma), spec.substr(comma + 1));
        std::string line = "route " + spec + ": ";
        for (std::size_t i = 0; i < path.size(); ++i) line += (i ? " > " : "") + path[i];
        report.note(path.empty() ? line + "unreachable" : line);
    }
    report.sort();
    print_and_save(report, args);
    return exit_code(report);
}

int cmd_graph(Context& ctx, const Args& args) {
    const std::vector<pv::Dataset> sets = all_sets(ctx);
    const pv::AdjacencyGraph graph = pv::build_graph(sets, pv::TopologyTolerances{});
    pv::Report report;
    pv::check_graph(graph, sets, report);
    if (!args.get("--check").empty()) {
        std::ifstream in(args.get("--check"), std::ios::binary);
        std::ostringstream text;
        text << in.rdbuf();
        std::string error;
        const auto saved = pv::graph_from_json(text.str(), error);
        if (!saved) {
            std::cerr << args.get("--check") << ": " << error << "\n";
            return 1;
        }
        pv::check_graph(*saved, sets, report);
        pv::compare_graphs(*saved, graph, report, args.get("--check"));
    }
    std::map<std::string, std::size_t> by_type;
    for (const pv::GraphEdge& e : graph.edges) ++by_type[std::string(pv::to_string(e.type))];
    for (const auto& [type, n] : by_type) report.note("edges " + type + ": " + std::to_string(n));
    if (!args.get("--out").empty()) {
        write_file(args.get("--out"), pv::graph_to_json(graph));
        report.note("graph written to " + args.get("--out"));
    }
    report.sort();
    print_and_save(report, args);
    return exit_code(report);
}

int cmd_repair(Context& ctx, const Args& args) {
    pv::Dataset* d = find_set(ctx, args.get("--set"));
    if (d == nullptr || args.get("--by").empty()) return usage("repair needs --set ID --by WHO [--apply]");
    pv::RepairOptions options;
    options.by = args.get("--by");
    options.today = ctx.today;
    options.include_verified = args.flag("--include-verified");
    options.reason = args.get("--reason");
    if (options.include_verified && options.reason.empty()) return usage("--include-verified needs --reason TEXT");
    const pv::RepairResult result = pv::plan_repairs(*d, options);
    std::size_t applied = 0, rejected = 0;
    for (const pv::RepairAction& a : result.actions) {
        std::cout << (a.applied ? "repair   " : "rejected ") << a.province << ": ";
        for (const std::string& o : a.operations) std::cout << o << " ";
        std::cout << "(area " << a.area_before_km2 << " -> " << a.area_after_km2 << " km2)";
        if (!a.rejected.empty()) std::cout << " - " << a.rejected;
        std::cout << "\n";
        (a.applied ? applied : rejected) += 1;
    }
    std::cout << applied << " safe repair(s), " << rejected << " rejected (left for manual review)\n";
    const auto log_path = ctx.paths.reports_dir() / "provinces" / ("repair-" + d->set.id + "-" + ctx.today + ".json");
    if (!args.flag("--apply")) {
        write_file(log_path, pv::repair_log_json(result.actions, ""));
        std::cout << "dry run: nothing written (log " << log_path.generic_string() << "); add --apply to apply the safe repairs\n";
        return rejected > 0 ? 3 : 0;
    }
    if (applied == 0) {
        std::cout << "nothing to apply\n";
        return rejected > 0 ? 3 : 0;
    }
    std::string error;
    const auto backup = aeternum::editor::backup_file(*d, error);
    if (backup.empty()) {
        std::cerr << error << "\n";
        return 1;
    }
    *d = result.dataset;
    if (const std::string e = pv::save_provinces(*d); !e.empty()) {
        std::cerr << e << " (the file on disk is unchanged)\n";
        return 1;
    }
    write_file(log_path, pv::repair_log_json(result.actions, backup.generic_string()));
    // Verify after the repair: the set must not have gained errors.
    pv::Report after;
    pv::check_integrity(*d, after);
    pv::check_revisions(*d, ctx.today, after);
    std::cout << "applied; backup " << backup.generic_string() << " (aeternum_provinces restore --set " << d->set.id
              << " --from <backup> undoes it); log " << log_path.generic_string() << "; after the repair: " << after.count(pv::Level::Error)
              << " errors\n";
    return after.has_errors() ? 1 : 0;
}

int cmd_check_verified(Context& ctx, const Args& args) {
    pv::Report report = ctx.load_report;
    for (const pv::Dataset& d : ctx.datasets) pv::check_revisions(d, ctx.today, report);
    pv::Report filtered;
    for (const pv::Issue& i : report.issues()) {
        if (i.code.rfind("geometry.", 0) == 0 || i.code.rfind("revision.", 0) == 0 || i.code.rfind("schema.", 0) == 0) {
            pv::Issue& copy = filtered.add(i.level, i.code, i.set, i.province, i.message);
            copy.at = i.at;
        }
    }
    std::size_t verified = 0;
    for (const pv::Dataset& d : ctx.datasets) {
        for (const pv::Province& p : d.provinces) verified += p.boundary_status == aeternum::sources::ReviewStatus::Verified;
    }
    filtered.note(std::to_string(verified) + " verified geometries checked against their approved hash");
    print_and_save(filtered, args);
    return filtered.has_errors() ? 1 : 0;
}

int cmd_adjacency(Context& ctx, const Args& args) {
    const auto land = load_land(ctx);
    if (!land) return 1;
    std::map<std::string, std::vector<pv::Adjacency>> adjacency;
    const pv::Report report = validate_all(ctx, &*land, &adjacency);
    for (const auto& [set, list] : adjacency) {
        std::cout << "set " << set << "\n";
        for (const pv::Adjacency& a : list) {
            std::cout << "  " << a.a << " - " << a.b << "  " << pv::to_string(a.type);
            if (a.shared_km > 0) std::cout << "  shared ~" << static_cast<long long>(std::llround(a.shared_km)) << " km";
            if (a.gap_km > 0) std::cout << "  gap " << std::to_string(a.gap_km).substr(0, 5) << " km";
            std::cout << "\n";
        }
    }
    std::size_t adjacency_issues = 0;
    for (const pv::Issue& i : report.issues()) {
        if (i.code.rfind("adjacency.", 0) == 0 || i.code.rfind("links.", 0) == 0) {
            std::cout << pv::to_string(i.level) << "  " << i.code << "  " << i.set << "/" << i.province << ": " << i.message << "\n";
            adjacency_issues += i.level == pv::Level::Error;
        }
    }
    (void)args;
    return adjacency_issues > 0 ? 1 : 0;
}

int cmd_generate(Context& ctx, const Args& args) {
    pv::Dataset* d = find_set(ctx, args.get("--set"));
    if (d == nullptr) return usage("generate needs --set ID");
    const auto land = load_land(ctx);
    if (!land) return 1;
    pv::GenerateOptions options;
    options.today = ctx.today;
    options.note = args.get("--note");
    options.include_manual = args.flag("--include-manual");
    pv::GenerateResult result;
    if (d->set.generation_method == "admin_units") {
        aeternum::geo::IssueLog log;
        const auto units = pv::load_admin_units(ctx.paths, d->set.admin_dataset, log);
        if (!units) {
            for (const auto& issue : log.items()) std::cerr << issue.message << "\n";
            return 1;
        }
        std::set<std::string> excluded, taken;
        for (const std::vector<pv::Dataset>* list : {&ctx.datasets, &ctx.others}) {
            for (const pv::Dataset& other : *list) {
                if (other.set.id == d->set.id) continue;
                for (const pv::Province& p : other.provinces) taken.insert(p.id);
                if (std::find(d->set.exclude_units_of.begin(), d->set.exclude_units_of.end(), other.set.id) != d->set.exclude_units_of.end()) {
                    for (const std::string& c : pv::admin_units_used(other)) excluded.insert(c);
                }
            }
        }
        auto attached_units = *units;
        const pv::IslandAttachment islands = pv::attach_uncovered_land(attached_units, *land, 100.0);
        result = pv::generate_admin_units(*d, attached_units, excluded, taken, options);
        result.report.note("game land not covered by the units: " + std::to_string(islands.pieces) + " pieces; " +
                           std::to_string(islands.attached) + " attached to the nearest unit within 100 km (" +
                           std::to_string(static_cast<long long>(islands.attached_km2)) + " km2), " +
                           std::to_string(islands.left) + " left uncovered (" +
                           std::to_string(static_cast<long long>(islands.left_km2)) + " km2)");
    } else if (d->set.generation_method == "sea_zones") {
        aeternum::geo::IssueLog log;
        const auto features = pv::load_marine_features(ctx.paths, d->set.marine_dataset, log);
        if (!features) {
            for (const auto& issue : log.items()) std::cerr << issue.message << "\n";
            return 1;
        }
        std::set<std::string> taken;
        for (const std::vector<pv::Dataset>* list : {&ctx.datasets, &ctx.others}) {
            for (const pv::Dataset& other : *list) {
                if (other.set.id == d->set.id) continue;
                for (const pv::Province& p : other.provinces) taken.insert(p.id);
            }
        }
        const auto started = std::chrono::steady_clock::now();
        result = pv::generate_sea_zones(*d, *land, *features, taken, options);
        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
        result.report.note("sea zones generated in " + std::to_string(static_cast<long long>(seconds)) + " s");
    } else {
        result = pv::generate_drafts(*d, *land, options);
    }

    result.report.note("ids: " + std::to_string(result.created.size()) + " created, " + std::to_string(result.updated.size()) + " updated, " +
                       std::to_string(result.unchanged.size()) + " unchanged, " + std::to_string(result.preserved.size()) + " preserved, " +
                       std::to_string(result.retired.size()) + " retired");
    // Validate what would be written, with the same rules as CI.
    if (result.dataset.set.extent_mode == pv::ExtentMode::Provinces) result.dataset.set.extent = pv::union_of_provinces(result.dataset);
    Context check = ctx;
    for (pv::Dataset& other : check.datasets) {
        if (other.set.id == result.dataset.set.id) other = result.dataset;
    }
    {
        std::vector<pv::Dataset> all = check.datasets;
        all.insert(all.end(), check.others.begin(), check.others.end());
        pv::resolve_extents(all, check.load_report);
        for (pv::Dataset& d2 : check.datasets) {
            for (const pv::Dataset& r2 : all) {
                if (r2.set.id == d2.set.id) d2.set.extent = r2.set.extent;
            }
        }
    }
    pv::Report report = result.report;
    report.append(validate_all(check, &*land, nullptr));

    const std::filesystem::path report_path =
        ctx.paths.reports_dir() / "provinces" / (d->set.id + "-generate-" + ctx.today + ".txt");
    std::ostringstream text;
    text << "AETERNUM draft generation, set " << d->set.id << ", " << ctx.today << (args.flag("--dry-run") ? " (dry run)" : "")
         << "\n\n";
    report.write_text(text);
    write_file(report_path, text.str());
    report.write_text(std::cout);
    std::cout << "generation report: " << report_path.generic_string() << "\n";
    if (args.flag("--dry-run")) {
        std::cout << "dry run: nothing written\n";
        return 0;
    }
    *d = result.dataset;
    if (const std::string error = pv::save_provinces(*d); !error.empty()) {
        std::cerr << error << "\n";
        return 1;
    }
    if (d->set.generation_method == "admin_units" && d->set.assign.empty()) {
        // The regions of a rules-based set (modern countries) are written by generate.
        std::ifstream in(d->set_file(), std::ios::binary);
        nlohmann::ordered_json root = nlohmann::ordered_json::parse(in);
        in.close();
        nlohmann::ordered_json regions = nlohmann::ordered_json::array();
        for (const pv::Region& r : d->set.regions) regions.push_back({{"id", r.id}, {"name", r.name}});
        root["regions"] = regions;
        write_file(d->set_file(), root.dump(1, '\t') + "\n");
        std::cout << "wrote " << d->set.regions.size() << " regions (modern countries) into " << d->set_file().generic_string() << "\n";
    }
    std::cout << "wrote " << d->provinces_file().generic_string() << "\n";
    return 0;
}

int cmd_record_edits(Context& ctx, const Args& args) {
    pv::Dataset* d = find_set(ctx, args.get("--set"));
    if (d == nullptr) return usage("record-edits needs --set ID");
    std::vector<pv::EditRecord> edited;
    if (const std::string error = pv::record_edits(*d, args.get("--by"), args.get("--note"), ctx.today, edited); !error.empty()) {
        std::cerr << error << "\n";
        return 1;
    }
    if (edited.empty()) {
        std::cout << "no unrecorded edits in set " << d->set.id << "\n";
        return 0;
    }
    if (const std::string error = pv::save_provinces(*d); !error.empty()) {
        std::cerr << error << "\n";
        return 1;
    }
    // Neighbours to look at again after the change.
    const auto land = load_land(ctx);
    pv::CheckOptions options;
    options.land = land ? &*land : nullptr;
    const auto adjacency = pv::compute_adjacency(*d, options.tolerances, options.land);
    for (const pv::EditRecord& e : edited) {
        std::cout << "recorded edit of " << e.id << ": status " << e.previous_status << " -> " << e.new_status << ", area "
                  << static_cast<long long>(e.area_before_km2) << " -> " << static_cast<long long>(e.area_after_km2) << " km2\n";
        for (const std::string& n : pv::affected_neighbours(adjacency, e.id)) std::cout << "  check neighbour: " << n << "\n";
    }
    std::cout << "run 'aeternum_provinces validate --set " << d->set.id << "' next\n";
    return 0;
}

int cmd_review(Context& ctx, const Args& args) {
    pv::Dataset* d = find_set(ctx, args.get("--set"));
    if (d == nullptr) return usage("review needs --set ID");
    const auto to = aeternum::sources::parse_review_status(args.get("--to"));
    if (!to) return usage("--to must be draft, in_review, verified, needs_revision or rejected");
    const auto land = load_land(ctx);
    if (!land) return 1;
    const pv::Report validation = validate_all(ctx, &*land, nullptr);
    if (const std::string error = pv::apply_review(*d, args.get("--province"), *to, args.get("--by"), args.get("--note"),
                                                   ctx.today, validation);
        !error.empty()) {
        std::cerr << error << "\n";
        return 1;
    }
    if (const std::string error = pv::save_provinces(*d); !error.empty()) {
        std::cerr << error << "\n";
        return 1;
    }
    std::cout << args.get("--province") << " is now " << args.get("--to") << "\n";
    return 0;
}

int cmd_extract(Context& ctx, const Args& args) {
    pv::Dataset* d = find_set(ctx, args.get("--set"));
    if (d == nullptr || args.get("--out").empty()) return usage("extract needs --set ID --province ID --out FILE");
    const pv::Province* p = d->find(args.get("--province"));
    if (p == nullptr) return usage("no such province");
    write_file(args.get("--out"), pv::provinces_to_geojson(d->set.id, {*p}));
    std::cout << "wrote " << args.get("--out") << " (edit it, then use 'replace')\n";
    return 0;
}

int cmd_replace(Context& ctx, const Args& args) {
    pv::Dataset* d = find_set(ctx, args.get("--set"));
    if (d == nullptr) return usage("replace needs --set ID --province ID --from FILE");
    const auto geometry = read_geometry_file(args.get("--from"));
    if (!geometry) return 1;
    if (const std::string error = pv::replace_geometry(*d, args.get("--province"), *geometry); !error.empty()) {
        std::cerr << error << "\n";
        return 1;
    }
    if (const std::string error = pv::save_provinces(*d); !error.empty()) {
        std::cerr << error << "\n";
        return 1;
    }
    std::cout << "geometry of " << args.get("--province") << " replaced; now run record-edits with --by and --note\n";
    return 0;
}

int save_or_fail(const pv::Dataset& d) {
    if (const std::string error = pv::save_provinces(d); !error.empty()) {
        std::cerr << error << "\n";
        return 1;
    }
    std::cout << "saved " << d.provinces_file().generic_string() << "\n";
    return 0;
}

int cmd_show(Context& ctx, const Args& args) {
    pv::Dataset* d = find_set(ctx, args.get("--set"));
    if (d == nullptr) return usage("show needs --set ID --province ID");
    const std::string id = args.get("--province");
    const pv::Province* p = d->find(id);
    if (p == nullptr) {
        if (const pv::RetiredProvince* r = d->find_retired(id)) {
            std::cout << id << " (retired " << r->at << " by " << r->by << ", " << pv::to_string(r->reason) << ")\n"
                      << "  last name: " << r->name << "\n  note: " << r->note << "\n  successors:";
            for (const std::string& s : r->successors) std::cout << " " << s;
            std::cout << "\n";
            return 0;
        }
        return usage("no province '" + id + "' in set '" + d->set.id + "'");
    }
    aeternum::geo::IssueLog log;
    const auto registry = aeternum::sources::load_registry(ctx.paths.registry(), log);
    if (!registry) {
        std::cerr << "cannot load data/sources/registry.json\n";
        return 1;
    }
    const auto file = aeternum::sources::load_provenance(
        ctx.paths.root / "data/provenance/province_sets" / (d->set.id + ".json"), log);
    const pv::ProvinceProvenance view = pv::provenance_of(*p, *registry, file ? &*file : nullptr);
    std::cout << p->id << "  \"" << p->name << "\"  kind " << pv::to_string(p->kind) << ", set " << d->set.id << ", region "
              << (p->region_id.empty() ? "-" : p->region_id) << ", continent " << p->continent_id << "\n";
    for (const pv::NameVariant& n : p->names) std::cout << "  name [" << n.lang << "] " << n.name << "\n";
    std::cout << "  boundary " << aeternum::sources::to_string(p->boundary_status) << ", method "
              << pv::to_string(p->generation_method) << ", geometry " << pv::to_string(p->geometry_source) << "\n"
              << "  created " << p->revision.created_at << ", modified " << p->revision.modified_at << ", "
              << p->revision.history.size() << " history events, hash " << p->revision.geometry_hash.substr(0, 19) << "...\n";
    if (!p->predecessors.empty()) {
        std::cout << "  predecessors:";
        for (const std::string& s : p->predecessors) std::cout << " " << s;
        std::cout << "\n";
    }
    std::cout << "geometry sources (from the registry):\n";
    for (const pv::GeometrySourceUse& g : view.geometry) {
        std::cout << "  " << g.citation.source;
        if (g.source == nullptr) {
            std::cout << "  NOT IN REGISTRY\n";
            continue;
        }
        std::cout << " " << (g.citation.dataset_version.empty() ? g.source->dataset_version : g.citation.dataset_version)
                  << "  licence " << aeternum::sources::to_string(g.source->license.status) << " (" << g.source->license.name
                  << "), source review " << aeternum::sources::to_string(g.source->review.status) << ", usage "
                  << aeternum::sources::to_string(g.source->usage) << "\n    " << g.citation.citation << "\n";
    }
    std::cout << "attribute provenance (" << (file ? "data/provenance/province_sets/" + d->set.id + ".json" : "no file") << "):\n";
    for (const pv::AttributeSource& a : view.attributes) {
        std::cout << "  " << a.field << ": " << pv::to_string(a.state);
        if (a.claim != nullptr) {
            std::cout << " (" << aeternum::sources::to_string(a.claim->kind) << ", claim review "
                      << aeternum::sources::to_string(a.claim->review.status) << ")";
        }
        std::cout << "\n";
    }
    std::cout << "historically verified: " << (view.historically_verified ? "yes" : "no") << "\n";
    for (const std::string& u : view.uncertainties) std::cout << "  - " << u << "\n";
    return 0;
}

int cmd_rename(Context& ctx, const Args& args) {
    pv::Dataset* d = find_set(ctx, args.get("--set"));
    if (d == nullptr) return usage("rename needs --set ID --province ID --name NAME --by WHO");
    if (const std::string error =
            pv::rename_province(*d, args.get("--province"), args.get("--name"), args.get("--by"), args.get("--note"), ctx.today);
        !error.empty()) {
        std::cerr << error << "\n";
        return 1;
    }
    std::cout << args.get("--province") << " renamed; the id is unchanged. Update the provenance claim for 'name'.\n";
    return save_or_fail(*d);
}

int cmd_retire(Context& ctx, const Args& args) {
    pv::Dataset* d = find_set(ctx, args.get("--set"));
    if (d == nullptr) return usage("retire needs --set ID --province ID --reason R --by WHO --note TEXT");
    const auto reason = pv::parse_retire_reason(args.get("--reason"));
    if (!reason) return usage("--reason must be split, merge, replace or retire");
    std::vector<std::string> successors;
    std::stringstream list(args.get("--successors"));
    for (std::string item; std::getline(list, item, ',');) {
        if (!item.empty()) successors.push_back(item);
    }
    if (const std::string error = pv::retire_province(*d, args.get("--province"), *reason, successors, args.get("--by"),
                                                      args.get("--note"), ctx.today);
        !error.empty()) {
        std::cerr << error << "\n";
        return 1;
    }
    std::cout << args.get("--province") << " retired (" << args.get("--reason") << "); the id can never be reused\n";
    return save_or_fail(*d);
}

int cmd_migrate(Context& ctx, const Args& args) {
    if (args.get("--by").empty()) return usage("migrate needs --by WHO");
    int status = 0;
    for (pv::Dataset& d : ctx.datasets) {
        const std::string from = d.file_schema;
        if (from == pv::kProvincesSchema) {
            std::cout << d.set.id << ": already " << pv::kProvincesSchema << "\n";
            continue;
        }
        if (const std::string error = pv::migrate_provinces_file(d, args.get("--by"), ctx.today); !error.empty()) {
            std::cerr << d.set.id << ": " << error << "\n";
            status = 1;
            continue;
        }
        std::cout << d.set.id << ": " << from << " -> " << pv::kProvincesSchema << ", " << d.provinces.size()
                  << " provinces, backup " << d.provinces_file().generic_string() << "." << [&] {
                         std::string s = from;
                         std::replace(s.begin(), s.end(), '/', '-');
                         return s;
                     }() << ".bak\n";
    }
    return status;
}

int cmd_coverage_report(Context& ctx, const Args& args) {
    const auto land = load_land(ctx);
    if (!land) return 1;
    std::vector<const pv::Dataset*> sets;
    for (const pv::Dataset& d : ctx.datasets) sets.push_back(&d);
    for (const pv::Dataset& d : ctx.others) sets.push_back(&d);

    struct Row {
        std::size_t provinces = 0;
        double km2 = 0, uncovered_km2 = 0;
        std::size_t uncovered_pieces = 0;
    };
    std::map<std::string, Row> by_continent, by_region;
    std::map<std::string, std::size_t> by_status, by_source, invalid_by_set;
    std::size_t total = 0, invalid = 0, historical = 0;
    geo::MultiPolygon all;
    std::map<std::string, std::string> region_name;
    for (const pv::Dataset* d : sets) {
        for (const pv::Region& r : d->set.regions) region_name[d->set.id + "/" + r.id] = r.name;
        pv::Report integrity;
        pv::check_integrity(*d, integrity);
        std::set<std::string> broken;
        for (const pv::Issue& i : integrity.issues()) {
            if (i.level == pv::Level::Error && i.code.rfind("geometry.", 0) == 0) broken.insert(i.province);
        }
        invalid += broken.size();
        invalid_by_set[d->set.id] = broken.size();
        for (const pv::Province& p : d->provinces) {
            const double km2 = geo::area_km2(p.geometry);
            ++total;
            Row& c = by_continent[p.continent_id.empty() ? "?" : p.continent_id];
            ++c.provinces;
            c.km2 += km2;
            Row& r = by_region[d->set.id + "/" + p.region_id];
            ++r.provinces;
            r.km2 += km2;
            ++by_status[std::string(aeternum::sources::to_string(p.boundary_status))];
            ++by_source[std::string(pv::to_string(p.geometry_source))];
            historical += p.geometry_source == pv::GeometrySource::HistoricalReconstruction ? 1u : 0u;
            for (geo::Polygon polygon : p.geometry) {
                geo::normalize_orientation(polygon);
                all.push_back(std::move(polygon));
            }
        }
    }
    const geo::MultiPolygon covered = geo::clip_union(all);
    geo::MultiPolygon land_n = *land;
    for (geo::Polygon& p : land_n) geo::normalize_orientation(p);
    const geo::MultiPolygon world_land = geo::clip_union(land_n);
    const double land_km2 = geo::area_km2(world_land);
    const double covered_land_km2 = geo::area_km2(geo::clip_intersection(covered, world_land));
    const double over_water_km2 = geo::area_km2(covered) - covered_land_km2;
    // Uncovered land, attributed to the continent of the nearest country.
    aeternum::geo::IssueLog log;
    const auto manifest = aeternum::geodata::load_manifest(ctx.paths.manifest(), log);
    std::vector<std::pair<geo::MultiPolygon, std::string>> countries;
    if (manifest) {
        if (const auto c = aeternum::geodata::load_dataset(ctx.paths, *manifest, "countries_50m", {"CONTINENT"}, log)) {
            for (const auto& f : c->features) countries.push_back({aeternum::geodata::clean_polygons(f, "countries", log), f.property("CONTINENT")});
        }
    }
    struct Piece {
        double km2;
        geo::LonLat at;
        std::string continent;
    };
    std::vector<Piece> pieces;
    for (const geo::Polygon& piece : geo::clip_difference(world_land, covered)) {
        const double km2 = geo::polygon_area_km2(piece);
        if (km2 < 0.05) continue;
        const geo::LonLat at = geo::interior_point(piece);
        std::string continent = "isole oceaniche";
        double best = 1e9;
        for (const auto& [shape, name] : countries) {
            const geo::Bounds b = geo::bounds_of(shape);
            const double dx = std::max({0.0, b.min_lon - at.lon, at.lon - b.max_lon});
            const double dy = std::max({0.0, b.min_lat - at.lat, at.lat - b.max_lat});
            const double gap = std::hypot(dx, dy);
            if (gap < best && gap < 2.0) {
                best = gap;
                continent = name;
            }
        }
        pieces.push_back({km2, at, continent});
    }
    std::sort(pieces.begin(), pieces.end(), [](const Piece& a, const Piece& b) { return a.km2 > b.km2; });
    std::map<std::string, std::pair<std::size_t, double>> gaps_by_continent;
    double uncovered_km2 = 0;
    for (const Piece& p : pieces) {
        gaps_by_continent[p.continent].first += 1;
        gaps_by_continent[p.continent].second += p.km2;
        uncovered_km2 += p.km2;
    }
    // Sources of the geometries, from the registry.
    const auto registry = aeternum::sources::load_registry(ctx.paths.registry(), log);
    std::map<std::string, std::size_t> refs;
    for (const pv::Dataset* d : sets) {
        for (const pv::Province& p : d->provinces) {
            for (const auto& c : p.source_refs) ++refs[c.source];
        }
    }

    std::ostringstream md;
    auto fmt = [](double v) { return std::to_string(static_cast<long long>(std::llround(v))); };
    auto pct = [](double a, double b) {
        char s[32];
        std::snprintf(s, sizeof s, "%.4f%%", b > 0 ? 100.0 * a / b : 0.0);
        return std::string(s);
    };
    md << "# Copertura provinciale del mondo\n\n"
       << "Generato da aeternum_provinces coverage-report il " << ctx.today << ". Terra di riferimento: Natural Earth 5.1.2 "
       << "1:10m (land + minor islands). Il mare non e' conteggiato come terra mancante; le zone marittime non esistono ancora.\n\n"
       << "## Totale\n\n"
       << "| Voce | Valore |\n|---|---|\n"
       << "| Province | " << total << " (" << sets.size() << " set) |\n"
       << "| Geometrie valide / non valide (controlli di integrita') | " << total - invalid << " / " << invalid << " |\n"
       << "| Terra del mondo | " << fmt(land_km2) << " km2 |\n"
       << "| Terra coperta da province | " << fmt(covered_land_km2) << " km2 (" << pct(covered_land_km2, land_km2) << ") |\n"
       << "| Terra senza provincia | " << fmt(uncovered_km2) << " km2 in " << pieces.size() << " pezzi |\n"
       << "| Superficie di province sull'acqua (coste diverse tra le fonti) | " << fmt(over_water_km2) << " km2 |\n"
       << "| Ricostruzioni storiche (historical_reconstruction) | " << historical << " |\n\n";
    md << "## Stato dei confini\n\n| Stato | Province |\n|---|---|\n";
    for (const auto& [s, n] : by_status) md << "| " << s << " | " << n << " |\n";
    md << "\n## Tipo di geometria\n\n| geometry_source | Province |\n|---|---|\n";
    for (const auto& [s, n] : by_source) md << "| " << s << " | " << n << " |\n";
    md << "\n## Per continente\n\n| Continente | Province | Superficie km2 | Terra mancante (pezzi / km2) |\n|---|---|---|---|\n";
    for (const auto& [c, r] : by_continent) md << "| " << c << " | " << r.provinces << " | " << fmt(r.km2) << " | |\n";
    for (const auto& [c, g] : gaps_by_continent) md << "| mancante: " << c << " | | | " << g.first << " / " << fmt(g.second) << " |\n";
    md << "\n## Terre senza provincia (le 30 piu' grandi)\n\n| km2 | Punto | Vicino a |\n|---|---|---|\n";
    for (std::size_t i = 0; i < pieces.size() && i < 30; ++i) {
        char at[64];
        std::snprintf(at, sizeof at, "%.3f, %.3f", pieces[i].at.lon, pieces[i].at.lat);
        char km[32];
        std::snprintf(km, sizeof km, "%.2f", pieces[i].km2);
        md << "| " << km << " | " << at << " | " << pieces[i].continent << " |\n";
    }
    md << "\n## Fonti delle geometrie\n\n| Fonte | Riferimenti | Licenza | Revisione della fonte |\n|---|---|---|---|\n";
    for (const auto& [s, n] : refs) {
        const aeternum::sources::Source* src = registry ? registry->find(s) : nullptr;
        md << "| " << s << " | " << n << " | " << (src ? src->license.name + " (" + std::string(aeternum::sources::to_string(src->license.status)) + ")" : "non nel registro")
           << " | " << (src ? std::string(aeternum::sources::to_string(src->review.status)) : "-") << " |\n";
    }
    md << "\n## Per set e regione\n\n| Set / regione | Province | Superficie km2 |\n|---|---|---|\n";
    for (const auto& [key, r] : by_region) {
        const auto it = region_name.find(key);
        md << "| " << key << (it != region_name.end() ? " (" + it->second + ")" : "") << " | " << r.provinces << " | " << fmt(r.km2) << " |\n";
    }
    md << "\n## Limiti\n\n"
       << "- Proiezione equirettangolare: le aree sono calcolate sulla sfera, la mappa deforma le alte latitudini (Groenlandia, Antartide).\n"
       << "- Le province del set mondo sono unita' amministrative moderne o loro gruppi: confini moderni, non del 1444.\n"
       << "- Nessuna regione e' ricostruita storicamente; nessun confine e' approvato da una persona.\n"
       << "- Le terre mancanti sono isolotti a piu' di 100 km dall'unita' piu' vicina o schegge tra coste di fonti diverse.\n";
    const std::string out = args.get("--out").empty() ? (ctx.paths.reports_dir() / "provinces" / "world_coverage.md").string() : args.get("--out");
    write_file(out, md.str());
    std::cout << "provinces " << total << ", land covered " << pct(covered_land_km2, land_km2) << ", uncovered " << fmt(uncovered_km2)
              << " km2 in " << pieces.size() << " pieces; report " << out << "\n";
    return 0;
}

int cmd_backups(Context& ctx, const Args& args) {
    pv::Dataset* d = find_set(ctx, args.get("--set"));
    if (d == nullptr) return usage("backups needs --set ID");
    const auto list = aeternum::editor::list_backups(*d);
    if (list.empty()) std::cout << "no backups in " << (d->dir / "backups").generic_string() << "\n";
    for (const auto& path : list) {
        std::error_code ec;
        std::cout << path.generic_string() << "  " << std::filesystem::file_size(path, ec) << " bytes\n";
    }
    std::cout << "(older versions are also in git: git log -- " << d->provinces_file().generic_string() << ")\n";
    return 0;
}

int cmd_restore(Context& ctx, const Args& args) {
    pv::Dataset* d = find_set(ctx, args.get("--set"));
    if (d == nullptr || args.get("--from").empty()) return usage("restore needs --set ID --from FILE");
    std::string error;
    if (!aeternum::editor::restore_backup(*d, args.get("--from"), error)) {
        std::cerr << error << "\n";
        return 1;
    }
    std::cout << "restored " << args.get("--from") << " into " << d->provinces_file().generic_string()
              << " (the replaced file was backed up first); run validate and aeternum_import\n";
    return 0;
}

int cmd_compare_reference(Context& ctx, const Args& args) {
    pv::Dataset* d = find_set(ctx, args.get("--set"));
    if (d == nullptr || args.get("--reference").empty()) return usage("compare-reference needs --set ID --reference FILE");
    std::string error;
    const auto layer = aeternum::editor::load_reference(args.get("--reference"), error);
    if (!layer) {
        std::cerr << error << "\n";
        return 1;
    }
    // For every province: the modern unit it overlaps most, how much of the
    // province lies in it and the intersection over union. A low value means
    // the province ignores the administrative geography (not that it is wrong
    // for 1444: modern units are a geographic reference only).
    std::cout << "province  geometry_source  best modern unit  share of province  IoU\n";
    double sum_iou = 0;
    for (const pv::Province& p : d->provinces) {
        const double area = geo::area_km2(p.geometry);
        const geo::Bounds b = geo::bounds_of(p.geometry);
        const aeternum::editor::ReferenceFeature* best = nullptr;
        double best_overlap = 0, best_iou = 0;
        for (const auto& f : layer->features) {
            if (!f.bounds.intersects(b)) continue;
            const double overlap = geo::area_km2(geo::clip_intersection(p.geometry, f.geometry));
            if (overlap > best_overlap) {
                best_overlap = overlap;
                best = &f;
                best_iou = overlap / (area + geo::area_km2(f.geometry) - overlap);
            }
        }
        sum_iou += best_iou;
        char line[256];
        std::snprintf(line, sizeof line, "%-22s %-18s %-34s %5.1f%%  %.2f", p.id.c_str(),
                      std::string(pv::to_string(p.geometry_source)).c_str(),
                      best ? (best->name + " [" + best->id + "]").substr(0, 34).c_str() : "-", area > 0 ? 100 * best_overlap / area : 0.0,
                      best_iou);
        std::cout << line << "\n";
    }
    if (!d->provinces.empty()) std::cout << "mean IoU " << sum_iou / static_cast<double>(d->provinces.size()) << "\n";
    return 0;
}

int cmd_import_reference(Context& ctx, const Args& args) {
    const std::string shp = args.get("--shp");
    const std::string out = args.get("--out");
    if (shp.empty() || out.empty() || args.get("--source").empty()) {
        return usage("import-reference needs --shp FILE --out FILE --source REGISTRY_ID [--version TEXT --id-field F --name-field F]");
    }
    aeternum::geo::IssueLog log;
    const auto registry = aeternum::sources::load_registry(ctx.paths.registry(), log);
    const aeternum::sources::Source* source = registry ? registry->find(args.get("--source")) : nullptr;
    if (source == nullptr) {
        std::cerr << "source '" << args.get("--source") << "' is not in data/sources/registry.json: register it first\n";
        return 1;
    }
    if (source->usage == aeternum::sources::Usage::Excluded ||
        source->license.status == aeternum::sources::LicenseStatus::VerifiedIncompatible) {
        std::cerr << "source '" << source->id << "' is excluded or has an incompatible licence\n";
        return 1;
    }
    std::string error;
    const auto file = aeternum::geodata::read_shapefile(shp, error);
    if (!file) {
        std::cerr << error << "\n";
        return 1;
    }
    aeternum::geodata::ReferenceInfo info;
    info.source = source->id;
    info.dataset_version = args.get("--version").empty() ? source->dataset_version : args.get("--version");
    std::error_code ec;
    const auto relative = std::filesystem::relative(std::filesystem::absolute(shp), ctx.paths.root, ec);
    info.original = ec ? shp : relative.generic_string();
    info.generated_at = ctx.today;
    info.id_field = args.get("--id-field");
    info.name_field = args.get("--name-field");
    for (const std::string& f : {info.id_field, info.name_field}) {
        if (!f.empty() && std::find(file->field_names.begin(), file->field_names.end(), f) == file->field_names.end()) {
            std::cerr << "field '" << f << "' is not in the DBF\n";
            return 1;
        }
    }
    std::size_t parts = 0, vertices = 0;
    for (const auto& r : file->records) {
        parts += r.polygons.size();
        for (const auto& p : r.polygons) {
            vertices += p.outer.size();
            for (const auto& h : p.holes) vertices += h.size();
        }
    }
    write_file(out, aeternum::geodata::reference_geojson(*file, info));
    std::cout << "read " << shp << " (" << file->crs_name << "): " << file->records.size() << " features, " << parts
              << " polygons, " << vertices << " vertices, " << file->null_shapes << " empty\n"
              << "wrote " << out << " (WGS84 lon/lat; original unchanged; licence " << source->license.name << ", "
              << aeternum::sources::to_string(source->license.status) << ")\n";
    if (source->license.attribution_required != aeternum::sources::Tri::No) {
        std::cout << "attribution: " << source->license.attribution_text << "\n";
    }
    return 0;
}

int cmd_diff(Context& ctx, const Args& args) {
    pv::Report report;
    auto read = [&](const std::string& path) -> std::optional<std::vector<pv::Province>> {
        std::ifstream in(path, std::ios::binary);
        if (!in) return std::nullopt;
        std::ostringstream buffer;
        buffer << in.rdbuf();
        const std::string text = buffer.str();
        std::string set = args.get("--set");
        if (set.empty()) {
            try {
                set = nlohmann::json::parse(text).value("set", "");
            } catch (const std::exception&) {
            }
        }
        return pv::parse_provinces(text, path, set, report);
    };
    const auto before = read(args.get("--old"));
    const auto after = read(args.get("--new"));
    if (!before || !after) return usage("diff needs readable --old and --new files");
    std::map<std::string, const pv::Province*> old_by_id;
    for (const pv::Province& p : *before) old_by_id[p.id] = &p;
    std::size_t changes = 0;
    for (const pv::Province& p : *after) {
        const auto it = old_by_id.find(p.id);
        if (it == old_by_id.end()) {
            std::cout << "added    " << p.id << "\n";
            ++changes;
            continue;
        }
        const pv::Province& o = *it->second;
        const bool geometry = pv::geometry_hash(o.geometry) != pv::geometry_hash(p.geometry);
        const bool status = o.boundary_status != p.boundary_status;
        if (geometry || status || o.name != p.name) {
            std::cout << "changed  " << p.id;
            if (geometry) {
                const double a = geo::area_km2(o.geometry), b = geo::area_km2(p.geometry);
                std::cout << "  geometry (area " << static_cast<long long>(a) << " -> " << static_cast<long long>(b) << " km2)";
            }
            if (status) std::cout << "  status " << aeternum::sources::to_string(o.boundary_status) << " -> " << aeternum::sources::to_string(p.boundary_status);
            if (o.name != p.name) std::cout << "  name '" << o.name << "' -> '" << p.name << "'";
            std::cout << "\n";
            ++changes;
        }
        old_by_id.erase(it);
    }
    for (const auto& [id, p] : old_by_id) {
        std::cout << "removed  " << id << "\n";
        ++changes;
    }
    std::cout << changes << " change(s)\n";
    (void)ctx;
    return 0;
}

int cmd_export_reference(Context& ctx, const Args& args) {
    pv::Dataset* d = find_set(ctx, args.get("--set"));
    if (d == nullptr || args.get("--out").empty()) return usage("export-reference needs --set ID --out DIR");
    const auto land = load_land(ctx);
    if (!land) return 1;
    const std::filesystem::path out = args.get("--out");
    auto polygons_to_geojson = [](const geo::MultiPolygon& m, const std::string& name) {
        nlohmann::ordered_json fc;
        fc["type"] = "FeatureCollection";
        fc["name"] = name;
        fc["features"] = nlohmann::ordered_json::array();
        for (geo::Polygon p : m) {
            geo::normalize_orientation(p);
            nlohmann::ordered_json rings = nlohmann::ordered_json::array();
            auto ring_json = [](const geo::Ring& r) {
                nlohmann::ordered_json a = nlohmann::ordered_json::array();
                for (std::size_t i = 0; i <= r.size(); ++i) a.push_back({r[i % r.size()].lon, r[i % r.size()].lat});
                return a;
            };
            rings.push_back(ring_json(p.outer));
            for (const geo::Ring& h : p.holes) rings.push_back(ring_json(h));
            fc["features"].push_back({{"type", "Feature"}, {"properties", nlohmann::ordered_json::object()},
                                      {"geometry", {{"type", "Polygon"}, {"coordinates", rings}}}});
        }
        return fc.dump();
    };
    write_file(out / "land_10m.geojson", polygons_to_geojson(pv::land_in_extent(*land, d->set.extent), "Natural Earth 1:10m land inside the extent (reference)"));
    write_file(out / "extent.geojson", polygons_to_geojson(d->set.extent, d->set.id + " extent"));
    nlohmann::ordered_json seeds;
    seeds["type"] = "FeatureCollection";
    seeds["features"] = nlohmann::ordered_json::array();
    for (const pv::Seed& s : d->set.seeds) {
        seeds["features"].push_back({{"type", "Feature"}, {"properties", {{"id", s.id}, {"seed_source", s.seed_source}}},
                                     {"geometry", {{"type", "Point"}, {"coordinates", {s.seed.lon, s.seed.lat}}}}});
    }
    write_file(out / "seeds.geojson", seeds.dump());
    std::cout << "reference layers written to " << out.generic_string()
              << " (land_10m, extent, seeds). Open them in QGIS together with " << d->provinces_file().generic_string() << "\n";
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    std::vector<std::string> raw(argv + 1, argv + argc);
    if (raw.empty() || raw[0] == "--help" || raw[0] == "-h") return usage();
    Args args;
    args.command = raw[0];
    for (std::size_t i = 1; i < raw.size(); ++i) {
        const std::string& a = raw[i];
        static const std::vector<std::string> kFlags{"--github", "--no-land", "--dry-run", "--include-manual", "--no-map", "--apply",
                                                      "--include-verified", "--write", "--verify", "--no-coverage"};
        if (std::find(kFlags.begin(), kFlags.end(), a) != kFlags.end()) {
            args.flags.push_back(a);
        } else if (a.rfind("--", 0) == 0 && i + 1 < raw.size()) {
            args.values[a] = raw[++i];
        } else {
            return usage("unexpected argument: " + a);
        }
    }

    Context ctx;
    ctx.paths.root = args.get("--root").empty() ? aeternum::geodata::find_root(std::filesystem::current_path())
                                                : std::filesystem::path(args.get("--root"));
    if (ctx.paths.root.empty()) return usage("cannot find the repository root; pass --root");
    ctx.today = args.get("--today").empty() ? today_utc() : args.get("--today");
    if (!load(ctx, args.get("--set"))) return 1;

    if (args.command == "validate") return cmd_validate(ctx, args);
    if (args.command == "check-verified") return cmd_check_verified(ctx, args);
    if (args.command == "adjacency") return cmd_adjacency(ctx, args);
    if (args.command == "generate") return cmd_generate(ctx, args);
    if (args.command == "record-edits") return cmd_record_edits(ctx, args);
    if (args.command == "review") return cmd_review(ctx, args);
    if (args.command == "extract") return cmd_extract(ctx, args);
    if (args.command == "replace") return cmd_replace(ctx, args);
    if (args.command == "diff") return cmd_diff(ctx, args);
    if (args.command == "export-reference") return cmd_export_reference(ctx, args);
    if (args.command == "show") return cmd_show(ctx, args);
    if (args.command == "rename") return cmd_rename(ctx, args);
    if (args.command == "retire") return cmd_retire(ctx, args);
    if (args.command == "migrate") return cmd_migrate(ctx, args);
    if (args.command == "import-reference") return cmd_import_reference(ctx, args);
    if (args.command == "backups") return cmd_backups(ctx, args);
    if (args.command == "coverage-report") return cmd_coverage_report(ctx, args);
    if (args.command == "graph") return cmd_graph(ctx, args);
    if (args.command == "navigation") return cmd_navigation(ctx, args);
    if (args.command == "repair") return cmd_repair(ctx, args);
    if (args.command == "restore") return cmd_restore(ctx, args);
    if (args.command == "compare-reference") return cmd_compare_reference(ctx, args);
    return usage("unknown command '" + args.command + "'");
}

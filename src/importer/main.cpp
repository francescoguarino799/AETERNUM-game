// aeternum_import: builds data/geo/build/world.aegeo from the raw datasets.
//
//   aeternum_import [--root DIR] [--force]   import (skipped when up to date)
//   aeternum_import --check [--root DIR]      exit 0 if the cache is current
//   aeternum_import places NAME [--root DIR]  look up Natural Earth places
//   aeternum_import terrain [--root DIR] [--force] [--width N]
//       shaded relief, land colour and ocean bottom images of the physical map
//       from the Natural Earth rasters (docs/cartography.md); exit 4 when the
//       rasters are not downloaded (the map is then drawn without them)
//   aeternum_import environment [--root DIR] [--force]
//       static geography of provinces and links (docs/environment.md):
//       data/geo/build/environment.aeenv, environment_report.txt and the tile
//       plan environment_tiles.txt read by scripts/fetch_environment; exit 4
//       when ETOPO 2022 is not downloaded, exit 5 when it was written but tiles
//       of the plan are still missing (download them and import again)
//   aeternum_import verify-chelsa [--root DIR]
//   aeternum_import climate-model [--root DIR]
//   aeternum_import verify-modera [--root DIR]
//   aeternum_import climate-history [--root DIR]
//       checks the CHELSA download (docs/environment.md) and the results of the
//       import: exit 0 complete, 6 not complete; pins data/geo/chelsa_monthly.lock
//   aeternum_import cog-prefix FILE LEVEL
//       bytes of a Cloud Optimized GeoTIFF that hold its overview LEVEL, from
//       the first bytes of the file (used by scripts/fetch_environment)
//
// Exit codes: 0 success, 1 import or validation errors, 2 usage error,
// 3 cache out of date (--check).

#include <algorithm>
#include <cctype>
#include <fstream>
#include <cstdlib>
#include <chrono>
#include <iostream>
#include <string>
#include <vector>

#include "geo/geojson.hpp"
#include "geodata/raster.hpp"
#include "geodata/geotiff.hpp"
#include "importer/climate_history.hpp"
#include "importer/climate_validation.hpp"
#include "importer/environment.hpp"
#include "importer/pipeline.hpp"
#include "provinces/sha256.hpp"
#include "world/world_map_io.hpp"

namespace {

using aeternum::importer::Paths;

std::filesystem::path find_root(std::filesystem::path start) {
    for (std::filesystem::path dir = std::filesystem::absolute(start); !dir.empty(); dir = dir.parent_path()) {
        if (std::filesystem::exists(dir / "data/geo/sources.json")) return dir;
        if (dir == dir.parent_path()) break;
    }
    return {};
}

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

int places(const Paths& paths, const std::string& query) {
    aeternum::geo::IssueLog log;
    aeternum::geo::GeoJsonOptions options;
    options.keep_properties = {"name", "nameascii", "adm0name", "featurecla"};
    const auto document =
        aeternum::geo::read_geojson_file(paths.raw_dir() / "ne_10m_populated_places_simple.geojson", options, log);
    if (!document) {
        for (const auto& issue : log.items()) std::cerr << issue.message << "\n";
        return 1;
    }
    const std::string needle = lower(query);
    int found = 0;
    for (const auto& feature : document->features) {
        if (feature.points.empty()) continue;
        if (lower(feature.property("nameascii")).find(needle) == std::string::npos &&
            lower(feature.property("name")).find(needle) == std::string::npos) {
            continue;
        }
        const auto p = feature.points.front();
        std::cout << feature.property("name") << " | " << feature.property("adm0name") << " | ["
                  << p.lon << ", " << p.lat << "] | " << feature.property("featurecla") << "\n";
        ++found;
    }
    std::cout << found << " match(es) in ne_10m_populated_places_simple\n";
    return 0;
}

int terrain(const Paths& paths, bool force, int width) {
    namespace gd = aeternum::geodata;
    const gd::TerrainSources src = gd::default_terrain_sources(paths.raw_dir());
    for (const auto& f : {src.relief, src.land_colour, src.ocean_bottom})
        if (!std::filesystem::exists(f)) {
            std::cout << "terrain: " << f.generic_string() << " not found (scripts/fetch_natural_earth downloads the rasters); the map is drawn without them\n";
            return 4;
        }
    const std::filesystem::path out = gd::terrain_dir(paths.root);
    if (!force && std::filesystem::exists(out / "land.aetimg") && std::filesystem::exists(out / "sea.aetimg")) {
        const auto built = std::min(std::filesystem::last_write_time(out / "land.aetimg"), std::filesystem::last_write_time(out / "sea.aetimg"));
        bool newer = false;
        for (const auto& f : {src.relief, src.land_colour, src.ocean_bottom}) newer = newer || std::filesystem::last_write_time(f) > built;
        if (!newer) {
            std::cout << "terrain is up to date (" << out.generic_string() << "); use --force to rebuild\n";
            return 0;
        }
    }
    const auto start = std::chrono::steady_clock::now();
    const gd::TerrainBuild b = gd::build_terrain(src, out, width);
    if (!b.ok) {
        std::cerr << "terrain: " << b.error << "\n";
        return 1;
    }
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    std::cout << "terrain: " << b.width << "x" << b.height << " images written to " << out.generic_string() << " in " << ms << " ms\n";
    return 0;
}

int environment(const Paths& paths, bool force) {
    namespace im = aeternum::importer;
    std::string error;
    const auto map = aeternum::world::read_world_map(paths.output(), error);
    if (!map) {
        std::cerr << "environment: the world map is needed first (" << error << "); run aeternum_import\n";
        return 1;
    }
    const im::EnvironmentInputs inputs = im::default_environment_inputs(paths.root);
    if (!std::filesystem::exists(inputs.etopo)) {
        std::cout << "environment: " << inputs.etopo.generic_string() << " not found (scripts/fetch_environment downloads it)\n";
        return 4;
    }
    im::EnvironmentOptions options;
    options.progress = true;
    const std::filesystem::path output = im::environment_output(paths.root);
    options.physical_width = 4096;
    options.relief_width = 8192;
    if (!force && std::filesystem::exists(output)) {
        std::cout << "environment: hashing the inputs\n";
        const im::EnvironmentIdentity id = im::identify_environment(*map, inputs, options);
        const im::EnvironmentIdentity climate_id = im::identify_climate(id, inputs, options.climate_grid);
        const auto current = aeternum::world::read_environment(output, error);
        const auto current_climate = aeternum::world::read_climate(im::climate_output(paths.root), error);
        if (current && current->fingerprint == id.fingerprint && current_climate && current_climate->fingerprint == climate_id.fingerprint) {
            std::cout << "environment is up to date (" << output.generic_string() << "); use --force to rebuild\n";
            return 0;
        }
    }
    const auto started = std::chrono::steady_clock::now();
    const im::EnvironmentBuild b = im::build_environment(*map, inputs, options);
    {
        std::ofstream plan(im::environment_plan_path(paths.root), std::ios::binary | std::ios::trunc);
        plan << "# Tiles used by aeternum_import environment (scripts/fetch_environment reads this list)\n";
        for (const auto& t : b.glo90_needed) plan << "glo90 " << t << "\n";
        for (const auto& t : b.worldcover_needed) plan << "worldcover " << t << "\n";
    }
    {
        std::ofstream report(im::environment_report_path(paths.root), std::ios::binary | std::ios::trunc);
        report << b.report;
    }
    for (const auto& w : b.warnings) std::cerr << "warning: " << w << "\n";
    if (!b.ok) {
        for (const auto& e : b.errors) std::cerr << "ERROR: " << e << "\n";
        std::cerr << "environment failed: nothing written (details in " << im::environment_report_path(paths.root).generic_string() << ")\n";
        return 1;
    }
    error = aeternum::world::write_environment(output, b.db);
    if (error.empty()) error = aeternum::world::write_climate(im::climate_output(paths.root), b.climate);
    if (!error.empty()) {
        std::cerr << error << "\n";
        return 1;
    }
    if (!aeternum::geodata::write_image_file(im::physical_land_path(paths.root), b.physical_land, error) ||
        !aeternum::geodata::write_image_file(im::physical_sea_path(paths.root), b.physical_sea, error) ||
        !aeternum::geodata::write_image_file(im::physical_relief_path(paths.root), b.physical_relief, error)) {
        std::cerr << "physical map: " << error << "\n";
        return 1;
    }
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    std::cout << "wrote " << output.generic_string() << " (" << std::filesystem::file_size(output) << " bytes: " << b.db.provinces.size()
              << " provinces, " << b.db.links.size() << " links) in " << seconds << " s; report "
              << im::environment_report_path(paths.root).generic_string() << "\n";
    std::cout << "wrote " << im::climate_output(paths.root).generic_string() << " (" << std::filesystem::file_size(im::climate_output(paths.root)) << " bytes)\n";
    if (!b.climate_ok) {
        std::cout << "incomplete: the CHELSA climatology is missing (scripts/fetch_chelsa)\n";
        return 5;
    }
    if (!b.glo90_missing.empty() || !b.worldcover_missing.empty()) {
        std::cout << "incomplete: " << b.glo90_missing.size() << " GLO-90 and " << b.worldcover_missing.size()
                  << " WorldCover tiles of the plan are not downloaded; those values are marked missing or derived\n";
        return 5;
    }
    return 0;
}

int verify_chelsa(const Paths& paths) {
    namespace im = aeternum::importer;
    const im::EnvironmentInputs inputs = im::default_environment_inputs(paths.root);
    const im::ClimateGrid grid;
    const im::ChelsaCheck check = im::verify_chelsa(inputs.chelsa_dir, grid, im::chelsa_lock_path(paths.root));
    std::string summary = check.summary, report = check.report;
    bool complete = check.complete;
    if (complete) {
        std::ofstream lock(im::chelsa_lock_path(paths.root), std::ios::binary | std::ios::trunc);
        for (const auto& [name, sha] : check.hashes) lock << name << " " << sha << "\n";
        std::string error;
        const auto climate = aeternum::world::read_climate(im::climate_output(paths.root), error);
        const std::vector<std::string> results = climate ? im::check_climate_results(*climate) : std::vector<std::string>{"climate.aeclim: " + error};
        std::string text = "\nProvince results: " + std::string(results.empty() ? "coherent" : std::to_string(results.size()) + " problems; import again if the climatology is still missing") + "\n";
        for (const auto& p : results) text += "problem: " + p + "\n";
        if (climate) {
            std::size_t measured = 0, missing = 0;
            std::string partial, derived;
            for (const auto& p : climate->provinces) {
                if (p.climate.status == aeternum::world::DataStatus::Measured) {
                    ++measured;
                    if (p.climate.coverage < 1000) partial += " " + p.id + " " + std::to_string(p.climate.coverage / 10) + "." + std::to_string(p.climate.coverage % 10) + "%";
                } else if (p.climate.status == aeternum::world::DataStatus::Derived) {
                    derived += " " + p.id;
                } else {
                    ++missing;
                }
            }
            text += "Provinces, spatial mean of their cells: " + std::to_string(measured) + "; partial:" + (partial.empty() ? " none" : partial) + "\n";
            text += "Provinces, the one cell under the label point:" + (derived.empty() ? std::string(" none") : derived) + "\n";
            text += "Provinces missing: " + std::to_string(missing) + "\n";
        }
        summary += text;
        report += text;
        complete = results.empty();
    }
    std::error_code ec;
    std::filesystem::create_directories(im::chelsa_report_path(paths.root).parent_path(), ec);
    std::ofstream(im::chelsa_report_path(paths.root), std::ios::binary | std::ios::trunc) << report;
    std::cout << summary;
    std::cout << (complete ? "CHELSA climatology: complete\n" : "CHELSA climatology: NOT complete, it stays missing\n");
    return complete ? 0 : 6;
}

int climate_model(const Paths& paths) {
    namespace im = aeternum::importer;
    std::string error;
    const auto map = aeternum::world::read_world_map(paths.root / "data/geo/build/world.aegeo", error);
    const auto environment = map ? aeternum::world::read_environment(im::environment_output(paths.root), error) : std::nullopt;
    const auto climate = environment ? aeternum::world::read_climate(im::climate_output(paths.root), error) : std::nullopt;
    const auto params = climate ? aeternum::world::load_seasonal_params(paths.root / "data/geo/climate_model.json", error) : std::nullopt;
    const auto stations = params ? im::load_climate_stations(paths.root / "data/geo/climate_stations.json", error) : std::nullopt;
    if (!stations) {
        std::cerr << error << "\n";
        return 1;
    }
    const im::ClimateValidation v = im::validate_climate_model(*map, *environment, *climate, *params, *stations);
    std::ofstream(paths.root / "data/geo/build/climate_model_report.txt", std::ios::binary | std::ios::trunc) << v.report;
    std::cout << v.report;
    return 0;
}

int verify_modera(const Paths& paths) {
    namespace im = aeternum::importer;
    const im::ModeRaCheck check = im::verify_modera(im::modera_dir(paths.root), im::modera_lock_path(paths.root));
    std::cout << check.report;
    if (check.complete) {
        std::ofstream lock(im::modera_lock_path(paths.root), std::ios::binary | std::ios::trunc);
        for (const auto& [name, sha] : check.hashes) lock << name << " " << sha << "\n";
    }
    return check.complete ? 0 : 6;
}

int climate_history(const Paths& paths) {
    namespace im = aeternum::importer;
    std::string error;
    const auto map = aeternum::world::read_world_map(paths.root / "data/geo/build/world.aegeo", error);
    const auto environment = map ? aeternum::world::read_environment(im::environment_output(paths.root), error) : std::nullopt;
    const auto climate = environment ? aeternum::world::read_climate(im::climate_output(paths.root), error) : std::nullopt;
    const auto settings = climate ? im::load_history_settings(paths.root / "data/geo/climate_model.json", error) : std::nullopt;
    if (!settings) {
        std::cerr << error << "\n";
        return 1;
    }
    std::ifstream lock(im::modera_lock_path(paths.root), std::ios::binary);
    if (!lock) {
        std::cerr << "data/geo/modera.lock not found: run aeternum_import verify-modera first\n";
        return 6;
    }
    std::string identity((std::istreambuf_iterator<char>(lock)), std::istreambuf_iterator<char>());
    identity = aeternum::provinces::sha256_hex(identity);
    const im::EnvironmentInputs inputs = im::default_environment_inputs(paths.root);
    const im::ClimateGrid grid;
    im::HistoryBuild b = im::build_climate_history(*map, *environment, *climate, im::modera_dir(paths.root), inputs.chelsa_dir, grid, *settings, identity);
    for (const auto& p : b.problems) std::cerr << "problem: " << p << "\n";
    if (!b.written) return 1;
    const std::string wrong = aeternum::world::write_climate_history(im::climate_history_output(paths.root), b.history);
    if (!wrong.empty()) {
        std::cerr << wrong << "\n";
        return 1;
    }
    std::ofstream(im::climate_history_report(paths.root), std::ios::binary | std::ios::trunc) << b.report;
    std::cout << b.report;
    return 0;
}

int cog_prefix(const std::string& file, int level) {
    std::string error;
    const auto t = aeternum::geodata::GeoTiff::open(file, error);
    if (!t) {
        std::cerr << error << "\n";
        return 1;
    }
    if (level < 0 || level >= static_cast<int>(t->levels().size())) {
        std::cerr << file << ": no overview " << level << " (" << t->levels().size() << " levels)\n";
        return 1;
    }
    std::cout << t->levels()[static_cast<std::size_t>(level)].data_end() << "\n";
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    std::vector<std::string> args(argv + 1, argv + argc);
    std::filesystem::path root;
    bool force = false;
    bool check = false;
    std::string command;
    std::string command_arg;
    int width = 4096;
    for (std::size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--root" && i + 1 < args.size()) {
            root = args[++i];
        } else if (args[i] == "--force") {
            force = true;
        } else if (args[i] == "--check") {
            check = true;
        } else if (args[i] == "places" && i + 1 < args.size()) {
            command = "places";
            command_arg = args[++i];
        } else if (args[i] == "terrain") {
            command = "terrain";
        } else if (args[i] == "environment") {
            command = "environment";
        } else if (args[i] == "verify-modera") {
            command = "verify-modera";
        } else if (args[i] == "climate-history") {
            command = "climate-history";
        } else if (args[i] == "climate-model") {
            command = "climate-model";
        } else if (args[i] == "verify-chelsa") {
            command = "verify-chelsa";
        } else if (args[i] == "cog-prefix" && i + 2 < args.size()) {
            return cog_prefix(args[i + 1], std::atoi(args[i + 2].c_str()));
        } else if (args[i] == "--width" && i + 1 < args.size()) {
            width = std::clamp(std::atoi(args[++i].c_str()), 256, 8192) / 2 * 2;
        } else if (args[i] == "--help" || args[i] == "-h") {
            std::cout << "usage: aeternum_import [--root DIR] [--force] | --check | places NAME | terrain [--width N] | environment | verify-chelsa | climate-model | verify-modera | climate-history | cog-prefix FILE LEVEL\n";
            return 0;
        } else {
            std::cerr << "unknown argument: " << args[i] << "\n";
            return 2;
        }
    }
    if (root.empty()) root = find_root(std::filesystem::current_path());
    if (root.empty() || !std::filesystem::exists(root / "data/geo/sources.json")) {
        std::cerr << "cannot find data/geo/sources.json; pass --root <repository>\n";
        return 2;
    }
    const Paths paths{root};

    if (command == "places") return places(paths, command_arg);
    if (command == "terrain") return terrain(paths, force, width);
    if (command == "environment") return environment(paths, force);
    if (command == "verify-chelsa") return verify_chelsa(paths);
    if (command == "climate-model") return climate_model(paths);
    if (command == "verify-modera") return verify_modera(paths);
    if (command == "climate-history") return climate_history(paths);

    const std::uint64_t expected = aeternum::importer::compute_fingerprint(paths);
    const auto current = aeternum::world::read_world_map_fingerprint(paths.output());
    const bool up_to_date = current && *current == expected;
    if (check) {
        std::cout << (up_to_date ? "world map is up to date\n" : "world map is missing or out of date\n");
        return up_to_date ? 0 : 3;
    }
    if (up_to_date && !force) {
        std::cout << "world map is up to date (" << paths.output().generic_string() << "); use --force to rebuild\n";
        return 0;
    }

    const auto started = std::chrono::steady_clock::now();
    std::cout << "AETERNUM import from " << root.generic_string() << "\n";
    aeternum::importer::ImportResult result = aeternum::importer::run_import(paths, std::cout);
    aeternum::importer::write_report(paths.report(), result);

    for (const auto& issue : result.log.items()) {
        if (issue.severity == aeternum::geo::Severity::Error) std::cerr << "ERROR " << issue.code << ": " << issue.message << "\n";
    }
    std::cout << result.log.error_count() << " errors, " << result.log.warning_count() << " warnings (details in "
              << paths.report().generic_string() << ")\n";
    if (!result.map || result.log.has_errors()) {
        std::cerr << "import failed: nothing written\n";
        return 1;
    }
    const std::string error = aeternum::world::write_world_map(paths.output(), *result.map);
    if (!error.empty()) {
        std::cerr << error << "\n";
        return 1;
    }
    const double seconds =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    std::cout << "wrote " << paths.output().generic_string() << " (" << std::filesystem::file_size(paths.output()) / 1024 / 1024
              << " MB) in " << seconds << " s\n";
    return 0;
}

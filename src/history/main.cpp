// aeternum_history: validates the historical dataset and builds the world campaign.
//
//   aeternum_history validate [--root DIR] [--dataset data/history/1444]
//   aeternum_history build    [--root DIR] [--dataset ...] [--campaign world_1444] [--name TEXT] [--check]
//   aeternum_history coverage [--root DIR] [--dataset ...]      print the coverage summary
//   aeternum_history titles   [--root DIR] [--dataset ...]      write build/history_titles.txt
//
//   build    validates, then writes data/campaigns/<id>/campaign.json, its
//            provenance file and <dataset>/reports/coverage.{json,md}.
//            The output only depends on the dataset: run it twice, get the same files.
//   --check  compare with the files on disk instead of writing (exit 3 if they differ)
//
// Exit codes: 0 ok (warnings allowed), 1 validation errors, 2 usage, 3 --check found differences.

#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "history/history.hpp"
#include "sources/parse.hpp"

namespace {

namespace fs = std::filesystem;
namespace hist = aeternum::history;

fs::path find_root(fs::path start) {
    for (fs::path dir = fs::absolute(start); !dir.empty(); dir = dir.parent_path()) {
        if (fs::exists(dir / "data/sources/registry.json")) return dir;
        if (dir == dir.parent_path()) break;
    }
    return {};
}

std::string read(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::ostringstream b;
    b << in.rdbuf();
    return b.str();
}

void print(const aeternum::geo::IssueLog& log) {
    for (const auto& issue : log.items()) {
        std::cout << (issue.severity == aeternum::geo::Severity::Error ? "ERROR " : "warn  ") << issue.code << "  " << issue.message
                  << "\n";
    }
}

}  // namespace

int main(int argc, char** argv) {
    std::vector<std::string> args(argv + 1, argv + argc);
    if (args.empty() || args[0] == "--help" || args[0] == "-h") {
        std::cout << "usage: aeternum_history validate|build|coverage|titles [--root DIR] [--dataset DIR] [--campaign ID] [--name TEXT] [--check]\n";
        return args.empty() ? 2 : 0;
    }
    const std::string command = args[0];
    fs::path root;
    std::string dataset_rel = "data/history/1444";
    hist::BuildOptions build_options;
    bool check = false;
    for (std::size_t i = 1; i < args.size(); ++i) {
        if (args[i] == "--root" && i + 1 < args.size()) root = args[++i];
        else if (args[i] == "--dataset" && i + 1 < args.size()) dataset_rel = args[++i];
        else if (args[i] == "--campaign" && i + 1 < args.size()) build_options.campaign_id = args[++i];
        else if (args[i] == "--name" && i + 1 < args.size()) build_options.campaign_name = args[++i];
        else if (args[i] == "--check") check = true;
        else {
            std::cerr << "unknown argument: " << args[i] << "\n";
            return 2;
        }
    }
    if (command != "validate" && command != "build" && command != "coverage" && command != "titles") {
        std::cerr << "unknown command: " << command << "\n";
        return 2;
    }
    if (root.empty()) root = find_root(fs::current_path());
    if (root.empty()) {
        std::cerr << "cannot find the repository; pass --root\n";
        return 2;
    }
    build_options.history_dir = dataset_rel;

    aeternum::geo::IssueLog log;
    const auto registry = aeternum::sources::load_registry(root / "data/sources/registry.json", log);
    auto dataset = hist::load_dataset(root / dataset_rel, log);
    auto provinces = hist::load_world_provinces(root, log);
    if (dataset) provinces = hist::dataset_provinces(*dataset, std::move(provinces));  // phase 4.6: a regional dataset
    if (!dataset || !registry || provinces.empty()) {
        print(log);
        std::cout << "cannot load the dataset\n";
        return 1;
    }

    if (command == "titles") {
        std::set<std::string> titles;
        auto collect = [&](const std::vector<aeternum::sources::Citation>& list) {
            for (const auto& c : list) if (c.source == "wikipedia_en") titles.insert(c.citation);
        };
        for (const auto& e : dataset->entities) collect(e.sources);
        for (const auto& r : dataset->rulers) collect(r.sources);
        for (const auto& r : dataset->relations) collect(r.sources);
        for (const auto& r : dataset->rules) collect(r.sources);
        for (const auto& p : dataset->peoples) collect(p.sources);
        for (const auto* cat : {&dataset->cultures, &dataset->religions, &dataset->languages}) {
            for (const auto& c : *cat) collect(c.sources);
        }
        fs::create_directories(root / "build");
        std::ofstream out(root / "build/history_titles.txt", std::ios::binary | std::ios::trunc);
        for (const std::string& t : titles) out << t << "\n";
        std::cout << titles.size() << " titles written to build/history_titles.txt\n";
        return 0;
    }

    hist::ValidationOptions options;
    options.registry = &*registry;
    hist::validate_dataset(*dataset, provinces, options, log);
    print(log);
    std::cout << "dataset " << dataset_rel << ": " << dataset->entities.size() << " entities, " << dataset->rulers.size()
              << " rulers, " << dataset->relations.size() << " relations, " << dataset->rules.size() << " rules, "
              << dataset->peoples.size() << " peoples, " << dataset->gaps.size() << " gaps; " << provinces.size()
              << " land provinces\n";
    std::cout << "validation: " << log.error_count() << " errors, " << log.warning_count() << " warnings\n";
    if (log.has_errors()) return 1;
    if (command == "validate") return 0;

    build_options.registry = &*registry;
    const hist::BuildResult result = hist::build_world_campaign(*dataset, provinces, build_options);
    if (command == "coverage") {
        std::cout << "\n" << result.coverage_md;
        return 0;
    }
    const fs::path campaign_path = root / "data/campaigns" / build_options.campaign_id / "campaign.json";
    std::vector<std::pair<fs::path, const std::string*>> outputs{
        {campaign_path, &result.campaign_json},
        {root / "data/provenance/campaigns" / (build_options.campaign_id + ".json"), &result.provenance_json},
        {root / dataset_rel / "reports/coverage.json", &result.coverage_json},
        {root / dataset_rel / "reports/coverage.md", &result.coverage_md},
    };
    for (const auto& [macro, text] : result.macro_reports) outputs.emplace_back(root / dataset_rel / "reports" / (macro + ".md"), &text);

    // Record what this build changes with respect to the campaign on disk.
    if (!check && fs::exists(campaign_path)) {
        aeternum::geo::IssueLog old_log;
        if (const auto before = aeternum::world::load_campaign(campaign_path, old_log)) {
            const std::string changes = hist::campaign_changes(*before, result.campaign);
            if (changes.find("Nessuna differenza") == std::string::npos) {
                fs::create_directories(root / dataset_rel / "reports");
                std::ofstream out(root / dataset_rel / "reports/changes.md", std::ios::binary | std::ios::trunc);
                out << changes;
                std::cout << "wrote    " << dataset_rel << "/reports/changes.md (differences from the previous build)\n";
            } else {
                std::cout << "no political differences from the previous build\n";
            }
        }
    }
    int status = 0;
    for (const auto& [path, text] : outputs) {
        const std::string rel = fs::relative(path, root).generic_string();
        if (check) {
            if (!fs::exists(path) || read(path) != *text) {
                std::cout << "DIFFERS  " << rel << "\n";
                status = 3;
            } else {
                std::cout << "same     " << rel << "\n";
            }
            continue;
        }
        fs::create_directories(path.parent_path());
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out << *text;
        std::cout << "wrote    " << rel << " (" << text->size() / 1024 << " KiB)\n";
    }
    std::cout << "campaign " << build_options.campaign_id << ": " << result.campaign.nations.size() << " nations, "
              << result.campaign.provinces.size() << " provinces\n";
    return status;
}

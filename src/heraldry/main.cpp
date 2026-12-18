// aeternum_heraldry: checks the heraldic registry against the scenario.
//
//   aeternum_heraldry check [--root DIR] [--campaign world_1444] [--no-decode] [--report]
//                           [--registry FILE] [--only id,id]
//
//   check      every nation of the campaign has a record; every image exists, decodes,
//              has the size and hash of the registry, a source, a period, a reviewer and a
//              free licence; nothing is "verified" without a person.
//   --report   also write data/heraldry/report.{md,json} and inventory.{md,csv}
//   --registry another registry (a sample of build.js --only), files relative to the root
//   --only     check only these nations (the sample)
//
//   aeternum_heraldry decode IN OUT   (phase 2.12) an image as raw RGBA for scripts/heraldry/archive_cutout.js
//
// Exit codes: 0 ok (warnings allowed), 1 errors, 2 usage.

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "heraldry/heraldry.hpp"

namespace {

namespace fs = std::filesystem;
namespace her = aeternum::heraldry;

fs::path find_root(fs::path start) {
    for (fs::path dir = fs::absolute(start); !dir.empty(); dir = dir.parent_path()) {
        if (fs::exists(dir / "data/heraldry/heraldry.json")) return dir;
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

}  // namespace

int main(int argc, char** argv) {
    std::vector<std::string> args(argv + 1, argv + argc);
    // Phase 2.12: "decode IN OUT": an image (PNG or JPEG, the game's own decoder) as raw pixels for the heraldic
    // pipeline (scripts/heraldry/archive_cutout.js): "RGBA", width and height as 32-bit little-endian, then the rows.
    if (args.size() == 3 && args[0] == "decode") {
        std::string error;
        const auto img = her::decode_image(args[1], error);
        if (!img) {
            std::cerr << error << "\n";
            return 1;
        }
        std::ofstream out(args[2], std::ios::binary);
        const auto u32 = [&](std::uint32_t v) {
            const char b[4] = {static_cast<char>(v & 0xFFu), static_cast<char>((v >> 8) & 0xFFu), static_cast<char>((v >> 16) & 0xFFu),
                               static_cast<char>((v >> 24) & 0xFFu)};
            out.write(b, 4);
        };
        out.write("RGBA", 4);
        u32(static_cast<std::uint32_t>(img->width));
        u32(static_cast<std::uint32_t>(img->height));
        out.write(reinterpret_cast<const char*>(img->rgba.data()), static_cast<std::streamsize>(img->rgba.size()));
        return out ? 0 : 1;
    }
    if (args.empty() || args[0] == "--help" || args[0] == "-h" || args[0] != "check") {
        std::cout << "usage: aeternum_heraldry check [--root DIR] [--campaign ID] [--no-decode] [--report] [--registry FILE] [--only id,id]\n"
                     "       aeternum_heraldry decode IN OUT   (an image as raw RGBA, for scripts/heraldry/archive_cutout.js)\n";
        return (args.empty() || args[0] != "--help") ? 2 : 0;
    }
    fs::path root = find_root(fs::current_path());
    fs::path registry_file;
    std::string campaign = "world_1444", only;
    bool decode = true, report = false;
    for (std::size_t i = 1; i < args.size(); ++i) {
        if (args[i] == "--root" && i + 1 < args.size()) root = args[++i];
        else if (args[i] == "--registry" && i + 1 < args.size()) registry_file = args[++i];
        else if (args[i] == "--only" && i + 1 < args.size()) only = "," + args[++i] + ",";
        else if (args[i] == "--campaign" && i + 1 < args.size()) campaign = args[++i];
        else if (args[i] == "--no-decode") decode = false;
        else if (args[i] == "--report") report = true;
        else {
            std::cerr << "unknown argument " << args[i] << "\n";
            return 2;
        }
    }
    if (root.empty()) {
        std::cerr << "repository root not found (data/heraldry/heraldry.json)\n";
        return 2;
    }

    aeternum::geo::IssueLog log;
    auto registry = her::load_registry(registry_file.empty() ? root / "data/heraldry/heraldry.json" : registry_file, log);
    auto camp = nlohmann::json::parse(read(root / "data/campaigns" / campaign / "campaign.json"), nullptr, false);
    auto ents = nlohmann::json::parse(read(root / "data/history/1444/entities.json"), nullptr, false);
    if (!registry || camp.is_discarded() || ents.is_discarded()) {
        for (const auto& issue : log.items()) std::cout << "ERROR " << issue.code << "  " << issue.message << "\n";
        std::cerr << "cannot read the registry, the campaign or the entities\n";
        return 1;
    }
    her::CheckOptions options;
    options.root = root;
    options.decode = decode;
    std::vector<her::NationInfo> nations;
    for (const auto& n : camp["nations"]) {
        const std::string entity = n.value("entity", std::string{});
        if (!only.empty() && only.find("," + entity + ",") == std::string::npos) continue;
        options.entities.push_back(entity);
        nations.push_back({entity, n.value("tag", std::string{}), n.value("name", std::string{})});
    }
    for (const auto& e : ents["entities"]) options.known.push_back(e.value("id", std::string{}));

    const her::Coverage c = her::check_registry(*registry, options, log);
    for (const auto& issue : log.items())
        std::cout << (issue.severity == aeternum::geo::Severity::Error ? "ERROR " : "warn  ") << issue.code << "  " << issue.message << "\n";
    std::cout << "nations " << c.entities << ", with symbol " << c.with_symbol << " (state " << c.state_symbol << ", house only "
              << c.house_only << ", original emblems " << c.original << "), verified " << c.verified << ", missing " << c.missing << ", images " << c.images
              << ", accepted for use in the game " << c.usage_approved << "\n";
    std::cout << "historical status:";
    for (const auto& [k, n] : c.by_historical) std::cout << " " << k << " " << n;
    std::cout << "\n" << log.error_count() << " errors, " << log.warning_count() << " warnings\n";

    if (report && !only.empty()) {
        std::cerr << "--report writes the reports of the whole scenario: not with --only\n";
        return 2;
    }
    if (report) {
        std::ofstream(root / "data/heraldry/inventory.md", std::ios::binary) << her::inventory_markdown(*registry, nations);
        std::ofstream(root / "data/heraldry/inventory.csv", std::ios::binary) << her::inventory_csv(*registry, nations);
        std::ofstream(root / "data/heraldry/report.md", std::ios::binary) << her::coverage_report(*registry, c, options.entities);
        nlohmann::json j = {{"start_date", registry->start_date},
                            {"nations", c.entities},
                            {"with_symbol", c.with_symbol},
                            {"state_symbol", c.state_symbol},
                            {"house_only", c.house_only},
                            {"original_emblems", c.original},
                            {"usage_approved", c.usage_approved},
                            {"verified", c.verified},
                            {"candidates", c.candidates},
                            {"missing", c.missing},
                            {"certainty", {{"high", c.certainty_high}, {"medium", c.certainty_medium}, {"low", c.certainty_low}}},
                            {"images", c.images},
                            {"rejected", c.rejected},
                            {"by_kind", c.by_kind},
                            {"by_license", c.by_license},
                            {"by_historical_status", c.by_historical},
                            {"with_wikidata", c.with_wikidata},
                            {"flags_repository_matches", c.flags_repository_matches},
                            {"suspicious_associations", c.suspicious},
                            {"errors", log.error_count()},
                            {"warnings", log.warning_count()}};
        std::ofstream(root / "data/heraldry/report.json", std::ios::binary) << j.dump(1) << "\n";
    }
    return log.has_errors() ? 1 : 0;
}

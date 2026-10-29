// aeternum_validate: checks the source registry and the provenance of data.
//
//   aeternum_validate [--root DIR] [--release] [--today YYYY-MM-DD] [--credits] [--github]
//
//   (default)  structural and consistency rules; errors block CI
//   --release  release gate: every source and claim in official content must
//              be approved by a person, every licence verified compatible
//   --credits  print the attribution lines of the sources in use
//   --github   also print GitHub Actions annotations (::error / ::warning)
//
// Exit codes: 0 no errors (warnings allowed), 1 errors, 2 usage error.

#include <chrono>
#include <ctime>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include "sources/parse.hpp"
#include "sources/validator.hpp"

namespace {

std::filesystem::path find_root(std::filesystem::path start) {
    for (std::filesystem::path dir = std::filesystem::absolute(start); !dir.empty(); dir = dir.parent_path()) {
        if (std::filesystem::exists(dir / "data/sources/registry.json")) return dir;
        if (dir == dir.parent_path()) break;
    }
    return {};
}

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

}  // namespace

int main(int argc, char** argv) {
    namespace src = aeternum::sources;
    std::vector<std::string> args(argv + 1, argv + argc);
    std::filesystem::path root;
    src::ValidationOptions options;
    bool credits = false;
    bool github = false;
    for (std::size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--root" && i + 1 < args.size()) {
            root = args[++i];
        } else if (args[i] == "--release") {
            options.release = true;
        } else if (args[i] == "--today" && i + 1 < args.size()) {
            options.today = args[++i];
            if (!src::is_valid_date(options.today) || options.today.size() != 10) {
                std::cerr << "--today must be YYYY-MM-DD\n";
                return 2;
            }
        } else if (args[i] == "--github") {
            github = true;
        } else if (args[i] == "--credits") {
            credits = true;
        } else if (args[i] == "--help" || args[i] == "-h") {
            std::cout << "usage: aeternum_validate [--root DIR] [--release] [--today YYYY-MM-DD] [--credits] [--github]\n";
            return 0;
        } else {
            std::cerr << "unknown argument: " << args[i] << "\n";
            return 2;
        }
    }
    if (root.empty()) root = find_root(std::filesystem::current_path());
    if (root.empty() || !std::filesystem::exists(root / "data/sources/registry.json")) {
        std::cerr << "cannot find data/sources/registry.json; pass --root <repository>\n";
        return 2;
    }
    if (options.today.empty()) options.today = today_utc();

    if (credits) {
        aeternum::geo::IssueLog log;
        const auto registry = src::load_registry(root / "data/sources/registry.json", log);
        if (!registry) {
            for (const auto& issue : log.items()) std::cerr << issue.message << "\n";
            return 1;
        }
        for (const std::string& line : src::attribution_lines(*registry)) std::cout << line << "\n";
        return 0;
    }

    const src::RepositoryReport report = src::validate_repository(root, options);
    for (const auto& issue : report.log.items()) {
        std::cout << (issue.severity == aeternum::geo::Severity::Error ? "ERROR " : "warn  ") << issue.code << "  "
                  << issue.message << "\n";
        if (github) {
            // GitHub turns these lines into annotations on the pull request.
            std::cout << (issue.severity == aeternum::geo::Severity::Error ? "::error" : "::warning")
                      << " title=" << issue.code << "::" << issue.message << "\n";
        }
    }
    std::cout << "\n";
    for (const std::string& line : report.summary) std::cout << line << "\n";
    std::cout << (options.release ? "release gate: " : "validation: ") << report.log.error_count() << " errors, "
              << report.log.warning_count() << " warnings\n";
    return report.log.has_errors() ? 1 : 0;
}

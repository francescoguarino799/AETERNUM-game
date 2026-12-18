// aeternum_validate: checks the source registry and the provenance of data.
//
//   aeternum_validate [--root DIR] [--release] [--today YYYY-MM-DD] [--credits] [--github]
//                     [--research-base DIR]
//   aeternum_validate --research-diff BASE_DIR CANDIDATE_DIR [--github]
//
//   (default)  structural and consistency rules; errors block CI
//   --release  release gate: every source and claim in official content must
//              be approved by a person, every licence verified compatible
//   --credits  print the attribution lines of the sources in use
//   --github   also print GitHub Actions annotations (::error / ::warning)
//   --research-base DIR  also compare data/history/research with an earlier
//              version of its files in DIR (CI: the base commit): nothing may be
//              deleted, rewritten or changed without a new revision
//   --research-diff BASE CANDIDATE  phase 5.3B: only the history rule, between two
//              directories of research files extracted from two commits
//              (scripts/check_research_history.sh); nothing else is validated
//
// Info lines ("info", ::notice) never change the exit code.
// Exit codes: 0 no errors (warnings allowed), 1 errors, 2 usage error.

#include <algorithm>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include "sources/parse.hpp"
#include "sources/research.hpp"
#include "sources/validator.hpp"

namespace {

std::filesystem::path find_root(std::filesystem::path start) {
    for (std::filesystem::path dir = std::filesystem::absolute(start); !dir.empty(); dir = dir.parent_path()) {
        if (std::filesystem::exists(dir / "data/sources/registry.json")) return dir;
        if (dir == dir.parent_path()) break;
    }
    return {};
}

void print_issues(const aeternum::geo::IssueLog& log, bool github) {
    using aeternum::geo::Severity;
    for (const auto& issue : log.items()) {
        const bool error = issue.severity == Severity::Error, warning = issue.severity == Severity::Warning;
        std::cout << (error ? "ERROR " : warning ? "warn  " : "info  ") << issue.code << "  " << issue.message << "\n";
        if (github) {
            // GitHub turns these lines into annotations on the pull request.
            std::cout << (error ? "::error" : warning ? "::warning" : "::notice") << " title=" << issue.code
                      << "::" << issue.message << "\n";
        }
    }
}

std::vector<aeternum::sources::ResearchFile> load_research_dir(const std::filesystem::path& dir, aeternum::geo::IssueLog& log) {
    std::vector<std::filesystem::path> paths;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (entry.is_regular_file() && entry.path().extension() == ".json") paths.push_back(entry.path());
    }
    std::sort(paths.begin(), paths.end());
    std::vector<aeternum::sources::ResearchFile> files;
    for (const auto& p : paths) {
        if (auto file = aeternum::sources::load_research(p, log)) files.push_back(std::move(*file));
    }
    return files;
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
    std::filesystem::path research_base;
    std::filesystem::path diff_base, diff_candidate;
    bool diff = false;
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
        } else if (args[i] == "--research-base" && i + 1 < args.size()) {
            research_base = args[++i];
        } else if (args[i] == "--research-diff" && i + 2 < args.size()) {
            diff = true;
            diff_base = args[++i];
            diff_candidate = args[++i];
        } else if (args[i] == "--credits") {
            credits = true;
        } else if (args[i] == "--help" || args[i] == "-h") {
            std::cout << "usage: aeternum_validate [--root DIR] [--release] [--today YYYY-MM-DD] [--credits] [--github] "
                         "[--research-base DIR]\n       aeternum_validate --research-diff BASE_DIR CANDIDATE_DIR [--github]\n";
            return 0;
        } else {
            std::cerr << "unknown argument: " << args[i] << "\n";
            return 2;
        }
    }
    if (diff) {
        for (const auto& dir : {diff_base, diff_candidate}) {
            if (!std::filesystem::is_directory(dir)) {
                std::cerr << "--research-diff: not a directory: " << dir.string() << "\n";
                return 2;
            }
        }
        aeternum::geo::IssueLog log;
        const auto before = load_research_dir(diff_base, log);
        const auto after = load_research_dir(diff_candidate, log);
        src::compare_research_sets(before, after, log);
        print_issues(log, github);
        std::cout << "research history: compared " << before.size() << " earlier file(s) with " << after.size()
                  << " current file(s): " << log.error_count() << " errors, " << log.warning_count() << " warnings\n";
        return log.has_errors() ? 1 : 0;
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

    src::RepositoryReport report = src::validate_repository(root, options);
    if (!research_base.empty()) {
        if (!std::filesystem::is_directory(research_base)) {
            std::cerr << "--research-base: not a directory: " << research_base.string() << "\n";
            return 2;
        }
        const auto before = load_research_dir(research_base, report.log);
        const auto after = load_research_dir(root / "data/history/research", report.log);
        src::compare_research_sets(before, after, report.log);
        report.summary.push_back("research history: compared " + std::to_string(before.size()) + " earlier file(s) with " +
                                 std::to_string(after.size()) + " current file(s)");
    }
    print_issues(report.log, github);
    std::cout << "\n";
    for (const std::string& line : report.summary) std::cout << line << "\n";
    std::cout << (options.release ? "release gate: " : "validation: ") << report.log.error_count() << " errors, "
              << report.log.warning_count() << " warnings, " << report.log.info_count() << " info\n";
    return report.log.has_errors() ? 1 : 0;
}

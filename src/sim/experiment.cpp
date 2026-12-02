#include "sim/experiment.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <nlohmann/json.hpp>
#include <sstream>
#include <system_error>

#include "provinces/sha256.hpp"
#include "sim/save.hpp"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#ifndef AETERNUM_BUILD_TYPE
#define AETERNUM_BUILD_TYPE "unknown"
#endif
#ifndef AETERNUM_CXX_FLAGS
#define AETERNUM_CXX_FLAGS "unknown"
#endif
#ifndef AETERNUM_COMPILER_ID
#define AETERNUM_COMPILER_ID "unknown"
#endif

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace aeternum::sim {

HashedSet hash_files(const fs::path& root, const std::vector<fs::path>& relative) {
    HashedSet out;
    std::vector<fs::path> sorted = relative;
    std::sort(sorted.begin(), sorted.end(), [](const fs::path& a, const fs::path& b) { return a.generic_string() < b.generic_string(); });
    std::string lines;
    for (const fs::path& p : sorted) {
        const auto digest = provinces::sha256_file_hex(root / p);
        if (!digest) {
            out.missing.push_back(p.generic_string());
            lines += "missing  " + p.generic_string() + "\n";
            continue;
        }
        std::error_code ec;
        const std::uintmax_t bytes = fs::file_size(root / p, ec);
        out.files.push_back({p.generic_string(), *digest, ec ? 0 : bytes});
        lines += *digest + "  " + p.generic_string() + "\n";
    }
    out.sha256 = provinces::sha256_hex(lines);
    return out;
}

std::vector<fs::path> files_under(const fs::path& root, const fs::path& directory) {
    std::vector<fs::path> out;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(root / directory, ec), end; !ec && it != end; it.increment(ec))
        if (it->is_regular_file(ec)) out.push_back(fs::relative(it->path(), root, ec));
    std::sort(out.begin(), out.end(), [](const fs::path& a, const fs::path& b) { return a.generic_string() < b.generic_string(); });
    return out;
}

BuildInfo build_info() {
    BuildInfo b;
    b.compiler = AETERNUM_COMPILER_ID;
#ifdef __VERSION__
    b.compiler_version = __VERSION__;
#endif
    b.build_type = AETERNUM_BUILD_TYPE;
    b.flags = AETERNUM_CXX_FLAGS;
    b.standard = std::to_string(__cplusplus);
#ifdef NDEBUG
    b.optimized = true;
#endif
    return b;
}

namespace {

std::vector<std::string> command_lines(const std::string& command) {
    std::vector<std::string> out;
#ifdef _WIN32
    FILE* pipe = _popen(command.c_str(), "r");
#else
    FILE* pipe = popen(command.c_str(), "r");
#endif
    if (!pipe) return out;
    std::string line;
    char buffer[4096];
    while (std::fgets(buffer, sizeof buffer, pipe)) {
        line += buffer;
        if (!line.empty() && line.back() == '\n') {
            while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) line.pop_back();
            out.push_back(line);
            line.clear();
        }
    }
    if (!line.empty()) out.push_back(line);
#ifdef _WIN32
    _pclose(pipe);
#else
    pclose(pipe);
#endif
    return out;
}

json set_summary(const HashedSet& set) {
    return {{"sha256", set.sha256}, {"files", set.files.size()}, {"missing", set.missing}};
}
json set_files(const HashedSet& set) {
    json files = json::array();
    for (const FileHash& f : set.files) files.push_back({{"path", f.path}, {"sha256", f.sha256}, {"bytes", f.bytes}});
    return files;
}

}  // namespace

GitState read_git_state(const fs::path& root) {
    GitState g;
    const std::string where = "git -C \"" + root.generic_string() + "\" ";
    const auto head = command_lines(where + "rev-parse HEAD 2>NUL");
    if (head.empty() || head.front().size() != 40) return g;
    g.available = true;
    g.head = head.front();
    g.porcelain = command_lines(where + "status --porcelain 2>NUL");
    for (const std::string& line : g.porcelain) {
        if (line.size() < 2) continue;
        g.untracked += line[0] == '?' ? 1 : 0;
        g.staged += line[0] != ' ' && line[0] != '?' ? 1 : 0;
        g.modified += line[1] != ' ' && line[0] != '?' ? 1 : 0;
    }
    return g;
}

fs::path this_executable(const fs::path& fallback) {
#ifdef _WIN32
    wchar_t buffer[4096];
    const DWORD n = GetModuleFileNameW(nullptr, buffer, 4096);
    if (n > 0 && n < 4096) return fs::path(std::wstring(buffer, n));
#endif
    return fallback;
}

std::string now_utc_iso() {
    const std::time_t t = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm tm{};
#ifdef _WIN32
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    char text[32];
    std::strftime(text, sizeof text, "%Y-%m-%dT%H:%M:%SZ", &tm);
    return text;
}

ExperimentIdentity identify_experiment(const IdentityRequest& q) {
    ExperimentIdentity id;
    id.started_at_utc = now_utc_iso();
    id.scenario = q.scenario;
    id.label = q.label;
    id.seed = q.seed;
    id.start_date = q.start_date;
    id.until_date = q.until_date;
    id.save_format = kSaveFormat;
    id.flags = q.flags;
    id.binary = q.binary;
    if (const auto digest = provinces::sha256_file_hex(q.binary)) id.binary_sha256 = *digest;
    std::error_code ec;
    id.binary_bytes = fs::file_size(q.binary, ec);
    if (ec) id.binary_bytes = 0;

    // What the engine is built from: not the tests, not the tools.
    std::vector<fs::path> sources = files_under(q.root, "src");
    for (const fs::path& more : {fs::path("cmake"), fs::path("third_party")})
        for (fs::path& p : files_under(q.root, more)) sources.push_back(std::move(p));
    sources.emplace_back("CMakeLists.txt");
    sources.emplace_back("CMakePresets.json");
    id.sources = hash_files(q.root, sources);
    std::vector<fs::path> rules = files_under(q.root, "data/rules");
    for (fs::path& p : files_under(q.root, "data/scripts")) rules.push_back(std::move(p));
    id.rules = hash_files(q.root, rules);
    id.scenario_data = hash_files(q.root, {fs::path("data/campaigns") / q.scenario / "campaign.json"});
    id.geography = hash_files(q.root, {"data/geo/build/world.aegeo", "data/geo/build/environment.aeenv", "data/geo/build/climate.aeclim", "data/geo/build/climate_history.aehist", "data/geo/climate_model.json"});
    // What decides for the states: no version number exists, so its identity is the hash of its code and of its parameters.
    id.ai = hash_files(q.root, {"src/sim/ai.hpp", "src/sim/ai.cpp", "src/sim/diplomacy.cpp", "src/sim/war_peace.cpp", "src/sim/war_city.cpp", "src/sim/war_crown.cpp", "src/sim/war_goals.cpp", "src/sim/succession.cpp", "data/rules/diplomacy.json", "data/rules/military.json", "data/rules/dynasty.json", "data/scripts/court.lua"});
    id.build = build_info();
    id.git = read_git_state(q.root);
    const auto built = fs::last_write_time(q.binary, ec);
    if (!ec)
        for (const FileHash& f : id.sources.files) {
            std::error_code ec2;
            const auto when = fs::last_write_time(q.root / f.path, ec2);
            if (!ec2 && when > built) id.sources_newer_than_binary.push_back(f.path);
        }
    std::string flags;
    for (const std::string& f : q.flags) flags += f + " ";
    id.config_key = provinces::sha256_hex(id.binary_sha256 + "|" + id.sources.sha256 + "|" + id.rules.sha256 + "|" + id.scenario_data.sha256 + "|" + id.geography.sha256 + "|" + flags);
    std::string stamp = id.started_at_utc;
    stamp.erase(std::remove_if(stamp.begin(), stamp.end(), [](char c) { return c == '-' || c == ':'; }), stamp.end());
    id.experiment_id = (q.label.empty() ? std::string("run") : q.label) + "-" + q.scenario + "-" + std::to_string(q.seed) + "-" + id.config_key.substr(0, 12) + "-" + stamp;
    return id;
}

std::string metadata_json(const ExperimentIdentity& id) {
    json flags = id.flags;
    json j{{"schema", "aeternum-lab/1"},
           {"experiment_id", id.experiment_id},
           {"started_at_utc", id.started_at_utc},
           {"label", id.label},
           {"scenario", id.scenario},
           {"seed", id.seed},
           {"seed_text", std::to_string(id.seed)},
           {"start_date", id.start_date},
           {"until_date", id.until_date},
           {"save_format", id.save_format},
           {"flags", flags},
           {"config_key", id.config_key},
           {"binary", {{"path", id.binary.generic_string()}, {"sha256", id.binary_sha256}, {"bytes", id.binary_bytes}}},
           {"build", {{"compiler", id.build.compiler}, {"compiler_version", id.build.compiler_version}, {"build_type", id.build.build_type}, {"flags", id.build.flags}, {"cplusplus", id.build.standard}, {"optimized", id.build.optimized}}},
           {"git", {{"available", id.git.available}, {"head", id.git.head}, {"entries", id.git.porcelain.size()}, {"modified", id.git.modified}, {"untracked", id.git.untracked}, {"staged", id.git.staged}}},
           {"sources", set_summary(id.sources)},
           {"sources_newer_than_binary", id.sources_newer_than_binary},
           {"rules", set_summary(id.rules)},
           {"scenario_data", set_summary(id.scenario_data)},
           {"geography", set_summary(id.geography)},
           {"ai", {{"version", "none: identified by the hash of its code and parameters"}, {"sha256", id.ai.sha256}, {"files", set_files(id.ai)}}}};
    return j.dump(1);
}

std::string manifest_json(const ExperimentIdentity& id) {
    json j{{"schema", "aeternum-lab/1"},
           {"experiment_id", id.experiment_id},
           {"git_status", id.git.porcelain},
           {"sources", set_files(id.sources)},
           {"rules", set_files(id.rules)},
           {"scenario_data", set_files(id.scenario_data)},
           {"geography", set_files(id.geography)}};
    return j.dump(0);
}

}  // namespace aeternum::sim

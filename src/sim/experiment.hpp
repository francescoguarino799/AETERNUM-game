#pragma once
// Who produced a result (docs/reports/simulation_lab/PHASE_1_2_REPORT.md). A commit does not say which code was compiled, and a
// checksum of the world says nothing about the code at all: an experiment is identified by SHA-256 hashes of the
// executable, of the sources and of the data as they are on disk, tracked by Git or not.

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace aeternum::sim {

struct FileHash {
    std::string path;  // relative to the root, with forward slashes
    std::string sha256;
    std::uintmax_t bytes = 0;
};
struct HashedSet {
    std::vector<FileHash> files;  // sorted by path
    std::string sha256;           // of the lines "sha256  path", so a renamed file changes it too
    std::vector<std::string> missing;
};
// Hash of the given files; the combined value depends on their names and contents only.
[[nodiscard]] HashedSet hash_files(const std::filesystem::path& root, const std::vector<std::filesystem::path>& relative);
// The regular files under a directory, relative to the root, sorted.
[[nodiscard]] std::vector<std::filesystem::path> files_under(const std::filesystem::path& root, const std::filesystem::path& directory);

struct BuildInfo {
    std::string compiler, compiler_version, build_type, flags, standard;
    bool optimized = false;
};
[[nodiscard]] BuildInfo build_info();

struct GitState {
    bool available = false;
    std::string head;
    std::vector<std::string> porcelain;  // `git status --porcelain`, one line a file
    int modified = 0, untracked = 0, staged = 0;
};
[[nodiscard]] GitState read_git_state(const std::filesystem::path& root);

// The whole identity of an experiment.
struct ExperimentIdentity {
    std::string experiment_id, started_at_utc, scenario, label;
    std::uint64_t seed = 0;
    std::string start_date, until_date;
    int save_format = 0;
    std::vector<std::string> flags;
    std::filesystem::path binary;
    std::string binary_sha256;
    std::uintmax_t binary_bytes = 0;
    HashedSet sources, rules, scenario_data, geography, ai;
    BuildInfo build;
    GitState git;
    std::vector<std::string> sources_newer_than_binary;  // the binary may not have been built from what the manifest lists
    // Binary, sources, rules, scenario, geography, flags, with no date and no seed: same value, same experimental conditions.
    std::string config_key;
};
struct IdentityRequest {
    std::filesystem::path root, binary;
    std::string scenario, label, start_date, until_date;
    std::uint64_t seed = 0;
    std::vector<std::string> flags;
};
[[nodiscard]] ExperimentIdentity identify_experiment(const IdentityRequest& request);

// metadata.json: the identity with the combined hashes; manifest.json: file by file.
[[nodiscard]] std::string metadata_json(const ExperimentIdentity& identity);
[[nodiscard]] std::string manifest_json(const ExperimentIdentity& identity);

// The executable of this process (its path on Windows; otherwise what the caller gave).
[[nodiscard]] std::filesystem::path this_executable(const std::filesystem::path& fallback);
[[nodiscard]] std::string now_utc_iso();

}  // namespace aeternum::sim

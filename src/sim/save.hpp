#pragma once
// Saved games (docs/simulation.md). A save holds everything the simulation can
// change, on top of the scenario it started from: holders and controllers of
// every province, heads of state, relations, scheduled events, the log, the
// calendar, the seed and the counters. Loading reads the scenario again,
// applies the saved state and checks that the restored world has the checksum
// recorded when saving. Files are written atomically.

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "sim/simulation.hpp"

namespace aeternum::sim {

// Version of the file format. Older versions are migrated step by step when
// loading; newer ones are refused. 2: events with id, priority, key, and the
// cancelled and executed events (phase 3.1); 1: the first format (phase 3.2).
// 7: changes of development and control by province (evolution map, docs/cartography.md).
// 8: no portraits; documented identity of rulers and characters (docs/rulers.md).
// 9: internal politics: institutions, factions, political people and families (docs/politics/README.md).
inline constexpr int kSaveFormat = 15;

struct SaveMeta {
    int format = kSaveFormat;
    std::string game_version;     // AETERNUM version that wrote the file
    std::string scenario;         // data/campaigns/<id>
    std::string scenario_sha256;  // of the scenario file when the game started
    std::string player, player_name;
    std::string game_date;        // YYYY-MM-DD of the campaign
    std::string saved_at;         // real date and time, UTC, ISO 8601
    std::string label;            // "manuale", "automatico", or a name
    std::uint64_t seed = 0;
    std::uint64_t checksum = 0;   // Simulation::checksum() of the saved state
};

// Writes `file` atomically: a temporary file next to it is written and closed,
// the previous save becomes `file.bak`, then the temporary file takes its name.
bool write_save(const Simulation& simulation, SaveMeta meta, const std::filesystem::path& file, std::string& error);

struct SaveInfo {
    std::filesystem::path path;
    SaveMeta meta;
    bool loadable = false;
    std::string problem;  // why it cannot be loaded (damaged, newer format, ...)
};
[[nodiscard]] SaveInfo read_save_info(const std::filesystem::path& file);
// Every *.json save in `dir`, newest first (by the time written in the file).
[[nodiscard]] std::vector<SaveInfo> list_saves(const std::filesystem::path& dir);

// Rebuilds the simulation from `file` and the scenario in `root`/data/campaigns.
// Rules are not stored: the caller installs them (install_core_rules) as for a
// new game, without scheduling the scenario events again (they are in the save).
// `warnings` gets what was restored with doubts (a scenario that changed since).
[[nodiscard]] std::optional<Simulation> load_save(const std::filesystem::path& file, const std::filesystem::path& root, std::string& error,
                                                  std::vector<std::string>& warnings, SaveMeta* meta = nullptr);

}  // namespace aeternum::sim

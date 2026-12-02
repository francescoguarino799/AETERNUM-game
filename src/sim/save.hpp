#pragma once
// Saved games (docs/simulation.md; phase 2.13: docs/reports/gui/PHASE_2_13_SAVE_SYSTEM.md). A save holds everything the
// simulation can change, on top of the scenario it started from: holders and controllers of every province, heads of
// state, relations, scheduled events, the log, the calendar, the seed and the counters. Loading reads the scenario
// again, applies the saved state and checks that the restored world has the checksum recorded when saving.
//
// Writing is atomic and verified: the text goes to a temporary file next to the save, is flushed to the disk, read back
// and compared byte for byte; only then the previous file becomes `file.bak` and the temporary file takes its name. A
// failure at any step leaves the previous save as it was. Since format 27 the file carries the SHA-256 of its own content
// (`meta.integrity`): a file changed or damaged after writing is refused, never half loaded.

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
// 16: the accounts' collection of taxes and upkeep of development (P0.3).
// 17: sieges, armies' supply, starting armies raised (P1.1).
// 18: whom each province controlled in play was taken from (P1.2.1).
// 19: an owner freeing its capital is no siege (P1.2.4).
// 27: the file's integrity (SHA-256 of its content), the kind of save, its name and the time played (GUI phase 2.13).
inline constexpr int kSaveFormat = 27;
// The name written in "$format": what says that a JSON file is a save of AETERNUM.
inline constexpr const char* kSaveFormatName = "aeternum-save";

struct SaveMeta {
    int format = kSaveFormat;
    std::string game_version;     // AETERNUM version that wrote the file
    std::string scenario;         // data/campaigns/<id>
    std::string scenario_sha256;  // of the scenario file when the game started: the version of the scenario's data
    std::string player, player_name;
    std::string game_date;        // YYYY-MM-DD of the campaign
    std::string saved_at;         // real date and time, UTC, ISO 8601
    std::string label;            // "manuale", "automatico", "script", or (before format 27) a name
    std::uint64_t seed = 0;
    std::uint64_t checksum = 0;   // Simulation::checksum() of the saved state
    // Format 27.
    std::string kind = "manual";  // "manual", "auto" (automatic), "quick" (F5), "script"
    std::string name;             // the name the player gave; "" = none (automatic and quick saves)
    std::int64_t play_seconds = -1;  // real time spent in the game until this save; -1 = not recorded (older files)
    std::string integrity;        // SHA-256 of the file's content with this field empty; "" in files before format 27
    int migrated_from = 0;        // when read: the format the file was written in, if it was migrated (0 = it was not)
};

// What is wrong with a file that cannot be loaded. Every problem has its own words (describe_problem).
enum class SaveProblem {
    None,
    Unreadable,       // the file cannot be opened
    Damaged,          // not a complete JSON object: truncated or broken
    NotASave,         // a JSON file, but not a save of AETERNUM
    MissingFields,    // a save without the fields every save has (scenario, date, ...)
    NewerFormat,      // written by a newer version of AETERNUM: never opened by force
    UnknownFormat,    // a format number no version ever wrote
    IntegrityFailed,  // the content does not match the SHA-256 written with it: changed or damaged after writing
    MissingScenario,  // the scenario it was played in is not in data/campaigns
};
[[nodiscard]] std::string describe_problem(SaveProblem problem);

// Writes `file` atomically and verified (above). `error` says why it failed, in words a player can act on (the disk is
// full, the folder cannot be written, ...); nothing is reported as saved before the file is in place.
bool write_save(const Simulation& simulation, SaveMeta meta, const std::filesystem::path& file, std::string& error);
// The two halves of write_save, for a write that does not stop the game: the text of the save (an immutable snapshot of
// the state, built where the simulation lives), then the verified, atomic write of that text, which touches no
// simulation and can run on another thread.
[[nodiscard]] std::optional<std::string> save_text(const Simulation& simulation, SaveMeta meta, std::string& error);
bool write_save_text(const std::string& text, const std::filesystem::path& file, std::string& error);

struct SaveInfo {
    std::filesystem::path path;
    SaveMeta meta;
    bool loadable = false;
    SaveProblem kind = SaveProblem::None;
    std::string problem;  // why it cannot be loaded, in words (with the detail when there is one)
};
// Reads the head of a save and checks what can be checked without rebuilding the world: JSON, format, integrity,
// required fields and, with `root`, that the scenario exists in `root`/data/campaigns.
[[nodiscard]] SaveInfo read_save_info(const std::filesystem::path& file, const std::filesystem::path& root = {});
// Every *.json save in `dir`, newest first (by the time written in the file). Files that cannot be loaded are listed
// too, with their problem: none is hidden or removed.
[[nodiscard]] std::vector<SaveInfo> list_saves(const std::filesystem::path& dir, const std::filesystem::path& root = {});

// Rebuilds the simulation from `file` and the scenario in `root`/data/campaigns.
// Rules are not stored: the caller installs them (install_core_rules) as for a
// new game, without scheduling the scenario events again (they are in the save).
// `warnings` gets what was restored with doubts (a scenario that changed since).
// Transactional: the world is built in a new Simulation, migrated in memory, checked (invariants, references); the file
// is never written, and on any failure nothing is returned, so the caller's game stays as it was.
[[nodiscard]] std::optional<Simulation> load_save(const std::filesystem::path& file, const std::filesystem::path& root, std::string& error,
                                                  std::vector<std::string>& warnings, SaveMeta* meta = nullptr);

// Tests only: makes the next write fail at a given step, as a full disk, a denied folder or a failed rename would.
namespace save_testing {
enum class Fault { None, DiskFull, Denied, Interrupted, Rename };
void inject_write_fault(Fault fault);
}  // namespace save_testing

}  // namespace aeternum::sim

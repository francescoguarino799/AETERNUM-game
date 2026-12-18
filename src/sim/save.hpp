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
#include <string_view>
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
// 30: states founded and dissolved in play, their identity, continuity and recognition, claims of provinces (ED-3.3).
// 31: the heraldic identities of states, their versions, the arms of houses and the symbols of movements (ED-3.4).
// 32: the territorial chronology and the registry of claims (ED-3.5).
// 33: treaties with their life, clauses, cause and provenance; the diplomatic archive, recognitions, violations, trust
//     and cooldowns (ED-3.6).
// 34: the chronicle of the world: every recorded fact with its source, provenance and the names of its day (ED-3.7).
// 35: the route of each march order (ED-3.7B): found again after loading it could go another way.
// 36: the strategic plans of the states (ED-3.8).
inline constexpr int kSaveFormat = 36;
// Phase 4.2: the oldest format this version reads. Every format from here to kSaveFormat is read; none is ever dropped
// without saying so here and in docs/reports/PHASE_4_2_SAVE_COMPATIBILITY_REPORT.md.
inline constexpr int kOldestSaveFormat = 1;

// Phase 4.2: one step of the chain that brings an older save to the current format, in memory only (the file is never
// written while loading). The steps go one format at a time, in order; save_migrations() lists them all, from 1 -> 2.
struct SaveMigration {
    int from = 0;               // the step reads this format and leaves the next one (from + 1)
    const char* what = "";      // what it does, as written in the code (and in the report, section E)
    bool rebuilt = false;       // what the format added is absent from such a file and is built at install from what it holds
    bool may_warn = false;      // loading such a file may warn the player (see load_save)
};
[[nodiscard]] const std::vector<SaveMigration>& save_migrations();

// Phase 4.2: what the chain did to a file when it was read: its format, the steps taken, how long they took. A file of
// the current format has no step. On failure, the step that failed and why; nothing of it is installed.
struct MigrationReport {
    int from = 0;               // the format of the file (0 = not read)
    int to = 0;                 // the format reached
    std::vector<int> steps;     // `from` of each step taken, in order
    double ms = 0;              // time of the chain (diagnostics only: it never enters the state)
    int failed_at = 0;          // the step that failed (its `from`); 0 = none failed
    std::string error;
};
// One line for the technical log ("formato 26 -> 36: 10 passi in 3 ms"); never written in the game's chronicle.
[[nodiscard]] std::string describe_migration(const MigrationReport& report);
// The name written in "$format": what says that a JSON file is a save of AETERNUM.
inline constexpr const char* kSaveFormatName = "aeternum-save";
// Phase 4.1: the largest file read as a save, about 20 times what a campaign of 100 years writes (50 MB, ED-3.9). A
// bigger file is refused as damaged before it is read into memory.
inline constexpr std::uintmax_t kMaxSaveBytes = std::uintmax_t{1} << 30;  // 1 GiB

// Phase 4.8: the identity of a campaign (docs/reports/PHASE_4_8_CAMPAIGN_IDENTITY_REPORT.md). A campaign is the game
// played from one start; a save is a picture of it at one date. The identity is descriptive metadata in `meta.campaign`:
// never in the state, never in the checksum, never a path. Optional in format 36: a file without it is "legacy".
inline constexpr int kCampaignMetaVersion = 1;
enum class CampaignStatus {
    Complete,      // written by 4.8 or later at the start of the campaign
    Legacy,        // the save is older than 4.8 (or its campaign was): what the file does not say stays unknown
    Damaged,       // the block is there but unreadable: treated as legacy, and said
    Inconsistent,  // the block contradicts the save (another scenario or start date): the identity is kept, the origin doubted
};
// A picture of the start, taken once and never updated by the game (the state may rename itself, fall, come back).
struct CampaignOrigin {
    std::string scenario;             // id of the scenario
    int scenario_version = 0;         // its data_version; 0 = unknown
    std::string scenario_sha256;      // its content fingerprint; "" = unknown
    std::string start_date;           // YYYY-MM-DD
    std::string nation, nation_name;  // tag and name at the start; "" = unknown (or an observer)
    std::optional<std::uint64_t> seed;
};
struct CampaignIdentity {
    int version = kCampaignMetaVersion;
    std::string id;          // 32 lowercase hex characters, made once at the start; "" = none
    std::string name;        // the name shown; "" = none given (a default is shown)
    std::string created_at;  // real date and time of the start, UTC ISO 8601; "" = unknown
    CampaignOrigin origin;
    bool origin_complete = true;  // false: recovered from a save older than 4.8 (written, so it stays known)
    // When read, never written:
    CampaignStatus status = CampaignStatus::Complete;
    std::string note;  // why it is not complete, in words
};
// 32 lowercase hex characters.
[[nodiscard]] bool valid_campaign_id(std::string_view id);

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
    MigrationReport migration;    // when read: what the chain of migrations did (phase 4.2); never written
    // Phase 4.8: written when `campaign.id` is set; when read, always set (a legacy file gets an id derived from its own
    // content, the same at every read).
    CampaignIdentity campaign;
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
    MigrationFailed,  // an older format whose conversion stopped at a step (phase 4.2): the step and the cause are in the detail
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
    // Phase 4.3: what the file system and the state say, for the list (never written: read with the file).
    std::uintmax_t bytes = 0;    // size of the file
    std::int64_t modified = 0;   // last write of the file, seconds since 1970 UTC; 0 = unknown
    std::string start_date;      // YYYY-MM-DD the campaign began (state.start); "" when the file does not say
    bool checking = false;       // phase 4.4: listed by the interface while another thread reads it (not loadable until then)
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
// Makes the next migration fail at the step that reads format `from` (0 = none), as a step meeting data it cannot read.
void fail_migration_at(int from);
}  // namespace save_testing

}  // namespace aeternum::sim

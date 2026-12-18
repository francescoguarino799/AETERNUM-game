#pragma once
// Automatic saves and the recovery of an interrupted game (phase 4.4, docs/reports/PHASE_4_4_AUTOSAVE_RECOVERY_REPORT.md).
// Pure logic and files, no SDL: Application calls it, tests/test_autosave.cpp checks it in temporary folders.
//
// - When: AutosaveScheduler, on the game's calendar (months_run), consulted only at the safe point (after a whole step of
//   the simulation). One save per interval; several intervals crossed in one step give one save of the state reached.
// - Where: <saves>/autosaves/, apart from the player's own saves. Each stream (a new game, or a game recovered from one
//   of its autosaves) has an id of 8 hex characters, in the file name: auto-<stream>-<sequence>-<YYYY-MM-DD>.json.
//   The id lives in the file names and in the session marker, never in the state: the save format stays 36.
// - Rotation: only after the new file was written (sim::write_save_text), read back and loaded again (sim::load_save,
//   the same checksum); then the oldest files of the same stream beyond the limit go, through game::delete_save.
// - Recovery: a marker (autosaves/session.marker, written atomically) says a session is running; a regular close
//   clears it. A marker found running at the start is an interrupted session: its stream's newest loadable autosave is
//   offered, never loaded without the player's choice.

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "game/save_catalog.hpp"  // FileVersion
#include "sim/save.hpp"

namespace aeternum::sim {
class Simulation;
}

namespace aeternum::game {

inline constexpr int kAutosaveCopiesMin = 2, kAutosaveCopiesMax = 10, kAutosaveCopiesDefault = 5;
inline constexpr std::string_view kAutosaveFolder = "autosaves";
inline constexpr std::string_view kSessionMarkerFile = "session.marker";  // not .json: never listed as a save

[[nodiscard]] std::filesystem::path autosave_dir(const std::filesystem::path& saves_dir);

// --- when -----------------------------------------------------------------------------------------------------
struct AutosaveScheduler {
    enum class Decision { None, Save, Busy };
    std::uint64_t mark = 0;     // months_run of the last deadline met (or of the new game, or of the load)
    bool owed = false;          // a deadline met a save in progress: the next free safe point saves the newest state
    std::uint64_t skipped = 0;  // deadlines met busy (the log says so)
    // After a new game or a load: the next deadline is `every` months from here; nothing is owed.
    void reset(std::uint64_t months_run) {
        mark = months_run;
        owed = false;
    }
    // At the safe point. `every_months` 0 = off. Busy: a deadline came while another save is written; it is owed, not
    // queued (one at a time, and the state saved is the newest when the writer is free).
    Decision at_safe_point(std::uint64_t months_run, int every_months, bool busy);
};

// --- streams and names ----------------------------------------------------------------------------------------
// 8 lowercase hex characters from std::random_device and the clock: never the game's random numbers.
[[nodiscard]] std::string new_stream_id();
struct AutosaveName {
    std::string stream;
    std::uint32_t sequence = 0;
    std::string date;  // YYYY-MM-DD of the game
};
[[nodiscard]] std::string autosave_file_name(const std::string& stream, std::uint32_t sequence, const std::string& date_iso);
[[nodiscard]] std::optional<AutosaveName> parse_autosave_name(const std::string& file_name);
// The files of `stream` in `dir`: regular .json files (never a link or a folder) named for it, oldest first.
[[nodiscard]] std::vector<std::filesystem::path> stream_files(const std::filesystem::path& dir, const std::string& stream);
// The next sequence of `stream`: past every file of it in `dir` and past `at_least` (the marker's), so a file the
// player deleted does not give its number again.
[[nodiscard]] std::uint32_t next_sequence(const std::filesystem::path& dir, const std::string& stream, std::uint32_t at_least = 0);

// --- write, verify, rotate (on the writer's thread) ------------------------------------------------------------
struct Rotation {
    std::vector<std::string> deleted;  // file names
    std::vector<std::string> errors;   // a file that could not go stays; the next rotation tries again
};
// Deletes the oldest files of `stream` beyond `copies` (clamped to 2-10), never `keep`, each through game::delete_save
// (inside `dir`, a regular .json file, never a link or a folder) with its preview. Files of other streams, manual saves
// and anything else in `dir` are never touched. Deterministic: by sequence, then name.
[[nodiscard]] Rotation rotate_autosaves(const std::filesystem::path& dir, const std::string& stream, int copies, const std::filesystem::path& keep);

struct SaveWriteResult {
    bool ok = false;
    std::string error;
    double write_ms = 0, verify_ms = 0, rotate_ms = 0;
    Rotation rotation;
    FileVersion version;          // phase 4.9B: the file just written, by its bytes (exists false when not written)
    std::uint64_t checksum = 0;   // phase 4.9B: the checksum of the snapshot saved (what an exit compares with the game)
};
// The whole of an autosave from a snapshot nobody else changes: sim::save_text, sim::write_save_text (temporary file,
// read back, then in place), then sim::load_save of the file with the snapshot's checksum, then the rotation. A file
// that does not load back is removed (it is this save's own new file) and nothing is rotated: the older ones stay.
[[nodiscard]] SaveWriteResult write_autosave(const sim::Simulation& snapshot, const sim::SaveMeta& meta, const std::filesystem::path& file,
                                             const std::string& stream, int copies, const std::filesystem::path& root);

// --- the session marker ---------------------------------------------------------------------------------------
struct SessionMarker {
    bool running = false;            // written at the start, cleared by a regular close
    std::string stream;              // the stream this session writes ("" before a game)
    std::string last_autosave;       // file name of its last verified autosave ("" none yet)
    std::uint32_t last_sequence = 0;
    std::string pending_recovery;    // stream of an interrupted session whose question is not answered yet
    std::int64_t started = 0, updated = 0;  // seconds since 1970 UTC
};
enum class MarkerRead { Missing, Ok, Damaged };
[[nodiscard]] MarkerRead read_session_marker(const std::filesystem::path& dir, SessionMarker& out);
// Atomic (sim::write_save_text: temporary file, read back, rename). "" or the reason.
[[nodiscard]] std::string write_session_marker(const std::filesystem::path& dir, const SessionMarker& marker);

// --- recovery -------------------------------------------------------------------------------------------------
struct RecoveryOffer {
    std::filesystem::path file;
    sim::SaveInfo info;
    std::string stream;
    bool fell_back = false;      // the newest file of the stream does not load: an older one is offered, and said
    std::string newest;          // that newest file's name
    std::string newest_problem;  // and why
};
struct SessionCheck {
    MarkerRead marker = MarkerRead::Missing;
    SessionMarker previous;    // as read (defaults when missing or damaged)
    bool interrupted = false;  // the previous session did not close regularly (or its question was never answered)
    std::string stream;        // the stream it wrote
    std::optional<RecoveryOffer> offer;  // none: no recovery point
};
// What the previous session left: from its marker, then the files of its stream (newest first, the first that
// read_save_info finds loadable). Reads files only; writes nothing.
[[nodiscard]] SessionCheck check_previous_session(const std::filesystem::path& saves_dir, const std::filesystem::path& root);
// The marker of the session that starts: running, the question still pending from an unanswered interruption.
[[nodiscard]] SessionMarker starting_marker(const SessionCheck& previous, std::int64_t now);

}  // namespace aeternum::game

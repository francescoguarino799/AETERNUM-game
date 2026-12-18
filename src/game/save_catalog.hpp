#pragma once
// Saves as the interface shows them (GUI phase 2.13, docs/reports/gui/PHASE_2_13_SAVE_SYSTEM.md and _LOAD_SYSTEM.md):
// the names a player can give, the kind of each save, the list sorted, searched and filtered, the save "Continua"
// opens, the slot of the next automatic save. Pure logic over sim::SaveInfo: no SDL, no file is written here. Phase 4.3
// (docs/reports/PHASE_4_3_SAVE_UI_REPORT.md) adds the compatibility of each file and the one operation on files that is
// neither a save nor a load: deleting a save the player chose, inside the saves folder only.

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <utility>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "sim/save.hpp"

namespace aeternum::game {

// --- kinds ---------------------------------------------------------------------------
enum class SaveKind { Manual, Auto, Quick, Script };
[[nodiscard]] SaveKind save_kind(const sim::SaveMeta& meta);
[[nodiscard]] const char* save_kind_label(SaveKind kind);  // "manuale", "automatico", "rapido", "di prova"
[[nodiscard]] const char* save_kind_id(SaveKind kind);     // "manual", "auto", "quick", "script" (meta.kind)

// The quick save is one file. Phase 4.4: automatic saves are in their own folder (game/autosave.hpp); the autosave-N.json
// files of 2.13-4.3 stay where they are, listed, never rotated nor deleted by the game.
inline constexpr const char* kQuickSaveFile = "quicksave.json";

// --- names ---------------------------------------------------------------------------
// A name the player types becomes the file `<name>.json` in the saves folder: the label shown and the file are the same
// text, so it must be a valid file name everywhere the game runs. Letters of any language are allowed.
// The code points of `s`, or nothing when it is not valid UTF-8 (overlong forms and surrogates refused).
[[nodiscard]] std::optional<std::vector<char32_t>> decode_utf8(std::string_view s);
inline constexpr std::size_t kMaxSaveNameChars = 60;
struct NameCheck {
    bool ok = false;
    std::string name;    // trimmed
    std::string reason;  // why it is refused, in words
};
[[nodiscard]] NameCheck check_save_name(std::string_view text);
// `dir`/<name>.json, built from UTF-8 (never through the system's code page).
[[nodiscard]] std::filesystem::path save_path(const std::filesystem::path& dir, const std::string& name);
// A path as UTF-8 text, for the interface and the logs.
[[nodiscard]] std::string utf8_path(const std::filesystem::path& path);
// The save in `saves` whose file is <name>.json, letters compared without case (the file systems of Windows and macOS
// do not tell "Roma" from "roma").
[[nodiscard]] std::optional<std::size_t> find_save_named(const std::vector<sim::SaveInfo>& saves, const std::string& name);
// A name to start from: the state played and the date in the game ("Repubblica di Venezia 1446-03-01").
[[nodiscard]] std::string suggest_save_name(const std::string& player_name, const std::string& game_date);

// --- the list ------------------------------------------------------------------------
// Newest: last written first (the file's time, then the time inside it). Name: A-Z. GameDate: the latest date of the
// campaign first. Size: the largest first. A file without the value goes after the ones that have it.
enum class SaveSort { Newest, Scenario, Nation, Name, GameDate, Size };
enum class SaveFilter { All, Manual, Automatic };
struct SaveQuery {
    std::string text;  // name, state, scenario or file; case and accents ignored
    SaveSort sort = SaveSort::Newest;
    SaveFilter filter = SaveFilter::All;
};
// Indices into `saves`, sorted and filtered. Files that cannot be loaded are kept whatever the filter (a problem is
// never hidden by it), after the others; the search applies to them as to the others.
[[nodiscard]] std::vector<std::size_t> arrange_saves(const std::vector<sim::SaveInfo>& saves, const SaveQuery& query);
// What "Continua" opens: the most recent save that can be loaded (never a damaged file because it is the newest).
[[nodiscard]] std::optional<std::size_t> continue_save(const std::vector<sim::SaveInfo>& saves);

// --- compatibility (phase 4.3) -------------------------------------------------------
// What the list says of a file: whether it opens, and how. From read_save_info and the registry of migrations
// (sim::save_migrations): nothing is guessed.
enum class SaveStatus {
    Checking,     // phase 4.4: still being read by the catalog's thread
    Current,      // the format of this version: opens as it is
    Migrated,     // an older format: converted in memory when loaded, the file untouched
    Warnings,     // an older format whose conversion has a documented limit (a step with may_warn)
    Unsupported,  // a newer or unknown format, or its scenario is not in the game: not loadable
    Invalid,      // damaged, not a save, changed after writing, or its conversion fails: not loadable
};
struct Compatibility {
    SaveStatus status = SaveStatus::Invalid;
    int format = 0;                     // the format written in the file; 0 = unknown
    std::string label;                  // "Compatibile", "Compatibile con migrazione", ...
    std::string detail;                 // one sentence: what happens on loading, or why it cannot
    std::vector<std::string> warnings;  // the limits of the steps it goes through, in the registry's words
};
[[nodiscard]] Compatibility save_compatibility(const sim::SaveInfo& save);

// --- deleting (phase 4.3) ------------------------------------------------------------
// Deletes `file`, a save the player chose: only a regular *.json file directly inside `dir` (both compared as canonical
// paths), never a directory, a link or anything outside the folder. Nothing goes with it (its .bak copy and its picture
// stay). False, with `error` in words, when it is refused or the system refuses it: the file is then as it was.
bool delete_save(const std::filesystem::path& dir, const std::filesystem::path& file, std::string& error);
// "10,6 MB", "412 KB", "812 byte".
[[nodiscard]] std::string size_label(std::uintmax_t bytes);

// --- words ---------------------------------------------------------------------------
// The name to show: the one given, otherwise the kind ("Salvataggio automatico") or the file.
[[nodiscard]] std::string save_title(const sim::SaveInfo& save);
// "45 min", "3 h 05 min", "meno di un minuto"; "" when not recorded (negative).
[[nodiscard]] std::string format_play_time(std::int64_t seconds);
// "30/11/2026 15:13" in the local time of the computer, from the UTC time written in the file; the text as it is when it
// cannot be read.
[[nodiscard]] std::string local_time_label(const std::string& iso_utc);

// --- the scan of the folders (phase 4.4) ---------------------------------------------------------------------------
// Changes when the file is written again: its last write time and its size.
[[nodiscard]] std::uint64_t file_stamp(const std::filesystem::path& file);
// Phase 4.9B: what a file holds, by its bytes and not by its date: there or not, its size and a 64-bit FNV-1a of its
// content. A file that cannot be read compares unequal to every version (`readable` false): it is never taken as known.
struct FileVersion {
    bool exists = false, readable = true;
    std::uint64_t size = 0, hash = 0;
    bool operator==(const FileVersion&) const = default;
};
[[nodiscard]] FileVersion file_version(const std::filesystem::path& file);
// Phase 4.9: a write never replaces, unseen, a file another session wrote. `expected` is the version this session knows
// (the one it loaded, wrote, or asked the player about; exists false = no file there). False, with the conflict in words,
// when the file is no longer that one.
[[nodiscard]] bool save_unchanged(const std::filesystem::path& file, const FileVersion& expected, std::string& error);

// Phase 4.9B: an exclusive lock between processes on `file` (created if missing, with its folder). Released by the
// destructor, and by the system when the process ends, even killed. Windows: the file opened with no sharing and deleted
// on close; elsewhere flock (compiled, not run on this project's machines).
class ProcessLock {
public:
    ProcessLock(const ProcessLock&) = delete;
    ProcessLock& operator=(const ProcessLock&) = delete;
    ~ProcessLock();
    // nullptr when another process still holds it after `wait_ms` (0: one try).
    [[nodiscard]] static std::unique_ptr<ProcessLock> acquire(const std::filesystem::path& file, int wait_ms);

private:
    ProcessLock() = default;
    std::intptr_t handle_ = -1;
};
// The lock of a saves folder, held by every session of the game while a save of it is checked and written.
inline constexpr const char* kWriteLockFile = ".aeternum-write.lock";
// Phase 4.9B: a manual or quick save written under the folder's lock: the file is checked against `expected` (when
// given) and written in the same hold, so no other session of the game can write it in between. `written`: its version
// after the write. False, with the reason, when the lock is not had in time, the file changed, or the write failed;
// nothing is written then.
[[nodiscard]] bool write_save_guarded(const std::string& text, const std::filesystem::path& file, const std::optional<FileVersion>& expected,
                                      FileVersion& written, std::string& error, int wait_ms = 10000);
// The catalog's cache: a file read once (sim::read_save_info, which reads and checks all of it) is not read again while
// its stamp stays the same. New or changed files are listed as being checked (SaveInfo::checking) and returned to be
// read, on another thread (SaveScan::read touches nothing but the files). The cache only spares reading for the list: a
// load always reads and checks the file again (sim::load_save), so a file changed after the check never loads unchecked.
class SaveScan {
public:
    using Entry = std::pair<std::uint64_t, sim::SaveInfo>;  // stamp when read, what was read
    struct Pass {
        std::vector<sim::SaveInfo> listed;                                   // every *.json of the folders
        std::vector<std::pair<std::filesystem::path, std::uint64_t>> unread;  // to read, with the stamp seen now
    };
    // The *.json regular files of ~/Desktop/aeternum (not deeper). Files gone are forgotten.
    [[nodiscard]] Pass list(const std::vector<std::filesystem::path>& dirs);
    [[nodiscard]] static std::vector<std::pair<std::string, Entry>> read(const std::vector<std::pair<std::filesystem::path, std::uint64_t>>& unread,
                                                                        const std::filesystem::path& root);
    void store(std::vector<std::pair<std::string, Entry>> read);
    [[nodiscard]] std::size_t size() const { return cache_.size(); }

private:
    std::map<std::string, Entry> cache_;  // by utf8 path
};

}  // namespace aeternum::game

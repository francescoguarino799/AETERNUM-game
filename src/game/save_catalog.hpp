#pragma once
// Saves as the interface shows them (GUI phase 2.13, docs/reports/gui/PHASE_2_13_SAVE_SYSTEM.md and _LOAD_SYSTEM.md):
// the names a player can give, the kind of each save, the list sorted, searched and filtered, the save "Continua"
// opens, the slot of the next automatic save. Pure logic over sim::SaveInfo: no SDL, no file is written here.

#include <cstddef>
#include <cstdint>
#include <filesystem>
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

// The files the game writes by itself: automatic saves rotate over kAutosaveSlots files, the quick save is one file.
inline constexpr int kAutosaveSlots = 3;
inline constexpr const char* kQuickSaveFile = "quicksave.json";

// --- names ---------------------------------------------------------------------------
// A name the player types becomes the file `<name>.json` in the saves folder: the label shown and the file are the same
// text, so it must be a valid file name everywhere the game runs. Letters of any language are allowed.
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
enum class SaveSort { Newest, Scenario, Nation };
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
// The file of the next automatic save: a free slot (autosave-1.json ... autosave-N.json), otherwise the oldest slot
// that holds a valid save. "" when every slot holds a file that cannot be loaded: those are never overwritten.
[[nodiscard]] std::string autosave_file(const std::vector<sim::SaveInfo>& saves, int slots = kAutosaveSlots);

// --- words ---------------------------------------------------------------------------
// The name to show: the one given, otherwise the kind ("Salvataggio automatico") or the file.
[[nodiscard]] std::string save_title(const sim::SaveInfo& save);
// "45 min", "3 h 05 min", "meno di un minuto"; "" when not recorded (negative).
[[nodiscard]] std::string format_play_time(std::int64_t seconds);
// "30/11/2026 15:13" in the local time of the computer, from the UTC time written in the file; the text as it is when it
// cannot be read.
[[nodiscard]] std::string local_time_label(const std::string& iso_utc);

}  // namespace aeternum::game

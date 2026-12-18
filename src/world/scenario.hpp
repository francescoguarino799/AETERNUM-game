#pragma once
// Phase 4.5: a historical scenario as the engine reads it (docs/campaigns.md). Three things are kept apart:
//   - the scenario: data/campaigns/<id>/scenario.json (the manifest) and the modules it names, never written by the game;
//   - the campaign: the sim::Simulation built from it (sim::start_scenario), which then lives on its own;
//   - the save: the state of a campaign (sim/save.hpp), restored as it is and never rebuilt from the scenario.
// This file reads and checks a scenario; it builds nothing and knows nothing of the simulation.

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "world/campaign.hpp"

namespace aeternum::world {

struct WorldMap;

// The version of the manifest's schema this engine reads. Another version is refused: it is never read as this one.
// When a schema 2 comes, its reader goes beside this one (parse_scenario_manifest) and the save migrations of phase 4.2
// stay out of it: a scenario is not a save.
inline constexpr int kScenarioSchema = 1;

enum class ScenarioSeverity { Error, Warning, Info };  // Error: the scenario cannot start; Warning: it starts, with a known limit

struct ScenarioFinding {
    ScenarioSeverity severity = ScenarioSeverity::Error;
    std::string code;     // stable, e.g. "scenario.date_invalid"
    std::string message;  // readable, with the element it is about
};

struct ScenarioReport {
    std::vector<ScenarioFinding> findings;
    void error(std::string code, std::string message) { findings.push_back({ScenarioSeverity::Error, std::move(code), std::move(message)}); }
    void warn(std::string code, std::string message) { findings.push_back({ScenarioSeverity::Warning, std::move(code), std::move(message)}); }
    void info(std::string code, std::string message) { findings.push_back({ScenarioSeverity::Info, std::move(code), std::move(message)}); }
    [[nodiscard]] std::size_t count(ScenarioSeverity s) const;
    [[nodiscard]] std::size_t count(std::string_view code) const;
    [[nodiscard]] bool blocked() const { return count(ScenarioSeverity::Error) > 0; }
    [[nodiscard]] const ScenarioFinding* first_error() const;
};

// A module of the scenario: where a part of the starting world comes from. `file` is relative to the repository root.
// source "scenario": the file holds the data; source "rules": the engine generates that part from its rule file.
struct ScenarioModule {
    std::string role;     // politics | territory | diplomacy | military | economy | provenance
    std::string source;   // scenario | rules
    std::string file;
    std::string section;  // the part of the file, when one file holds several modules ("nations", "provinces", ...)
};

struct ScenarioManifest {
    int schema = 0;
    std::string id;           // stable: the directory's name, independent of the displayed name
    std::string name, description;
    std::string start_date;   // YYYY-MM-DD, proleptic Gregorian as the engine counts days
    int data_version = 0;     // of this scenario's data, raised by whoever changes them; not the game's, not the save format
    std::string period;       // displayed, e.g. "1444–1821"
    std::string status;       // of the data: draft | in_review | reviewed
    bool enabled = true;
    std::string geography;    // the world map it is drawn on (repository-relative)
    std::vector<ScenarioModule> modules;
    std::string provenance;   // the general provenance, in words
    std::vector<std::string> limitations;  // known limits, shown with the scenario
    std::vector<std::string> requirements; // rule files it needs
    // Phase 4.6, all optional in schema 1: what the catalog shows without loading the world. A field left out is shown
    // as "non indicato", never filled in.
    std::string kind;               // historical | demo | experimental ("" = not declared: treated as experimental)
    std::string subtitle, summary;  // summary: one or two sentences; description stays the long text
    std::string region;             // the area covered, in words ("Mondo intero", "Penisola italiana e isole")
    std::string coverage;           // what is and is not in the data, in words
    std::string date_precision = "day";  // day | month | year: how much of start_date the sources support
    std::string historical_status;  // verified | partial | reconstruction | approximation | draft | unverified ("" = unverified)
    std::vector<std::string> sources;  // the main sources, in short
    std::optional<int> declared_states, declared_provinces;  // "counts": checked against the data by validate_scenario
    [[nodiscard]] const ScenarioModule* module(std::string_view role) const;
};

// The five natures of a historical datum (phase 4.5 §9), from the kinds of data/provenance (sources/model.hpp):
// attested -> Documented, interpretation -> Reconstruction, estimate -> Approximation, design_choice -> Original, unknown -> Unknown.
enum class DataOrigin { Documented, Reconstruction, Approximation, Original, Unknown };
inline constexpr std::size_t kDataOrigins = 5;
[[nodiscard]] std::string_view origin_label(DataOrigin o);  // "documentato", "ricostruzione", ...

struct ScenarioProvenance {
    bool present = false;
    std::array<std::size_t, kDataOrigins> claims{};  // by DataOrigin
    std::size_t reviewed = 0, draft = 0;             // review status of the claims (verified vs draft/in_review/...)
    std::map<std::string, DataOrigin> fields;        // "nation:VEN/ruler" -> origin; absent = no claim (not verified)
    std::optional<DataOrigin> defaults;              // the file's blanket description of the fields without a claim
    // The origin of a field: its claim, else the file's default, else nullopt (nothing says what it is).
    [[nodiscard]] std::optional<DataOrigin> of(std::string_view subject, std::string_view field) const;
};

// Explicit starting data a scenario may give instead of the rules (schema 1, both optional; world_1444 gives neither).
struct ScenarioArmy {
    std::string owner, province;
    std::map<std::string, int> regiments;  // unit type -> count
};

struct Scenario {
    ScenarioManifest manifest;
    Campaign world;                               // nations, provinces, relations: copied into each new campaign
    std::map<std::string, std::int64_t> treasuries;  // tag -> treasury in the state's own currency, engine units (as in saves)
    std::vector<ScenarioArmy> armies;             // non-empty: they replace the armies the rules would raise
    ScenarioProvenance provenance;
    std::string content_sha256;                   // of the module files, in the order of the manifest
    std::string campaign_sha256;                  // of the campaign file alone, as saves record it (SaveMeta::scenario_sha256)
};

// Reads the manifest. Structural problems go in the report; nullopt only when nothing usable is left.
[[nodiscard]] std::optional<ScenarioManifest> parse_scenario_manifest(std::string_view text, std::string_view context, ScenarioReport& report);

// The directory of scenario `id` under `root` (data/campaigns/<id>).
[[nodiscard]] std::filesystem::path scenario_dir(const std::filesystem::path& root, std::string_view id);

// Manifest, then every module, each file read once. Structural checks only (the map is not needed); the data are
// never corrected: what is wrong is reported and left as it is. nullopt when a required module could not be read.
[[nodiscard]] std::optional<Scenario> load_scenario(const std::filesystem::path& root, std::string_view id, ScenarioReport& report);

// The references: provinces against the map, owners, capitals, dynasties, relations, armies, treasuries, provenance.
// `unit_types`: when given, the army regiments are checked against them (the military rules).
void validate_scenario(const Scenario& scenario, const WorldMap& map, ScenarioReport& report, const std::vector<std::string>* unit_types = nullptr);

// Every manifest under data/campaigns, for a catalog: id, name, date. Two directories with the same id are an error
// for both; a directory without a manifest is reported, not listed.
struct ScenarioEntry {
    std::filesystem::path dir;
    std::optional<ScenarioManifest> manifest;
};
[[nodiscard]] std::vector<ScenarioEntry> scan_scenarios(const std::filesystem::path& root, ScenarioReport& report);

// --- Phase 4.6: the catalog ---------------------------------------------------------------------------------------
// Three statuses kept apart: whether the files load (technical), how well the history is supported (historical), and
// whether the player is offered the scenario (playability, derived from the other two and the manifest's kind).
enum class TechnicalStatus { Unchecked, Loadable, NotLoadable, Incomplete, Unsupported };
enum class HistoricalStatus { Verified, Partial, Reconstruction, Approximation, Draft, Unverified };
enum class Playability { Available, AvailableWithWarnings, InDevelopment, Experimental, Unavailable };
[[nodiscard]] std::string_view technical_label(TechnicalStatus s);    // "caricabile", "non caricabile", ...
[[nodiscard]] std::string_view historical_label(HistoricalStatus s);  // "documentazione verificata", ...
[[nodiscard]] std::string_view playability_label(Playability p);      // "disponibile", "sperimentale", ...
[[nodiscard]] std::string_view kind_label(std::string_view kind);     // "storico", "dimostrativo", "sperimentale", "non dichiarato"
[[nodiscard]] HistoricalStatus historical_status_of(const ScenarioManifest& m);
// The start date at the precision the manifest declares: "1º gennaio 1492", "aprile 1492", "1492".
[[nodiscard]] std::string start_date_label(const ScenarioManifest& m);

struct CatalogEntry {
    std::string id;  // the directory's name: stable, whatever the displayed name
    std::filesystem::path dir;
    std::optional<ScenarioManifest> manifest;
    std::vector<ScenarioFinding> manifest_findings;  // what reading the manifest alone found
    TechnicalStatus technical = TechnicalStatus::Unchecked;
    std::optional<ScenarioReport> validation;        // the full check, once the card has been opened
    std::size_t states = 0, provinces = 0;           // from the data, once validated
    std::string content_sha256;                      // of the modules, once validated
    [[nodiscard]] HistoricalStatus historical() const;
    [[nodiscard]] Playability playability() const;
    [[nodiscard]] std::string name() const;          // the manifest's name, else the id
    [[nodiscard]] std::optional<std::tuple<int, int, int>> start() const;  // real date for sorting; nullopt if unreadable
};

enum class CatalogSort { Date, Name };
enum class CatalogFilter { All, Playable, Historical, NotHistorical };  // NotHistorical: demo and experimental
struct CatalogQuery {
    std::string text;                 // in the name, subtitle or id, without regard to case
    CatalogSort sort = CatalogSort::Date;
    CatalogFilter filter = CatalogFilter::All;
    int from_year = 0, to_year = 0;   // the period: start year within [from, to]; 0 = no bound
};

// The scenarios under data/campaigns, from their manifests only: no module is read, so the list stays light however
// many scenarios there are. A scenario's data are read by validate_entry, when its card is opened.
struct ScenarioCatalog {
    std::vector<CatalogEntry> entries;  // in directory order
    std::vector<ScenarioFinding> findings;  // of the scan: duplicate ids, directories without a manifest
    [[nodiscard]] static ScenarioCatalog scan(const std::filesystem::path& root);
    [[nodiscard]] const CatalogEntry* find(std::string_view id) const;
    [[nodiscard]] CatalogEntry* find(std::string_view id);
    [[nodiscard]] std::vector<const CatalogEntry*> by_name(std::string_view text) const;  // case-insensitive substring
    [[nodiscard]] std::vector<const CatalogEntry*> on_date(std::string_view start_date) const;
    [[nodiscard]] std::vector<const CatalogEntry*> query(const CatalogQuery& q) const;
};

// Loads and checks one scenario of the catalog (load_scenario + validate_scenario), fills its validation, counts and
// technical status. Nothing is cached elsewhere: the result lives in the entry, i.e. in the catalog the caller holds.
void validate_entry(CatalogEntry& entry, const std::filesystem::path& root, const WorldMap& map, const std::vector<std::string>* unit_types = nullptr);

// What the choice of a scenario hands to the next step (the nation, phase 4.7): enough to find the same data again.
struct ScenarioSelection {
    std::string id, start_date, content_sha256;
    int data_version = 0;
    [[nodiscard]] bool empty() const { return id.empty(); }
};
// The selection of a validated, playable entry; nullopt (and why) otherwise.
[[nodiscard]] std::optional<ScenarioSelection> select_scenario(const CatalogEntry& entry, std::string& why_not);

}  // namespace aeternum::world

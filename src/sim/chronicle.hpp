#pragma once
// ED-3.7 (docs/reports/ED_3_7_CHRONICLE_REPORT.md): the memory of the world. One append-only registry of the facts the
// systems record (political events, the territorial chronology, treaties, violations, recognitions, heraldic versions,
// battles, wars, economic crises), each with its source (the domain registry and its id), its provenance and a snapshot
// of the names of the time. The domain registries stay the truth of their domain and the current state stays theirs:
// nothing in the simulation reads the chronicle, it draws no random number and it is not in the checksum.
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "geo/issues.hpp"

namespace aeternum::sim {

class Simulation;
struct GameState;
struct PoliticalEvent;
struct TerritorialEvent;
struct Treaty;
struct TreatyViolation;
struct RecognitionRecord;
struct HeraldicVersion;
struct Battle;
struct Crisis;

// Importance, filterable: 1 minor, 2 normal, 3 important, 4 major, 5 epochal (criteria in data/rules/chronicle.json).
enum ChronicleImportance : int { kMinor = 1, kNormal = 2, kImportant = 3, kMajor = 4, kEpochal = 5 };

struct ChronicleEvent {
    std::uint64_t id = 0;       // permanent; ids grow with (day, order of recording)
    int day = 0;                // serial day of the simulation (1444 is negative)
    std::string category;       // politics | dynasty | states | territory | war | military | diplomacy | economy | society | heraldry | nature | other
    std::string kind;           // the domain's kind ("succession", "cession", "alliance_signed", "battle", ...)
    int importance = kNormal;
    std::string subject;                 // the main state (tag), "" = none
    std::vector<std::string> others;     // other states involved (tags)
    std::vector<std::string> provinces;  // provinces involved (ids, sorted)
    std::uint64_t war = 0;      // chronicle id of the war's declaration (the war's episode), 0 = none
    std::uint64_t treaty = 0;   // ED-3.6 treaty id, 0 = none
    std::string dynasty;        // dynasty id, "" = none
    std::uint64_t episode = 0;  // chronicle id of the first event of the episode it belongs to, 0 = its own
    std::vector<std::uint64_t> related;  // other chronicle events it is linked to
    // Where it comes from: the registry (political | territorial | treaty | treaty_end | violation | recognition | heraldry |
    // battle | war | war_end | crisis | crisis_end | scenario) and the id there (0 = none).
    std::string source;
    std::uint64_t source_id = 0;
    std::string provenance;   // scenario | simulation | player | migration | developer | derived
    std::string reliability;  // documented | reconstruction | unverified | simulated | migrated | incomplete
    std::string cause;        // why, as the domain recorded it (Italian)
    std::string detail;       // what else the domain recorded (Italian), "" = nothing
    std::string reference;    // a source of the data, when the project keeps one ("" = none)
    std::vector<std::pair<std::string, std::string>> names;  // tag -> its name on that day (the snapshot)
    std::vector<std::string> values;  // structured values of the kind (before/after...), read by the title
};

// A part of the history the chronicle cannot hold: what an older registry lost before ED-3.7, or what was never recorded.
struct ChronicleGap {
    std::string source;   // the registry
    std::uint64_t lost = 0;  // records known lost (by their ids), 0 = unknown
    int until = 0;        // serial day: the history before it is incomplete (0 = unknown)
    std::string note;     // in Italian
};

struct ChronicleRules;

struct ChronicleState {
    std::vector<ChronicleEvent> events;  // by id (id = position + 1), append-only, never capped
    std::uint64_t next_id = 1;
    bool built = false;      // the bootstrap and the import of older registries are done
    int migrated_from = 0;   // save format the chronicle was rebuilt from (0 = recorded since the start)
    int recorded_since = 0;  // serial day from which the chronicle records live
    std::map<std::string, std::uint64_t> open_wars;  // "A|B" (sorted) -> chronicle id of its declaration
    std::vector<ChronicleGap> gaps;
    // Derived (rebuilt by index_chronicle, never saved).
    std::unordered_map<std::string, std::uint64_t> by_key;  // "source:id" -> chronicle id
    std::unordered_map<std::string, std::vector<std::uint32_t>> by_state, by_province, by_dynasty;
    std::unordered_map<std::uint64_t, std::vector<std::uint32_t>> by_war, by_treaty, by_episode;
    std::unordered_map<std::uint64_t, std::vector<std::uint32_t>> by_related;  // event id -> events that link to it
    std::vector<std::string> search;  // by position: lowercase title and names, for the text search
    // Transient: the rules (installed), the import in progress, the weight of the states on a day (importance only).
    std::shared_ptr<const ChronicleRules> rules;
    bool importing = false;
    bool indexed = false;  // the derived indices match the events (false after loading, until install)
    mutable int weights_day = 0;
    mutable bool weights_valid = false;
    mutable long long world_development = 0;
    mutable std::unordered_map<std::string, long long> development;
};

struct ChronicleRules {
    int battle_min_men = 6000;        // engaged on both sides: smaller battles are not history
    int battle_great_men = 30000;     // a battle this large is important
    int great_power_permille = 10;    // a state with this share of the world's development is a great power (ED-3.7B: was 25)
    int major_cession_provinces = 5;  // a cession of this many provinces is important
    int world_war_states = 8;         // a war episode with this many states is epochal
    // ED-3.7B: importance by scope (thousandths of the world's development).
    int major_transfer_permille = 5;    // provinces changing owner in one event: major
    int epochal_transfer_permille = 15; // ... epochal (only the territorial event: its peace and its war at most major)
    int major_state_permille = 5;       // a state founded, freed, restored, unified or ended of this weight: major
    int epochal_state_permille = 15;    // ... epochal
    int great_war_states = 4;           // a war that ends with this many states in it: important
    int long_war_years = 5;             // a war that lasted this long: one level more (at most major)
    bool record_occupations = true;   // occupations and liberations of single provinces (minor)
    std::map<std::string, int> importance;  // "category:kind" or "kind" -> importance (overrides the defaults)
};
[[nodiscard]] ChronicleRules load_chronicle_rules(const std::filesystem::path& file, geo::IssueLog& log);

// --- recording --------------------------------------------------------------------------------------------------------

// Records `e` (id and order set here) unless an event with the same source key exists: returns its id. Before the
// chronicle is built (no engine, the systems still installing) it records nothing and returns 0.
std::uint64_t publish(GameState& state, ChronicleEvent e);
// The publishers the domain registries call when a fact is recorded (each a no-op until the chronicle is built).
void chronicle_political(GameState& state, const PoliticalEvent& e);
void chronicle_territorial(GameState& state, const TerritorialEvent& e);
void chronicle_treaty_signed(GameState& state, const Treaty& t);
void chronicle_treaty_ended(GameState& state, const Treaty& t);
void chronicle_violation(GameState& state, const TreatyViolation& v);
void chronicle_recognition(GameState& state, const RecognitionRecord& r);
void chronicle_heraldry(GameState& state, const HeraldicVersion& v);
void chronicle_battle(GameState& state, const Battle& b, bool attacker_won, int attacker_men, int defender_men);
void chronicle_crisis(GameState& state, const Crisis& c, bool ended);
// Opened and closed wars against the relations of the campaign (the truth); the daily system calls it.
void observe_wars(GameState& state);

// The bootstrap (the situation of the scenario, never a founding of every state) and the import of the registries that
// exist (a campaign of an older format: provenance "migration", the gaps declared). Idempotent; then the chronicle records live.
void build_chronicle(GameState& state, int migrated_from = 0);
// The derived indices, from the events (after loading, or to check them).
void index_chronicle(GameState& state);
// The rules, the daily system "chronicle" (wars), the build. Installed last: it reads what the other systems recorded.
void install_chronicle(Simulation& simulation, std::shared_ptr<const ChronicleRules> rules);
[[nodiscard]] const ChronicleRules& chronicle_rules(const GameState& state);

// --- reading ----------------------------------------------------------------------------------------------------------

struct ChronicleQuery {
    int from = 0, to = 0;  // serial days, both inclusive; from > to or both 0 = any
    std::vector<std::string> categories;  // empty = any
    int min_importance = 0;
    std::string state, province, dynasty, provenance;  // "" = any
    std::uint64_t war = 0, treaty = 0, episode = 0;
    std::string text;  // case-insensitive, in titles and names ("" = any)
    bool newest_first = false;
};
struct ChroniclePage {
    std::vector<const ChronicleEvent*> events;
    std::size_t total = 0;  // matching events
};
[[nodiscard]] ChroniclePage query_chronicle(const GameState& state, const ChronicleQuery& q, std::size_t offset, std::size_t limit);
[[nodiscard]] const ChronicleEvent* chronicle_event(const GameState& state, std::uint64_t id);
// Readable title from the event alone (the names of its day): never raw ids.
[[nodiscard]] std::string chronicle_title(const GameState& state, const ChronicleEvent& e);
[[nodiscard]] std::string chronicle_name(const ChronicleEvent& e, const std::string& tag);  // the snapshot, else a readable fallback
[[nodiscard]] std::string chronicle_category_name(const std::string& category);
[[nodiscard]] std::string chronicle_importance_name(int importance);
[[nodiscard]] std::string chronicle_provenance_name(const std::string& provenance);
[[nodiscard]] std::string chronicle_reliability_name(const std::string& reliability);
[[nodiscard]] const std::vector<std::string>& chronicle_categories();

// The political map at a day, from the territorial chronology: owner and controller of each province as recorded.
struct PastMap {
    int day = 0;
    std::map<std::string, std::string> owner, controller;  // only provinces whose holder differs from today's
    bool complete = false;  // the territorial chronology covers everything from that day to today
    int covered_from = 0;   // the earliest day the reconstruction is sure of
    std::string note;       // what is missing, in Italian
};
[[nodiscard]] PastMap past_map(const GameState& state, int day);

// Invariants of the chronicle (called by check_invariants).
void check_chronicle(const GameState& state, std::vector<std::string>& out);

}  // namespace aeternum::sim

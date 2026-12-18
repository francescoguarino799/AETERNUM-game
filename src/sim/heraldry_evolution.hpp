#pragma once
// ED-3.4 (docs/reports/phase-ed-3.4/ED_3_4_REPORT.md): the evolution of the heraldic identity of states.
//   - ONE identity system: the states are those of world::Campaign::nations, their political identity StateIdentity
//     (phase 3.1); the heraldic identity (GameState::heraldry) is a record beside them, keyed by its own permanent id,
//     with versions that are never rewritten. The scenario's symbols stay those of the registry data/heraldry
//     (referenced by entity id: no asset is copied, changed or replaced).
//   - It never decides anything of the simulation: it READS the structured political events (phase 3.1, ED-3.2, ED-3.3)
//     once, in order, and turns them into heraldic versions by explicit rules (data/rules/heraldry.json). Ownership,
//     governments, houses, relations, armies and money are never touched; it is not in the checksum.
//   - Original identities are composed from the controlled catalogue data/heraldry/catalog.json (heraldry::generate):
//     deterministic (state, campaign seed, purpose), checked for the catalogue's rules and for likeness to every active
//     identity (stricter with predecessors and sibling successors).
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "geo/issues.hpp"
#include "heraldry/composition.hpp"
#include "sim/simulation.hpp"
#include "sim/statehood.hpp"

namespace aeternum::sim {

// What a change of regime does to the heraldry: the first rule that matches wins (data/rules/heraldry.json).
struct HeraldryRegimeRule {
    std::string to;                       // a regime id ("" = any)
    std::string from_family, to_family;   // monarchy | republic | other ("" = any)
    bool same_family = false;             // matches only when the family does not change
    std::string action;                   // none | institutional_variant | new_emblem | restore_or_variant
    std::string why;                      // in Italian, shown in the chronology
};
// What the registry says of a scenario state's symbol, read once by the engine (the simulation never decodes images).
struct HeraldryBase {
    std::string tradition;   // shield | banner | seal | roundel (from the kind of the primary symbol)
    std::string provenance;  // historical | reconstruction | original | generated (from the design type; ED-3.9)
    bool flag = false;       // the record has a documented flag of the state
    bool dynastic = false;   // the record has a symbol of the ruling house
    std::string dynastic_provenance;
};
struct HeraldryRules {
    int provisional_months = 12;
    double max_global = 0.85, max_related = 0.70;  // likeness allowed with any active identity / with related states
    int attempts = 24;
    std::map<std::string, std::string> ornaments;  // regime id or family -> crown | wreath | swords
    bool dynastic_inescutcheon = true;
    std::vector<HeraldryRegimeRule> regime_change;
    std::map<std::string, std::string> founding;   // origin -> movement | derived | original | union | restored
    std::string claimed = "claimed";               // method of a successor that claims continuity
    std::vector<std::string> movement_events;      // political events that give a movement its symbol
    heraldry::Catalog catalog;
    std::map<std::string, HeraldryBase> base;      // by registry entity id
};
// The rules, the catalogue and what the registry says of the scenario's symbols.
[[nodiscard]] std::optional<HeraldryRules> load_heraldry_rules(const std::filesystem::path& rules_file, const std::filesystem::path& catalog_file,
                                                               const std::filesystem::path& registry_file, geo::IssueLog& log);

// The identities at the start (or of a save made before ED-3.4): one per state of the registry of nations, its first
// version from the registry (scenario states) or from what ED-3.3 recorded (states born in play). Nothing if built.
void build_heraldry(GameState& state, const HeraldryRules& rules, const StatehoodRules* statehood);
// Reads the political events recorded since the last call and applies the rules; checks the provisional versions once
// a month. Returns the number of versions adopted.
int heraldry_update(GameState& state, const HeraldryRules& rules, const StatehoodRules* statehood);
// Builds (if needed) and adds the daily system "heraldry" (sim/engine.cpp canonical_system_names).
void install_heraldry(Simulation& simulation, std::shared_ptr<const HeraldryRules> rules, std::shared_ptr<const StatehoodRules> statehood);

// --- queries ---------------------------------------------------------------------------------------------------------
[[nodiscard]] const HeraldicIdentity* heraldic_identity(const GameState& state, const std::string& tag);
[[nodiscard]] const HeraldicVersion* current_heraldry(const GameState& state, const std::string& tag);
// Every version of the state's identity, oldest first (a restored state's include the old state's).
[[nodiscard]] std::vector<const HeraldicVersion*> heraldic_history(const GameState& state, const std::string& tag);
// The houses that reigned on the state, oldest first.
[[nodiscard]] std::vector<const DynasticTenure*> dynastic_history(const GameState& state, const std::string& tag);
// The composition shown by a version (empty when it shows an asset or is provisional).
[[nodiscard]] std::optional<heraldry::Composition> composition_of(const HeraldicVersion& version);
// Pairs of states whose active original identities are at least `threshold` alike (the check of the tests and reports).
[[nodiscard]] std::vector<std::pair<std::string, std::string>> similar_identities(const GameState& state, double threshold);
// A digest of the whole heraldic record (determinism checks: same campaign, same digest).
[[nodiscard]] std::uint64_t heraldry_digest(const GameState& state);
// Labels in Italian.
[[nodiscard]] std::string provenance_label(const std::string& provenance);
[[nodiscard]] std::string change_label(const std::string& change);
[[nodiscard]] std::string version_code(std::uint64_t id);  // "H12"

}  // namespace aeternum::sim

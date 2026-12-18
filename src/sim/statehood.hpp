#pragma once
// Phase 3.1 (docs/reports/phase-3.1/PHASE_3_1_REPORT.md): the state apart from its government, its house and its name.
//   - The STATE is its tag: permanent, never its name. Its identity (StateIdentity) keeps the short name, the title, the
//     names it bore, its symbolic identity, its ideology and the government in office.
//   - The GOVERNMENT is the regime of sim/politics (institutions, factions, coalition) with an id and a day of taking
//     office: a new one opens with every change of regime, of head or of coalition (political_events.hpp).
//   - The HOUSE is a Dynasty, the ruler a Character of the Court (sim/dynasty): a succession or the end of a house never
//     ends the state.
//   - The NAME: the current official name is world::Nation::name (its only owner); a change goes through rename_state.
// The rules (data/rules/statehood.json) classify the regimes, list the only changes of regime allowed and their
// requirements, and the ideologies with the year each becomes available. Nothing here is random.
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "geo/issues.hpp"
#include "sim/dynasty.hpp"
#include "sim/economy.hpp"
#include "sim/politics.hpp"
#include "sim/simulation.hpp"

namespace aeternum::sim {

struct RegimeInfo {
    std::string id, family, label, legitimation, succession, law;  // family: monarchy | republic | other
    std::vector<std::string> limits;
    bool documented_1444 = false;
};
struct TransitionRule {
    std::string id, to, kind, label;  // kind: regime | institution
    std::vector<std::string> from;    // regimes it starts from; "*" = any
    int min_legitimacy = -1, max_legitimacy = -1, min_centralization = -1001, min_army_loyalty = -1;
    std::int64_t min_stability = -1000000;
    int crisis_min = 0, from_year = 0;
    bool no_crisis = false;
    std::int64_t cost_stability = 0;
    int cost_legitimacy = 0;
    std::string dynasty = "keep";  // keep | deposed | new_head
    bool rename = false, action = false;  // action: offered to the player as a decision
};
struct Ideology {
    std::string id, name, reference;
    int from_year = 0;
    std::vector<std::string> families;
};
struct StatehoodRules {
    std::map<std::string, RegimeInfo> regimes;
    std::map<std::string, std::pair<std::string, std::string>> titles;  // family -> (title, pattern with {short})
    std::vector<std::string> short_prefixes;
    std::vector<TransitionRule> transitions;
    std::vector<Ideology> ideologies;
    std::map<std::string, std::string> default_ideology;  // family or regime id -> ideology id
    std::map<std::string, int> dynastic_legitimacy;        // claim -> thousandths
    [[nodiscard]] const RegimeInfo* regime(const std::string& id) const;
    [[nodiscard]] const TransitionRule* transition(const std::string& id) const;
    [[nodiscard]] const Ideology* ideology(const std::string& id) const;
};
// data/rules/statehood.json; every regime of `politics` must be classified, and every transition must lead to one.
[[nodiscard]] std::optional<StatehoodRules> load_statehood_rules(const std::filesystem::path& file, const PoliticsRules* politics, geo::IssueLog& log);

// --- the identity of the states -------------------------------------------------------------------------------
// The short name read from an official name of the dataset ("Regno di Francia" -> "Francia"), "" when the name has
// another form: derived, never invented.
[[nodiscard]] std::string derive_short_name(const StatehoodRules& rules, const std::string& official);
// Identities of the states that have none (a new game, a save before phase 3.1) with the government in office of each.
void build_identities(GameState& state, const StatehoodRules& rules);
void install_statehood(Simulation& simulation, std::shared_ptr<const StatehoodRules> rules);

// --- queries ----------------------------------------------------------------------------------------------------
[[nodiscard]] const StateIdentity* identity_of(const GameState& state, const std::string& tag);
// The claim of the reigning house in thousandths (data/rules/statehood.json "dynastic_legitimacy"), -1 without a court.
[[nodiscard]] int dynastic_legitimacy_of(const GameState& state, const StatehoodRules& rules, const std::string& tag);
// What the state is now: "exists" (holds provinces) | "without_territory" | "exile" (ED-3.3: lost its land in play,
// its ruler lives) | "dissolved".
[[nodiscard]] std::string existence(const GameState& state, const std::string& tag);
// How power is handed on now: primogeniture | agnatic | elective | designated | contested (a running contest) |
// term | clerical | collective | appointed (from the regime when there is no throne).
[[nodiscard]] std::string succession_method(const GameState& state, const StatehoodRules& rules, const std::string& tag);
[[nodiscard]] const RegimeInfo* regime_info_of(const GameState& state, const StatehoodRules& rules, const std::string& tag);
// Every transition of the rules that starts from the state's regime, allowed or not and why (in Italian).
struct TransitionOption {
    const TransitionRule* rule = nullptr;
    bool allowed = false;
    std::string reason;
};
[[nodiscard]] std::vector<TransitionOption> transitions_for(const GameState& state, const StatehoodRules& rules, const std::string& tag);
[[nodiscard]] ActionResult can_transition(const GameState& state, const StatehoodRules& rules, const std::string& tag, const std::string& transition);
// Ideologies a government of this family may hold in this year.
[[nodiscard]] std::vector<const Ideology*> available_ideologies(const StatehoodRules& rules, int year, const std::string& family);

// --- changes ----------------------------------------------------------------------------------------------------
// The change of regime of a rule: costs, the regime and its institutions (politics), the head (by the rule: kept, a
// collective government, a new head), the law of succession, the ideology if the new family excludes it, the name if
// the rule renames and the short name is known. The state, its tag, provinces and relations stay. Every step recorded.
ActionResult apply_transition(GameState& state, const StatehoodRules& rules, const PoliticsRules& politics, const DynastyRules& dynasty,
                              const std::string& tag, const std::string& transition, const std::string& cause);
// A new official name (and short name, title: "" keeps them). The old name goes into the history; the state is the same.
ActionResult rename_state(GameState& state, const std::string& tag, const std::string& official, const std::string& short_name, const std::string& title,
                          const std::string& cause);
// A new orientation of the government: refused if the ideology is not yet available in this year or not for its family.
ActionResult set_ideology(GameState& state, const StatehoodRules& rules, const std::string& tag, const std::string& ideology, const std::string& cause);
// The ruler designates `character` as heir (law "designated"; a living member of the court, not the ruler).
ActionResult designate_heir(GameState& state, const std::string& tag, std::uint64_t character);
// Sets the law of succession of a hereditary throne: male_preference (primogeniture) | agnatic | designated.
ActionResult set_succession_law(GameState& state, const std::string& tag, const std::string& law, const std::string& cause);

}  // namespace aeternum::sim

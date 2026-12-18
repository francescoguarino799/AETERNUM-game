#pragma once
// Internal politics (docs/politics/README.md): every state is governed through
// its own institutions (a royal council and an assembly of estates, a great
// council and a signoria, a chapter, a diet, a divan, a kurultai...), by people
// who belong to families and factions with their own interests. Majorities,
// coalitions and seats use the algorithms ported from ElectoralSim
// (sim/electoral.hpp). Crises come in three levels: a government without a
// majority, a government that loses control, a revolutionary crisis; none follows
// from a number alone, each needs its conditions. Everything is deterministic
// (streams of the campaign's seed) and saved.
//
// Documented rulers stay the dataset's: the political class around them is
// generated and always said to be generated.

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "geo/issues.hpp"
#include "sim/dynasty.hpp"
#include "sim/economy.hpp"
#include "sim/simulation.hpp"

namespace aeternum::sim {

struct FactionRule {
    std::string id, name, kind, rank;
    int weight = 0, families = 0, centralization = 0, tradition = 0, army = 0;
    std::vector<std::string> interests;
    bool excluded = false;
};
struct OfficeRule {
    std::string id, name, honorific;
    std::vector<std::string> factions;  // preferred, in order
};
struct MemberStateRule {
    std::string tag, name;
};
struct BodyRule {
    std::string id, name, kind, selection, method = "dhondt", faction, elector;
    int seats = 0, threshold = 500;
    bool only_with_estates = false;
    std::vector<std::string> factions;
    std::vector<OfficeRule> offices;
    std::vector<MemberStateRule> members;
};
struct RegimeRule {
    std::string id, name, reform_to, centralize_to, overthrow_to;
    bool elections = false, coalitions = false;
    int election_years = 0;
    std::vector<FactionRule> factions;
    std::vector<BodyRule> bodies;
    [[nodiscard]] const FactionRule* faction(const std::string& id) const;
};
struct Era {
    int from = 1444;
    std::string name;
    std::map<std::string, int> weights;  // faction id or kind -> thousandths
};
// A social group and what makes it grow: weights of drivers in thousandths
// (rural, urban, coastal, capital, provinces, centralization, war, army, debt, peace).
struct SocialGroupRule {
    std::string id, name;
    int base = 0;
    std::map<std::string, int> drivers;
    std::vector<std::string> kinds;  // faction kinds that draw their power from it
};
struct NameRules {
    std::string id, pattern = "{given} {surname}", unique, patronymic;
    std::vector<std::string> male, female, noble, common;
    std::map<std::string, std::string> honorifics;
};
struct PoliticsRules {
    // thresholds (thousandths)
    int majority = 500, support_ok = 450, regime_ok = 400, control_lost = 400, revolution_opposition = 800, anti_regime_share = 500;
    int organization_min = 300, mobilization_min = 250, army_loyal = 600, army_deserts = 400, cooldown_years = 10;
    int revolt_months_min = 3, revolt_months_max = 14;
    double cohesion_distance = 0.9;
    // effects
    std::vector<int> tax_crisis{0, 40, 110, 220}, stability_crisis{0, -40, -120, -250};
    int tax_per_centralization = 120, tax_min = 600, tax_max = 1150, desertion_monthly = 25, rebel_men_per_wealth = 30, rebel_men_max_share = 600,
        civil_war_treasury_monthly = 20;
    std::map<std::string, std::string> interests;  // id -> name
    std::vector<Era> eras;
    std::vector<std::pair<int, int>> mortality;
    std::map<std::string, RegimeRule> regimes;
    std::map<std::string, std::string> by_tag, by_type;
    std::vector<std::string> lineage_regions, lineage_types;
    std::map<std::string, std::string> estates;                      // tag -> name of the assembly
    std::map<std::string, std::pair<std::string, int>> republic_heads;  // tag -> title, term in months
    std::vector<SocialGroupRule> society;
    std::map<std::string, std::string> driver_names;  // driver id -> what it is, in Italian
    int urban_development = 7;                         // a province this developed counts as urban
    int society_min = 500, society_max = 2000;         // limits of a group's effect on its factions
    std::map<std::string, NameRules> names;
    std::map<std::string, std::string> name_by_tag, name_by_culture;
    [[nodiscard]] const RegimeRule* regime(const std::string& id) const;
    [[nodiscard]] const Era& era(int year) const;
};
// data/rules/politics.json and data/rules/political_names.json.
[[nodiscard]] std::optional<PoliticsRules> load_politics_rules(const std::filesystem::path& politics, const std::filesystem::path& names, geo::IssueLog& log);

// Regime of a state at the start: by tag, then by kind of polity and region.
[[nodiscard]] std::string regime_of(const PoliticsRules& rules, const world::Nation& nation);

// Builds the polities that do not exist yet (new games, saves before politics)
// and adds the monthly and yearly systems. Needs install_dynasties first.
void install_politics(Simulation& simulation, const PoliticsRules& rules, const DynastyRules& dynasty);
// The same, without a Simulation: what install_politics builds for every state.
void build_polities(GameState& state, const PoliticsRules& rules, const DynastyRules& dynasty);
// One month of politics for one state (the monthly system calls it for each; tests too).
void politics_month(GameState& state, const PoliticsRules& rules, const DynastyRules& dynasty, const std::string& tag);
void politics_year(GameState& state, const PoliticsRules& rules, const DynastyRules& dynasty, const std::string& tag);

// --- queries -------------------------------------------------------------------------------

[[nodiscard]] const Polity* polity_of(const GameState& state, const std::string& tag);
[[nodiscard]] const Faction* faction_of(const Polity& polity, const std::string& id);
// What the opposition wants and can do (docs/politics/README.md, the three levels).
struct OppositionAnalysis {
    int opposition = 0;            // thousandths of the power not supporting the government
    int change_government = 0, reform_regime = 0, overthrow_regime = 0;  // thousandths of the power, by goal
    bool fragmented = false;       // no connected majority among the opposition (ElectoralSim)
    bool capable = false;          // organised and mobilised enough to act
    int organization = 0, mobilization = 0;
    bool revolutionary = false;    // the conditions of a revolutionary crisis are all there
    std::string verdict;           // why, in Italian
};
[[nodiscard]] OppositionAnalysis analyse_opposition(const GameState& state, const PoliticsRules& rules, const std::string& tag);
// Men of the state's armies, and how many would follow the regime.
[[nodiscard]] int army_men(const GameState& state, const std::string& tag);

// --- decisions ---------------------------------------------------------------------------
// Ids: concede:<faction> | repress:<faction> | appoint:<faction> | centralize | elections | coalition
struct PoliticalDecision {
    std::string id, label, consequence;
    bool enabled = false;
    std::string reason;
};
[[nodiscard]] std::vector<PoliticalDecision> political_decisions(const GameState& state, const PoliticsRules& rules, const std::string& tag);
ActionResult political_action(GameState& state, const PoliticsRules& rules, const DynastyRules& dynasty, const std::string& tag, const std::string& id);

// Starts a revolt or revolution of these factions now (the monthly system does it
// when the conditions hold; tests and scripted events may force it). Fails when
// they have no means: "rivolta senza mezzi".
ActionResult start_uprising(GameState& state, const PoliticsRules& rules, const std::string& tag, const std::vector<std::string>& factions, const std::string& goal);
// Ends the running uprising now with the outcome its strength gives (tests).
void resolve_uprising(GameState& state, const PoliticsRules& rules, const DynastyRules& dynasty, const std::string& tag);
// Changes the regime of a state and rebuilds its institutions; families and people stay.
void change_regime(GameState& state, const PoliticsRules& rules, const DynastyRules& dynasty, const std::string& tag, const std::string& regime, const std::string& why);
// Phase 3.1: a new government of the same state under the same regime (a new coalition and its leaders): the state,
// its ruler, its provinces and its relations stay; recorded as a political event.
void replace_government(GameState& state, const PoliticsRules& rules, const DynastyRules& dynasty, const std::string& tag, const std::string& why);
// Phase 3.1: the head of the state after a deposition or a change of regime (`who` 0 or `republic`: no single ruler, a
// collective government with this title). Recorded as a political event; the house's claim is set again by the rules.
void install_head(GameState& state, const std::string& tag, std::uint64_t who, const std::string& title, bool republic);

// The society of a state now: drivers from the game's state, shares of the groups
// (thousandths, summing to 1000). The yearly system smooths them into Polity::society.
struct SocietyDrivers {
    std::map<std::string, int> values;  // driver id -> 0..1000
};
[[nodiscard]] SocietyDrivers society_drivers(const GameState& state, const PoliticsRules& rules, const std::string& tag);
[[nodiscard]] std::vector<int> society_targets(const PoliticsRules& rules, const SocietyDrivers& drivers);
// Recomputes the society of a state (the yearly system does it; tests too).
void update_society(GameState& state, const PoliticsRules& rules, const std::string& tag);

// Why a faction supports or opposes the government: each cause with its weight in
// thousandths of support, the strongest first (the panel's "perché").
[[nodiscard]] std::vector<std::pair<int, std::string>> support_reasons(const GameState& state, const PoliticsRules& rules, const std::string& tag, const std::string& faction);

// Forgets the generated political people dead for more than `years` (their family,
// offices and history stay): saves do not grow for ever. Children keep their family;
// a link to a forgotten father becomes 0.
void prune_political_dead(GameState& state, int years);

// A name of `tradition` for a person of this rank (tests and the generator).
[[nodiscard]] std::string family_name(const PoliticsRules& rules, const std::string& tradition, const std::string& rank, Rng& rng);

}  // namespace aeternum::sim

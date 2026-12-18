#pragma once
// ED-3.2 (docs/reports/phase-ed-3.2/ED_3_2_REPORT.md): rebellions, revolts and civil wars.
//   1. Discontent: every province of a state has a value 0..1000 that moves every month towards what the conditions
//      of the simulation ask (stability, legitimacy, crisis, taxes, occupation, devastation, shortage, wars lost, a
//      contested throne, a recent change of regime, a province ceded by another state, local powers, centralisation,
//      bankruptcy, a disloyal army, revolts next door, the resentment of repression). Each cause is kept with its weight.
//   2. Opposition: connected provinces discontented enough give birth to a movement; it spreads to neighbouring
//      provinces that share its causes, loses those that calm down, merges with a movement of its kind next to it, splits
//      when its provinces fall apart.
//   3. Movement -> insurrection -> civil war: organisation and support raise it; in arms its regiments are armies of
//      sim/military (its side, sim/rebels.hpp), recruited from the development of its provinces, never without end.
//   4. The government represses, arrests, concedes, grants autonomy, negotiates, pardons, accepts; the AI does it for
//      the states it plays, and leads both the armies of the state (a guard stays at the capital) and the rebels'.
//   5. A revolt ends in a victory of the government, of the rebels, a compromise or a stalemate. Since ED-3.3 a movement
//      of independence that wins founds its state (sim/state_formation) when it meets the requirements; any other
//      victory changes the government of the same state. Every step is a PoliticalEvent of phase 3.1.
// Everything is deterministic: the only draws come from the streams of the simulation.
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "geo/issues.hpp"
#include "sim/dynasty.hpp"
#include "sim/economy.hpp"
#include "sim/military.hpp"
#include "sim/movement_graph.hpp"
#include "sim/politics.hpp"
#include "sim/rebels.hpp"
#include "sim/simulation.hpp"
#include "sim/statehood.hpp"

namespace aeternum::sim {

struct StateRules;  // ED-3.3 (sim/state_formation.hpp)

struct RebelCause {
    std::string id, name;
    std::vector<std::string> kinds;
    bool available = true;
    std::string why;  // when not available
    std::map<std::string, int> values;  // the numbers of data/rules/rebellion.json "causes"
    [[nodiscard]] int value(const std::string& key, int fallback = 0) const;
};
struct RebelActionRule {
    std::map<std::string, int> values;
    [[nodiscard]] int value(const std::string& key, int fallback = 0) const;
};
struct RebelKind {
    std::string id, name, title;
    std::vector<std::string> goals;
};
struct RebellionRules {
    int update_months = 1;
    std::map<std::string, int> discontent, thresholds, organization, recruitment, outcomes, regime_factor;
    std::string unit = "infantry";
    std::vector<RebelCause> causes;
    std::map<std::string, RebelActionRule> actions;
    int cooldown_months = 6;
    std::map<std::string, RebelKind> kinds;
    std::map<std::string, std::string> goals;  // id -> Italian
    [[nodiscard]] const RebelCause* cause(const std::string& id) const;
    [[nodiscard]] int get(const std::map<std::string, int>& m, const std::string& key) const;
};
[[nodiscard]] std::optional<RebellionRules> load_rebellion_rules(const std::filesystem::path& file, geo::IssueLog& log);

// What the system reads. Military rules and the graph are needed for armies; without them a movement still forms,
// spreads (with the graph) and is dealt with politically, but never takes up arms.
struct RebellionContext {
    const RebellionRules* rules = nullptr;
    const MilitaryRules* military = nullptr;
    const MovementGraph* graph = nullptr;
    const EconomyRules* economy = nullptr;
    const PoliticsRules* politics = nullptr;
    const DynastyRules* dynasty = nullptr;
    const StatehoodRules* statehood = nullptr;
    const StateRules* states = nullptr;  // ED-3.3: with it a movement of independence that wins founds its state
};

// The monthly system "rebellion" and the daily "rebel_orders" (orders of the armies of revolts, every 5 days). The rules
// held by value are copied; null pointers leave their part out (see RebellionContext).
void install_rebellion(Simulation& simulation, const RebellionRules& rules, const MilitaryRules* military, std::shared_ptr<const MovementGraph> graph,
                       const EconomyRules* economy, const PoliticsRules* politics, std::shared_ptr<const DynastyRules> dynasty,
                       std::shared_ptr<const StatehoodRules> statehood, const StateRules* states = nullptr);

// --- the steps of a month (the system runs them in this order; tests call them one by one) -----------------------
void update_discontent(GameState& state, const RebellionContext& context);
void update_movements(GameState& state, const RebellionContext& context);  // birth, spread, organisation, stages, outcomes
void government_ai(GameState& state, const RebellionContext& context);     // the states the AI plays
void rebel_orders(GameState& state, const RebellionContext& context);      // the armies of revolts and of the states against them

// --- queries ------------------------------------------------------------------------------------------------------
[[nodiscard]] int discontent_of(const GameState& state, const std::string& province);
// The movements of a state, active first then by id.
[[nodiscard]] std::vector<const RebelMovement*> movements_of(const GameState& state, const std::string& tag, bool active_only = true);
[[nodiscard]] int rebel_men(const GameState& state, const RebelMovement& movement);
[[nodiscard]] int rebel_regiments(const GameState& state, const RebelMovement& movement);
[[nodiscard]] std::vector<std::string> provinces_held_by(const GameState& state, const RebelMovement& movement);
[[nodiscard]] int state_men(const GameState& state, const std::string& tag);
// ED-3.2B: the men of the state standing on its own provinces, the forces a civil war is fought with this month (an army
// besieging abroad counts again as soon as it comes home: no penalty for being at war).
[[nodiscard]] int home_men(const GameState& state, const std::string& tag);
// The men a movement in arms may keep now (data/rules/rebellion.json "recruitment").
[[nodiscard]] int rebel_capacity(const GameState& state, const RebellionContext& context, const RebelMovement& movement);
[[nodiscard]] const CivilWar* civil_war_of(const GameState& state, const std::string& tag);  // the one running, or nullptr
[[nodiscard]] bool in_civil_war(const GameState& state, const std::string& tag);
[[nodiscard]] bool has_armed_movement(const GameState& state, const std::string& tag);
// Movements that won an autonomy and want independence: what ED-3.3 will read to found states.
[[nodiscard]] std::vector<const RebelMovement*> independence_candidates(const GameState& state);
[[nodiscard]] std::string stage_name(const std::string& stage);  // Italian
[[nodiscard]] std::string kind_name(const RebellionRules& rules, const std::string& kind);
[[nodiscard]] std::string cause_name(const RebellionRules& rules, const std::string& cause);

// --- the government's actions ---------------------------------------------------------------------------------------
// Ids: repress | arrest | concede | autonomy | negotiate | amnesty | accept_demands.
struct RebelAction {
    std::string id, label;
    bool enabled = false;
    std::string reason;       // why not, when not enabled
    std::string cost;         // what it costs, in Italian
    std::string requirements;
    std::string consequence;  // what it is expected to do
};
[[nodiscard]] std::vector<RebelAction> rebel_actions(const GameState& state, const RebellionContext& context, const std::string& tag, std::uint64_t movement);
ActionResult rebel_action(GameState& state, const RebellionContext& context, const std::string& tag, std::uint64_t movement, const std::string& action);

// --- changes (the system, the actions; tests may call them to set a scene) ----------------------------------------
// A new movement of `kind` in these provinces of `tag` (the first is its origin), with these causes; returns its id.
std::uint64_t found_movement(GameState& state, const RebellionContext& context, const std::string& tag, const std::string& kind,
                             const std::vector<std::string>& provinces, const std::vector<std::string>& causes);
// The movement takes up arms now: its first regiments in its provinces. Fails without military rules.
ActionResult start_insurrection(GameState& state, const RebellionContext& context, std::uint64_t movement);
// The insurrection becomes a civil war (or joins the one running in the state).
void start_civil_war(GameState& state, const RebellionContext& context, std::uint64_t movement, const std::string& cause);
// Ends a movement in arms: "government" (it is beaten), "rebels" (its goals are carried out), "compromise".
void end_conflict(GameState& state, const RebellionContext& context, std::uint64_t movement, const std::string& outcome, const std::string& why);

}  // namespace aeternum::sim

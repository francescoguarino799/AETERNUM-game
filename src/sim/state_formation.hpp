#pragma once
// ED-3.3 (docs/reports/phase-ed-3.3/ED_3_3_REPORT.md): birth and end of states.
//   - The REGISTRY of states is the one the game already has: world::Campaign::nations (inside GameState). A state founded
//     in play is appended there with a tag "N<number>" (GameState::next_state_number, never reused); a state that ends
//     stays there, with StateIdentity::dissolved set, its identity and its history. The scenario's file is never written.
//   - FOUNDING (found_state) is one transaction: the request is checked whole first (plan_founding: provinces, control,
//     capital, name, tag), then applied; if the world breaks an invariant afterwards, the state before is restored.
//   - Ownership changes only here (and in the treaties of sim/war_peace): owner, controller, armies, recruitments,
//     relations, wars, recognitions and the history of each province change together.
//   - DISSOLUTION ends a state that can no longer go on; a state without land is not dissolved at once (exile).
//   - SUCCESSION, UNIFICATION, RESTORATION, RECOGNITION: each its own operation with its requirements.
// Everything is deterministic: no draw at all (decisions follow rules on values of the simulation).
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "geo/issues.hpp"
#include "sim/diplomacy.hpp"
#include "sim/dynasty.hpp"
#include "sim/economy.hpp"
#include "sim/military.hpp"
#include "sim/movement_graph.hpp"
#include "sim/politics.hpp"
#include "sim/rebellion.hpp"
#include "sim/simulation.hpp"
#include "sim/statehood.hpp"

namespace aeternum::sim {

struct StateNamePattern {
    std::string official, title;
};
struct StateRules {
    int update_months = 1;
    std::string tag_prefix = "N";
    std::map<std::string, int> founding, predecessor_ai, capital, recognition, dissolution, restoration, collapse;
    std::map<std::string, StateNamePattern> names;  // provisional | republic | monarchy | union
    std::string with_leader = "principality", without_leader = "provisional_government";
    std::vector<std::array<std::uint8_t, 3>> colors;
    [[nodiscard]] int get(const std::map<std::string, int>& m, const std::string& key) const;
};
[[nodiscard]] std::optional<StateRules> load_state_rules(const std::filesystem::path& file, geo::IssueLog& log);

// What the operations read. Without politics/dynasty a new state has no institutions (refused); without military rules
// no militia; without the graph no contiguity checks (every requested province is taken as connected).
struct StateContext {
    const StateRules* rules = nullptr;
    const StatehoodRules* statehood = nullptr;
    const PoliticsRules* politics = nullptr;
    const DynastyRules* dynasty = nullptr;
    const EconomyRules* economy = nullptr;
    const MilitaryRules* military = nullptr;
    const MovementGraph* graph = nullptr;
    const RebellionRules* rebellion = nullptr;
    const DiplomacyRules* diplomacy = nullptr;  // opinions for recognition (without: recognition after the wait)
};

// --- founding -------------------------------------------------------------------------------------------------------
struct FoundingRequest {
    std::string from;                    // the state the provinces belong to now
    std::vector<std::string> provinces;  // the territory asked for
    std::vector<std::string> contested;  // provinces claimed but not taken (they stay with `from`, with a claim)
    std::string origin = "secession";    // independence | civil_war | secession | fragmentation | successor | unification | restoration
    std::string source = "agreement";    // independence | war | treaty | agreement | dissolution | fusion | restoration | collapse
    std::uint64_t movement = 0;          // the movement it comes from (its armies, its leader, its history)
    std::uint64_t leader = 0;            // a living character to rule it; 0 = the movement's leader, or none
    std::string capital;                 // "" = chosen by the rules
    std::string name, short_name, title; // "" = from the rules (marked generated)
    std::string name_kind;               // "" = generated (or the restored state's)
    std::string restores;                // a dissolved state it restores
    std::string continuity = "new";      // new | continuing | restored | claimed
    std::string continuity_of;
    std::string cause;                   // why, in Italian
    bool recognized_by_predecessor = false;  // the old state agrees (treaty, agreement, a war it lost): truce, recognition
    bool war_with_predecessor = false;       // the old state refuses: a war of independence starts
    bool militia = false;                    // raise the regiments of the rules (a region that declares itself)
    std::vector<std::uint64_t> armies;       // armies of `from` that pass to the new state by the agreement
    bool fail_after_commit_for_tests = false;  // tests only: makes the commit fail to prove the rollback
};
// The founding checked, nothing changed: whether it can be done and how (tag, capital, name, the provinces it takes).
struct FoundingPlan {
    bool ok = false;
    std::string reason;
    std::string tag, capital, name, short_name, title, name_kind, regime_entity;
    std::vector<std::string> provinces, contested;
    std::uint64_t leader = 0;
    std::array<std::uint8_t, 3> color{128, 128, 128}, second{0, 0, 0};
};
struct ChangeResult {
    bool ok = false;
    std::string reason;
    std::string tag;                 // the state made (founding, restoration, union)
    std::vector<std::string> tags;   // every state made (fragmentation)
};
[[nodiscard]] FoundingPlan plan_founding(const GameState& state, const StateContext& context, const FoundingRequest& request);
ChangeResult found_state(GameState& state, const StateContext& context, const FoundingRequest& request);
// The request a movement makes: the provinces its side holds, those of its own still held by the state that support it
// and touch them (the rest contested), its leader, its civil war's government.
[[nodiscard]] FoundingRequest request_from_movement(const GameState& state, const StateContext& context, const RebelMovement& movement, const std::string& source);
// A movement of independence that won its civil war founds its state, if it meets the requirements (otherwise the
// autonomy of ED-3.2 stays). Its armies become the new state's.
ChangeResult found_from_movement(GameState& state, const StateContext& context, std::uint64_t movement);
// The autonomous regions: independence movements not in arms whose provinces, still of their state, kept the autonomy
// granted by a victory, a compromise or the government (ED-3.2), whatever became of the movement since (it may have ended).
[[nodiscard]] std::vector<const RebelMovement*> autonomous_regions(const GameState& state);
// An autonomous region declares its independence: the old state agrees or fights.
ActionResult can_declare_independence(const GameState& state, const StateContext& context, std::uint64_t movement);
ChangeResult declare_independence(GameState& state, const StateContext& context, std::uint64_t movement);
// The government of a state lets an autonomous region go (the player's decision; the AI's in declare_independence).
ChangeResult grant_independence(GameState& state, const StateContext& context, const std::string& tag, std::uint64_t movement);

// --- dissolution, succession, unification, restoration ---------------------------------------------------------------
struct DissolutionSpec {
    std::string cause;                    // in Italian
    std::string source = "dissolution";   // dissolution | fusion | treaty | collapse
    std::vector<std::string> successors;  // states that take its place
    std::string continuity_to;            // the successor that keeps its legal continuity ("" = none)
    std::string absorbed_by;              // merged into (unification, union of crowns)
};
[[nodiscard]] ActionResult can_dissolve(const GameState& state, const std::string& tag);
// Ends a state with no province left: wars end, alliances, treaties, truces and proposals go, its armies pass to the
// successor with its continuity (or are disbanded), its treasury too; its identity and history stay.
ChangeResult dissolve_state(GameState& state, const std::string& tag, const DissolutionSpec& spec);
// A state breaks up: every group of its provinces becomes a successor state; `continuing` (an index into groups, or -1)
// keeps its tag instead of becoming a new state. Without a continuing group the state is dissolved.
ChangeResult fragment_state(GameState& state, const StateContext& context, const std::string& tag, const std::vector<std::vector<std::string>>& groups,
                            int continuing, const std::string& cause);
// Unification. Modes: "merge" (b joins a, a goes on with its tag and continuity), "new" (both become a new state, both
// dissolved with it as successor). Requires a tie: a union of crowns, a vassal bond, or both opinions at least 100.
[[nodiscard]] ActionResult can_unify(const GameState& state, const StateContext& context, const std::string& a, const std::string& b, const std::string& mode);
ChangeResult unify_states(GameState& state, const StateContext& context, const std::string& a, const std::string& b, const std::string& mode, const std::string& cause);
// A dissolved state restored on provinces of `from`: a new tag, its old name, continuity "restored".
[[nodiscard]] ActionResult can_restore(const GameState& state, const StateContext& context, const std::string& old, const std::vector<std::string>& provinces);
ChangeResult restore_state(GameState& state, const StateContext& context, const std::string& old, const std::string& from, const std::vector<std::string>& provinces,
                           const std::string& cause, const std::string& source);
// The state merged into another by a union of crowns (sim/succession incorporate): dissolved, absorbed by `into`.
void absorb_state(GameState& state, const std::string& tag, const std::string& into, const std::string& cause);

// --- recognition ---------------------------------------------------------------------------------------------------
// Whether `by` recognises `tag`. States of the scenario are recognised by all; a dynamic state only by those in its list.
[[nodiscard]] bool recognizes(const GameState& state, const std::string& by, const std::string& tag);
void set_recognition(GameState& state, const std::string& by, const std::string& tag, bool recognised, const std::string& cause);

// --- capitals ------------------------------------------------------------------------------------------------------
// The capital the rules choose among `provinces` (they must be of `tag` or about to be); "" = none valid.
[[nodiscard]] std::string choose_capital(const GameState& state, const StateRules& rules, const std::string& tag, const std::vector<std::string>& provinces,
                                         const std::string& origin, const std::string& side, const std::string& restores);
// A state whose capital is no longer its own takes another (the most developed province it holds); recorded.
// ED-3.5: also a territorial event (or the capital of the event being built); `source` is the political event's.
bool relocate_capital(GameState& state, const std::string& tag, const std::string& cause, const std::string& source = "dissolution");

// --- the month ---------------------------------------------------------------------------------------------------
// Steps: states that lost their land (exile, annexation recorded), dissolutions by the rules, declarations of
// independence, collapses, recognitions, capitals no longer owned.
void states_month(GameState& state, const StateContext& context);
// The monthly system "states" (after "rebellion"); the rules held are copied.
void install_states(Simulation& simulation, const StateRules& rules, std::shared_ptr<const StatehoodRules> statehood, const PoliticsRules* politics,
                    std::shared_ptr<const DynastyRules> dynasty, const EconomyRules* economy, const MilitaryRules* military,
                    std::shared_ptr<const MovementGraph> graph, const RebellionRules* rebellion, const DiplomacyRules* diplomacy);

// --- queries -------------------------------------------------------------------------------------------------------
[[nodiscard]] std::string new_state_tag(const GameState& state);
// exists | without_territory | exile | dissolved
[[nodiscard]] std::string state_status(const GameState& state, const std::string& tag);
[[nodiscard]] std::vector<std::string> dynamic_states(const GameState& state);
[[nodiscard]] std::vector<std::string> dissolved_states(const GameState& state);
[[nodiscard]] std::vector<std::string> states_named(const GameState& state, const std::string& name);  // official or short, any time
[[nodiscard]] std::vector<std::string> states_of_origin(const GameState& state, const std::string& origin);
// Provinces the state owned at some point of the game (owner changes recorded in province_history).
[[nodiscard]] std::vector<std::string> former_territory(const GameState& state, const std::string& tag);
// The ED-3.3 events of a state (and of those it came from), oldest first: its path movement -> state.
[[nodiscard]] std::vector<const PoliticalEvent*> state_chronicle(const GameState& state, const std::string& tag);
[[nodiscard]] std::string origin_name(const std::string& origin);       // Italian
[[nodiscard]] std::string status_name(const std::string& status);       // Italian
[[nodiscard]] std::string continuity_name(const std::string& continuity);  // Italian

}  // namespace aeternum::sim

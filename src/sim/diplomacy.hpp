#pragma once
// Diplomacy (docs/diplomacy.md): what a state thinks of another, alliances,
// gifts, war declared with its consequences, white peace by agreement, truces,
// and the diplomacy of the states the player does not govern. Every action has
// its check (the interface shows the reason), its cost and its effect on the
// state of the campaign; the AI uses the same functions. The relations live in
// the campaign (alliance and war are relations like those of the 1444 dataset).

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "geo/issues.hpp"
#include "sim/dynasty.hpp"
#include "sim/economy.hpp"
#include "sim/military.hpp"
#include "sim/movement_graph.hpp"

namespace aeternum::sim {

// ED-3.6 (data/rules/diplomacy.json, block "treaties"): trust, violations, access, guarantees, claims, cooldowns, the
// treaty AI and the weights of territorial continuity. Design values, never historical data.
struct TreatyRules {
    int trust_min = -100, trust_max = 100;
    int trust_violation = -50, trust_broken = -20, trust_kept = 10, trust_honoured = 15, trust_refused = -20;
    int trust_decay_months = 6;          // every this many months trust moves one point towards 0
    int trust_opinion_permille = 500;    // trust's share in the opinion (the part "fiducia")
    int violation_opinion = -60;         // the harmed state's opinion of the violator
    std::vector<int> access_months{60};
    int access_accept_opinion = 20;
    int recognition_accept_opinion = 0;  // an AI state recognises an asker it thinks at least this well of
    int guarantee_months = 120, guarantee_max = 2, guarantee_accept_opinion = 0;
    int guarantee_honour_permille = 800;  // an AI guarantor joins when its men and the guaranteed's are at least this share of the attacker's side
    int claim_cession_years = 25, claim_restoration_years = 25, claim_succession_years = 20;
    int cooldown_refused_months = 24, cooldown_broken_months = 120;
    int rival_opinion = -100;            // at or below: a rival (or a rivalry of the scenario)
    // The treaty AI (system "treaty_ai"): one look every ai_every_months per state, chances in thousandths.
    int ai_every_months = 6, ai_guarantee_chance = 150, ai_access_chance = 500, ai_trade_chance = 100;
    int ai_guarantee_weak_permille = 500, ai_guarantee_threat_permille = 1500;
    int ai_break_alliance_opinion = -40, ai_break_alliance_trust = -30, ai_alliance_min_years = 10;
    // Territorial continuity (sim/territory.hpp): thousandths added to a province's worth in a peace.
    int demand_adjacent_permille = 300, demand_enclave_permille = 600;  // the winner's view of what it asks
    int cost_core_permille = 300, cost_exclave_permille = 250;          // the loser's: dearer next to its capital, cheaper (never free) in an exclave
    int alliance_exclave_bonus = 20, guarantee_enclave_bonus = 20;      // opinion points the AI adds to a partner next to its exclaves
};

struct DiplomacyRules {
    TreatyRules treaties;  // ED-3.6
    std::map<std::string, int> relation_opinion;  // by relation type
    int shared_religion = 15, different_religion = -15, shared_culture = 10, border = -10;
    int opinion_min = -200, opinion_max = 200, decay_monthly = 2;
    std::int64_t declaration_stability = -1000;  // thousandths of a point
    int declaration_opinion = -80;
    bool defensive_allies = true;
    int truce_months = 60;
    int peace_accept_below_score = 25, exhaustion_months = 48;
    int alliance_max = 3, alliance_accept_opinion = 30, alliance_break_opinion = -60;
    Money gift_cost = 10'000;
    int gift_opinion = 20, gift_cap = 100;
    // AI
    int ai_every_months = 3, ai_war_max_opinion = -20;
    Money ai_war_min_treasury = 20'000;
    std::int64_t ai_war_strength_permille = 1600;
    int ai_war_chance = 150, ai_alliance_min_opinion = 30, ai_alliance_chance = 300;
    // Internal politics seen from abroad (docs/politics/README.md): how much weaker a
    // state in a crisis of level 0-3 looks, and in a civil war; a state whose own crisis
    // is above war_max_own_crisis does not start wars.
    std::vector<int> crisis_weakness{0, 0, 150, 250};
    int civil_war_weakness = 400, war_max_own_crisis = 1;
    int ai_peace_after_months = 12, ai_peace_losing_score = -15;
    // Treaties, proposals, denouncements (docs/diplomacy.md, phase of the courts).
    int pact_opinion = 15, pact_accept_opinion = 0, pact_break_stability_permille = -1000, pact_max = 3;
    std::vector<int> pact_months{60, 120};
    int marriage_opinion = 25, marriage_accept_opinion = 10, marriage_max = 2;
    int denounce_opinion = -25;
    int proposal_days = 30, decline_opinion = -10;
    int ai_pact_chance = 150, ai_marriage_chance = 120, ai_player_offer_chance = 250;
    bool structured_peace = false;  // E4.5: the AI's wars end by treaty (sim/war_peace.hpp), not by its white peace
    // E4.5.1: thousandths. A subject's men over its overlord's to rise; less when the overlord is at war elsewhere. A claim's support for its backer to go to war.
    int ai_independence_strength = 800, ai_independence_busy = 400, ai_dynastic_war_support = 500;
    // E4.5.2: how much it likes its overlord, leaving aside what the bond itself adds to the opinion: above this it stays.
    int ai_independence_max_opinion = 0;
    // The rulers' traits push the AI's choices (data/rules/dynasty.json); null: no courts.
    std::shared_ptr<const DynastyRules> dynasty;
};
[[nodiscard]] std::optional<DiplomacyRules> load_diplomacy_rules(const std::filesystem::path& path, geo::IssueLog& log);

// --- opinion ------------------------------------------------------------------------
struct OpinionPart {
    std::string label;  // "alleanza", "stessa religione", "confine comune", "dono"...
    int value = 0;
};
struct Opinion {
    int total = 0;
    std::vector<OpinionPart> parts;  // what makes the total, largest first
};
// What `from` thinks of `to`. `graph` (may be null) gives the common border.
[[nodiscard]] Opinion opinion(const GameState& state, const DiplomacyRules& rules, const MovementGraph* graph, const std::string& from,
                              const std::string& to);
[[nodiscard]] bool borders(const GameState& state, const MovementGraph& graph, const std::string& a, const std::string& b);
// States holding a province next to one of `tag`'s (sorted, without `tag`).
[[nodiscard]] std::vector<std::string> neighbours_of(const GameState& state, const MovementGraph& graph, const std::string& tag);
// Adds `points` to what `from` thinks of `to` because of something done in play.
void change_opinion(GameState& state, const DiplomacyRules& rules, const std::string& from, const std::string& to, int points, int cap = 0);

// --- relations ----------------------------------------------------------------------
[[nodiscard]] bool allied(const GameState& state, const std::string& a, const std::string& b);
[[nodiscard]] std::vector<std::string> allies_of(const GameState& state, const std::string& tag);
[[nodiscard]] const Truce* truce_between(const GameState& state, const std::string& a, const std::string& b);

// War score of `a` against `b`, -100..+100 (docs/diplomacy.md), and the whole
// months the war between them has lasted.
[[nodiscard]] int war_score(const GameState& state, const std::string& a, const std::string& b);
[[nodiscard]] int war_months(const GameState& state, const std::string& a, const std::string& b);

// --- actions (the player's and the AI's) ---------------------------------------------
// An alliance needs the other state's consent: a state governed by the AI decides
// by its opinion; the player's state cannot be asked yet (no proposals to the player).
[[nodiscard]] ActionResult can_propose_alliance(const GameState& state, const DiplomacyRules& rules, const MovementGraph* graph, const std::string& from,
                                                const std::string& to);
ActionResult propose_alliance(GameState& state, const DiplomacyRules& rules, const MovementGraph* graph, const std::string& from, const std::string& to,
                              bool record = true);
[[nodiscard]] ActionResult can_break_alliance(const GameState& state, const std::string& from, const std::string& to);
ActionResult break_alliance(GameState& state, const DiplomacyRules& rules, const std::string& from, const std::string& to, bool record = true);
[[nodiscard]] ActionResult can_send_gift(const GameState& state, const DiplomacyRules& rules, const std::string& from, const std::string& to);
ActionResult send_gift(GameState& state, const DiplomacyRules& rules, const std::string& from, const std::string& to, bool record = true);
// sim::declare_war, then its consequences: stability, the target's opinion, the
// target's allies joining in its defence.
ActionResult declare_war_on(GameState& state, const DiplomacyRules& rules, const MilitaryRules& military, const std::string& from, const std::string& to,
                            bool record = true);
// Whether `who` would accept a white peace from `other` (an AI state's rule), and why not.
[[nodiscard]] ActionResult accepts_peace(const GameState& state, const DiplomacyRules& rules, const std::string& who, const std::string& other);
[[nodiscard]] ActionResult can_propose_peace(const GameState& state, const DiplomacyRules& rules, const std::string& from, const std::string& to);
// A white peace if the other side accepts: sim::make_peace and a truce.
ActionResult propose_peace(GameState& state, const DiplomacyRules& rules, const std::string& from, const std::string& to, bool record = true);

// --- treaties, proposals, history (phase of the courts) -------------------------------------
[[nodiscard]] const Treaty* treaty_between(const GameState& state, const std::string& type, const std::string& a, const std::string& b);
[[nodiscard]] int treaties_of(const GameState& state, const std::string& type, const std::string& tag);  // in force
// A non-aggression pact: both promise no war for `months`; the other state decides by its opinion and its ruler.
[[nodiscard]] ActionResult can_propose_pact(const GameState& state, const DiplomacyRules& rules, const MovementGraph* graph, const std::string& from,
                                            const std::string& to, int months);
ActionResult propose_pact(GameState& state, const DiplomacyRules& rules, const MovementGraph* graph, const std::string& from, const std::string& to, int months,
                          bool record = true);
// Breaking a pact before its term costs the breaker stability and the other's goodwill.
[[nodiscard]] ActionResult can_break_pact(const GameState& state, const std::string& from, const std::string& to);
ActionResult break_pact(GameState& state, const DiplomacyRules& rules, const std::string& from, const std::string& to, bool record = true);
// A royal marriage between two monarchies: lasting goodwill; a war between them ends it.
[[nodiscard]] ActionResult can_propose_marriage(const GameState& state, const DiplomacyRules& rules, const MovementGraph* graph, const std::string& from,
                                                const std::string& to);
ActionResult propose_marriage(GameState& state, const DiplomacyRules& rules, const MovementGraph* graph, const std::string& from, const std::string& to,
                              bool record = true);
// Denouncing a state: each thinks worse of the other.
[[nodiscard]] ActionResult can_denounce(const GameState& state, const std::string& from, const std::string& to);
ActionResult denounce(GameState& state, const DiplomacyRules& rules, const std::string& from, const std::string& to, bool record = true);

// Trade embargoes (Trade phase 3.1, docs/trade.md): a treaty of type "embargo", a = the
// state that promulgates it, b = its target, in force until revoked. While it holds
// no goods pass between the two states, either way, in a market or between markets.
// No diplomatic cost yet.
[[nodiscard]] ActionResult can_declare_embargo(const GameState& state, const std::string& by, const std::string& target);
ActionResult declare_embargo(GameState& state, const std::string& by, const std::string& target, bool record = true);
[[nodiscard]] ActionResult can_lift_embargo(const GameState& state, const std::string& by, const std::string& target);
ActionResult lift_embargo(GameState& state, const std::string& by, const std::string& target, bool record = true);
[[nodiscard]] const Treaty* embargo_by(const GameState& state, const std::string& by, const std::string& target);
// Is trade between a and b forbidden by an embargo of either against the other?
[[nodiscard]] bool embargoed(const GameState& state, const std::string& a, const std::string& b);
[[nodiscard]] std::vector<std::string> embargoes_by(const GameState& state, const std::string& tag);       // its targets
[[nodiscard]] std::vector<std::string> embargoes_against(const GameState& state, const std::string& tag);  // who targets it
// Proposals to the player (the AI asks, the player answers in the panel). An
// accepted proposal is checked again and made as if proposed now.
[[nodiscard]] const Proposal* find_proposal(const GameState& state, std::uint64_t id);
ActionResult answer_proposal(GameState& state, const DiplomacyRules& rules, const MovementGraph* graph, std::uint64_t id, bool accept, bool record = true);
// History of a pair, newest first.
[[nodiscard]] std::vector<DiploRecord> pair_history(const GameState& state, const std::string& a, const std::string& b, std::size_t limit = 12);

// Monthly: play's opinion changes fade, ended truces go.
void install_diplomacy(Simulation& simulation, const DiplomacyRules& rules);
// Monthly, after the military AI: each state the player does not govern, on its
// own month every ai_every_months, considers peace, then alliances, then war.
// Thousandths by which the state's forces look weaker to its neighbours because of its
// internal politics: a crisis of control or a revolutionary one, a civil war (its
// armies split). 0 without politics.
[[nodiscard]] int internal_weakness(const GameState& state, const DiplomacyRules& rules, const std::string& tag);

void install_diplomatic_ai(Simulation& simulation, const DiplomacyRules& rules, const MilitaryRules& military, std::shared_ptr<const MovementGraph> graph);
// The month (0 .. every-1) on which a state looks at its diplomacy: from its tag, stable.
[[nodiscard]] int diplomacy_turn(const std::string& tag, int every);

}  // namespace aeternum::sim

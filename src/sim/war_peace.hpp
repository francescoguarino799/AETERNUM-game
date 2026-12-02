#pragma once
// E4.5.1: why a war was begun, how the two sides stand, what a treaty does, and how a state goes back to its
// army of peace (docs/military.md, "Guerra e pace"). A war stays a relation of the campaign; a white peace stays
// sim::make_peace. Here is what a treaty adds to it, always checked first: no province twice, no state that does
// not exist, no owner and controller out of step. The AI and the player use the same functions.

#include <memory>
#include <string>
#include <vector>

#include "sim/diplomacy.hpp"
#include "sim/military.hpp"

namespace aeternum::sim {

[[nodiscard]] const WarRecord* war_record(const GameState& state, const std::string& a, const std::string& b);
// A record for a war just begun: `goal` "" = the game reads it from the world as it stands now, never later.
void open_war_record(GameState& state, const MilitaryRules& rules, const std::string& a, const std::string& b, const std::string& goal = {}, const std::string& for_state = {});
void note_battle(GameState& state, const std::string& winner, const std::string& loser, int winner_losses, int loser_losses);
[[nodiscard]] const char* war_goal_name(const std::string& goal);  // Italian, for the interface

// How `a` stands against `b`, -100..100, and what makes it. Nothing here alone decides it: more armies are worth a few points.
struct NegotiatingScore {
    int total = 0;
    int occupation = 0, capital = 0, goal = 0, battles = 0, losses = 0, strength = 0, allies = 0, economy = 0, captive = 0;
};
[[nodiscard]] NegotiatingScore negotiating_score(const GameState& state, const MilitaryRules& rules, const std::string& a, const std::string& b);

// E4.5.1: what makes a war last. How far tag has come of what it can bear (thousandths; 1000: it cannot go on).
[[nodiscard]] int war_weariness(const GameState& state, const std::string& tag, const std::string& enemy);
// What it still has to fight with, thousandths: land, army, money and size against the enemy, what the war has left of them.
struct WarResolve {
    int total = 0, land = 0, army = 0, money = 0, size = 0;
};
[[nodiscard]] WarResolve war_resolve(const GameState& state, const MilitaryRules& rules, const std::string& tag, const std::string& enemy);
// How far the declared goal has been reached by the arms of whoever declared it, thousandths; 0 for a goal that names nothing.
[[nodiscard]] int goal_progress(const GameState& state, const WarRecord& war);
// Is this clause what the war was declared for? Asking for anything else costs more.
[[nodiscard]] bool clause_on_goal(const WarRecord& war, const PeaceClause& clause);
// Does a winner keep fighting rather than sit down? Only while it is getting somewhere and can afford to.
[[nodiscard]] bool winner_presses(const GameState& state, const MilitaryRules& rules, const std::string& winner, const std::string& loser);
// The days the war of `tag` may still go on before it can no longer afford it, from where it stands.
[[nodiscard]] int war_days_left(const GameState& state, const MilitaryRules& rules, const std::string& tag, const std::string& enemy);
// The month of a war: what it has done to each side. Called for every war once a month; public for the tests.
void wear_wars(GameState& state, const EconomyRules& economy, const MilitaryRules& rules);

// A treaty between two states at war: what is wrong with it, or nothing.
[[nodiscard]] ActionResult validate_terms(const GameState& state, const MilitaryRules& rules, const std::string& from, const std::string& to, const std::vector<PeaceClause>& clauses);
// What a treaty costs `who`, in points of the score.
[[nodiscard]] int terms_cost(const GameState& state, const MilitaryRules& rules, const std::string& who, const std::vector<PeaceClause>& clauses);
// What `winner` asks, by the goal of the war, within `budget` points.
[[nodiscard]] std::vector<PeaceClause> build_demands(const GameState& state, const MilitaryRules& rules, const std::string& winner, const std::string& loser, int budget);
// How much `loser` would bear now.
[[nodiscard]] int peace_tolerance(const GameState& state, const MilitaryRules& rules, const DiplomacyRules& diplomacy, const std::string& loser, const std::string& winner);
// Peace, truce and clauses, at once. Validated first; `from` and `to` are the two states at war.
// `reason`: how the report should call this end, when the terms alone do not say it.
ActionResult apply_treaty(GameState& state, const MilitaryRules& rules, const std::string& from, const std::string& to, const std::vector<PeaceClause>& clauses, bool record = true, const char* reason = nullptr, const char* detail = nullptr);
// E4.5.1: wars fought for a state that has made its peace have no reason left: they end with it. Returns how many.
int end_wars_of_allies(GameState& state, const MilitaryRules& rules);

// The player's offers, and the AI's to the player. An AI state answers at once: yes, or no with what it would accept.
struct PeaceAnswer {
    bool accepted = false;
    std::string reason;
    std::vector<PeaceClause> counter;  // what it would sign instead; empty: nothing
    std::string note;                  // E4.5.1: why those terms and not the others
};
[[nodiscard]] PeaceAnswer weigh_offer(const GameState& state, const MilitaryRules& rules, const DiplomacyRules& diplomacy, const std::string& who, const std::string& other, const std::vector<PeaceClause>& clauses);
ActionResult offer_peace(GameState& state, const MilitaryRules& rules, const DiplomacyRules& diplomacy, const std::string& from, const std::string& to, const std::vector<PeaceClause>& clauses, std::uint64_t counter_of = 0, bool record = true);
ActionResult answer_peace_offer(GameState& state, const MilitaryRules& rules, std::uint64_t id, bool accept, bool record = true);
[[nodiscard]] const PeaceOffer* find_peace_offer(const GameState& state, std::uint64_t id);

// The regiments the AI wants in peace: threats, means, allies. Never below a garrison of its lands; for the player, only a hint.
[[nodiscard]] Establishment weigh_establishment(const GameState& state, const EconomyRules& economy, const MilitaryRules& rules, const DiplomacyRules& diplomacy, const MovementGraph& graph, const std::string& tag);
// What the AI recruits up to in peace, once weighed; `fallback` before that.
[[nodiscard]] int establishment_target(const GameState& state, const std::string& tag, int fallback);

// Monthly: treaties' payments, the AI's negotiations, the demobilisation of the states at peace.
void install_war_peace(Simulation& simulation, const EconomyRules& economy, const MilitaryRules& rules, const DiplomacyRules& diplomacy, std::shared_ptr<const MovementGraph> graph);

}  // namespace aeternum::sim

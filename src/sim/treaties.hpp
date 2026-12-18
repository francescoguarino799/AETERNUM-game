#pragma once
// ED-3.6 (docs/reports/ED_3_6_DIPLOMATIC_REPORT.md): the diplomatic order. Treaties have a life: signed with structured
// clauses, a cause and a provenance, in force in GameState::treaties, then ended (expired, terminated, violated,
// annulled) and kept in DiplomacyState::archive, never erased. Alliances stay relations of the campaign (the truth, as
// the owner of a province in ED-3.5) and a treaty "alliance" documents each; a truce stays a Truce and a treaty "peace"
// documents the peace that made it. Recognition stays in StateIdentity's lists (ED-3.3) and is recorded here as it
// happens. Trust, violations and cooldowns live here; the actions of the player and of the AI use the same functions.
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "sim/diplomacy.hpp"

namespace aeternum::sim {

struct PolicyRules;

// --- the registry -----------------------------------------------------------------------------------------------------

// The clauses a treaty of `type` between a and b binds to when none are given.
[[nodiscard]] std::vector<TreatyClause> default_clauses(const std::string& type, const std::string& a, const std::string& b);
// Signs: gives it an id (and today's dates when missing, and its default clauses), puts it in force. Returns the id.
std::uint64_t sign_treaty(GameState& state, Treaty treaty);
// Ends a treaty in force: status expired | terminated | violated | annulled, with its reason; it goes to the archive.
// False when no treaty in force has that id.
bool end_treaty(GameState& state, std::uint64_t id, const std::string& status, const std::string& reason);
// Ends every treaty in force for which `which` is true. Returns how many.
int end_treaties_where(GameState& state, const std::function<bool(const Treaty&)>& which, const std::string& status, const std::string& reason);
// In force or archived.
[[nodiscard]] const Treaty* find_treaty(const GameState& state, std::uint64_t id);
// The treaty in force of `type` between a and b (either order), or null.
[[nodiscard]] const Treaty* treaty_in_force(const GameState& state, const std::string& type, const std::string& a, const std::string& b);
// The treaty in force of `type` from a to b (directional types: military_access, guarantee, embargo), or null.
[[nodiscard]] const Treaty* directed_treaty(const GameState& state, const std::string& type, const std::string& a, const std::string& b);
// Every treaty of `tag`, in force first, then (with `archived`) the archive newest first.
[[nodiscard]] std::vector<const Treaty*> treaties_of_state(const GameState& state, const std::string& tag, bool archived = true);
// Treaties whose term has come end (expired): trust grows for a treaty kept to its term. One place for every type;
// `which` (when given) limits it to some treaties (the policy system expires only the trade agreements).
int expire_treaties(GameState& state, const std::function<bool(const Treaty&)>& which = {});
[[nodiscard]] std::string treaty_type_name(const std::string& type);      // "Alleanza", "Accesso militare", ...
[[nodiscard]] std::string treaty_status_name(const std::string& status);  // "in vigore", "scaduto", ...
[[nodiscard]] std::string clause_name(const std::string& kind);           // "Difesa reciproca", "Cessione di provincia", ...

// --- alliances and peace ------------------------------------------------------------------------------------------------

// The relation "alliance" and its treaty, together. `since` is the relation's date as the campaign writes it.
void form_alliance(GameState& state, const std::string& a, const std::string& b, const std::string& cause, const std::string& source = "game");
// Removes the relation and ends its treaty with `status`. False when the two were not allied.
bool end_alliance(GameState& state, const std::string& a, const std::string& b, const std::string& status, const std::string& reason);
// A truce until `until` and the treaty "peace" that made it, with the clauses applied (PeaceClause kinds) and a cause.
std::uint64_t make_truce(GameState& state, const std::string& a, const std::string& b, int until, const std::vector<PeaceClause>& applied, const std::string& cause);
// Everything of `tag` ends: alliances, treaties, truces and proposals (status annulled, with the reason), its history stays.
void close_diplomacy_of(GameState& state, const std::string& tag, const std::string& reason);

// --- recognition --------------------------------------------------------------------------------------------------------

// Called by set_recognition (sim/state_formation.hpp) and by the proposals: the record of what happened.
void note_recognition(GameState& state, const std::string& by, const std::string& of, const std::string& kind, const std::string& cause,
                      const std::string& source, std::uint64_t treaty = 0, std::uint64_t political_event = 0);
[[nodiscard]] std::vector<const RecognitionRecord*> recognition_records(const GameState& state, const std::string& tag, std::size_t limit = 0);
// Who recognises `tag`, and who refuses it, among the states with land: for a state of the scenario everybody but those who
// withdrew their recognition.
struct RecognitionView {
    std::vector<std::string> by, refused, not_yet;
    bool universal = false;  // a state of the scenario no one has disowned
};
[[nodiscard]] RecognitionView recognition_view(const GameState& state, const std::string& tag);
// The treaties that need recognition both ways (alliance, non-aggression, marriage, trade, access, guarantee) between a and b
// end, annulled: called when one stops recognising the other.
int annul_for_recognition(GameState& state, const std::string& a, const std::string& b);

// `asker` asks `by` to recognise it: `by` governed by the AI answers at once (not at war, opinion of the asker at least the
// rules' recognition_accept_opinion); the player answers a proposal. A refusal starts the cooldown.
[[nodiscard]] ActionResult can_request_recognition(const GameState& state, const DiplomacyRules& rules, const MovementGraph* graph, const std::string& asker,
                                                   const std::string& by);
ActionResult request_recognition(GameState& state, const DiplomacyRules& rules, const MovementGraph* graph, const std::string& asker, const std::string& by,
                                 bool record = true);
// `by` recognises `of` on its own initiative (also a recognition withdrawn before, given back).
[[nodiscard]] ActionResult can_grant_recognition(const GameState& state, const std::string& by, const std::string& of);
ActionResult grant_recognition(GameState& state, const std::string& by, const std::string& of, bool record = true);
// `by` withdraws its recognition of `of` (a state of the scenario too): the treaties that need it end, annulled; `of` thinks
// worse of `by`. Never towards an ally (break the alliance first).
[[nodiscard]] ActionResult can_withdraw_recognition(const GameState& state, const std::string& by, const std::string& of);
ActionResult withdraw_recognition(GameState& state, const DiplomacyRules& rules, const std::string& by, const std::string& of, bool record = true);

// --- trust ----------------------------------------------------------------------------------------------------------------

[[nodiscard]] int trust(const GameState& state, const std::string& from, const std::string& to);
void change_trust(GameState& state, const TreatyRules& rules, const std::string& from, const std::string& to, int points);

// --- violations -----------------------------------------------------------------------------------------------------------

// A treaty broken by `by` to the harm of `against`, through `clause`: recorded, the treaty ends as violated (when in force),
// and the consequences of the rules follow: the harmed state's trust and opinion of the violator. Returns the record's id.
std::uint64_t record_violation(GameState& state, const DiplomacyRules& rules, std::uint64_t treaty, const std::string& clause, const std::string& by,
                               const std::string& against, const std::string& event, std::vector<std::string> extra_consequences = {});
[[nodiscard]] std::vector<const TreatyViolation*> violations_of(const GameState& state, const std::string& tag, std::size_t limit = 0);

// --- cooldowns ------------------------------------------------------------------------------------------------------------

[[nodiscard]] bool cooling(const GameState& state, const std::string& kind, const std::string& from, const std::string& to);
void start_cooldown(GameState& state, const std::string& kind, const std::string& from, const std::string& to, int months);

// --- military access -----------------------------------------------------------------------------------------------------

// The states whose lands `tag` may cross by a treaty of access (the grantors), sorted.
[[nodiscard]] std::vector<std::string> access_granted_to(const GameState& state, const std::string& tag);
// Would `grantor` (governed by the AI) let `asker` pass? Its reason when not.
[[nodiscard]] ActionResult weigh_access(const GameState& state, const DiplomacyRules& rules, const MovementGraph* graph, const std::string& grantor, const std::string& asker);
// `asker` asks `grantor` for passage: the AI answers at once; the player answers a proposal.
[[nodiscard]] ActionResult can_request_access(const GameState& state, const DiplomacyRules& rules, const MovementGraph* graph, const std::string& asker,
                                              const std::string& grantor, int months);
ActionResult request_access(GameState& state, const DiplomacyRules& rules, const MovementGraph* graph, const std::string& asker, const std::string& grantor, int months,
                            bool record = true);
// `grantor` grants passage on its own initiative (the player's offer to an AI state is accepted by that state's rule).
[[nodiscard]] ActionResult can_grant_access(const GameState& state, const DiplomacyRules& rules, const std::string& grantor, const std::string& grantee, int months);
ActionResult grant_access(GameState& state, const DiplomacyRules& rules, const std::string& grantor, const std::string& grantee, int months, bool record = true);
// Revoking access before its term is a violation of the clause "passage".
[[nodiscard]] ActionResult can_revoke_access(const GameState& state, const std::string& grantor, const std::string& grantee);
ActionResult revoke_access(GameState& state, const DiplomacyRules& rules, const std::string& grantor, const std::string& grantee, bool record = true);

// --- guarantees ----------------------------------------------------------------------------------------------------------

[[nodiscard]] std::vector<std::string> guarantors_of(const GameState& state, const std::string& tag);
// Would `guaranteed` (governed by the AI) accept the guarantee of `guarantor`?
[[nodiscard]] ActionResult weigh_guarantee(const GameState& state, const DiplomacyRules& rules, const MovementGraph* graph, const std::string& guaranteed,
                                           const std::string& guarantor);
[[nodiscard]] ActionResult can_offer_guarantee(const GameState& state, const DiplomacyRules& rules, const MovementGraph* graph, const std::string& guarantor,
                                               const std::string& guaranteed);
// The AI accepts (or not) at once; the player answers a proposal.
ActionResult offer_guarantee(GameState& state, const DiplomacyRules& rules, const MovementGraph* graph, const std::string& guarantor, const std::string& guaranteed,
                             bool record = true);
// `asker` asks `guarantor` (governed by the AI) to guarantee it: the guarantor's own rule (strength, opinion, its limit).
[[nodiscard]] ActionResult can_request_guarantee(const GameState& state, const DiplomacyRules& rules, const MovementGraph* graph, const std::string& asker,
                                                 const std::string& guarantor);
ActionResult request_guarantee(GameState& state, const DiplomacyRules& rules, const MovementGraph* graph, const std::string& asker, const std::string& guarantor,
                               bool record = true);
// The guarantor withdraws: allowed (terminated) while the guaranteed is at peace; while it is at war it is a violation.
[[nodiscard]] ActionResult can_withdraw_guarantee(const GameState& state, const std::string& guarantor, const std::string& guaranteed);
ActionResult withdraw_guarantee(GameState& state, const DiplomacyRules& rules, const std::string& guarantor, const std::string& guaranteed, bool record = true);
// Called by declare_war_on after the allies: each guarantor of `target` joins its defence, is prevented (recorded), or
// declines (an AI guarantor too weak: a violation). Returns the guarantors that joined.
std::vector<std::string> honour_guarantees(GameState& state, const DiplomacyRules& rules, const MilitaryRules& military, const std::string& attacker,
                                           const std::string& target, bool record);

// --- war against the treaties --------------------------------------------------------------------------------------------

// A war that breaks a non-aggression pact in force between the two: the pact ends violated (with its consequences and the
// stability of breaking it), then the war is declared as usual. Refused when nothing else would prevent the war.
[[nodiscard]] ActionResult can_declare_war_breaking(const GameState& state, const DiplomacyRules& rules, const MilitaryRules& military, const std::string& from,
                                                    const std::string& to);
ActionResult declare_war_breaking(GameState& state, const DiplomacyRules& rules, const MilitaryRules& military, const std::string& from, const std::string& to,
                                  bool record = true);

// --- territorial continuity in the AI's view ------------------------------------------------------------------------------

// What a province is to a state in a peace, from the real land borders (sim/territory.hpp, GameState::geography): next to
// `other`'s land; in `tag`'s capital part and next to its capital; in one of `tag`'s exclaves; in an enclave of `tag`
// surrounded by `other`. All false without a map.
struct ProvincePlace {
    bool touches_other = false, core = false, exclave = false, enclave_in_other = false;
};
[[nodiscard]] ProvincePlace province_place(const GameState& state, const std::string& province, const std::string& tag, const std::string& other);
// Thousandths of a province's worth to the winner asking for it, and of its cost to the loser giving it up (1000 = as before).
[[nodiscard]] int demand_weight(const GameState& state, const TreatyRules& rules, const std::string& province, const std::string& winner, const std::string& loser);
[[nodiscard]] int cession_weight(const GameState& state, const TreatyRules& rules, const std::string& province, const std::string& loser, const std::string& winner);
// Does `partner` border one of `tag`'s exclaves?
[[nodiscard]] bool guards_exclave(const GameState& state, const std::string& tag, const std::string& partner);

// --- rivals -----------------------------------------------------------------------------------------------------------------

// A rivalry of the scenario, or an opinion at or below the rules' rival_opinion.
[[nodiscard]] bool rivals(const GameState& state, const DiplomacyRules& rules, const MovementGraph* graph, const std::string& a, const std::string& b);

// --- the system -----------------------------------------------------------------------------------------------------------

// The records of a game started or saved before ED-3.6: alliances of the campaign get their treaty (source scenario on the
// first day, migration afterwards), truces their peace (migration, clauses unknown: only the truce), treaties their clauses,
// recognitions their records from the political events. Invents nothing. Idempotent.
void build_diplomacy(GameState& state);
// build_diplomacy, the rules for the code that has none at hand, and the monthly system "treaties": trust fades, ended
// cooldowns go.
void install_treaties(Simulation& simulation, std::shared_ptr<const DiplomacyRules> rules);
// The AI of treaties (system "treaty_ai", monthly): guarantees, access, trade, alliances that no longer hold, reactions to
// violations; each state on its own month, with cooldowns, never a proposal twice.
void install_treaty_ai(Simulation& simulation, std::shared_ptr<const DiplomacyRules> rules, const MilitaryRules& military, const PolicyRules* policy,
                       std::shared_ptr<const MovementGraph> graph);
// Consistency of the diplomatic records with the campaign, for check_invariants: one line per problem.
void check_diplomacy(const GameState& state, std::vector<std::string>& out);

}  // namespace aeternum::sim

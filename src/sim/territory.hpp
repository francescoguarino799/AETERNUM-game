#pragma once
// ED-3.5 (docs/reports/ED_3_5_TERRITORIAL_REPORT.md): territory. Sovereignty (ProvinceState::owner) and military control
// (ProvinceState::controller) are two different things: an occupation changes only the controller, and the owner changes
// only by a legitimate operation (a treaty, a founding, a unification, an incorporation, the developer's tools), always
// through transfer_provinces. Every change of owner or controller becomes a territorial event with its cause; every
// claim has its provenance; statuses, continuity, enclaves and exclaves are derived, never stored.
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "sim/simulation.hpp"

namespace aeternum::world {
struct WorldMap;
}

namespace aeternum::sim {

class Simulation;

// --- the chronology ---------------------------------------------------------------------------------------------------

// While it lives, every change of owner or controller recorded with record_province_change joins one event: the
// operation that opens it says what happened and why. A scope opened inside another joins the outer one. An event that
// changed nothing is dropped when the scope closes.
class TerritoryScope {
public:
    TerritoryScope(GameState& state, TerritorialEvent header);
    ~TerritoryScope();
    TerritoryScope(const TerritoryScope&) = delete;
    TerritoryScope& operator=(const TerritoryScope&) = delete;
    // The event being built (the outer one if this scope joined it).
    [[nodiscard]] TerritorialEvent& event();

private:
    GameState& s_;
    bool owner_ = false;
};

// Called by record_province_change for kinds "owner" and "controller": joins the open event, or records one of its own
// (an occupation, a liberation, a change of owner whose operation did not say more).
void note_territorial_change(GameState& state, const std::string& province, const ProvinceChange& change);
// Called by relocate_capital: the capital of `tag` moved from `before` to `after` (either may be "").
void note_capital_move(GameState& state, const std::string& tag, const std::string& before, const std::string& after, const std::string& cause);

// Events touching a province, or a state (as loser, recipient, or owner or controller of a province), newest first.
[[nodiscard]] std::vector<const TerritorialEvent*> territorial_events_of_province(const GameState& state, const std::string& province, std::size_t limit = 0);
[[nodiscard]] std::vector<const TerritorialEvent*> territorial_events_of_state(const GameState& state, const std::string& tag, std::size_t limit = 0);
// Readable, for the panels: "Cessione", "Occupazione", ...; "militare", "diplomatica", ...
[[nodiscard]] std::string territorial_kind_name(const std::string& kind);
[[nodiscard]] std::string territorial_category_name(const std::string& category);

// --- transfers of sovereignty -----------------------------------------------------------------------------------------

enum class CessionMark { Clear, Record, Keep };  // GameState::ceded_from of the provinces: cleared, set to the old owner, untouched

struct TransferRequest {
    std::vector<std::string> provinces;
    std::string to;
    std::string kind = "transfer";        // TerritorialEvent::kind
    std::string category = "political";   // TerritorialEvent::category
    std::string cause, treaty, source = "simulation";
    std::uint64_t political_event = 0;
    // Control. By default the new owner holds what it receives. With keep_foreign_enemy, a third state at war with the
    // new owner keeps what it occupies (the rule of ED-3.3); `side` is a movement's side that took part (it never keeps).
    bool keep_foreign_enemy = false;
    std::string side;
    CessionMark cession = CessionMark::Clear;
    // A loser whose capital is among the provinces receives another (relocate_capital: its most developed province).
    bool move_capitals = true;
};
struct TransferResult {
    bool ok = false;
    std::string error;
    std::uint64_t event = 0;           // the territorial event (an outer scope's when joined; 0 when nothing moved)
    std::vector<std::string> losers;   // the previous owners, sorted, without duplicates
    std::vector<std::string> moved;    // the provinces that changed owner, in request order
};

// Why the request cannot be applied ("" when it can): unknown or repeated provinces, an unknown or dissolved recipient.
// Provinces the recipient already owns are no error: nothing to move.
[[nodiscard]] std::string validate_transfer(const GameState& state, const TransferRequest& request);
// Validates, then applies everything or nothing: owners, control, occupations, cessions, the claims the recipient
// obtains (resolved), the capitals of the losers, one territorial event, the map's flag. Armies are not touched: those
// standing in land no longer their side's go home by the forced return of sim/military (P1.2.3).
TransferResult transfer_provinces(GameState& state, const TransferRequest& request);

// --- claims -----------------------------------------------------------------------------------------------------------

struct ClaimResult {
    bool ok = false;
    std::string error;
    std::uint64_t id = 0;
};
// A new claim of `tag` on `province`, with its origin and reason (never invented: the caller says where it comes from).
// Refused for an unknown province or state, a dissolved state, the owner itself, or a claim already active.
ClaimResult add_claim(GameState& state, const std::string& tag, const std::string& province, const std::string& origin, const std::string& reason, int expires = 0);
// Ends an active claim: status resolved, expired or void, with its resolution. False when there was none.
bool end_claim(GameState& state, const std::string& tag, const std::string& province, const std::string& status, const std::string& resolution);
// Ends every active claim of `tag` (status void), e.g. when it is dissolved. Returns how many.
int void_claims_of(GameState& state, const std::string& tag, const std::string& resolution);
// Ends the claims whose expiry day has come. Returns how many.
int expire_claims(GameState& state);
[[nodiscard]] std::vector<const ClaimRecord*> claims_on(const GameState& state, const std::string& province, bool active_only = true);
[[nodiscard]] std::vector<const ClaimRecord*> claims_by(const GameState& state, const std::string& tag, bool active_only = true);
[[nodiscard]] std::string claim_origin_name(const std::string& origin);

// --- control ----------------------------------------------------------------------------------------------------------

// The derived status of a province: one of nazionale, occupata, ribelle, senza_stato; plus the flags.
struct TerritorialStatus {
    std::string owner, holder;     // holder: who holds it in fact (the controller, or the owner)
    bool occupied = false;         // held by another state
    bool rebel = false;            // held by a movement's side
    bool contested = false;        // claimed by others
    bool autonomous = false;       // under a local authority (scenario data) or with an autonomy granted (ED-3.2)
    bool stateless = false;        // no owner
    std::string code;              // national | occupied | rebel | stateless
    std::string label;             // readable: "nazionale", "occupata da Milano", ...
};
[[nodiscard]] TerritorialStatus territorial_status(const GameState& state, const std::string& province);

// What a state owns, holds and claims, counted.
struct TerritorySummary {
    int owned = 0;                 // provinces it owns
    int held_by_others = 0;        // of those, held by another state or a side
    int holding_of_others = 0;     // provinces of others it holds
    int claimed = 0;               // provinces it claims (active claims)
    int claimed_on_it = 0;         // its provinces others claim
};
[[nodiscard]] TerritorySummary territory_summary(const GameState& state, const std::string& tag);

// --- continuity -------------------------------------------------------------------------------------------------------

// A part of a state's territory: provinces connected by land borders (world::ProvinceRecord::neighbors).
struct TerritoryPart {
    std::vector<std::string> provinces;  // sorted
    bool capital = false;      // holds the capital
    bool coastal = false;      // some province touches a sea zone
    bool enclave = false;      // no coast, and every land neighbour belongs to one single other state
    std::string surrounded_by; // that state, for an enclave
};
struct TerritoryShape {
    std::vector<TerritoryPart> parts;  // the capital's part first, then by size, then by first province
    int exclaves = 0;                  // parts other than the first
    int enclaves = 0;
    [[nodiscard]] bool contiguous() const { return parts.size() <= 1; }
};
// From the real land adjacencies of the map; provinces missing from the map count as parts of their own. A state need
// not be contiguous to exist: this is information, never a condition.
[[nodiscard]] TerritoryShape territory_shape(const GameState& state, const world::WorldMap& map, const std::string& tag);
// Every state owning land, in one pass.
[[nodiscard]] std::map<std::string, TerritoryShape> territory_shapes(const GameState& state, const world::WorldMap& map);

// --- the system -------------------------------------------------------------------------------------------------------

// Builds what is missing: the claims of the provinces become records (origin scenario on the first day, registry
// afterwards), and a state saved before ED-3.5 gets its chronology from province_history (source migration). Idempotent.
void build_territory(GameState& state);
// build_territory, and the monthly system "territory": claims whose expiry came end.
void install_territory(Simulation& simulation);
// Consistency of the records with the provinces (for check_invariants): one line per problem.
void check_territory(const GameState& state, std::vector<std::string>& out);

}  // namespace aeternum::sim

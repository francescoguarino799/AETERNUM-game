#pragma once
// Invariants of the state (P0.3.5, docs/audit/ECONOMY_REBALANCING_REPORT.md): what every valid
// state of a campaign satisfies, checked at the borders of the system, not at every operation.
// A saved game is checked when it is loaded (a broken one is refused, never repaired); the
// simulator checks every month with `aeternum_sim run --check`; tests use both.
//
// Money, quantities and prices are integers (thousandths, millionths), so they cannot be NaN or
// infinite; what can go wrong with them is a negative value where the model has none, a value
// stuck at the limit of int64 (a saturated muldiv or mul) or an id that points nowhere. The only
// floating point values in the state, the marching speeds, must be finite and positive.

#include <map>
#include <string>
#include <vector>

#include "sim/simulation.hpp"

namespace aeternum::sim {

// Every invariant the state breaks, one line each (empty = valid). At most `limit` lines.
[[nodiscard]] std::vector<std::string> check_invariants(const GameState& state, std::size_t limit = 50);

// Month after month: the invariants of the state, and that every province's goods add up from
// one month to the next (stock before + produced + bought + imported - consumed - sold -
// exported - spoiled = stock now): no good appears or vanishes without its cause.
class InvariantMonitor {
public:
    explicit InvariantMonitor(const GameState& state);
    // After every day: on the first of a month (after its systems) checks; returns the new violations.
    std::vector<std::string> observe(const GameState& state);
    [[nodiscard]] int months_checked() const { return months_; }
    [[nodiscard]] int violations() const { return violations_; }

private:
    std::map<std::string, std::map<std::string, Quantity>> stocks_;  // province -> good -> stock
    std::uint64_t last_month_ = 0;
    int months_ = 0, violations_ = 0;
};

}  // namespace aeternum::sim

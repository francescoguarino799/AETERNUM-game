#pragma once
// Phase 1.6: why the AI decided what it decided (docs/reports/simulation_lab/PHASE_1_6_REPORT.md). It only looks: the
// state holds it through a pointer, null unless the laboratory asks for it (`aeternum_sim lab --telemetry`); not saved,
// not in the checksum, read by no rule, and it draws no random number. The decision code calls it after deciding, with
// the values it decided on, and never asks it anything.
//
// What it keeps, a year at a time:
//   tallies: how many times each (state, subsystem, decision, outcome, reason) happened, with the first case in full and
//            the minimum, maximum and sum of every value, so that frequencies and reasons can be rebuilt;
//   events:  the decisions that change the world (an investment made, a war declared, an alliance signed), one by one;
//   ledgers: every state's accounts of the year, item by item, as the economy closed them each month.
// Schema of what it writes: "aeternum-ai-telemetry/1" (telemetry.jsonl).

#include <cstdint>
#include <initializer_list>
#include <map>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace aeternum::sim {

struct GameState;

class DecisionTelemetry {
public:
    using Values = std::initializer_list<std::pair<const char*, std::int64_t>>;
    static constexpr const char* kSchema = "aeternum-ai-telemetry/1";

    // One decision. `outcome` is one of: selected, rejected, not_considered, unavailable, deferred, blocked, executed, failed.
    void note(const GameState& s, std::string_view tag, std::string_view subsystem, std::string_view decision, std::string_view outcome,
              std::string_view reason, std::string_view subject = {}, Values values = {});
    // The same, and kept one by one too: for the decisions that change the world.
    void event(const GameState& s, std::string_view tag, std::string_view subsystem, std::string_view decision, std::string_view outcome,
               std::string_view reason, std::string_view subject = {}, Values values = {});
    // Every day: at each close of a month, the accounts of every state are added to its year.
    void observe(const GameState& s);
    // The lines of the year that has closed (tallies, events, ledgers, alliances), in a fixed order; the year starts over.
    [[nodiscard]] std::vector<std::string> close_year(const GameState& s, int year, bool partial);
    [[nodiscard]] static std::string header(const std::string& experiment_id, const std::string& seed, int investment_payback_months = 240, const std::string& economic_policy = "baseline");

private:
    struct Tally {
        std::int64_t count = 0;
        std::string first_date, first_subject;
        std::vector<std::pair<std::string, std::int64_t>> first;
        std::map<std::string, std::int64_t> min, max, sum;
    };
    struct LedgerYear {
        int months = 0;
        std::map<std::string, std::int64_t> items;
        std::int64_t treasury_start = 0, treasury_end = 0;
        bool started = false;
    };
    using Key = std::tuple<std::string, std::string, std::string, std::string, std::string>;  // tag, subsystem, decision, outcome, reason
    void add(const GameState& s, const Key& key, std::string_view subject, Values values);

    std::map<Key, Tally> tallies_;
    std::vector<std::string> events_;
    std::map<std::string, LedgerYear> ledgers_;
    std::map<std::string, std::int64_t> alliance_months_;  // "a|b": months in force this year
    std::uint64_t last_month_ = 0;
    bool seen_month_ = false;
};

// The relations between two states that are among `types` (the access relations of the military rules), by name.
[[nodiscard]] std::string relation_types_between(const GameState& s, const std::vector<std::string>& types, const std::string& a, const std::string& b);

}  // namespace aeternum::sim

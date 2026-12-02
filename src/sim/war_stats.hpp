#pragma once
// E4.5.1: every war of a run, for the comparisons (docs/audit/MILITARY_WAR_E451.md). It only looks: not saved, not in
// the checksum, read by no rule, and it works the same with any set of rules. Aggregates: scripts/war_report.js.

#include <map>
#include <string>
#include <vector>

namespace aeternum::sim {

struct GameState;

// How the end of a war is told apart, by what stood when it was signed.
//   capitulation: the loser could no longer resist (capital in enemy hands, or most of the land).
//   decisive:     the winner obtained what the war was for.
//   negotiated:   clauses, but neither of the two above.
//   status_quo:   a treaty that changes nothing, with no exhaustion behind it.
//   exhaustion:   signed because one side could not go on, whatever the score.
//   coalition:    the state it was defending, or fighting for, has made its peace.
//   other:        ended outside a treaty (the player's white peace, an event, a state gone).
struct WarEndNote {
    std::string reason, winner;
    int score = 0, ceded = 0;
    std::string detail;  // idle: what kept it quiet
    bool goal_met = false;   // phase 1.4: the treaty gave what the war was declared for
    std::string clauses;     // phase 1.4: what it gave, "kind:province:tag" separated by spaces
};

class WarStats {
public:
    struct Entry {
        std::string a, b, goal;
        int start = 0, end = 0;
        bool from_scenario = false, ended = false;
        int conflict = 0;
        int dev_a = 0, dev_b = 0, rank_a = 0, rank_b = 0;
        int men_a = 0, men_b = 0;
        int income_a = 0, income_b = 0;  // d.c. a month, when it began
        int battles = 0;
        std::string reason, winner, detail;
        bool goal_met = false;
        std::string clauses;
        int score = 0, ceded = 0;
        int last_action = 0;
    };
    void observe(const GameState& state);
    void note_end(const std::string& a, const std::string& b, const WarEndNote& note) { notes_[key(a, b)] = note; }
    [[nodiscard]] std::string to_json(const GameState& state) const;
    [[nodiscard]] const std::vector<Entry>& entries() const { return entries_; }

private:
    static std::string key(const std::string& a, const std::string& b) { return a < b ? a + "|" + b : b + "|" + a; }
    std::vector<Entry> entries_;
    std::map<std::string, std::size_t> open_;
    std::map<std::string, WarEndNote> notes_;
    int next_conflict_ = 1;
};

}  // namespace aeternum::sim

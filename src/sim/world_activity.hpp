#pragma once
// What the world did, year by year, for the experiments of the laboratory (docs/reports/simulation_lab/PHASE_1_2_REPORT.md).
// It only looks: it reads the state between two days, changes nothing, and is neither saved nor in the checksum. It does
// not rely on the short memories of the game (24 months of accounts, 96 changes a province): it compares the state with
// itself month by month and writes what it finds as it goes, so a run of 377 years keeps all of it.
//
// A vector of raw counts in five categories, never one score: no weight says that a world is alive or dead.

#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "sim/simulation.hpp"

namespace aeternum::sim {

struct MilitaryRules;

class WorldActivity {
public:
    // Where the lines go. Each channel is a file of JSON lines in the run's directory.
    enum class Channel {
        Activity,  // one line a year: the five categories, the world at the end of the year, the checksum
        Events,    // one line for each change of owner, war, bond, bankruptcy, state gone or come
        States,    // every ten years, one line a state with land
        Ai,        // every ten years: what the AI's counters added in that time
        // Phase 1.4 (schema aeternum-activity/3).
        Markets,   // at the start and every ten years: price, supply and demand of every good in every market
        Armies,    // at the start and every ten years: one line an army, with its fatigue and supply
        Wars,      // one line a war when it ends, and the wars still open at the end of the run
        Sieges,    // one line a siege when it ends, and those still under way at the end
        Reigns,    // one line a reign when it ends, and those still going at the end
    };
    using Sink = std::function<void(Channel, const std::string&)>;
    using Checksum = std::function<std::uint64_t()>;

    // Takes the state as the baseline: from here on, only what changes counts.
    // With the military rules it also knows the garrisons of the sieges (sim/military.hpp).
    WorldActivity(const GameState& state, Sink sink, Checksum checksum, const MilitaryRules* rules = nullptr);

    // After every day: on the first of a month, compares; on the first of January, closes the year.
    // Returns true when it has just closed a year.
    bool observe(const GameState& state);
    // The last year, if the run ended inside it: its line says "partial".
    void finish(const GameState& state);
    // Phase 1.3: the states as the run begins, before its first day, in the channel of the decades.
    void initial(const GameState& state);
    // A world in one line: for the first line of a run, and its last.
    [[nodiscard]] static std::string world_line(const GameState& state);

    [[nodiscard]] int years_closed() const { return years_closed_; }

    // Which category a kind of the log belongs to: "political", "military", "economic", "territorial",
    // "diplomatic"; "mirror" when another entry already says the same (the loser's view of a battle); "" when unknown.
    [[nodiscard]] static const char* category_of_log_kind(const std::string& kind);

private:
    using Counters = std::map<std::string, std::int64_t>;
    using Bond = std::tuple<std::string, std::string, std::string>;  // type, a, b

    void take_baseline(const GameState& s);
    void compare_month(const GameState& s, bool accounts_closed);
    void close_year(const GameState& s, bool partial);
    void close_decade(const GameState& s);
    void write_states(const GameState& s, const char* snapshot);
    void event(const GameState& s, const std::string& kind, const std::string& fields);
    void daily(const GameState& s);
    void write_markets(const GameState& s, const char* snapshot);
    void write_armies(const GameState& s, const char* snapshot);
    void close_open(const GameState& s);
    void end_reign(const GameState& s, const std::string& tag, std::uint64_t successor, bool open);
    void end_siege(const GameState& s, const std::string& province, bool open);
    void end_war(const GameState& s, std::size_t entry, bool open);

    Sink sink_;
    Checksum checksum_;
    std::uint64_t last_month_ = 0;
    int year_ = 0, years_closed_ = 0;
    // The counts of the year under way, by category.
    Counters political_, military_, economic_, territorial_, diplomatic_, other_kinds_;
    std::map<std::string, std::map<std::string, std::int64_t>> goods_;  // good -> produced, consumed, unmet
    std::int64_t income_ = 0, expenses_ = 0, military_spending_ = 0, deficit_state_months_ = 0, peak_men_ = 0;
    // What it compares with.
    std::size_t log_seen_ = 0;
    std::vector<std::pair<std::string, std::string>> owner_controller_;  // in the order of the provinces
    std::vector<int> development_;                                       // likewise
    std::map<std::string, int> held_;                                    // provinces owned, by state
    std::set<Bond> bonds_;
    std::set<std::pair<std::string, std::string>> unions_;
    std::map<std::string, std::string> regimes_;
    std::map<std::string, std::uint64_t> rulers_;
    std::map<std::string, std::string> capitals_;  // phase 1.3
    std::map<std::string, int> bankruptcies_;
    std::map<std::uint64_t, std::string> army_at_;
    std::map<std::string, std::int64_t> ai_seen_;
    std::int64_t ai_total_seen_ = 0;
    std::uint64_t next_treaty_ = 0, next_battle_ = 0, next_regiment_ = 0, next_army_ = 0, next_crisis_ = 0, next_contract_ = 0;
    std::int64_t battle_ = 0, supply_ = 0, cold_ = 0, heat_ = 0, treasuries_ = 0;
    std::size_t ceded_ = 0;
    // Phase 1.4.
    const MilitaryRules* rules_ = nullptr;
    Counters logistics_;  // of the year: army-months, men-months, fatigue and supply weighted by men, what the supply found
    std::int64_t fatigue_max_ = 0;
    struct SiegeTrack {
        std::string tag, holder, owner;
        int start = 0, progress_max = 0, garrison_start = -1, garrison_full = -1, garrison_losses = 0, blockade_days = 0, relief_days = 0, last_relief = 0;
    };
    std::map<std::string, SiegeTrack> sieges_;  // by province
    struct Reign {
        std::uint64_t ruler = 0;
        int start = 0;
        bool before_the_run = false;
    };
    std::map<std::string, Reign> reigns_;              // by state
    std::map<std::string, std::uint64_t> heirs_;      // yesterday's heir, by state
    std::map<std::string, std::uint64_t> claimants_;  // yesterday's claimant, by state
    std::map<std::string, WarRecord> war_records_;    // the last seen of each war, "a|b"
    std::vector<bool> wars_written_;                  // by entry of GameState::war_stats
};

}  // namespace aeternum::sim

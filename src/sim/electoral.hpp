#pragma once
// Majorities, seats and coalitions (docs/politics/ELECTORALSIM_INTEGRATION.md).
//
// A selective C++ port of algorithms of ElectoralSim
// (https://github.com/Ayush12358/ElectoralSim, commit bb2db033, Apache License 2.0;
// Copyright 2025-2026 Ayush Joshi / Ayush Maurya, see third_party/electoralsim/NOTICE):
//   - seat allocation: D'Hondt, Sainte-Laguë, Hare and Droop largest remainder
//     (electoral_sim/systems/allocation.py);
//   - coalitions: minimum winning, minimum connected winning, policy strain,
//     predicted stability, government formation, Laver-Shepsle portfolios
//     (electoral_sim/engine/coalition.py, strain.py);
//   - survival: monthly collapse probability, sigmoid model (engine/government.py);
//   - Condorcet winner of ranked ballots (systems/alternative.py), with weighted blocs.
// Changes from the original: integer votes compared by cross-multiplication (no
// floating point in the allocations, so every platform gives the same seats);
// thresholds in thousandths; ballots weighted by bloc instead of one row per voter;
// ties keep the original rule, the lowest index wins. Nothing here knows the game.

#include <cstdint>
#include <optional>
#include <vector>

namespace aeternum::sim::electoral {

// Seats per party from its votes. `threshold_permille`: minimum share to qualify.
[[nodiscard]] std::vector<int> dhondt(const std::vector<std::int64_t>& votes, int seats, int threshold_permille = 0);
[[nodiscard]] std::vector<int> sainte_lague(const std::vector<std::int64_t>& votes, int seats, int threshold_permille = 0);
[[nodiscard]] std::vector<int> hare_quota(const std::vector<std::int64_t>& votes, int seats, int threshold_permille = 0);
[[nodiscard]] std::vector<int> droop_quota(const std::vector<std::int64_t>& votes, int seats, int threshold_permille = 0);

// Votes needed for a majority of `total` at `threshold_permille` (500: more than half).
[[nodiscard]] std::int64_t majority_of(std::int64_t total, int threshold_permille = 500);

struct Coalition {
    std::vector<int> members;   // party indices, increasing
    std::int64_t seats = 0;
    double range = 0;           // spread of the members' positions (connected coalitions)
};
// Every coalition with a majority that loses it without any one of its members,
// fewest members first (up to 16 parties: the search is exhaustive).
[[nodiscard]] std::vector<Coalition> minimum_winning_coalitions(const std::vector<std::int64_t>& seats, int threshold_permille = 500);
// The minimum winning coalitions whose members lie within `max_distance` on one
// policy dimension, most cohesive first.
[[nodiscard]] std::vector<Coalition> minimum_connected_winning(const std::vector<std::int64_t>& seats, const std::vector<double>& positions,
                                                               int threshold_permille = 500, double max_distance = 1.0);
// Weighted mean distance between the members' positions (rows: members, columns: dimensions).
[[nodiscard]] double coalition_strain(const std::vector<std::vector<double>>& positions, const std::vector<double>& weights);
// 0..1, higher is more stable (sigmoid model).
[[nodiscard]] double predict_coalition_stability(double strain, double majority_margin, int parties);

struct Formation {
    bool success = false;
    std::vector<int> members;
    std::int64_t seats = 0, majority = 0;
    double margin = 0, strain = 0, stability = 0;
};
// The most cohesive minimum connected winning coalition on the first dimension,
// otherwise the smallest minimum winning one; strain and stability on every dimension.
[[nodiscard]] Formation form_government(const std::vector<std::int64_t>& seats, const std::vector<std::vector<double>>& positions, int threshold_permille = 500,
                                        double max_distance = 1.0);

// Monthly probability that a government falls (sigmoid model).
[[nodiscard]] double collapse_probability(int months_in_office, double strain, double stability, double base_rate = 0.05, int max_term = 60);

// For each policy dimension, the coalition member holding the coalition's median seat.
[[nodiscard]] std::vector<int> laver_shepsle(const std::vector<int>& coalition, const std::vector<std::int64_t>& seats, const std::vector<std::vector<double>>& positions);

// Ranked ballots cast by blocs: `ranking` lists candidates best first; unlisted ones rank last.
struct Ballot {
    std::int64_t weight = 1;
    std::vector<int> ranking;
};
// The candidate who beats every other head to head, if there is one.
[[nodiscard]] std::optional<int> condorcet_winner(const std::vector<Ballot>& ballots, int candidates);
// First preferences: the most weighted (lowest index on a tie).
[[nodiscard]] int plurality_winner(const std::vector<Ballot>& ballots, int candidates);

}  // namespace aeternum::sim::electoral

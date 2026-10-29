// Copyright 2025-2026 Ayush Joshi (ElectoralSim); C++ port for AETERNUM.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.
//
// Modified: ported from Python/NumPy to C++20 (see electoral.hpp for the changes).

#include "sim/electoral.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace aeternum::sim::electoral {

namespace {

std::int64_t total(const std::vector<std::int64_t>& v) { return std::accumulate(v.begin(), v.end(), std::int64_t{0}); }

std::vector<std::int64_t> qualified(const std::vector<std::int64_t>& votes, int threshold_permille) {
    std::vector<std::int64_t> v = votes;
    for (auto& x : v) x = std::max<std::int64_t>(0, x);
    const std::int64_t t = total(v);
    if (threshold_permille > 0 && t > 0)
        for (auto& x : v)
            if (x * 1000 < t * threshold_permille) x = 0;
    return v;
}

// Highest-averages methods: the next seat goes to the largest votes / divisor(seats);
// divisors compared as fractions, the lowest index on a tie (np.argmax).
template <typename Divisor>
std::vector<int> highest_averages(const std::vector<std::int64_t>& votes, int seats, int threshold_permille, Divisor divisor) {
    std::vector<int> out(votes.size(), 0);
    const std::vector<std::int64_t> v = qualified(votes, threshold_permille);
    if (seats <= 0 || total(v) <= 0) return out;
    for (int k = 0; k < seats; ++k) {
        std::size_t best = 0;
        for (std::size_t i = 1; i < v.size(); ++i)
            if (v[i] * divisor(out[best]) > v[best] * divisor(out[i])) best = i;
        ++out[best];
    }
    return out;
}

// Largest remainder with quota numerator/denominator.
std::vector<int> largest_remainder(const std::vector<std::int64_t>& votes, int seats, int threshold_permille, bool droop) {
    std::vector<int> out(votes.size(), 0);
    const std::vector<std::int64_t> v = qualified(votes, threshold_permille);
    const std::int64_t t = total(v);
    if (seats <= 0 || t <= 0) return out;
    // Hare: quota = t / seats (exact fraction); Droop: floor(t / (seats + 1)) + 1.
    const std::int64_t qn = droop ? t / (seats + 1) + 1 : t, qd = droop ? 1 : seats;
    std::vector<std::int64_t> rem(v.size());  // remainders scaled by qd
    int given = 0;
    for (std::size_t i = 0; i < v.size(); ++i) {
        out[i] = static_cast<int>(v[i] * qd / qn);
        rem[i] = v[i] * qd - static_cast<std::int64_t>(out[i]) * qn;
        given += out[i];
    }
    std::vector<std::size_t> order(v.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return rem[a] > rem[b]; });
    for (int k = 0; k < seats - given && k < static_cast<int>(order.size()); ++k) ++out[order[static_cast<std::size_t>(k)]];
    return out;
}

}  // namespace

std::vector<int> dhondt(const std::vector<std::int64_t>& votes, int seats, int threshold_permille) {
    return highest_averages(votes, seats, threshold_permille, [](int s) { return static_cast<std::int64_t>(s) + 1; });
}
std::vector<int> sainte_lague(const std::vector<std::int64_t>& votes, int seats, int threshold_permille) {
    return highest_averages(votes, seats, threshold_permille, [](int s) { return 2 * static_cast<std::int64_t>(s) + 1; });
}
std::vector<int> hare_quota(const std::vector<std::int64_t>& votes, int seats, int threshold_permille) { return largest_remainder(votes, seats, threshold_permille, false); }
std::vector<int> droop_quota(const std::vector<std::int64_t>& votes, int seats, int threshold_permille) { return largest_remainder(votes, seats, threshold_permille, true); }

std::int64_t majority_of(std::int64_t t, int threshold_permille) { return t * threshold_permille / 1000 + 1; }

std::vector<Coalition> minimum_winning_coalitions(const std::vector<std::int64_t>& seats, int threshold_permille) {
    std::vector<Coalition> out;
    const std::size_t n = std::min<std::size_t>(seats.size(), 16);
    const std::int64_t majority = majority_of(total(seats), threshold_permille);
    // Every subset, by size then lexicographic (itertools.combinations order).
    std::vector<std::vector<int>> subsets;
    for (std::uint32_t mask = 1; mask < (1u << n); ++mask) {
        std::vector<int> m;
        for (std::size_t i = 0; i < n; ++i)
            if (mask & (1u << i)) m.push_back(static_cast<int>(i));
        subsets.push_back(std::move(m));
    }
    std::stable_sort(subsets.begin(), subsets.end(), [](const auto& a, const auto& b) { return a.size() != b.size() ? a.size() < b.size() : a < b; });
    for (const auto& m : subsets) {
        std::int64_t sum = 0;
        for (const int p : m) sum += seats[static_cast<std::size_t>(p)];
        if (sum < majority) continue;
        const bool minimal = std::none_of(m.begin(), m.end(), [&](int p) { return sum - seats[static_cast<std::size_t>(p)] >= majority; });
        if (minimal) out.push_back({m, sum, 0});
    }
    return out;
}

std::vector<Coalition> minimum_connected_winning(const std::vector<std::int64_t>& seats, const std::vector<double>& positions, int threshold_permille, double max_distance) {
    std::vector<Coalition> out;
    for (Coalition c : minimum_winning_coalitions(seats, threshold_permille)) {
        double lo = positions[static_cast<std::size_t>(c.members.front())], hi = lo;
        for (const int p : c.members) {
            lo = std::min(lo, positions[static_cast<std::size_t>(p)]);
            hi = std::max(hi, positions[static_cast<std::size_t>(p)]);
        }
        c.range = hi - lo;
        if (c.range <= max_distance) out.push_back(std::move(c));
    }
    std::stable_sort(out.begin(), out.end(), [](const Coalition& a, const Coalition& b) { return a.range < b.range; });
    return out;
}

double coalition_strain(const std::vector<std::vector<double>>& positions, const std::vector<double>& weights) {
    const std::size_t n = positions.size();
    if (n < 2) return 0.0;
    double wsum = 0;
    for (std::size_t i = 0; i < n; ++i) wsum += i < weights.size() ? weights[i] : 1.0;
    if (wsum == 0) return 0.0;
    double strain = 0, wtotal = 0;
    for (std::size_t i = 0; i < n; ++i)
        for (std::size_t j = i + 1; j < n; ++j) {
            double d2 = 0;
            for (std::size_t k = 0; k < positions[i].size() && k < positions[j].size(); ++k) d2 += (positions[i][k] - positions[j][k]) * (positions[i][k] - positions[j][k]);
            const double w = ((i < weights.size() ? weights[i] : 1.0) / wsum) * ((j < weights.size() ? weights[j] : 1.0) / wsum);
            strain += std::sqrt(d2) * w;
            wtotal += w;
        }
    return wtotal == 0 ? 0.0 : strain / wtotal;
}

double predict_coalition_stability(double strain, double majority_margin, int parties) {
    const double strain_factor = 1.0 / (1.0 + strain);
    const double margin_factor = 0.5 + 0.5 * std::clamp(majority_margin * 5, 0.0, 1.0);
    const double party_factor = 1.0 / std::sqrt(static_cast<double>(std::max(1, parties)));
    const double raw = strain_factor * margin_factor * party_factor;
    return 1.0 / (1.0 + std::exp(-5 * (raw - 0.5)));
}

Formation form_government(const std::vector<std::int64_t>& seats, const std::vector<std::vector<double>>& positions, int threshold_permille, double max_distance) {
    Formation f;
    const std::int64_t t = total(seats);
    f.majority = majority_of(t, threshold_permille);
    std::vector<double> first;
    for (const auto& p : positions) first.push_back(p.empty() ? 0.0 : p.front());
    std::vector<Coalition> c = minimum_connected_winning(seats, first, threshold_permille, max_distance);
    if (c.empty()) c = minimum_winning_coalitions(seats, threshold_permille);
    if (c.empty() || t <= 0) return f;
    f.success = true;
    f.members = c.front().members;
    f.seats = c.front().seats;
    std::vector<std::vector<double>> pos;
    std::vector<double> w;
    for (const int m : f.members) {
        pos.push_back(positions[static_cast<std::size_t>(m)]);
        w.push_back(static_cast<double>(seats[static_cast<std::size_t>(m)]));
    }
    f.strain = coalition_strain(pos, w);
    f.margin = static_cast<double>(f.seats - f.majority) / static_cast<double>(t);
    f.stability = predict_coalition_stability(f.strain, f.margin, static_cast<int>(f.members.size()));
    return f;
}

double collapse_probability(int months, double strain, double stability, double base_rate, int max_term) {
    if (months >= max_term) return 1.0;
    const double time_factor = static_cast<double>(months) / static_cast<double>(max_term);
    const double hazard = base_rate * (1.0 + strain) * (1.0 + (1.0 - stability));
    const double x = 10 * (time_factor - 0.5);
    return std::clamp(hazard / (1.0 + std::exp(-x)), 0.0, 1.0);
}

std::vector<int> laver_shepsle(const std::vector<int>& coalition, const std::vector<std::int64_t>& seats, const std::vector<std::vector<double>>& positions) {
    const std::size_t dims = coalition.empty() ? 0 : positions[static_cast<std::size_t>(coalition.front())].size();
    std::vector<int> out(dims, -1);
    std::int64_t t = 0;
    for (const int p : coalition) t += seats[static_cast<std::size_t>(p)];
    for (std::size_t d = 0; d < dims; ++d) {
        std::vector<int> order = coalition;
        std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return positions[static_cast<std::size_t>(a)][d] < positions[static_cast<std::size_t>(b)][d]; });
        std::int64_t cum = 0;
        for (const int p : order) {
            cum += seats[static_cast<std::size_t>(p)];
            if (cum * 2 > t) {
                out[d] = p;
                break;
            }
        }
    }
    return out;
}

std::optional<int> condorcet_winner(const std::vector<Ballot>& ballots, int candidates) {
    const auto n = static_cast<std::size_t>(std::max(0, candidates));
    std::vector<std::int64_t> pair(n * n, 0);  // pair[i*n+j]: weight preferring i to j
    for (const Ballot& b : ballots) {
        std::vector<std::size_t> rank(n, n + 1);  // unranked: last
        for (std::size_t k = 0; k < b.ranking.size(); ++k)
            if (b.ranking[k] >= 0 && static_cast<std::size_t>(b.ranking[k]) < n) rank[static_cast<std::size_t>(b.ranking[k])] = k;
        for (std::size_t i = 0; i < n; ++i)
            for (std::size_t j = 0; j < n; ++j)
                if (i != j && rank[i] < rank[j]) pair[i * n + j] += b.weight;
    }
    for (std::size_t c = 0; c < n; ++c) {
        bool all = true;
        for (std::size_t o = 0; o < n && all; ++o)
            if (o != c && pair[c * n + o] <= pair[o * n + c]) all = false;
        if (all) return static_cast<int>(c);
    }
    return std::nullopt;
}

int plurality_winner(const std::vector<Ballot>& ballots, int candidates) {
    std::vector<std::int64_t> first(static_cast<std::size_t>(std::max(0, candidates)), 0);
    for (const Ballot& b : ballots)
        if (!b.ranking.empty() && b.ranking.front() >= 0 && b.ranking.front() < candidates) first[static_cast<std::size_t>(b.ranking.front())] += b.weight;
    return first.empty() ? -1 : static_cast<int>(std::max_element(first.begin(), first.end()) - first.begin());
}

}  // namespace aeternum::sim::electoral

#pragma once
// Land movement network of the armies (docs/military.md). Vertices are the
// land provinces of the imported map; edges are their land borders
// (ProvinceRecord::neighbors, from the topology graph: point contacts, straits
// and sea zones are not land links). Geography only: who may enter a province is
// a separate rule (sim/military.hpp), given to each search as a predicate.
//
// Shortest paths use the Boost Graph Library (Boost 1.89.0, header only),
// hidden behind this interface: no other header of the game includes Boost.
//
// Cost of a link = whole days of march = ceil(great-circle km between the label
// points of the two provinces / km per day), at least one. A* uses as heuristic
// the great-circle km left to the goal / km per day: it never exceeds the real
// cost (each link costs at least its own distance, and the great circle obeys
// the triangle inequality), so A* returns the same minimum as Dijkstra.
//
// E4.1: a LegTimeModel, when set, lengthens a leg by the conditions of the day
// (sim/movement_environment.hpp). It never shortens one, so the heuristic stays
// admissible. Without one, or without a day, a leg costs what it always did.

#include <climits>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "geo/types.hpp"
#include "sim/climate_exposure.hpp"

namespace aeternum::world {
struct WorldMap;
}

namespace aeternum::sim {

enum class PathAlgorithm { AStar, Dijkstra };

struct PathResult {
    bool found = false;
    std::vector<std::string> provinces;  // start to goal, both included (just the start when they coincide)
    int days = 0;                        // marching days at the requested speed
    std::string reason;                  // why not, in Italian, for the interface
    std::size_t examined = 0;            // provinces taken from the queue (performance)
};

inline constexpr int kNoDay = INT_MIN;                // a search with no date: the base cost
inline constexpr std::int64_t kLegWhole = 1'000'000'000;  // a whole leg, in ArmyOrder::leg_progress

// A day's share of a leg of `days`, rounded up. A whole number of days stays exact, so constant
// conditions give the leg exactly ceil(days) days of march.
[[nodiscard]] std::int64_t leg_step_for(double days);

// How long a leg takes under the conditions of a day. Pure: the same arguments give the same result.
class LegTimeModel {
public:
    virtual ~LegTimeModel() = default;
    // Days the leg would take if the conditions of `day` lasted; at least `base_days`.
    [[nodiscard]] virtual double leg_days(int from, int to, double base_days, int day) const = 0;
    // Days of march to finish it from `progress`, a day at a time from `first_day`: the sum of
    // leg_step_for(leg_days(...)) reaching kLegWhole. A model may do this faster, not differently.
    [[nodiscard]] virtual int march_days(int from, int to, double base_days, int first_day, std::int64_t progress) const;
    // E4.2: how hard a day on this leg is, in thousandths: at least 1000. No river in it: a wait is not a climb.
    [[nodiscard]] virtual int difficulty_permille(int from, int to, int day) const;
    // E4.2: how hard the ground and the season of a province are for an army at rest, in thousandths: at least 1000.
    [[nodiscard]] virtual int harshness_permille(int province, int day) const;
    // E4.3: the mean daily minimum and maximum an army meets in a province, or on the leg to `to` (-1: halted).
    [[nodiscard]] virtual ThermalDay thermal_day(int province, int to, int day) const;
    // E4.4.1: what can be expected there on that day: the monthly means of the reference climate, without
    // the anomaly of that year, which no one could know beforehand. By default, what will be.
    [[nodiscard]] virtual ThermalDay forecast_day(int province, int day) const;
};

class MovementGraph {
public:
    MovementGraph();
    ~MovementGraph();
    MovementGraph(MovementGraph&&) noexcept;
    MovementGraph& operator=(MovementGraph&&) noexcept;
    MovementGraph(const MovementGraph&) = delete;
    MovementGraph& operator=(const MovementGraph&) = delete;

    // The land provinces of the imported map and their land borders.
    [[nodiscard]] static MovementGraph from_world(const world::WorldMap& map);
    // Any graph (tests): ids, label points, links as pairs of indices; duplicate
    // links (a province pair sharing several borders) count once.
    [[nodiscard]] static MovementGraph from_parts(std::vector<std::string> ids, std::vector<geo::LonLat> points,
                                                  const std::vector<std::pair<std::uint32_t, std::uint32_t>>& links);

    [[nodiscard]] std::size_t vertex_count() const;
    [[nodiscard]] std::size_t edge_count() const;
    [[nodiscard]] int index(std::string_view id) const;  // -1 when not a land province of the graph
    [[nodiscard]] const std::string& id(int vertex) const;
    [[nodiscard]] geo::LonLat point(int vertex) const;
    [[nodiscard]] std::vector<int> neighbours(int vertex) const;
    [[nodiscard]] double link_km(int a, int b) const;                     // -1 when not adjacent
    // The base cost: distance and speed only, in any season (the reach of supply, retreats).
    [[nodiscard]] int leg_days(int a, int b, double km_per_day) const;   // -1 when not adjacent

    // Set once, before the graph is shared. Null: the base cost everywhere.
    void set_time_model(std::shared_ptr<const LegTimeModel> model);
    [[nodiscard]] const LegTimeModel* time_model() const;
    // What a day of march towards b adds to ArmyOrder::leg_progress, under the conditions of `day`;
    // kLegWhole divided by the days the leg would take, rounded up, so n equal days cover n-day legs.
    [[nodiscard]] std::int64_t leg_step(int a, int b, double km_per_day, int day) const;
    // Days to finish a leg from `progress`, marching from `first_day` on, a day at a time. -1 when not adjacent.
    [[nodiscard]] int leg_days_from(int a, int b, double km_per_day, int first_day, std::int64_t progress = 0) const;

    // `passable(vertex)` says whether the army may enter a province; the start
    // is always allowed (the army is already there). `first_day` is the first day of march: each
    // leg is priced from the day the march would reach it.
    using Passable = std::function<bool(int vertex)>;
    [[nodiscard]] PathResult find_path(std::string_view from, std::string_view to, double km_per_day, const Passable& passable,
                                       PathAlgorithm algorithm = PathAlgorithm::AStar, int first_day = kNoDay) const;
    // The nearest province, in days of march, for which `goal(vertex)` holds,
    // within `max_days` (Dijkstra, stopped at the first goal); the start does
    // not count. The path leads to it; not found when there is none in range.
    [[nodiscard]] PathResult nearest(std::string_view from, double km_per_day, const Passable& passable, const std::function<bool(int vertex)>& goal,
                                     int max_days, int first_day = kNoDay) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace aeternum::sim

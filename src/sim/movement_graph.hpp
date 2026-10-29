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

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "geo/types.hpp"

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
    [[nodiscard]] int leg_days(int a, int b, double km_per_day) const;   // -1 when not adjacent

    // `passable(vertex)` says whether the army may enter a province; the start
    // is always allowed (the army is already there).
    using Passable = std::function<bool(int vertex)>;
    [[nodiscard]] PathResult find_path(std::string_view from, std::string_view to, double km_per_day, const Passable& passable,
                                       PathAlgorithm algorithm = PathAlgorithm::AStar) const;
    // The nearest province, in days of march, for which `goal(vertex)` holds,
    // within `max_days` (Dijkstra, stopped at the first goal); the start does
    // not count. The path leads to it; not found when there is none in range.
    [[nodiscard]] PathResult nearest(std::string_view from, double km_per_day, const Passable& passable, const std::function<bool(int vertex)>& goal,
                                     int max_days) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace aeternum::sim

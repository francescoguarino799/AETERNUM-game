#include "sim/movement_graph.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <queue>
#include <set>
#include <tuple>
#include <unordered_map>

#include <boost/graph/adjacency_list.hpp>
#include <boost/graph/astar_search.hpp>
#include <boost/graph/connected_components.hpp>
#include <boost/graph/dijkstra_shortest_paths.hpp>
#include <boost/graph/filtered_graph.hpp>
#include <boost/property_map/function_property_map.hpp>

#include "geo/geometry.hpp"
#include "world/world_map.hpp"

namespace aeternum::sim {

namespace {

// Undirected land graph; the edge property is the length of the link in km.
using Graph = boost::adjacency_list<boost::vecS, boost::vecS, boost::undirectedS, boost::no_property, boost::property<boost::edge_weight_t, double>>;
using Vertex = boost::graph_traits<Graph>::vertex_descriptor;
using Edge = boost::graph_traits<Graph>::edge_descriptor;

// Hides the provinces the army may not enter; the start always stays.
struct EnterFilter {
    const MovementGraph::Passable* passable = nullptr;
    Vertex start = 0;
    bool operator()(Vertex v) const { return v == start || passable == nullptr || !*passable || (*passable)(static_cast<int>(v)); }
};
using Filtered = boost::filtered_graph<Graph, boost::keep_all, EnterFilter>;

struct GoalReached {};  // stops a search as soon as the goal leaves the queue

int days_for(double km, double km_per_day) { return std::max(1, static_cast<int>(std::ceil(km / km_per_day - 1e-9))); }

}  // namespace

std::int64_t leg_step_for(double days) {
    double d = std::max(1.0, days);
    // The same tolerance as days_for.
    if (const double whole = std::round(d); std::fabs(d - whole) <= 1e-9) d = whole;
    return static_cast<std::int64_t>(std::ceil(static_cast<double>(kLegWhole) / d));
}

int LegTimeModel::difficulty_permille(int, int, int) const { return 1000; }
int LegTimeModel::harshness_permille(int, int) const { return 1000; }
ThermalDay LegTimeModel::thermal_day(int, int, int) const { return {}; }
ThermalDay LegTimeModel::forecast_day(int province, int day) const { return thermal_day(province, -1, day); }

int LegTimeModel::march_days(int from, int to, double base_days, int first_day, std::int64_t progress) const {
    int days = 0;
    for (int day = first_day; progress < kLegWhole; ++day, ++days) progress += leg_step_for(leg_days(from, to, base_days, day));
    return days;
}

struct MovementGraph::Impl {
    Graph graph;
    std::vector<std::string> ids;
    std::vector<geo::LonLat> points;
    std::unordered_map<std::string, int> index;
    std::vector<int> component;  // land masses: provinces linked by land, with any owner
    std::shared_ptr<const LegTimeModel> model;

    // Whole days of a leg for a search reaching it after `elapsed` days.
    [[nodiscard]] double cost(const Edge& e, double km_per_day, int first_day, double elapsed) const;
    // The search when a leg's price depends on the day. Boost's astar_search relaxes an undirected
    // edge both ways with one weight, which is wrong when the weight is that of a day: it can lower
    // a province reached earlier. A march is first in, first out (leaving later never arrives
    // earlier: each day adds a positive share), so this label-setting search is exact.
    [[nodiscard]] PathResult dated_path(int s, int t, double km_per_day, const Passable& passable, int first_day, bool heuristic) const;
};

PathResult MovementGraph::Impl::dated_path(int s, int t, double km_per_day, const Passable& passable, int first_day, bool heuristic) const {
    PathResult out;
    const std::size_t n = ids.size();
    std::vector<double> dist(n, std::numeric_limits<double>::max());
    std::vector<int> pred(n, -1);
    std::vector<char> done(n, 0);
    const auto estimate = [&](int v) { return heuristic ? geo::great_circle_km(points[static_cast<std::size_t>(v)], points[static_cast<std::size_t>(t)]) / km_per_day : 0.0; };
    using Item = std::tuple<double, double, int>;  // estimate to the goal, days so far, province: ties are deterministic
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> queue;
    dist[static_cast<std::size_t>(s)] = 0;
    queue.emplace(estimate(s), 0.0, s);
    while (!queue.empty()) {
        const int v = std::get<2>(queue.top());
        queue.pop();
        const auto u = static_cast<std::size_t>(v);
        if (done[u]) continue;
        done[u] = 1;
        ++out.examined;
        if (v == t) break;
        for (auto [it, end] = boost::out_edges(static_cast<Vertex>(v), graph); it != end; ++it) {
            const int w = static_cast<int>(boost::target(*it, graph));
            const auto x = static_cast<std::size_t>(w);
            if (done[x] || (passable && !passable(w))) continue;
            const double d = dist[u] + cost(*it, km_per_day, first_day, dist[u]);
            if (d < dist[x]) {
                dist[x] = d;
                pred[x] = v;
                queue.emplace(d + estimate(w), d, w);
            }
        }
    }
    if (!done[static_cast<std::size_t>(t)]) {
        out.reason = "ogni percorso via terra attraversa territori non accessibili";
        return out;
    }
    std::vector<std::string> back;
    for (int v = t; v != -1; v = pred[static_cast<std::size_t>(v)]) back.push_back(ids[static_cast<std::size_t>(v)]);
    out.provinces.assign(back.rbegin(), back.rend());
    out.days = static_cast<int>(std::lround(dist[static_cast<std::size_t>(t)]));
    out.found = true;
    return out;
}

double MovementGraph::Impl::cost(const Edge& e, double km_per_day, int first_day, double elapsed) const {
    const double km = boost::get(boost::edge_weight, graph, e);
    if (!model || first_day == kNoDay) return days_for(km, km_per_day);
    return model->march_days(static_cast<int>(boost::source(e, graph)), static_cast<int>(boost::target(e, graph)), km / km_per_day, first_day + static_cast<int>(elapsed), 0);
}

MovementGraph::MovementGraph() : impl_(std::make_unique<Impl>()) {}
MovementGraph::~MovementGraph() = default;
MovementGraph::MovementGraph(MovementGraph&&) noexcept = default;
MovementGraph& MovementGraph::operator=(MovementGraph&&) noexcept = default;

MovementGraph MovementGraph::from_parts(std::vector<std::string> ids, std::vector<geo::LonLat> points,
                                        const std::vector<std::pair<std::uint32_t, std::uint32_t>>& links) {
    MovementGraph g;
    Impl& d = *g.impl_;
    d.ids = std::move(ids);
    d.points = std::move(points);
    d.points.resize(d.ids.size());
    d.graph = Graph(d.ids.size());
    for (std::size_t i = 0; i < d.ids.size(); ++i) d.index.emplace(d.ids[i], static_cast<int>(i));
    std::set<std::pair<std::uint32_t, std::uint32_t>> seen;
    for (auto [a, b] : links) {
        if (a == b || a >= d.ids.size() || b >= d.ids.size()) continue;
        if (a > b) std::swap(a, b);
        if (!seen.insert({a, b}).second) continue;
        boost::add_edge(a, b, geo::great_circle_km(d.points[a], d.points[b]), d.graph);
    }
    d.component.assign(d.ids.size(), 0);
    boost::connected_components(d.graph, d.component.data());
    return g;
}

MovementGraph MovementGraph::from_world(const world::WorldMap& map) {
    std::vector<std::string> ids;
    std::vector<geo::LonLat> points;
    std::vector<std::pair<std::uint32_t, std::uint32_t>> links;
    for (std::uint32_t i = 0; i < map.provinces.size(); ++i) {
        const world::ProvinceRecord& p = map.provinces[i];
        ids.push_back(p.id);
        points.push_back(p.label_point);
        for (const std::uint32_t n : p.neighbors)
            if (n < map.provinces.size()) links.emplace_back(i, n);
    }
    return from_parts(std::move(ids), std::move(points), links);
}

std::size_t MovementGraph::vertex_count() const { return boost::num_vertices(impl_->graph); }
std::size_t MovementGraph::edge_count() const { return boost::num_edges(impl_->graph); }

int MovementGraph::index(std::string_view id) const {
    const auto it = impl_->index.find(std::string(id));
    return it == impl_->index.end() ? -1 : it->second;
}

const std::string& MovementGraph::id(int vertex) const { return impl_->ids.at(static_cast<std::size_t>(vertex)); }
geo::LonLat MovementGraph::point(int vertex) const { return impl_->points.at(static_cast<std::size_t>(vertex)); }

std::vector<int> MovementGraph::neighbours(int vertex) const {
    std::vector<int> out;
    for (auto [it, end] = boost::adjacent_vertices(static_cast<Vertex>(vertex), impl_->graph); it != end; ++it) out.push_back(static_cast<int>(*it));
    std::sort(out.begin(), out.end());
    return out;
}

double MovementGraph::link_km(int a, int b) const {
    if (a < 0 || b < 0 || static_cast<std::size_t>(std::max(a, b)) >= vertex_count()) return -1;
    const auto [e, found] = boost::edge(static_cast<Vertex>(a), static_cast<Vertex>(b), impl_->graph);
    return found ? boost::get(boost::edge_weight, impl_->graph, e) : -1;
}

int MovementGraph::leg_days(int a, int b, double km_per_day) const {
    const double km = link_km(a, b);
    return km < 0 ? -1 : days_for(km, km_per_day);
}

void MovementGraph::set_time_model(std::shared_ptr<const LegTimeModel> model) { impl_->model = std::move(model); }
const LegTimeModel* MovementGraph::time_model() const { return impl_->model.get(); }

std::int64_t MovementGraph::leg_step(int a, int b, double km_per_day, int day) const {
    const double km = link_km(a, b);
    if (km < 0) return kLegWhole;
    return leg_step_for(impl_->model && day != kNoDay ? impl_->model->leg_days(a, b, km / km_per_day, day) : km / km_per_day);
}

int MovementGraph::leg_days_from(int a, int b, double km_per_day, int first_day, std::int64_t progress) const {
    const double km = link_km(a, b);
    if (km < 0) return -1;
    if (impl_->model && first_day != kNoDay) return impl_->model->march_days(a, b, km / km_per_day, first_day, progress);
    int days = 0;
    for (; progress < kLegWhole; ++days) progress += leg_step_for(km / km_per_day);
    return days;
}

PathResult MovementGraph::find_path(std::string_view from, std::string_view to, double km_per_day, const Passable& passable,
                                    PathAlgorithm algorithm, int first_day) const {
    PathResult out;
    const int s = index(from), t = index(to);
    if (s < 0) {
        out.reason = "provincia di partenza sconosciuta";
        return out;
    }
    if (t < 0) {
        out.reason = "la destinazione non è una provincia di terra";
        return out;
    }
    if (s == t) {
        out.found = true;
        out.provinces = {std::string(from)};
        return out;
    }
    if (passable && !passable(t)) {
        out.reason = "la destinazione non è accessibile a questo esercito";
        return out;
    }
    const Impl& d = *impl_;
    if (d.component[static_cast<std::size_t>(s)] != d.component[static_cast<std::size_t>(t)]) {
        out.reason = boost::degree(static_cast<Vertex>(t), d.graph) == 0
                         ? "la destinazione si raggiunge solo per mare: i trasporti navali non esistono ancora"
                         : "nessun collegamento via terra: servono le flotte, non ancora disponibili";
        return out;
    }

    if (d.model && first_day != kNoDay) return d.dated_path(s, t, km_per_day, passable, first_day, algorithm == PathAlgorithm::AStar);

    const Filtered fg(d.graph, boost::keep_all{}, EnterFilter{&passable, static_cast<Vertex>(s)});
    const std::size_t n = boost::num_vertices(d.graph);
    std::vector<Vertex> pred(n);
    std::vector<double> dist(n, std::numeric_limits<double>::infinity());
    const auto index_map = boost::get(boost::vertex_index, fg);
    auto pred_map = boost::make_iterator_property_map(pred.begin(), index_map);
    auto dist_map = boost::make_iterator_property_map(dist.begin(), index_map);
    // Weights are whole days at this army's speed, from the day the march reaches the leg (the
    // search leaves a province by its out-edges, so the source of an edge is the side reached first).
    auto weight = boost::make_function_property_map<Edge, double>([&](const Edge& e) { return d.cost(e, km_per_day, first_day, dist[boost::source(e, d.graph)]); });
    const Vertex goal = static_cast<Vertex>(t);
    std::size_t examined = 0;

    if (algorithm == PathAlgorithm::AStar) {
        struct Heuristic : boost::astar_heuristic<Filtered, double> {
            const Impl* d;
            Vertex goal;
            double speed;
            double operator()(Vertex v) const { return geo::great_circle_km(d->points[v], d->points[goal]) / speed; }
        };
        struct Visitor : boost::default_astar_visitor {
            Vertex goal;
            std::size_t* examined;
            void examine_vertex(Vertex v, const Filtered&) {
                ++*examined;
                if (v == goal) throw GoalReached{};
            }
        };
        Heuristic h;
        h.d = &d;
        h.goal = goal;
        h.speed = km_per_day;
        Visitor vis;
        vis.goal = goal;
        vis.examined = &examined;
        try {
            boost::astar_search(fg, static_cast<Vertex>(s), h,
                                boost::predecessor_map(pred_map).distance_map(dist_map).weight_map(weight).visitor(vis));
        } catch (const GoalReached&) {
        }
    } else {
        struct Visitor : boost::default_dijkstra_visitor {
            Vertex goal;
            std::size_t* examined;
            void examine_vertex(Vertex v, const Filtered&) {
                ++*examined;
                if (v == goal) throw GoalReached{};
            }
        };
        Visitor vis;
        vis.goal = goal;
        vis.examined = &examined;
        try {
            boost::dijkstra_shortest_paths(fg, static_cast<Vertex>(s), boost::predecessor_map(pred_map).distance_map(dist_map).weight_map(weight).visitor(vis));
        } catch (const GoalReached&) {
        }
    }
    out.examined = examined;
    // Boost initialises unreached distances to numeric_limits<double>::max(), not infinity.
    if (!(dist[goal] < std::numeric_limits<double>::max() / 2)) {
        out.reason = "ogni percorso via terra attraversa territori non accessibili";
        return out;
    }
    std::vector<std::string> back;
    for (Vertex v = goal;; v = pred[v]) {
        back.push_back(d.ids[v]);
        if (v == static_cast<Vertex>(s) || pred[v] == v) break;
    }
    out.provinces.assign(back.rbegin(), back.rend());
    out.days = static_cast<int>(std::lround(dist[goal]));
    out.found = true;
    return out;
}

PathResult MovementGraph::nearest(std::string_view from, double km_per_day, const Passable& passable, const std::function<bool(int vertex)>& goal,
                                  int max_days, int first_day) const {
    PathResult out;
    const int s = index(from);
    if (s < 0) {
        out.reason = "provincia di partenza sconosciuta";
        return out;
    }
    const Impl& d = *impl_;
    const Filtered fg(d.graph, boost::keep_all{}, EnterFilter{&passable, static_cast<Vertex>(s)});
    const std::size_t n = boost::num_vertices(d.graph);
    std::vector<Vertex> pred(n);
    std::vector<double> dist(n, std::numeric_limits<double>::max());
    const auto index_map = boost::get(boost::vertex_index, fg);
    auto pred_map = boost::make_iterator_property_map(pred.begin(), index_map);
    auto dist_map = boost::make_iterator_property_map(dist.begin(), index_map);
    auto weight = boost::make_function_property_map<Edge, double>([&](const Edge& e) { return d.cost(e, km_per_day, first_day, dist[boost::source(e, d.graph)]); });
    struct Found {
        Vertex v;
    };
    struct OutOfRange {};
    struct Visitor : boost::default_dijkstra_visitor {
        Vertex start;
        const std::function<bool(int)>* goal;
        const std::vector<double>* dist;
        double max_days;
        std::size_t* examined;
        void examine_vertex(Vertex v, const Filtered&) {
            ++*examined;
            if ((*dist)[v] > max_days) throw OutOfRange{};
            if (v != start && (*goal)(static_cast<int>(v))) throw Found{v};
        }
    };
    std::size_t examined = 0;
    Visitor vis;
    vis.start = static_cast<Vertex>(s);
    vis.goal = &goal;
    vis.dist = &dist;
    vis.max_days = max_days;
    vis.examined = &examined;
    std::optional<Vertex> found;
    try {
        boost::dijkstra_shortest_paths(fg, static_cast<Vertex>(s), boost::predecessor_map(pred_map).distance_map(dist_map).weight_map(weight).visitor(vis));
    } catch (const Found& f) {
        found = f.v;
    } catch (const OutOfRange&) {
    }
    out.examined = examined;
    if (!found) {
        out.reason = "nessuna provincia adatta entro " + std::to_string(max_days) + " giorni di marcia";
        return out;
    }
    std::vector<std::string> back;
    for (Vertex v = *found;; v = pred[v]) {
        back.push_back(d.ids[v]);
        if (v == static_cast<Vertex>(s) || pred[v] == v) break;
    }
    out.provinces.assign(back.rbegin(), back.rend());
    out.days = static_cast<int>(std::lround(dist[*found]));
    out.found = true;
    return out;
}

}  // namespace aeternum::sim

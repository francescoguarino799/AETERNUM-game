// Navigation network of the sea zones: see maritime.hpp and docs/seas.md.

#include "provinces/maritime.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <numbers>
#include <queue>
#include <set>
#include <unordered_map>

#include "geo/clip.hpp"
#include "geo/geometry.hpp"
#include "provinces/spatial.hpp"
#include "provinces/topology.hpp"

namespace aeternum::provinces {

namespace {

using geo::LonLat;
using json = nlohmann::json;
using ojson = nlohmann::ordered_json;
using VKey = std::pair<long long, long long>;

struct VKeyHash {
    std::size_t operator()(const VKey& k) const { return std::hash<long long>{}(k.first * 1'000'003LL ^ k.second); }
};

VKey vkey(LonLat p) { return {std::llround(p.lon * 1e7), std::llround(p.lat * 1e7)}; }

double wrap(double dlon) {
    if (dlon > 180) return dlon - 360;
    if (dlon < -180) return dlon + 360;
    return dlon;
}

double km_between(LonLat a, LonLat b) {
    const double x = wrap(b.lon - a.lon) * std::cos((a.lat + b.lat) * 0.5 * std::numbers::pi / 180.0) * 111.32;
    return std::hypot(x, (b.lat - a.lat) * 110.574);
}

// Distance in km from p to the segment a-b, in a plane tangent at p.
double km_to_segment(LonLat p, LonLat a, LonLat b) {
    const double kx = std::cos(p.lat * std::numbers::pi / 180.0) * 111.32, ky = 110.574;
    const double ax = wrap(a.lon - p.lon) * kx, ay = (a.lat - p.lat) * ky;
    const double bx = wrap(b.lon - p.lon) * kx, by = (b.lat - p.lat) * ky;
    const double dx = bx - ax, dy = by - ay;
    const double len2 = dx * dx + dy * dy;
    const double t = len2 > 0 ? std::clamp(-(ax * dx + ay * dy) / len2, 0.0, 1.0) : 0.0;
    return std::hypot(ax + t * dx, ay + t * dy);
}

double round2(double v) { return std::round(v * 100.0) / 100.0; }
double round6(double v) { return std::round(v * 1e6) / 1e6; }

template <typename F>
void for_each_ring_of(const geo::MultiPolygon& g, F&& f) {
    for (const geo::Polygon& p : g) {
        f(p.outer);
        for (const geo::Ring& h : p.holes) f(h);
    }
}

// Segments of many rings on a grid of `cell` degrees, each with an owner.
class SegmentGrid {
public:
    struct Segment {
        LonLat a, b;
        std::uint32_t owner;
    };

    explicit SegmentGrid(double cell) : cell_(cell) {}

    void add(LonLat a, LonLat b, std::uint32_t owner) {
        const auto index = static_cast<std::uint32_t>(segments_.size());
        segments_.push_back({a, b, owner});
        const long long x0 = cx(std::min(a.lon, b.lon)), x1 = cx(std::max(a.lon, b.lon));
        const long long y0 = cx(std::min(a.lat, b.lat)), y1 = cx(std::max(a.lat, b.lat));
        if ((x1 - x0 + 1) * (y1 - y0 + 1) <= 64) {
            for (long long x = x0; x <= x1; ++x) {
                for (long long y = y0; y <= y1; ++y) cells_[{x, y}].push_back(index);
            }
            return;
        }
        // Long segments (cut lines across the oceans): the cells along the line.
        const double len = std::hypot(b.lon - a.lon, b.lat - a.lat);
        const int steps = static_cast<int>(std::ceil(len / (cell_ * 0.5)));
        std::set<VKey> seen;
        for (int k = 0; k <= steps; ++k) {
            const double f = static_cast<double>(k) / steps;
            const LonLat q{a.lon + (b.lon - a.lon) * f, a.lat + (b.lat - a.lat) * f};
            for (long long dx = -1; dx <= 1; ++dx) {
                for (long long dy = -1; dy <= 1; ++dy) {
                    const VKey c{cx(q.lon) + dx, cx(q.lat) + dy};
                    if (seen.insert(c).second) cells_[c].push_back(index);
                }
            }
        }
    }

    // Calls f(segment, km) for every segment within `km` of p (each once).
    template <typename F>
    void near(LonLat p, double km, F&& f) const {
        ++stamp_;
        if (visited_.size() < segments_.size()) visited_.resize(segments_.size(), 0);
        const double rlat = km / 110.574 + 1e-9;
        const double rlon = km / (111.32 * std::max(0.02, std::cos(p.lat * std::numbers::pi / 180.0))) + 1e-9;
        auto scan = [&](double lon) {
            for (long long x = cx(lon - rlon); x <= cx(lon + rlon); ++x) {
                for (long long y = cx(p.lat - rlat); y <= cx(p.lat + rlat); ++y) {
                    const auto it = cells_.find({x, y});
                    if (it == cells_.end()) continue;
                    for (const std::uint32_t i : it->second) {
                        if (visited_[i] == stamp_) continue;
                        visited_[i] = stamp_;
                        const Segment& s = segments_[i];
                        const double d = km_to_segment(p, s.a, s.b);
                        if (d <= km) f(s, d);
                    }
                }
            }
        };
        scan(p.lon);
        // Rings are split at the antimeridian: look on the other side too.
        if (p.lon + rlon > 180) scan(p.lon - 360);
        if (p.lon - rlon < -180) scan(p.lon + 360);
    }

    [[nodiscard]] const std::vector<Segment>& segments() const { return segments_; }

private:
    [[nodiscard]] long long cx(double v) const { return static_cast<long long>(std::floor(v / cell_)); }
    double cell_;
    std::vector<Segment> segments_;
    std::unordered_map<VKey, std::vector<std::uint32_t>, VKeyHash> cells_;
    mutable std::vector<std::uint32_t> visited_;
    mutable std::uint32_t stamp_ = 0;
};

struct ZoneRef {
    const Dataset* set;
    const Province* province;
};

std::vector<ZoneRef> sea_zones(const std::vector<Dataset>& sets) {
    std::vector<ZoneRef> out;
    for (const Dataset& d : sets) {
        for (const Province& p : d.provinces) {
            if (p.kind == ProvinceKind::Sea && !p.geometry.empty()) out.push_back({&d, &p});
        }
    }
    std::sort(out.begin(), out.end(), [](const ZoneRef& a, const ZoneRef& b) { return a.province->id < b.province->id; });
    return out;
}

LonLat representative_point(const geo::MultiPolygon& g) {
    std::size_t best = 0;
    double best_area = -1;
    for (std::size_t i = 0; i < g.size(); ++i) {
        const double a = std::abs(geo::polygon_area_deg2(g[i]));
        if (a > best_area) {
            best_area = a;
            best = i;
        }
    }
    return geo::interior_point(g[best]);
}

// Distance along a direction from p to the first shore (within search_km).
std::optional<double> ray_to_shore(LonLat p, double ux, double uy, const SegmentGrid& shores, double search_km) {
    const double kx = std::cos(p.lat * std::numbers::pi / 180.0) * 111.32, ky = 110.574;
    for (double step = 0.25; step <= search_km; step += 0.25) {
        const LonLat q{p.lon + ux * step / kx, p.lat + uy * step / ky};
        bool hit = false;
        shores.near(q, 0.15, [&](const SegmentGrid::Segment&, double) { hit = true; });
        if (hit) return step;
    }
    return std::nullopt;
}

// Width of a strait at p: the shortest chord through p from shore to shore,
// over 18 directions (every 10 degrees). Approximate: Natural Earth 1:10m.
std::optional<double> strait_width(LonLat p, const SegmentGrid& shores, double search_km) {
    std::optional<double> best;
    for (int k = 0; k < 18; ++k) {
        const double a = k * 10.0 * std::numbers::pi / 180.0;
        const double ux = std::cos(a), uy = std::sin(a);
        const auto there = ray_to_shore(p, ux, uy, shores, best ? std::min(search_km, *best) : search_km);
        if (!there) continue;
        const auto back = ray_to_shore(p, -ux, -uy, shores, best ? std::min(search_km, *best - *there) : search_km);
        if (!back) continue;
        if (!best || *there + *back < *best) best = *there + *back;
    }
    return best;
}

}  // namespace

std::string_view to_string(PassageType v) {
    switch (v) {
        case PassageType::OpenSea: return "open_sea";
        case PassageType::Narrow: return "narrow";
        case PassageType::Strait: return "strait";
    }
    return "open_sea";
}

const ZoneNode* NavigationGraph::zone(const std::string& id) const {
    const auto it = std::lower_bound(zones.begin(), zones.end(), id, [](const ZoneNode& z, const std::string& k) { return z.id < k; });
    return it != zones.end() && it->id == id ? &*it : nullptr;
}

std::vector<std::string> NavigationGraph::neighbours(const std::string& id) const {
    std::vector<std::string> out;
    for (const NavEdge& e : edges) {
        if (e.a == id) out.push_back(e.b);
        if (e.b == id) out.push_back(e.a);
    }
    std::sort(out.begin(), out.end());
    return out;
}

std::vector<std::string> NavigationGraph::route(const std::string& from, const std::string& to) const {
    std::map<std::string, std::size_t> index;
    for (std::size_t i = 0; i < zones.size(); ++i) index[zones[i].id] = i;
    if (!index.contains(from) || !index.contains(to)) return {};
    std::vector<std::vector<std::pair<std::size_t, double>>> adj(zones.size());
    for (const NavEdge& e : edges) {
        const auto a = index.find(e.a), b = index.find(e.b);
        if (a == index.end() || b == index.end()) continue;
        // Through the passage: zone point -> passage -> zone point.
        const double w = km_between(zones[a->second].at, e.at) + km_between(e.at, zones[b->second].at);
        adj[a->second].push_back({b->second, w});
        adj[b->second].push_back({a->second, w});
    }
    std::vector<double> dist(zones.size(), std::numeric_limits<double>::infinity());
    std::vector<std::size_t> prev(zones.size(), zones.size());
    using Item = std::pair<double, std::size_t>;
    std::priority_queue<Item, std::vector<Item>, std::greater<>> queue;
    dist[index[from]] = 0;
    queue.push({0, index[from]});
    while (!queue.empty()) {
        const auto [d, u] = queue.top();
        queue.pop();
        if (d > dist[u]) continue;
        for (const auto& [v, w] : adj[u]) {
            if (d + w < dist[v]) {
                dist[v] = d + w;
                prev[v] = u;
                queue.push({dist[v], v});
            }
        }
    }
    const std::size_t target = index[to];
    if (!std::isfinite(dist[target])) return {};
    std::vector<std::string> path;
    for (std::size_t v = target; v != zones.size(); v = prev[v]) path.push_back(zones[v].id);
    std::reverse(path.begin(), path.end());
    return path;
}

std::vector<std::vector<std::string>> NavigationGraph::components() const {
    std::map<std::string, std::vector<std::string>> adj;
    for (const ZoneNode& z : zones) adj[z.id];
    for (const NavEdge& e : edges) {
        adj[e.a].push_back(e.b);
        adj[e.b].push_back(e.a);
    }
    std::set<std::string> seen;
    std::vector<std::vector<std::string>> out;
    for (const auto& entry : adj) {
        const std::string& start = entry.first;
        if (seen.contains(start)) continue;
        std::vector<std::string> component;
        std::vector<std::string> stack{start};
        seen.insert(start);
        while (!stack.empty()) {
            const std::string u = stack.back();
            stack.pop_back();
            component.push_back(u);
            for (const std::string& v : adj[u]) {
                if (seen.insert(v).second) stack.push_back(v);
            }
        }
        std::sort(component.begin(), component.end());
        out.push_back(std::move(component));
    }
    std::stable_sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.size() > b.size(); });
    return out;
}

NavigationGraph build_navigation(const std::vector<Dataset>& sets, const geo::MultiPolygon* land, const NavigationTolerances& t) {
    NavigationGraph graph;
    const std::vector<ZoneRef> zones = sea_zones(sets);
    std::map<std::string, std::uint32_t> zone_index;
    for (std::uint32_t i = 0; i < zones.size(); ++i) {
        const ZoneRef& z = zones[i];
        zone_index[z.province->id] = i;
        ZoneNode node;
        node.id = z.province->id;
        if (z.province->sea) {
            node.category = z.province->sea->category;
            node.isolated = z.province->sea->isolated;
        }
        const LonLat at = representative_point(z.province->geometry);
        node.at = {round6(at.lon), round6(at.lat)};
        node.area_km2 = round2(geo::area_km2(z.province->geometry));
        graph.zones.push_back(node);
    }

    // 1. Passages: samples every <= 2 km along every zone boundary, other
    //    zones within contact_m. Zones are water, so a shared boundary is water.
    SegmentGrid boundaries(0.05);
    for (std::uint32_t i = 0; i < zones.size(); ++i) {
        for_each_ring_of(zones[i].province->geometry, [&](const geo::Ring& ring) {
            for (std::size_t k = 0; k < ring.size(); ++k) boundaries.add(ring[k], ring[(k + 1) % ring.size()], i);
        });
    }
    struct Shared {
        double km = 0;
        std::vector<LonLat> samples;
    };
    std::map<std::pair<std::uint32_t, std::uint32_t>, Shared> directed;
    for (std::uint32_t i = 0; i < zones.size(); ++i) {
        for_each_ring_of(zones[i].province->geometry, [&](const geo::Ring& ring) {
            for (std::size_t k = 0; k < ring.size(); ++k) {
                const LonLat a = ring[k], b = ring[(k + 1) % ring.size()];
                const double len = km_between(a, b);
                const int n = std::max(1, static_cast<int>(std::ceil(len / 2.0)));
                for (int s = 0; s < n; ++s) {
                    const double f = (s + 0.5) / n;
                    const LonLat q{a.lon + wrap(b.lon - a.lon) * f, a.lat + (b.lat - a.lat) * f};
                    std::set<std::uint32_t> others;
                    boundaries.near(q, t.contact_m / 1000.0, [&](const SegmentGrid::Segment& seg, double) {
                        if (seg.owner != i) others.insert(seg.owner);
                    });
                    for (const std::uint32_t j : others) {
                        Shared& sh = directed[{i, j}];
                        sh.km += len / n;
                        sh.samples.push_back(q);
                    }
                }
            }
        });
    }
    // Coastlines of the zones only (not the boundaries between zones).
    SegmentGrid coastlines(0.05);
    for (const SegmentGrid::Segment& seg : boundaries.segments()) {
        const LonLat m{seg.a.lon + wrap(seg.b.lon - seg.a.lon) * 0.5, (seg.a.lat + seg.b.lat) * 0.5};
        bool between_zones = false;
        boundaries.near(m, t.contact_m / 1000.0, [&](const SegmentGrid::Segment& other, double) {
            if (other.owner != seg.owner) between_zones = true;
        });
        if (!between_zones) coastlines.add(seg.a, seg.b, seg.owner);
    }
    std::map<std::pair<std::uint32_t, std::uint32_t>, const Shared*> pairs;
    for (const auto& [key, sh] : directed) {
        const auto pair = std::pair{std::min(key.first, key.second), std::max(key.first, key.second)};
        const Shared*& best = pairs[pair];
        if (best == nullptr || sh.km > best->km) best = &sh;
    }
    for (const auto& [key, sh] : pairs) {
        // The sample nearest to the mean of the samples, away from the coast
        // when possible (a sample on a coastal vertex is ambiguous): a point
        // on the passage, in open water.
        LonLat mean{0, 0};
        for (const LonLat& q : sh->samples) mean = {mean.lon + q.lon, mean.lat + q.lat};
        mean = {mean.lon / static_cast<double>(sh->samples.size()), mean.lat / static_cast<double>(sh->samples.size())};
        std::vector<std::pair<double, std::size_t>> by_distance;
        for (std::size_t k = 0; k < sh->samples.size(); ++k) by_distance.push_back({km_between(sh->samples[k], mean), k});
        std::sort(by_distance.begin(), by_distance.end());
        LonLat at = sh->samples[by_distance.front().second];
        for (const auto& [d, k] : by_distance) {
            bool near_coast = false;
            coastlines.near(sh->samples[k], 0.1, [&](const SegmentGrid::Segment&, double) { near_coast = true; });
            if (!near_coast) {
                at = sh->samples[k];
                break;
            }
        }
        at = {round6(at.lon), round6(at.lat)};
        const std::string& a = zones[key.first].province->id;
        const std::string& b = zones[key.second].province->id;
        if (sh->km < t.passage_min_km) {
            graph.point_contacts.push_back({std::min(a, b), std::max(a, b), round2(sh->km), at});
            continue;
        }
        NavEdge e;
        e.a = std::min(a, b);
        e.b = std::max(a, b);
        e.passage_km = round2(sh->km);
        e.type = sh->km >= t.narrow_km ? PassageType::OpenSea : PassageType::Narrow;
        e.at = at;
        graph.edges.push_back(e);
    }
    std::sort(graph.edges.begin(), graph.edges.end(), [](const NavEdge& x, const NavEdge& y) { return std::tie(x.a, x.b) < std::tie(y.a, y.b); });
    std::sort(graph.point_contacts.begin(), graph.point_contacts.end(),
              [](const PointContact& x, const PointContact& y) { return std::tie(x.a, x.b) < std::tie(y.a, y.b); });

    // Land provinces: shores of the straits and coasts.
    struct LandRef {
        const Province* province;
        geo::Bounds bounds;
    };
    std::vector<LandRef> lands;
    for (const Dataset& d : sets) {
        for (const Province& p : d.provinces) {
            if (p.kind == ProvinceKind::Land && !p.geometry.empty()) lands.push_back({&p, geo::bounds_of(p.geometry)});
        }
    }
    std::sort(lands.begin(), lands.end(), [](const LandRef& a, const LandRef& b) { return a.province->id < b.province->id; });

    // 2. Straits (declared in the sea sets).
    std::unique_ptr<SegmentGrid> shore_grid;
    if (land != nullptr) {
        shore_grid = std::make_unique<SegmentGrid>(0.05);
        std::vector<geo::Bounds> near_straits;
        for (const Dataset& d : sets) {
            for (const Strait& s : d.set.straits) near_straits.push_back(geo::Bounds{s.at.lon - 3, s.at.lat - 3, s.at.lon + 3, s.at.lat + 3});
        }
        for (const geo::Polygon& p : *land) {
            const geo::Bounds b = geo::bounds_of(p);
            if (std::none_of(near_straits.begin(), near_straits.end(), [&](const geo::Bounds& n) { return n.intersects(b); })) continue;
            auto add_ring = [&](const geo::Ring& ring) {
                for (std::size_t k = 0; k < ring.size(); ++k) shore_grid->add(ring[k], ring[(k + 1) % ring.size()], 0);
            };
            add_ring(p.outer);
            for (const geo::Ring& h : p.holes) add_ring(h);
        }
    }
    for (const Dataset& d : sets) {
        for (const Strait& s : d.set.straits) {
            StraitInfo info;
            info.id = s.id;
            info.zones = s.zones;
            for (const ZoneRef& z : zones) {
                if (geo::bounds_of(z.province->geometry).contains(s.at) && geo::point_in_multipolygon(s.at, z.province->geometry)) {
                    info.in_water = true;
                    info.zone_at = z.province->id;
                    break;
                }
            }
            if (shore_grid) {
                if (const auto w = strait_width(s.at, *shore_grid, t.strait_search_km)) info.width_km = round2(*w);
            }
            // Shores: land provinces within half the width (plus 10 km) of the point.
            const double reach = std::max(10.0, info.width_km.value_or(20.0) * 0.5 + 10.0);
            for (const LandRef& l : lands) {
                if (!l.bounds.expanded(reach / 50.0 + 0.1).contains(s.at)) continue;
                bool close = false;
                for_each_ring_of(l.province->geometry, [&](const geo::Ring& ring) {
                    for (std::size_t k = 0; k < ring.size() && !close; ++k) {
                        close = km_to_segment(s.at, ring[k], ring[(k + 1) % ring.size()]) <= reach;
                    }
                });
                if (close) info.shores.push_back(l.province->id);
            }
            if (s.zones.size() == 2 && zone_index.contains(s.zones[0]) && zone_index.contains(s.zones[1])) {
                const std::string a = std::min(s.zones[0], s.zones[1]), b = std::max(s.zones[0], s.zones[1]);
                const std::uint32_t ia = zone_index[a], ib = zone_index[b];
                for (NavEdge& e : graph.edges) {
                    if (e.a != a || e.b != b) continue;
                    info.connected = true;
                    double best = km_between(s.at, e.at);
                    LonLat nearest = e.at;
                    for (const auto& k : {std::pair{ia, ib}, std::pair{ib, ia}}) {
                        const auto it = directed.find(k);
                        if (it == directed.end()) continue;
                        for (const LonLat& q : it->second.samples) {
                            const double dq = km_between(s.at, q);
                            if (dq < best) {
                                best = dq;
                                nearest = q;
                            }
                        }
                    }
                    info.passage_distance_km = round2(best);
                    info.passage_at = LonLat{round6(nearest.lon), round6(nearest.lat)};
                    if (best <= t.strait_reach_km) {
                        e.type = PassageType::Strait;
                        e.strait = e.strait.empty() ? s.id : e.strait + "," + s.id;
                    }
                }
            }
            graph.straits.push_back(std::move(info));
        }
    }
    std::sort(graph.straits.begin(), graph.straits.end(), [](const StraitInfo& x, const StraitInfo& y) { return x.id < y.id; });

    // 3. Coasts: the boundary of a land province shared with no other land
    //    province, where it runs along the coastline of a sea zone.
    std::unordered_map<VKey, std::vector<std::uint32_t>, VKeyHash> owners;
    for (std::uint32_t i = 0; i < lands.size(); ++i) {
        for_each_ring_of(lands[i].province->geometry, [&](const geo::Ring& ring) {
            for (const LonLat& v : ring) {
                auto& list = owners[vkey(v)];
                if (list.empty() || list.back() != i) list.push_back(i);
            }
        });
    }
    for (std::uint32_t i = 0; i < lands.size(); ++i) {
        const Province& p = *lands[i].province;
        std::map<std::uint32_t, double> by_zone;
        double perimeter = 0;
        std::size_t island_parts = 0;
        for (const geo::Polygon& polygon : p.geometry) {
            bool part_has_border = false;
            double part_coast = 0;
            auto scan = [&](const geo::Ring& ring) {
                for (std::size_t k = 0; k < ring.size(); ++k) {
                    const LonLat a = ring[k], b = ring[(k + 1) % ring.size()];
                    const double len = km_between(a, b);
                    perimeter += len;
                    // Shared with another land province: a land border, not coast.
                    const auto& oa = owners[vkey(a)];
                    const auto& ob = owners[vkey(b)];
                    bool shared = false;
                    for (const std::uint32_t j : oa) {
                        if (j != i && std::find(ob.begin(), ob.end(), j) != ob.end()) shared = true;
                    }
                    if (shared) {
                        part_has_border = true;
                        continue;
                    }
                    const int n = std::max(1, static_cast<int>(std::ceil(len / 1.0)));
                    for (int s = 0; s < n; ++s) {
                        const double f = (s + 0.5) / n;
                        const LonLat q{a.lon + wrap(b.lon - a.lon) * f, a.lat + (b.lat - a.lat) * f};
                        std::uint32_t nearest = 0;
                        double best = std::numeric_limits<double>::infinity();
                        coastlines.near(q, t.coast_m / 1000.0, [&](const SegmentGrid::Segment& seg, double d) {
                            if (d < best || (d == best && seg.owner < nearest)) {
                                best = d;
                                nearest = seg.owner;
                            }
                        });
                        if (std::isfinite(best)) {
                            by_zone[nearest] += len / n;
                            part_coast += len / n;
                        }
                    }
                }
            };
            scan(polygon.outer);
            for (const geo::Ring& h : polygon.holes) scan(h);
            if (!part_has_border && part_coast > 0) ++island_parts;
        }
        const double needed = std::min(t.coast_min_km, t.coast_min_fraction * perimeter);
        LandCoast coast;
        coast.province = p.id;
        coast.island_parts = island_parts;
        for (const auto& [zone, km] : by_zone) {
            if (km < needed) continue;  // a few samples near a corner of another zone
            coast.zones.push_back({zones[zone].province->id, round2(km)});
            coast.coast_km += km;
        }
        if (coast.zones.empty()) continue;
        coast.coast_km = round2(coast.coast_km);
        std::sort(coast.zones.begin(), coast.zones.end(), [](const CoastContact& x, const CoastContact& y) { return x.zone < y.zone; });
        graph.coasts.push_back(std::move(coast));
    }
    return graph;
}

std::string navigation_to_json(const NavigationGraph& g) {
    ojson root;
    root["schema"] = "aeternum-navigation/1";
    root["note"] = "Generated by aeternum_provinces navigation from the official geometries (docs/seas.md). "
                   "Coasts are not ports; passages are geography, not movement rules.";
    ojson zones = ojson::array();
    for (const ZoneNode& z : g.zones) {
        zones.push_back({{"id", z.id}, {"category", std::string(to_string(z.category))}, {"isolated", z.isolated},
                         {"at", {z.at.lon, z.at.lat}}, {"area_km2", z.area_km2}});
    }
    root["zones"] = zones;
    ojson edges = ojson::array();
    for (const NavEdge& e : g.edges) {
        ojson j{{"a", e.a}, {"b", e.b}, {"type", std::string(to_string(e.type))}, {"passage_km", e.passage_km}, {"at", {e.at.lon, e.at.lat}}};
        if (!e.strait.empty()) j["strait"] = e.strait;
        edges.push_back(j);
    }
    root["edges"] = edges;
    ojson coasts = ojson::array();
    for (const LandCoast& c : g.coasts) {
        ojson zs = ojson::array();
        for (const CoastContact& z : c.zones) zs.push_back({{"zone", z.zone}, {"coast_km", z.coast_km}});
        coasts.push_back({{"province", c.province}, {"coast_km", c.coast_km}, {"island_parts", c.island_parts}, {"zones", zs}});
    }
    root["coasts"] = coasts;
    ojson straits = ojson::array();
    for (const StraitInfo& s : g.straits) {
        ojson j{{"id", s.id}, {"zones", s.zones}, {"in_water", s.in_water}, {"zone_at", s.zone_at}, {"connected", s.connected},
                {"shores", s.shores}};
        j["width_km"] = s.width_km ? ojson(*s.width_km) : ojson(nullptr);
        j["passage_distance_km"] = s.passage_distance_km ? ojson(*s.passage_distance_km) : ojson(nullptr);
        j["passage_at"] = s.passage_at ? ojson({s.passage_at->lon, s.passage_at->lat}) : ojson(nullptr);
        straits.push_back(j);
    }
    root["straits"] = straits;
    ojson contacts = ojson::array();
    for (const PointContact& c : g.point_contacts) {
        contacts.push_back({{"a", c.a}, {"b", c.b}, {"shared_km", c.shared_km}, {"at", {c.at.lon, c.at.lat}}});
    }
    root["point_contacts"] = contacts;
    return root.dump(1, '\t') + "\n";
}

std::optional<NavigationGraph> navigation_from_json(const std::string& text, std::string& error) {
    const json root = json::parse(text, nullptr, false);
    if (root.is_discarded() || !root.is_object() || root.value("schema", "") != "aeternum-navigation/1") {
        error = "not an aeternum-navigation/1 file";
        return std::nullopt;
    }
    NavigationGraph g;
    try {
        auto point = [](const json& j) { return LonLat{j.at(0).get<double>(), j.at(1).get<double>()}; };
        for (const json& z : root.at("zones")) {
            ZoneNode n;
            n.id = z.at("id").get<std::string>();
            n.category = parse_sea_category(z.value("category", "sea")).value_or(SeaCategory::Sea);
            n.isolated = z.value("isolated", false);
            n.at = point(z.at("at"));
            n.area_km2 = z.value("area_km2", 0.0);
            g.zones.push_back(n);
        }
        for (const json& e : root.at("edges")) {
            NavEdge n;
            n.a = e.at("a").get<std::string>();
            n.b = e.at("b").get<std::string>();
            const std::string type = e.value("type", "open_sea");
            n.type = type == "strait" ? PassageType::Strait : type == "narrow" ? PassageType::Narrow : PassageType::OpenSea;
            n.passage_km = e.value("passage_km", 0.0);
            n.at = point(e.at("at"));
            n.strait = e.value("strait", "");
            g.edges.push_back(n);
        }
        for (const json& c : root.at("coasts")) {
            LandCoast n;
            n.province = c.at("province").get<std::string>();
            n.coast_km = c.value("coast_km", 0.0);
            n.island_parts = c.value("island_parts", std::size_t{0});
            for (const json& z : c.at("zones")) n.zones.push_back({z.at("zone").get<std::string>(), z.value("coast_km", 0.0)});
            g.coasts.push_back(n);
        }
        for (const json& s : root.value("straits", json::array())) {
            StraitInfo n;
            n.id = s.at("id").get<std::string>();
            n.zones = s.value("zones", std::vector<std::string>{});
            n.in_water = s.value("in_water", false);
            n.zone_at = s.value("zone_at", "");
            n.connected = s.value("connected", false);
            n.shores = s.value("shores", std::vector<std::string>{});
            if (s.contains("width_km") && s["width_km"].is_number()) n.width_km = s["width_km"].get<double>();
            if (s.contains("passage_distance_km") && s["passage_distance_km"].is_number()) {
                n.passage_distance_km = s["passage_distance_km"].get<double>();
            }
            if (s.contains("passage_at") && s["passage_at"].is_array()) n.passage_at = point(s["passage_at"]);
            g.straits.push_back(n);
        }
        for (const json& c : root.value("point_contacts", json::array())) {
            g.point_contacts.push_back({c.at("a").get<std::string>(), c.at("b").get<std::string>(), c.value("shared_km", 0.0), point(c.at("at"))});
        }
    } catch (const std::exception& e) {
        error = e.what();
        return std::nullopt;
    }
    return g;
}

MaritimeResult check_maritime(const std::vector<Dataset>& sets, const NavigationGraph& graph, const MaritimeCheckOptions& options,
                              Report& report) {
    MaritimeResult result;
    const std::vector<ZoneRef> zones = sea_zones(sets);
    std::map<std::string, const ZoneRef*> by_id;
    for (const ZoneRef& z : zones) by_id[z.province->id] = &z;
    std::set<std::string> land_ids;
    for (const Dataset& d : sets) {
        for (const Province& p : d.provinces) {
            if (p.kind == ProvinceKind::Land) land_ids.insert(p.id);
        }
    }
    auto add = [&](Level level, const char* code, const std::string& zone, std::string message) -> Issue& {
        const auto it = by_id.find(zone);
        return report.add(level, code, it != by_id.end() ? it->second->set->set.id : "", zone, std::move(message));
    };

    // 1. Overlaps between sea zones (pairs from the bounding-box index).
    std::vector<geo::Bounds> boxes;
    for (const ZoneRef& z : zones) boxes.push_back(geo::bounds_of(z.province->geometry));
    for (const auto& [i, j] : options.check_overlaps ? candidate_pairs(boxes, 0.0) : std::vector<std::pair<std::uint32_t, std::uint32_t>>{}) {
        const geo::MultiPolygon overlap = geo::clip_intersection(normalized(zones[i].province->geometry), normalized(zones[j].province->geometry));
        const double km2 = geo::area_km2(overlap);
        if (km2 <= 0.0001) continue;
        // Width of the overlap (2 area / perimeter): a sliver a few metres
        // wide along a long shared boundary is rounding, whatever its area.
        double perimeter_km = 0;
        for_each_ring_of(overlap, [&](const geo::Ring& ring) {
            for (std::size_t k = 0; k < ring.size(); ++k) perimeter_km += km_between(ring[k], ring[(k + 1) % ring.size()]);
        });
        const double width_m = perimeter_km > 0 ? 2000.0 * km2 / perimeter_km : 0.0;
        const bool real = km2 > options.overlap_km2 && width_m > options.sliver_width_m;
        Issue& issue = add(real ? Level::Error : Level::Review, real ? "sea.overlap" : "sea.overlap_numeric", zones[i].province->id,
                           "overlaps '" + zones[j].province->id + "' by " + std::to_string(km2).substr(0, 8) + " km2 (about " +
                               std::to_string(static_cast<long long>(std::ceil(width_m))) + " m wide)");
        issue.other = zones[j].province->id;
        issue.value = km2;
        issue.unit = "km2";
        if (!overlap.empty()) issue.at = geo::interior_point(overlap.front());
    }

    // 2. Zones on land and water without zone (against Natural Earth).
    if (options.land != nullptr) {
        const geo::MultiPolygon land = normalized(*options.land);
        std::vector<geo::Bounds> land_boxes;
        for (const geo::Polygon& p : land) land_boxes.push_back(geo::bounds_of(p));
        for (std::size_t i = 0; i < zones.size(); ++i) {
            geo::MultiPolygon near;
            for (std::size_t k = 0; k < land.size(); ++k) {
                if (land_boxes[k].intersects(boxes[i])) near.push_back(land[k]);
            }
            if (near.empty()) continue;
            const geo::MultiPolygon on_land = geo::clip_intersection(normalized(zones[i].province->geometry), near);
            const double km2 = geo::area_km2(on_land);
            if (km2 > options.gap_km2) {
                Issue& issue = add(Level::Error, "sea.on_land", zones[i].province->id,
                                   std::to_string(km2).substr(0, 8) + " km2 of the zone lie on Natural Earth land (an island inside the zone?)");
                issue.value = km2;
                issue.unit = "km2";
                if (!on_land.empty()) issue.at = geo::interior_point(on_land.front());
            }
        }
        geo::MultiPolygon cut = land;
        for (const ZoneRef& z : zones) {
            for (geo::Polygon p : z.province->geometry) {
                geo::normalize_orientation(p);
                cut.push_back(std::move(p));
            }
        }
        result.water_km2 = geo::area_km2(geo::clip_difference_tiled(geo::rectangle(-180, -90, 180, 90), land));
        std::size_t listed = 0;
        for (const geo::Polygon& piece : geo::clip_difference_tiled(geo::rectangle(-180, -90, 180, 90), cut)) {
            const double km2 = geo::polygon_area_km2(piece);
            if (km2 <= options.gap_km2) continue;
            result.gap_km2 += km2;
            ++result.gap_pieces;
            if (listed++ < 200) {
                Issue& issue = report.add(Level::Warning, "sea.gap", "", "", std::to_string(km2).substr(0, 8) + " km2 of water belong to no sea zone");
                issue.value = km2;
                issue.unit = "km2";
                issue.at = geo::interior_point(piece);
            }
        }
        result.covered_km2 = result.water_km2 - result.gap_km2;
        report.note("sea coverage: water " + std::to_string(static_cast<long long>(result.water_km2)) + " km2, in zones " +
                    std::to_string(static_cast<long long>(result.covered_km2)) + " km2, gaps " +
                    std::to_string(static_cast<long long>(result.gap_km2)) + " km2 in " + std::to_string(result.gap_pieces) + " pieces");
    }

    // 3. Graph: unknown zones, isolated and unreachable zones.
    std::map<std::string, std::size_t> degree;
    for (const ZoneRef& z : zones) degree[z.province->id] = 0;
    std::set<std::pair<std::string, std::string>> seen_edges;
    for (const NavEdge& e : graph.edges) {
        for (const std::string& id : {e.a, e.b}) {
            if (!by_id.contains(id)) report.add(Level::Error, "sea.unknown_zone", "", id, "a navigation link refers to a zone that does not exist");
        }
        if (!seen_edges.insert({e.a, e.b}).second) add(Level::Error, "sea.duplicate_link", e.a, "link to '" + e.b + "' listed twice");
        ++degree[e.a];
        ++degree[e.b];
    }
    for (const ZoneNode& z : graph.zones) {
        if (!by_id.contains(z.id)) report.add(Level::Error, "sea.unknown_zone", "", z.id, "the navigation graph lists a zone that does not exist");
    }
    const auto components = graph.components();
    std::set<std::string> main_group;
    if (!components.empty()) main_group.insert(components.front().begin(), components.front().end());
    for (const ZoneRef& z : zones) {
        const std::string& id = z.province->id;
        const bool isolated = z.province->sea && z.province->sea->isolated;
        if (degree[id] == 0 && !isolated) {
            Issue& issue = add(Level::Error, "sea.isolated", id, "no navigable passage to any other zone");
            issue.at = representative_point(z.province->geometry);
        } else if (degree[id] > 0 && !main_group.contains(id) && !isolated) {
            add(Level::Error, "sea.unreachable", id, "not reachable from the world ocean (separate group of zones)");
        } else if (isolated && degree[id] > 0) {
            add(Level::Warning, "sea.declared_isolated_connected", id, "declared isolated but it has navigable passages");
        } else if (isolated) {
            add(Level::Exception, "sea.isolated", id, "isolated by geography, as declared: " + z.province->sea->isolation_note);
        }
    }
    for (const PointContact& c : graph.point_contacts) {
        Issue& issue = add(Level::Review, "sea.point_contact", c.a,
                           "touches '" + c.b + "' along " + std::to_string(c.shared_km).substr(0, 4) + " km only: not a navigable passage");
        issue.other = c.b;
        issue.at = c.at;
    }
    // Every passage point must be water (a link must not cross land).
    if (options.land != nullptr) {
        for (const NavEdge& e : graph.edges) {
            if (geo::point_in_multipolygon(e.at, *options.land)) {
                Issue& issue = add(Level::Error, "sea.passage_on_land", e.a, "the passage to '" + e.b + "' lies on land");
                issue.other = e.b;
                issue.at = e.at;
            }
        }
    }

    // 4. Straits.
    std::map<std::string, const Strait*> declared;
    std::map<std::string, std::string> set_of_strait;
    for (const Dataset& d : sets) {
        for (const Strait& s : d.set.straits) {
            if (declared.contains(s.id) || by_id.contains(s.id) || land_ids.contains(s.id)) {
                report.add(Level::Error, "sea.strait_duplicate_id", d.set.id, s.id, "strait id already used");
            }
            declared[s.id] = &s;
            set_of_strait[s.id] = d.set.id;
            for (const std::string& z : s.zones) {
                if (!by_id.contains(z)) report.add(Level::Error, "sea.strait_unknown_zone", d.set.id, s.id, "strait refers to unknown zone '" + z + "'");
            }
            if (s.crossing != "open") {
                report.add(Level::Warning, "sea.strait_crossing", d.set.id, s.id, "crossing conditions are reserved for later phases: only 'open' is used now");
            }
        }
    }
    for (const StraitInfo& s : graph.straits) {
        const Strait* def = declared.contains(s.id) ? declared[s.id] : nullptr;
        auto issue_at = [&](Level level, const char* code, std::string message) -> Issue& {
            Issue& i = report.add(level, code, set_of_strait[s.id], s.id, std::move(message));
            if (def != nullptr) i.at = def->at;
            return i;
        };
        if (!s.in_water) issue_at(Level::Error, "sea.strait_on_land", "the strait's point is not in any sea zone");
        if (!s.connected) {
            issue_at(Level::Error, "sea.strait_not_connected", "its zones share no navigable passage");
        } else if (s.passage_distance_km && *s.passage_distance_km > options.tolerances.strait_reach_km) {
            issue_at(Level::Warning, "sea.strait_far",
                     "the point is " + std::to_string(static_cast<long long>(*s.passage_distance_km)) + " km from the passage between its zones");
        }
        if (!s.width_km) issue_at(Level::Review, "sea.strait_width_unknown", "width not measurable on Natural Earth 1:10m (shores not found)");
        if (s.shores.empty()) issue_at(Level::Review, "sea.strait_no_shores", "no land province on its shores");
    }

    // 5. Coasts.
    for (const LandCoast& c : graph.coasts) {
        if (!land_ids.contains(c.province)) report.add(Level::Error, "sea.coast_unknown_province", "", c.province, "coast of an unknown land province");
        for (const CoastContact& z : c.zones) {
            if (!by_id.contains(z.zone)) report.add(Level::Error, "sea.coast_unknown_zone", "", c.province, "coast on unknown zone '" + z.zone + "'");
        }
    }

    // 6. Saved graph against the geometries.
    if (options.saved != nullptr) {
        const NavigationGraph& saved = *options.saved;
        auto edge_key = [](const NavEdge& e) { return e.a + "|" + e.b + "|" + std::string(to_string(e.type)); };
        std::set<std::string> a, b;
        for (const NavEdge& e : saved.edges) a.insert(edge_key(e));
        for (const NavEdge& e : graph.edges) b.insert(edge_key(e));
        std::size_t only_saved = 0, only_now = 0;
        for (const std::string& k : a) {
            if (b.contains(k)) continue;
            ++only_saved;
            report.add(Level::Error, "sea.graph_mismatch", "", k.substr(0, k.find('|')), "saved link " + k + " is not in the geometries any more");
        }
        for (const std::string& k : b) {
            if (a.contains(k)) continue;
            ++only_now;
            report.add(Level::Error, "sea.graph_mismatch", "", k.substr(0, k.find('|')), "link " + k + " is missing from the saved graph");
        }
        auto coast_key = [](const LandCoast& c) {
            std::string k = c.province + ":";
            for (const CoastContact& z : c.zones) k += z.zone + ",";
            return k;
        };
        std::set<std::string> ca, cb;
        for (const LandCoast& c : saved.coasts) ca.insert(coast_key(c));
        for (const LandCoast& c : graph.coasts) cb.insert(coast_key(c));
        std::size_t coast_diff = 0;
        for (const std::string& k : ca) coast_diff += cb.contains(k) ? 0u : 1u;
        for (const std::string& k : cb) coast_diff += ca.contains(k) ? 0u : 1u;
        if (coast_diff > 0) {
            report.add(Level::Error, "sea.coast_mismatch", "", "",
                       std::to_string(coast_diff) + " coast entries differ between the saved graph and the geometries");
        }
        report.note("navigation graph against the saved one: " + std::to_string(saved.edges.size()) + " saved links, " +
                    std::to_string(graph.edges.size()) + " regenerated, " + std::to_string(only_saved) + " only saved, " +
                    std::to_string(only_now) + " only regenerated; coast entries differing: " + std::to_string(coast_diff));
    }

    // Coverage by basin (the regions of the sea sets).
    std::map<std::string, std::pair<std::size_t, double>> by_basin;
    for (const ZoneRef& z : zones) {
        std::string basin = z.province->region_id;
        for (const Region& r : z.set->set.regions) {
            if (r.id == z.province->region_id) basin = r.name;
        }
        auto& entry = by_basin[basin.empty() ? std::string("(senza bacino)") : basin];
        ++entry.first;
        entry.second += geo::area_km2(z.province->geometry);
    }
    for (const auto& [basin, entry] : by_basin) {
        report.note("  basin " + basin + ": " + std::to_string(entry.first) + " zones, " +
                    std::to_string(static_cast<long long>(std::llround(entry.second))) + " km2");
    }
    std::map<PassageType, std::size_t> by_type;
    for (const NavEdge& e : graph.edges) ++by_type[e.type];
    std::size_t island_coasts = 0, multi = 0;
    for (const LandCoast& c : graph.coasts) {
        island_coasts += c.island_parts > 0 ? 1u : 0u;
        multi += c.zones.size() > 1 ? 1u : 0u;
    }
    report.note("sea zones: " + std::to_string(zones.size()) + "; navigable links " + std::to_string(graph.edges.size()) + " (open sea " +
                std::to_string(by_type[PassageType::OpenSea]) + ", narrow " + std::to_string(by_type[PassageType::Narrow]) + ", strait " +
                std::to_string(by_type[PassageType::Strait]) + "); point contacts " + std::to_string(graph.point_contacts.size()) +
                "; groups " + std::to_string(components.size()));
    report.note("coasts: " + std::to_string(graph.coasts.size()) + " coastal land provinces of " + std::to_string(land_ids.size()) + " (" +
                std::to_string(multi) + " on more than one zone, " + std::to_string(island_coasts) +
                " with island parts); interior: " + std::to_string(land_ids.size() - graph.coasts.size()));
    return result;
}

}  // namespace aeternum::provinces

#include "provinces/topology.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <set>
#include <unordered_map>

#include "geo/clip.hpp"
#include "geo/geometry.hpp"
#include "geo/projection.hpp"
#include "provinces/io.hpp"
#include "provinces/spatial.hpp"

namespace aeternum::provinces {

namespace {

using geo::LonLat;
using VKey = std::pair<long long, long long>;

struct VHash {
    std::size_t operator()(const VKey& k) const {
        return std::hash<long long>{}(k.first) ^ (std::hash<long long>{}(k.second) * 0x9E3779B97F4A7C15ULL);
    }
};

VKey vkey(LonLat p) { return {std::llround(p.lon * 1e7), std::llround(p.lat * 1e7)}; }

double km_between(LonLat a, LonLat b) {
    const double k = std::numbers::pi / 180.0;
    const double x = (b.lon - a.lon) * std::cos((a.lat + b.lat) * 0.5 * k) * 111.32;
    const double y = (b.lat - a.lat) * 110.574;
    return std::hypot(x, y);
}

template <typename F>
void for_each_ring(const geo::MultiPolygon& g, F&& fn) {
    for (std::size_t k = 0; k < g.size(); ++k) {
        fn(g[k].outer, k, 0);
        for (std::size_t h = 0; h < g[k].holes.size(); ++h) fn(g[k].holes[h], k, h + 1);
    }
}

geo::Bounds expanded(const geo::Bounds& b, double d) { return b.expanded(d); }

// Uniform grid of all province vertices for nearest-province queries.
class VertexGrid {
public:
    VertexGrid(const std::vector<ProvinceRef>& refs, double cell) : cell_(cell) {
        for (std::uint32_t i = 0; i < refs.size(); ++i) {
            for_each_ring(refs[i].province->geometry, [&](const geo::Ring& ring, std::size_t, std::size_t) {
                for (std::size_t v = 0; v < ring.size(); v += std::max<std::size_t>(1, ring.size() / 4000)) {
                    grid_[key(ring[v])].push_back({i, ring[v]});
                }
            });
        }
    }
    // Provinces with a vertex within `km` of p, nearest first.
    [[nodiscard]] std::vector<std::pair<double, std::uint32_t>> near(LonLat p, double km) const {
        std::map<std::uint32_t, double> best;
        const int reach = static_cast<int>(std::ceil(km / (cell_ * 111.32 * std::max(0.05, std::cos(p.lat * std::numbers::pi / 180.0))))) + 1;
        const long long cx = cx_of(p.lon), cy = cx_of(p.lat);
        for (long long x = cx - reach; x <= cx + reach; ++x) {
            for (long long y = cy - reach; y <= cy + reach; ++y) {
                const auto it = grid_.find(pack(x, y));
                if (it == grid_.end()) continue;
                for (const auto& [i, v] : it->second) {
                    const double d = km_between(p, v);
                    if (d > km) continue;
                    auto [entry, inserted] = best.emplace(i, d);
                    if (!inserted) entry->second = std::min(entry->second, d);
                }
            }
        }
        std::vector<std::pair<double, std::uint32_t>> out;
        for (const auto& [i, d] : best) out.push_back({d, i});
        std::sort(out.begin(), out.end());
        return out;
    }

private:
    long long cx_of(double v) const { return static_cast<long long>(std::floor(v / cell_)); }
    static long long pack(long long x, long long y) { return x * 1'000'003LL + y; }
    long long key(LonLat p) const { return pack(cx_of(p.lon), cx_of(p.lat)); }
    double cell_;
    std::unordered_map<long long, std::vector<std::pair<std::uint32_t, LonLat>>> grid_;
};

geo::MultiPolygon parts_near(const geo::MultiPolygon& g, const geo::Bounds& box) {
    geo::MultiPolygon out;
    for (const geo::Polygon& p : g) {
        if (geo::bounds_of(p).intersects(box)) {
            geo::Polygon q = p;
            geo::normalize_orientation(q);
            out.push_back(std::move(q));
        }
    }
    return out;
}

double perimeter_km(const geo::Polygon& p) {
    double total = 0;
    auto ring = [&](const geo::Ring& r) {
        for (std::size_t i = 0; i < r.size(); ++i) total += km_between(r[i], r[(i + 1) % r.size()]);
    };
    ring(p.outer);
    for (const geo::Ring& h : p.holes) ring(h);
    return total;
}

}  // namespace

std::vector<ProvinceRef> land_provinces(const std::vector<Dataset>& sets) {
    std::vector<ProvinceRef> refs;
    for (const Dataset& d : sets) {
        for (const Province& p : d.provinces) {
            if (p.kind != ProvinceKind::Land || p.geometry.empty()) continue;
            refs.push_back({&d, &p, geo::bounds_of(p.geometry)});
        }
    }
    return refs;
}

std::vector<std::pair<std::uint32_t, std::uint32_t>> candidate_pairs(const std::vector<geo::Bounds>& boxes, double margin) {
    struct Entry {
        double x0, x1, y0, y1;
        std::uint32_t id;
    };
    std::vector<Entry> entries;
    for (std::uint32_t i = 0; i < boxes.size(); ++i) {
        const geo::Bounds& b = boxes[i];
        if (b.empty()) continue;
        const Entry e{b.min_lon - margin, b.max_lon + margin, b.min_lat - margin, b.max_lat + margin, i};
        entries.push_back(e);
        // Copies across the antimeridian, so that boxes at +180 meet boxes at -180.
        if (e.x0 < -180.0) entries.push_back({e.x0 + 360.0, e.x1 + 360.0, e.y0, e.y1, i});
        if (e.x1 > 180.0) entries.push_back({e.x0 - 360.0, e.x1 - 360.0, e.y0, e.y1, i});
    }
    std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) { return a.x0 < b.x0 || (a.x0 == b.x0 && a.id < b.id); });
    std::vector<std::pair<std::uint32_t, std::uint32_t>> pairs;
    std::vector<const Entry*> active;
    for (const Entry& e : entries) {
        active.erase(std::remove_if(active.begin(), active.end(), [&](const Entry* a) { return a->x1 < e.x0; }), active.end());
        for (const Entry* a : active) {
            if (a->id == e.id || a->y1 < e.y0 || a->y0 > e.y1) continue;
            pairs.push_back({std::min(a->id, e.id), std::max(a->id, e.id)});
        }
        active.push_back(&e);
    }
    std::sort(pairs.begin(), pairs.end());
    pairs.erase(std::unique(pairs.begin(), pairs.end()), pairs.end());
    return pairs;
}

std::vector<std::string> AdjacencyGraph::neighbours(const std::string& id, AdjacencyType type) const {
    std::vector<std::string> out;
    for (const GraphEdge& e : edges) {
        if (e.type != type) continue;
        if (e.a == id) out.push_back(e.b);
        if (e.b == id) out.push_back(e.a);
    }
    return out;
}

AdjacencyGraph build_graph(const std::vector<Dataset>& sets, const TopologyTolerances& t) {
    const std::vector<ProvinceRef> refs = land_provinces(sets);
    std::unordered_map<VKey, std::vector<std::uint32_t>, VHash> owners;
    for (std::uint32_t i = 0; i < refs.size(); ++i) {
        for_each_ring(refs[i].province->geometry, [&](const geo::Ring& ring, std::size_t, std::size_t) {
            for (const LonLat& v : ring) {
                auto& list = owners[vkey(v)];
                if (list.empty() || list.back() != i) list.push_back(i);
            }
        });
    }
    std::set<std::pair<std::uint32_t, std::uint32_t>> touching;
    for (const auto& [k, list] : owners) {
        for (std::size_t a = 0; a < list.size(); ++a) {
            for (std::size_t b = a + 1; b < list.size(); ++b) touching.insert({std::min(list[a], list[b]), std::max(list[a], list[b])});
        }
    }
    std::map<std::pair<std::uint32_t, std::uint32_t>, double> directed;
    for (std::uint32_t i = 0; i < refs.size(); ++i) {
        for_each_ring(refs[i].province->geometry, [&](const geo::Ring& ring, std::size_t, std::size_t) {
            for (std::size_t k = 0; k < ring.size(); ++k) {
                const LonLat u = ring[k], v = ring[(k + 1) % ring.size()];
                const auto ou = owners.find(vkey(u));
                if (ou == owners.end() || ou->second.size() < 2) continue;
                const auto ov = owners.find(vkey(v));
                if (ov == owners.end() || ov->second.size() < 2) continue;
                const double len = km_between(u, v);
                for (const std::uint32_t j : ou->second) {
                    if (j != i && std::find(ov->second.begin(), ov->second.end(), j) != ov->second.end()) directed[{i, j}] += len;
                }
            }
        });
    }
    AdjacencyGraph g;
    const Tolerances base;
    for (const auto& [i, j] : touching) {
        const auto ab = directed.find({i, j});
        const auto ba = directed.find({j, i});
        const double shared = std::max(ab == directed.end() ? 0.0 : ab->second, ba == directed.end() ? 0.0 : ba->second);
        GraphEdge e{refs[i].province->id, refs[j].province->id,
                    shared >= base.shared_border_min_km ? AdjacencyType::LandBorder : AdjacencyType::PointContact, shared, 0.0};
        if (e.b < e.a) std::swap(e.a, e.b);
        g.edges.push_back(e);
    }
    // Proximity: close without touching (islands off a coast, a strait).
    std::vector<geo::Bounds> boxes;
    for (const ProvinceRef& r : refs) boxes.push_back(r.bounds);
    const double margin = t.proximity_km / 80.0;
    std::map<std::uint32_t, std::unique_ptr<SegmentIndex>> indices;
    std::map<std::uint32_t, KmFrame> frames;
    auto index_of = [&](std::uint32_t i) -> const SegmentIndex& {
        auto it = indices.find(i);
        if (it == indices.end()) {
            const geo::Bounds& b = refs[i].bounds;
            frames.emplace(i, KmFrame((b.min_lat + b.max_lat) * 0.5));
            it = indices.emplace(i, std::make_unique<SegmentIndex>(refs[i].province->geometry, frames.at(i), 10.0)).first;
        }
        return *it->second;
    };
    for (const auto& [i, j] : candidate_pairs(boxes, margin)) {
        if (touching.contains({i, j})) continue;
        // Query the vertices of the smaller province against the larger one.
        const bool i_small = refs[i].bounds.max_lon - refs[i].bounds.min_lon < refs[j].bounds.max_lon - refs[j].bounds.min_lon;
        const std::uint32_t small = i_small ? i : j, big = i_small ? j : i;
        const SegmentIndex& index = index_of(big);
        const KmFrame& frame = frames.at(big);
        const geo::Bounds near_big = expanded(refs[big].bounds, margin);
        double best = t.proximity_km + 1;
        for_each_ring(refs[small].province->geometry, [&](const geo::Ring& ring, std::size_t, std::size_t) {
            for (const LonLat& v : ring) {
                if (!near_big.contains(v)) continue;
                best = std::min(best, index.distance(frame.to_km(v), t.proximity_km));
            }
        });
        if (best <= t.proximity_km) {
            GraphEdge e{refs[i].province->id, refs[j].province->id, AdjacencyType::Proximity, 0.0, best};
            if (e.b < e.a) std::swap(e.a, e.b);
            g.edges.push_back(e);
        }
    }
    for (const Dataset& d : sets) {
        for (const Link& l : d.set.links) {
            GraphEdge e{l.a, l.b, l.type == LinkType::Strait ? AdjacencyType::Strait : AdjacencyType::Naval, 0.0, 0.0};
            if (e.b < e.a) std::swap(e.a, e.b);
            g.edges.push_back(e);
        }
    }
    std::sort(g.edges.begin(), g.edges.end(), [](const GraphEdge& x, const GraphEdge& y) {
        return std::tie(x.a, x.b, x.type) < std::tie(y.a, y.b, y.type);
    });
    return g;
}

std::string graph_to_json(const AdjacencyGraph& graph) {
    nlohmann::ordered_json root;
    root["schema"] = "aeternum-adjacency/1";
    nlohmann::ordered_json list = nlohmann::ordered_json::array();
    for (const GraphEdge& e : graph.edges) {
        nlohmann::ordered_json j;
        j["a"] = e.a;
        j["b"] = e.b;
        j["type"] = std::string(to_string(e.type));
        if (e.shared_km > 0) j["shared_km"] = std::round(e.shared_km * 1000.0) / 1000.0;
        if (e.gap_km > 0) j["gap_km"] = std::round(e.gap_km * 1000.0) / 1000.0;
        list.push_back(j);
    }
    root["edges"] = list;
    return root.dump(1, '\t') + "\n";
}

std::optional<AdjacencyGraph> graph_from_json(const std::string& text, std::string& error) {
    try {
        const auto root = nlohmann::json::parse(text);
        if (root.value("schema", "") != "aeternum-adjacency/1") {
            error = "not an aeternum-adjacency/1 file";
            return std::nullopt;
        }
        AdjacencyGraph g;
        static const std::pair<std::string_view, AdjacencyType> types[] = {
            {"land_border", AdjacencyType::LandBorder}, {"point_contact", AdjacencyType::PointContact},
            {"sea_contact", AdjacencyType::SeaContact}, {"strait", AdjacencyType::Strait},
            {"naval", AdjacencyType::Naval},           {"strait_candidate", AdjacencyType::StraitCandidate},
            {"proximity", AdjacencyType::Proximity}};
        for (const auto& e : root.at("edges")) {
            GraphEdge edge;
            edge.a = e.at("a").get<std::string>();
            edge.b = e.at("b").get<std::string>();
            const std::string type = e.at("type").get<std::string>();
            bool known = false;
            for (const auto& [name, value] : types) {
                if (name == type) {
                    edge.type = value;
                    known = true;
                }
            }
            if (!known) {
                error = "unknown edge type '" + type + "'";
                return std::nullopt;
            }
            edge.shared_km = e.value("shared_km", 0.0);
            edge.gap_km = e.value("gap_km", 0.0);
            g.edges.push_back(edge);
        }
        return g;
    } catch (const std::exception& e) {
        error = e.what();
        return std::nullopt;
    }
}

void check_graph(const AdjacencyGraph& graph, const std::vector<Dataset>& sets, Report& report) {
    std::map<std::string, std::string> set_of;
    for (const Dataset& d : sets) {
        for (const Province& p : d.provinces) set_of[p.id] = d.set.id;
    }
    std::set<std::tuple<std::string, std::string, int>> seen;
    for (const GraphEdge& e : graph.edges) {
        for (const std::string* id : {&e.a, &e.b}) {
            if (!set_of.contains(*id)) {
                Issue& i = report.add(Level::Error, "graph.unknown_id", "", *id, "adjacency " + e.a + " - " + e.b + " refers to a missing province");
                i.other = id == &e.a ? e.b : e.a;
            }
        }
        if (e.a == e.b) report.add(Level::Error, "graph.unknown_id", set_of[e.a], e.a, "a province adjacent to itself");
        if (!seen.insert({std::min(e.a, e.b), std::max(e.a, e.b), static_cast<int>(e.type)}).second) {
            Issue& i = report.add(Level::Error, "graph.duplicate", set_of[e.a], e.a, std::string(to_string(e.type)) + " with '" + e.b + "' listed twice");
            i.other = e.b;
        }
    }
}

void compare_graphs(const AdjacencyGraph& saved, const AdjacencyGraph& current, Report& report, const std::string& label) {
    using Key = std::tuple<std::string, std::string, int>;
    auto keys = [](const AdjacencyGraph& g) {
        std::set<Key> out;
        for (const GraphEdge& e : g.edges) out.insert({std::min(e.a, e.b), std::max(e.a, e.b), static_cast<int>(e.type)});
        return out;
    };
    const std::set<Key> a = keys(saved), b = keys(current);
    std::size_t reported = 0, missing = 0, extra = 0;
    for (const Key& k : a) {
        if (b.contains(k)) continue;
        ++missing;
        if (reported++ < 200) {
            Issue& i = report.add(Level::Error, "graph.mismatch", "", std::get<0>(k),
                                  label + " has " + std::string(to_string(static_cast<AdjacencyType>(std::get<2>(k)))) + " with '" +
                                      std::get<1>(k) + "', the geometries do not");
            i.other = std::get<1>(k);
        }
    }
    for (const Key& k : b) {
        if (a.contains(k)) continue;
        ++extra;
        if (reported++ < 200) {
            Issue& i = report.add(Level::Error, "graph.mismatch", "", std::get<0>(k),
                                  "the geometries give " + std::string(to_string(static_cast<AdjacencyType>(std::get<2>(k)))) + " with '" +
                                      std::get<1>(k) + "', " + label + " does not");
            i.other = std::get<1>(k);
        }
    }
    report.note("graph comparison with " + label + ": " + std::to_string(a.size()) + " saved edges, " + std::to_string(b.size()) +
                " regenerated, " + std::to_string(missing) + " only saved, " + std::to_string(extra) + " only regenerated");
}

std::string region_of(const Province& p, bool has_land_neighbour) {
    const geo::Bounds b = geo::bounds_of(p.geometry);
    const double lon = (b.min_lon + b.max_lon) * 0.5, lat = (b.min_lat + b.max_lat) * 0.5;
    const double area = geo::area_km2(p.geometry);
    if (p.continent_id == "antarctica") return "antarctica";
    if (!has_land_neighbour && area < 50'000) return "islands";
    const bool mediterranean = lon > -10 && lon < 37 && lat > 30 && lat < 46;
    if (p.continent_id == "europe" || mediterranean) return "europe";
    if (p.continent_id == "north_america") return (lat < 22 || (lat < 27 && lon > -90 && lon < -59)) ? "central_america" : "north_america";
    return p.continent_id.empty() ? "islands" : p.continent_id;
}

TopologyResult check_topology(const std::vector<Dataset>& sets, const TopologyOptions& options, Report& report) {
    const TopologyTolerances& t = options.tolerances;
    TopologyResult result;
    const std::vector<ProvinceRef> refs = land_provinces(sets);
    result.provinces = refs.size();
    std::vector<geo::Bounds> boxes;
    for (const ProvinceRef& r : refs) boxes.push_back(r.bounds);
    const auto pairs = candidate_pairs(boxes, 0.002);

    // Incremental mode: the listed provinces and every province paired with them.
    std::vector<bool> focus(refs.size(), options.only.empty());
    if (!options.only.empty()) {
        for (std::uint32_t i = 0; i < refs.size(); ++i) {
            focus[i] = std::find(options.only.begin(), options.only.end(), refs[i].province->id) != options.only.end();
        }
        const std::vector<bool> seed = focus;
        for (const auto& [i, j] : pairs) {
            if (seed[i]) focus[j] = true;
            if (seed[j]) focus[i] = true;
        }
    }
    auto add = [&](Level level, const char* code, const ProvinceRef& r, std::string message) -> Issue& {
        return report.add(level, code, r.set->set.id, r.province->id, std::move(message));
    };

    // 1. Duplicated geometries.
    std::map<std::string, std::vector<std::uint32_t>> by_hash;
    for (std::uint32_t i = 0; i < refs.size(); ++i) by_hash[geometry_hash(refs[i].province->geometry)].push_back(i);
    for (const auto& [hash, list] : by_hash) {
        for (std::size_t k = 1; k < list.size(); ++k) {
            if (!focus[list[k]] && !focus[list[0]]) continue;
            Issue& i = add(Level::Error, "duplicate.geometry", refs[list[k]], "same geometry as '" + refs[list[0]].province->id + "'");
            i.other = refs[list[0]].province->id;
            i.at = representative(refs[list[k]].province->geometry);
        }
    }

    // 2. Rings, parts and coordinates of each province.
    const std::unique_ptr<geo::Projection> projection = geo::make_default_projection();
    for (std::uint32_t i = 0; i < refs.size(); ++i) {
        if (!focus[i]) continue;
        const ProvinceRef& r = refs[i];
        const geo::MultiPolygon& g = r.province->geometry;
        double worst_roundtrip = 0;
        LonLat worst_at{};
        std::set<std::pair<VKey, VKey>> segments;
        bool duplicate_segment = false;
        LonLat dup_at{};
        for_each_ring(g, [&](const geo::Ring& ring, std::size_t part, std::size_t ring_index) {
            const std::size_t n = ring.size();
            for (std::size_t k = 0; k < n; ++k) {
                const LonLat v = ring[k];
                const LonLat back = projection->inverse(projection->forward(v));
                const double err = std::max(std::abs(back.lon - v.lon), std::abs(back.lat - v.lat));
                if (err > worst_roundtrip) {
                    worst_roundtrip = err;
                    worst_at = v;
                }
                // Zero-width spike: out to a vertex and straight back.
                const LonLat prev = ring[(k + n - 1) % n], next = ring[(k + 1) % n];
                if (n >= 4 && std::abs(prev.lon - next.lon) < 1e-7 && std::abs(prev.lat - next.lat) < 1e-7) {
                    Issue& issue = add(Level::Warning, "geometry.spike", r, "zero-width spike at vertex " + std::to_string(k));
                    issue.polygon = static_cast<int>(part);
                    issue.ring = static_cast<int>(ring_index);
                    issue.vertex = static_cast<int>(k);
                    issue.at = v;
                }
                VKey a = vkey(v), b = vkey(next);
                if (a == b) continue;
                if (b < a) std::swap(a, b);
                if (!segments.insert({a, b}).second && !duplicate_segment) {
                    duplicate_segment = true;
                    dup_at = v;
                }
            }
        });
        if (worst_roundtrip > 1e-9) {
            Issue& issue = add(Level::Error, "coordinates.projection_roundtrip", r,
                               "projection round trip moves a vertex by " + std::to_string(worst_roundtrip) + " degrees");
            issue.at = worst_at;
            issue.value = worst_roundtrip;
            issue.unit = "deg";
        }
        if (duplicate_segment) {
            Issue& issue = add(Level::Warning, "geometry.duplicate_segment", r, "an edge appears twice in the province");
            issue.at = dup_at;
        }
        // Multipart: distant tiny fragments, parts sharing an edge.
        if (g.size() >= 2) {
            const double total = geo::area_km2(g);
            std::vector<geo::Bounds> part_boxes;
            for (const geo::Polygon& p : g) part_boxes.push_back(geo::bounds_of(p));
            for (std::size_t k = 0; k < g.size(); ++k) {
                const double a = geo::polygon_area_km2(g[k]);
                if (a >= total * t.fragment_fraction) continue;
                double nearest = 1e9;
                for (std::size_t m = 0; m < g.size(); ++m) {
                    if (m == k) continue;
                    const geo::Bounds& x = part_boxes[k];
                    const geo::Bounds& y = part_boxes[m];
                    const double dx = std::max({0.0, x.min_lon - y.max_lon, y.min_lon - x.max_lon});
                    const double dy = std::max({0.0, x.min_lat - y.max_lat, y.min_lat - x.max_lat});
                    nearest = std::min(nearest, std::hypot(dx * 111.32 * std::cos(x.min_lat * std::numbers::pi / 180.0), dy * 110.574));
                }
                if (nearest > t.fragment_far_km) {
                    Issue& issue = add(Level::Review, "multipart.distant_fragment", r,
                                       "part " + std::to_string(k) + " (" + std::to_string(a).substr(0, 6) + " km2) is " +
                                           std::to_string(static_cast<long long>(nearest)) + " km from the rest of the province");
                    issue.polygon = static_cast<int>(k);
                    issue.at = geo::interior_point(g[k]);
                    issue.value = nearest;
                    issue.unit = "km";
                }
            }
            std::map<std::pair<VKey, VKey>, std::size_t> edge_part;
            std::set<std::pair<std::size_t, std::size_t>> touching_parts;
            for (std::size_t k = 0; k < g.size(); ++k) {
                const geo::Ring& ring = g[k].outer;
                for (std::size_t v = 0; v < ring.size(); ++v) {
                    VKey a = vkey(ring[v]), b = vkey(ring[(v + 1) % ring.size()]);
                    if (b < a) std::swap(a, b);
                    const auto [it, inserted] = edge_part.emplace(std::make_pair(a, b), k);
                    if (!inserted && it->second != k) touching_parts.insert({std::min(it->second, k), std::max(it->second, k)});
                }
            }
            for (const auto& [pa, pb] : touching_parts) {
                Issue& issue = add(Level::Warning, "multipart.parts_touch", r,
                                   "parts " + std::to_string(pa) + " and " + std::to_string(pb) + " share an edge");
                issue.polygon = static_cast<int>(pa);
                issue.at = geo::interior_point(g[pa]);
            }
        }
    }

    // 3. Pairs: overlaps and border coherence.
    std::vector<std::unique_ptr<std::unordered_map<VKey, char, VHash>>> vertex_sets(refs.size());
    auto vertices_of = [&](std::uint32_t i) -> const std::unordered_map<VKey, char, VHash>& {
        if (!vertex_sets[i]) {
            vertex_sets[i] = std::make_unique<std::unordered_map<VKey, char, VHash>>();
            for_each_ring(refs[i].province->geometry, [&](const geo::Ring& ring, std::size_t, std::size_t) {
                for (const LonLat& v : ring) vertex_sets[i]->emplace(vkey(v), 1);
            });
        }
        return *vertex_sets[i];
    };
    std::map<std::uint32_t, std::unique_ptr<SegmentIndex>> indices;
    std::map<std::uint32_t, KmFrame> frames;
    auto index_of = [&](std::uint32_t i) -> const SegmentIndex& {
        auto it = indices.find(i);
        if (it == indices.end()) {
            const geo::Bounds& b = refs[i].bounds;
            frames.emplace(i, KmFrame((b.min_lat + b.max_lat) * 0.5));
            it = indices.emplace(i, std::make_unique<SegmentIndex>(refs[i].province->geometry, frames.at(i), 2.0)).first;
        }
        return *it->second;
    };
    std::size_t within_precision_pairs = 0, within_precision_vertices = 0;
    double within_precision_max = 0;
    for (const auto& [i, j] : pairs) {
        if (!focus[i] && !focus[j]) continue;
        if (!refs[i].bounds.intersects(refs[j].bounds) &&
            !refs[i].bounds.expanded(0.002).intersects(refs[j].bounds)) continue;
        ++result.pairs_checked;
        const ProvinceRef& a = refs[i];
        const ProvinceRef& b = refs[j];
        // Overlap, measured on the parts near the other province only.
        const geo::MultiPolygon pa = parts_near(a.province->geometry, b.bounds);
        const geo::MultiPolygon pb = parts_near(b.province->geometry, a.bounds);
        if (!pa.empty() && !pb.empty()) {
            const geo::MultiPolygon inter = geo::clip_intersection(pa, pb);
            const double area = pieces_km2(inter);
            if (area > t.numeric_overlap_km2) {
                const double smaller = std::min(geo::area_km2(a.province->geometry), geo::area_km2(b.province->geometry));
                const char* code = area <= t.overlap_km2 ? "overlap.numeric"
                                   : (area >= smaller * t.duplicate_fraction ? "overlap.duplicate" : "overlap.area");
                const Level level = area <= t.overlap_km2 ? Level::Review : Level::Error;
                Issue& issue = add(level, code, a, "overlaps '" + b.province->id + "' by " + std::to_string(area).substr(0, 9) + " km2" +
                                                       (std::string(code) == "overlap.duplicate" ? " (almost all of the smaller province)" : ""));
                issue.other = b.province->id;
                issue.at = representative(inter);
                issue.value = area;
                issue.unit = "km2";
            }
        }
        // Borders side by side: vertices close to the other's border but not on it.
        for (const auto& [x, y] : {std::pair{i, j}, std::pair{j, i}}) {
            const ProvinceRef& p = refs[x];
            const ProvinceRef& q = refs[y];
            const auto& q_vertices = vertices_of(y);
            const geo::Bounds near_q = q.bounds.expanded(t.border_gap_m / 80'000.0);
            std::size_t off = 0, near = 0;
            double worst = 0, nearest_vertex = 1e9;
            LonLat off_at{}, near_at{};
            const SegmentIndex* index = nullptr;
            const KmFrame* frame = nullptr;
            for_each_ring(p.province->geometry, [&](const geo::Ring& ring, std::size_t, std::size_t) {
                for (std::size_t k = 0; k < ring.size(); ++k) {
                    const LonLat v = ring[k];
                    if (!near_q.contains(v) || q_vertices.contains(vkey(v))) continue;
                    // Only stretches of the common border: a ring neighbour of v is
                    // shared with q (a coast facing q across water is not a border).
                    const LonLat prev = ring[(k + ring.size() - 1) % ring.size()], next = ring[(k + 1) % ring.size()];
                    if (!q_vertices.contains(vkey(prev)) && !q_vertices.contains(vkey(next))) continue;
                    if (index == nullptr) {
                        index = &index_of(y);
                        frame = &frames.at(y);
                    }
                    const auto [d_km, closest] = index->nearest(frame->to_km(v), t.border_gap_m / 1000.0);
                    const double d = d_km * 1000.0;
                    if (d > t.border_gap_m || d < 0.1) continue;  // far, or exactly on the other's edge
                    ++off;
                    if (d > worst) {
                        worst = d;
                        off_at = v;
                    }
                    (void)closest;
                    if (d < t.near_vertex_m) {
                        ++near;
                        if (d < nearest_vertex) {
                            nearest_vertex = d;
                            near_at = v;
                        }
                    }
                }
            });
            if (worst <= t.source_precision_m) {
                // Below the precision of the source: counted once, not listed.
                if (off > 0) {
                    ++within_precision_pairs;
                    within_precision_vertices += off;
                    within_precision_max = std::max(within_precision_max, worst);
                }
                continue;
            }
            if (near > 0) {
                Issue& issue = add(Level::Review, "border.near_vertex", p,
                                   std::to_string(near) + " vertices within " + std::to_string(static_cast<int>(t.near_vertex_m)) +
                                       " m of the border of '" + q.province->id + "' without being on it");
                issue.other = q.province->id;
                issue.at = near_at;
                issue.value = nearest_vertex;
                issue.unit = "m";
            }
            if (off > near) {
                Issue& issue = add(Level::Warning, "border.not_coincident", p,
                                   std::to_string(off - near) + " vertices run beside the border of '" + q.province->id +
                                       "' (up to " + std::to_string(static_cast<long long>(worst)) + " m) instead of sharing it");
                issue.other = q.province->id;
                issue.at = off_at;
                issue.value = worst;
                issue.unit = "m";
            }
        }
    }

    if (within_precision_pairs > 0) {
        report.note("borders: " + std::to_string(within_precision_vertices) + " vertices in " + std::to_string(within_precision_pairs) +
                    " neighbour pairs lie up to " + std::to_string(static_cast<long long>(std::ceil(within_precision_max))) +
                    " m from the neighbour's border without sharing it: within the source precision (" +
                    std::to_string(static_cast<long long>(t.source_precision_m)) + " m), not listed");
    }

    // 4. Gaps against the land reference.
    if (options.land != nullptr && options.only.empty()) {
        geo::MultiPolygon all;
        for (const ProvinceRef& r : refs) {
            for (geo::Polygon p : r.province->geometry) {
                geo::normalize_orientation(p);
                all.push_back(std::move(p));
            }
        }
        const geo::MultiPolygon covered = geo::clip_union(all);
        geo::MultiPolygon land = *options.land;
        for (geo::Polygon& p : land) geo::normalize_orientation(p);
        const geo::MultiPolygon land_union = geo::clip_union(land);
        result.land_km2 = geo::area_km2(land_union);
        result.covered_land_km2 = geo::area_km2(geo::clip_intersection(covered, land_union));
        geo::MultiPolygon pieces;
        for (const geo::Polygon& p : geo::clip_difference(land_union, covered)) {
            if (piece_km2(p) > t.gap_km2) pieces.push_back(p);
        }
        std::sort(pieces.begin(), pieces.end(), [](const geo::Polygon& x, const geo::Polygon& y) { return piece_km2(x) > piece_km2(y); });
        const VertexGrid grid(refs, 0.05);
        std::vector<geo::Bounds> land_boxes;
        for (const geo::Polygon& p : land_union) land_boxes.push_back(geo::bounds_of(p));
        std::size_t lakes = 0, listed = 0;
        double unlisted_km2 = 0;
        for (const geo::Polygon& piece : pieces) {
            const double area = piece_km2(piece);
            const LonLat at = geo::interior_point(piece);
            if (options.lakes != nullptr && geo::point_in_multipolygon(at, *options.lakes)) {
                ++lakes;
                continue;
            }
            result.gap_km2 += area;
            bool whole_island = false;
            for (std::size_t k = 0; k < land_union.size(); ++k) {
                if (land_boxes[k].contains(at) && geo::point_in_polygon(at, land_union[k])) {
                    whole_island = std::abs(piece_km2(land_union[k]) - area) < std::max(0.05, area * 0.01);
                    break;
                }
            }
            std::vector<std::pair<double, std::uint32_t>> near;
            {
                std::map<std::uint32_t, double> best;
                auto visit = [&](LonLat q) {
                    for (const auto& [dist, i] : grid.near(q, 25.0)) {
                        auto [entry, inserted] = best.emplace(i, dist);
                        if (!inserted) entry->second = std::min(entry->second, dist);
                    }
                };
                visit(at);
                const std::size_t step = std::max<std::size_t>(1, piece.outer.size() / 64);
                for (std::size_t k = 0; k < piece.outer.size(); k += step) visit(piece.outer[k]);
                for (const auto& [i, dist] : best) near.push_back({dist, i});
                std::sort(near.begin(), near.end());
            }
            const double width_km = 2.0 * area / std::max(1e-9, perimeter_km(piece));
            std::string code;
            Level level = Level::Warning;
            const Dataset* owner_set = near.empty() ? nullptr : refs[near.front().second].set;
            if (whole_island) {
                code = "gap.island";
            } else if (!near.empty() && width_km < t.sliver_width_km) {
                code = "gap.sliver";
            } else if (!near.empty() && near.front().first < 1.0) {
                code = "gap.land";
                if (owner_set != nullptr && owner_set->set.coverage == Coverage::CompleteLand) level = Level::Error;
            } else {
                code = "gap.unclassified";
                level = Level::Review;
            }
            if (listed >= 300) {
                unlisted_km2 += area;
                continue;
            }
            ++listed;
            std::string neighbours;
            for (std::size_t k = 0; k < near.size() && k < 3; ++k) neighbours += (k ? ", " : "") + refs[near[k].second].province->id;
            Issue& issue = report.add(level, code, owner_set ? owner_set->set.id : "", "",
                                      std::to_string(area).substr(0, 8) + " km2 of land without province" +
                                          (neighbours.empty() ? std::string(" (no province within 25 km)") : " near " + neighbours));
            issue.at = at;
            issue.value = area;
            issue.unit = "km2";
            if (!near.empty()) issue.other = refs[near.front().second].province->id;
        }
        if (listed < pieces.size()) {
            report.add(Level::Warning, "gap.summary", "", "",
                       std::to_string(pieces.size() - listed - lakes) + " further gaps, " +
                           std::to_string(static_cast<long long>(unlisted_km2)) + " km2 (listed: the 300 largest)");
        }
        report.note("land reference: Natural Earth 1:10m land + minor islands, " + std::to_string(static_cast<long long>(result.land_km2)) +
                    " km2; covered " + std::to_string(static_cast<long long>(result.covered_land_km2)) + " km2; gaps " +
                    std::to_string(static_cast<long long>(result.gap_km2)) + " km2 in " + std::to_string(pieces.size() - lakes) +
                    " pieces; in lakes (not missing land): " + std::to_string(lakes));
    }

    // 5. Adjacency graph of the whole partition (incremental: of the focus only).
    if (options.only.empty()) {
        result.graph = build_graph(sets, t);
    } else {
        std::vector<Dataset> subset;
        for (const Dataset& d : sets) {
            Dataset part = d;
            part.provinces.clear();
            for (std::uint32_t i = 0; i < refs.size(); ++i) {
                if (focus[i] && refs[i].set == &d) part.provinces.push_back(*refs[i].province);
            }
            if (!part.provinces.empty()) subset.push_back(std::move(part));
        }
        result.graph = build_graph(subset, t);
    }
    check_graph(result.graph, sets, report);
    report.note("topology: " + std::to_string(refs.size()) + " land provinces, " + std::to_string(pairs.size()) +
                " candidate pairs from the index, " + std::to_string(result.pairs_checked) + " checked; graph: " +
                std::to_string(result.graph.edges.size()) + " edges");
    return result;
}

std::size_t check_listed_integrity(const std::vector<Dataset>& sets, const std::vector<std::string>& ids, Report& report) {
    std::size_t found = 0;
    for (const Dataset& d : sets) {
        Dataset part = d;
        std::erase_if(part.provinces, [&](const Province& p) { return std::find(ids.begin(), ids.end(), p.id) == ids.end(); });
        found += part.provinces.size();
        if (part.provinces.empty()) continue;
        Report integrity;
        check_integrity(part, integrity);
        for (const Issue& i : integrity.issues()) {
            const bool listed = std::find(ids.begin(), ids.end(), i.province) != ids.end();
            const bool set_level = i.code.starts_with("seed.") || i.code.starts_with("links.") || i.code.starts_with("extent.") ||
                                   i.code.starts_with("coverage.") || i.code.starts_with("generation.");
            if (listed && !set_level) {
                Issue& copy = report.add(i.level, i.code, i.set, i.province, i.message);
                copy = i;
            }
        }
    }
    return found;
}

}  // namespace aeternum::provinces

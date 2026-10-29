// generation.method "sea_zones": see seas.hpp and docs/seas.md.

#include "provinces/seas.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <numbers>
#include <unordered_map>

#include "geo/clip.hpp"
#include "geo/geometry.hpp"
#include "provinces/admin_units.hpp"
#include "provinces/io.hpp"
#include "provinces/spatial.hpp"

namespace aeternum::provinces {

namespace {

using geo::LonLat;
using VKey = std::pair<long long, long long>;

struct VKeyHash {
    std::size_t operator()(const VKey& k) const { return std::hash<long long>{}(k.first * 1'000'003LL ^ k.second); }
};

VKey vkey(LonLat p) { return {std::llround(p.lon * 1e7), std::llround(p.lat * 1e7)}; }

double km_between(LonLat a, LonLat b) {
    double dlon = b.lon - a.lon;
    if (dlon > 180) dlon -= 360;
    if (dlon < -180) dlon += 360;
    const double x = dlon * std::cos((a.lat + b.lat) * 0.5 * std::numbers::pi / 180.0) * 111.32;
    return std::hypot(x, (b.lat - a.lat) * 110.574);
}

bool is_regenerable(const Province& p) {
    return p.generation_method == GenerationMethod::Automatic && p.boundary_status == sources::ReviewStatus::Draft;
}

void append(geo::MultiPolygon& to, const geo::MultiPolygon& from) { to.insert(to.end(), from.begin(), from.end()); }

using Point2 = std::array<double, 2>;

// Sutherland-Hodgman: the part of a convex polygon where a*x + b*y <= c.
std::vector<Point2> clip_half_plane(const std::vector<Point2>& poly, double a, double b, double c) {
    std::vector<Point2> out;
    for (std::size_t i = 0; i < poly.size(); ++i) {
        const Point2 p = poly[i], q = poly[(i + 1) % poly.size()];
        const double fp = a * p[0] + b * p[1] - c, fq = a * q[0] + b * q[1] - c;
        if (fp <= 0) out.push_back(p);
        if ((fp < 0 && fq > 0) || (fp > 0 && fq < 0)) {
            const double t = fp / (fp - fq);
            out.push_back({p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t});
        }
    }
    return out;
}

// Near-spikes left by the clipping of marine features against the coast are
// a few centimetres wide; 1e-5 degrees (about 1 m) is far below the precision
// of Natural Earth 1:10m and removes them (docs/seas.md).
constexpr double kSimplifyDeg = 1e-5;

// Slits (a ring running out and back to within kSimplifyDeg of where it
// left) and near-spikes go; a union then rebuilds simple polygons.
// (Clipper's SimplifyPaths is not used: on these coasts it moved whole
// islands, tens of thousands of km2.)
geo::MultiPolygon clean_zone(const geo::MultiPolygon& shape) {
    geo::MultiPolygon out = snap_to_file_grid(shape, kSimplifyDeg);
    out = snap_to_file_grid(geo::clip_union(out), kSimplifyDeg);
    // Slivers under about 2 m between nearly parallel edges can still cross
    // in exact arithmetic (the clipper sees them as touching): those polygons
    // only get an opening (shrink then grow by 2e-5 degrees).
    auto crossing = [](const geo::Polygon& p) {
        bool any = !ring_self_intersections(p.outer, 1).empty();
        for (const geo::Ring& h : p.holes) any = any || !ring_self_intersections(h, 1).empty();
        return any;
    };
    geo::MultiPolygon fixed;
    for (const geo::Polygon& p : out) {
        geo::MultiPolygon parts{p};
        for (double radius = 2e-5; radius <= 8e-5 && std::any_of(parts.begin(), parts.end(), crossing); radius *= 2) {
            geo::MultiPolygon next;
            for (const geo::Polygon& q : parts) {
                if (!crossing(q)) {
                    next.push_back(q);
                    continue;
                }
                const geo::MultiPolygon opened = geo::clip_offset(geo::clip_offset({q}, -radius), radius);
                append(next, snap_to_file_grid(geo::clip_intersection(opened, {q}), kSimplifyDeg));
            }
            parts = std::move(next);
        }
        append(fixed, parts);
    }
    return fixed;
}

struct Unit {
    geo::MultiPolygon geometry;
    int feature = -1;  // index in the features, -1 = water outside every feature
    int zone = -1;     // index in the rules, -1 = not assigned yet
    double km2 = 0;
};

}  // namespace

std::optional<std::vector<MarineFeature>> load_marine_features(const geodata::Paths& paths, const std::string& dataset_id,
                                                               geo::IssueLog& log) {
    const auto manifest = geodata::load_manifest(paths.manifest(), log);
    if (!manifest) return std::nullopt;
    const auto document = geodata::load_dataset(paths, *manifest, dataset_id, {"name", "featurecla"}, log);
    if (!document) return std::nullopt;
    std::vector<MarineFeature> out;
    geo::IssueLog quiet;
    for (const geo::Feature& f : document->features) {
        MarineFeature m;
        m.name = f.property("name");
        m.category = f.property("featurecla");
        if (m.name.empty()) m.name = "(unnamed " + m.category + " " + std::to_string(f.index) + ")";
        m.geometry = geodata::clean_polygons(f, m.name, quiet);
        if (!m.geometry.empty()) out.push_back(std::move(m));
    }
    return out;
}

std::vector<geo::MultiPolygon> voronoi_split(const geo::MultiPolygon& area, const std::vector<geo::LonLat>& seeds) {
    if (seeds.size() <= 1) return {area};
    // Across the antimeridian (the Pacific), western parts move by +360 so the
    // area is contiguous; a polar cap spanning every longitude is left as is.
    const geo::Bounds box = geo::bounds_of(area);
    bool shift = box.min_lon <= -179.999 && box.max_lon >= 179.999;
    for (const geo::Polygon& p : area) {
        const geo::Bounds b = geo::bounds_of(p);
        if (b.max_lon - b.min_lon > 300) shift = false;
    }
    geo::MultiPolygon work;
    for (const geo::Polygon& p : area) {
        work.push_back(shift && geo::bounds_of(p).max_lon <= 0.0 ? geo::translate({p}, 360, 0).front() : p);
    }
    std::vector<LonLat> s = seeds;
    if (shift) {
        for (LonLat& q : s) {
            if (q.lon < 0) q.lon += 360;
        }
    }
    double mean_lat = 0;
    for (const LonLat& q : s) mean_lat += std::abs(q.lat);
    mean_lat /= static_cast<double>(s.size());
    const double kx = std::max(0.5, std::cos(mean_lat * std::numbers::pi / 180.0));

    std::vector<geo::MultiPolygon> cells;
    geo::MultiPolygon remaining = normalized(work);
    for (std::size_t k = 0; k < s.size(); ++k) {
        if (k + 1 == s.size()) {
            cells.push_back(remaining);
            break;
        }
        // Cell of seed k in the scaled plane (x = lon * kx), as a convex polygon.
        std::vector<Point2> poly = {{-720 * kx, -100}, {900 * kx, -100}, {900 * kx, 100}, {-720 * kx, 100}};
        const Point2 sk{s[k].lon * kx, s[k].lat};
        for (std::size_t j = 0; j < s.size(); ++j) {
            if (j == k) continue;
            const Point2 sj{s[j].lon * kx, s[j].lat};
            // |p - sk|^2 <= |p - sj|^2  <=>  2 (sj - sk) . p <= |sj|^2 - |sk|^2
            poly = clip_half_plane(poly, 2 * (sj[0] - sk[0]), 2 * (sj[1] - sk[1]),
                                   sj[0] * sj[0] + sj[1] * sj[1] - sk[0] * sk[0] - sk[1] * sk[1]);
            if (poly.empty()) break;
        }
        if (poly.size() < 3) {
            cells.emplace_back();
            continue;
        }
        geo::Polygon h;
        for (const Point2& q : poly) h.outer.push_back({q[0] / kx, q[1]});
        geo::normalize_orientation(h);
        const geo::MultiPolygon half{h};
        cells.push_back(geo::clip_intersection(remaining, half));
        remaining = geo::clip_difference(remaining, half);
    }
    if (shift) {
        for (geo::MultiPolygon& cell : cells) {
            if (cell.empty()) continue;
            geo::MultiPolygon east = geo::clip_intersection(cell, geo::rectangle(-180, -90, 180, 90));
            const geo::MultiPolygon west = geo::clip_intersection(cell, geo::rectangle(180, -90, 540, 90));
            append(east, geo::translate(west, -360, 0));
            cell = east;
        }
    }
    return cells;
}

GenerateResult generate_sea_zones(const Dataset& input, const geo::MultiPolygon& land, const std::vector<MarineFeature>& features,
                                  const std::set<std::string>& taken_ids, const GenerateOptions& options, SeaGenerateStats* stats_out) {
    GenerateResult result;
    result.dataset = input;
    Dataset& d = result.dataset;
    Report& r = result.report;
    const std::string& set = d.set.id;
    const std::vector<SeaZoneRule>& rules = d.set.sea_zones;
    SeaGenerateStats stats;

    // Land and protected zones block the water.
    std::vector<geo::Polygon> blockers;
    for (const geo::Polygon& p : land) {
        geo::Polygon q = p;
        geo::normalize_orientation(q);
        blockers.push_back(std::move(q));
    }
    for (const Province& p : d.provinces) {
        if (p.kind != ProvinceKind::Sea || is_regenerable(p)) continue;
        result.preserved.push_back(p.id);
        for (geo::Polygon q : p.geometry) {
            geo::normalize_orientation(q);
            blockers.push_back(std::move(q));
        }
    }
    std::vector<geo::Bounds> blocker_boxes;
    for (const geo::Polygon& p : blockers) blocker_boxes.push_back(geo::bounds_of(p));

    // Features named by the rules.
    std::map<std::string, std::vector<std::size_t>> rules_of_feature;
    for (std::size_t z = 0; z < rules.size(); ++z) {
        for (const std::string& name : rules[z].features) rules_of_feature[name].push_back(z);
    }
    std::set<std::string> known;
    for (const MarineFeature& f : features) known.insert(f.name);
    for (const auto& [name, zones] : rules_of_feature) {
        if (!known.contains(name)) {
            stats.unknown_features.push_back(name);
            r.add(Level::Error, "generate.unknown_feature", set, rules[zones.front()].id,
                  "Natural Earth has no marine feature named '" + name + "'");
        }
    }

    // 1. Water of every feature, smallest first; later features lose what is taken.
    std::vector<std::size_t> order(features.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::vector<double> deg2(features.size());
    for (std::size_t i = 0; i < features.size(); ++i) {
        for (const geo::Polygon& p : features[i].geometry) deg2[i] += geo::polygon_area_deg2(p);
    }
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return deg2[a] < deg2[b]; });
    std::vector<Unit> units;
    std::vector<geo::Bounds> unit_boxes;
    for (const std::size_t i : order) {
        if (features[i].geometry.empty()) continue;
        const geo::Bounds box = geo::bounds_of(features[i].geometry).expanded(0.01);
        geo::MultiPolygon cut;
        for (std::size_t b = 0; b < blockers.size(); ++b) {
            if (blocker_boxes[b].intersects(box)) cut.push_back(blockers[b]);
        }
        for (std::size_t u = 0; u < units.size(); ++u) {
            if (unit_boxes[u].intersects(box)) append(cut, units[u].geometry);
        }
        geo::MultiPolygon piece = geo::clip_difference_tiled(normalized(features[i].geometry), cut);
        if (piece.empty()) continue;
        Unit unit;
        unit.km2 = geo::area_km2(piece);
        unit.feature = static_cast<int>(i);
        unit.geometry = std::move(piece);
        unit_boxes.push_back(geo::bounds_of(unit.geometry));
        units.push_back(std::move(unit));
    }

    // 2. Water no feature covers.
    {
        geo::MultiPolygon cut(blockers.begin(), blockers.end());
        for (const Unit& u : units) append(cut, u.geometry);
        for (geo::Polygon& p : geo::clip_difference_tiled(geo::rectangle(-180, -90, 180, 90), cut)) {
            Unit unit;
            unit.geometry = {std::move(p)};
            unit.km2 = geo::area_km2(unit.geometry);
            units.push_back(std::move(unit));
        }
    }

    // 3. Listed features go to their zones; a feature shared by several zones
    //    is split among their seeds.
    std::vector<Unit> assigned_units;
    for (Unit& u : units) {
        if (u.feature < 0) continue;
        const auto it = rules_of_feature.find(features[static_cast<std::size_t>(u.feature)].name);
        if (it == rules_of_feature.end()) continue;
        const std::vector<std::size_t>& zones = it->second;
        if (zones.size() == 1) {
            u.zone = static_cast<int>(zones.front());
            continue;
        }
        std::vector<LonLat> seeds;
        for (const std::size_t z : zones) {
            if (!rules[z].seed) {
                r.add(Level::Error, "generate.seed_missing", set, rules[z].id,
                      "feature '" + it->first + "' is shared by several zones: every one needs a seed");
            }
            seeds.push_back(rules[z].seed.value_or(LonLat{0, 0}));
        }
        const std::vector<geo::MultiPolygon> cells = voronoi_split(u.geometry, seeds);
        for (std::size_t k = 0; k < cells.size(); ++k) {
            if (cells[k].empty()) continue;
            Unit part;
            part.geometry = cells[k];
            part.feature = u.feature;
            part.zone = static_cast<int>(zones[k]);
            part.km2 = geo::area_km2(part.geometry);
            assigned_units.push_back(std::move(part));
        }
        u.geometry.clear();
        u.km2 = 0;
        u.zone = -2;  // replaced by its cells
    }
    std::erase_if(units, [](const Unit& u) { return u.zone == -2; });
    for (Unit& u : assigned_units) units.push_back(std::move(u));
    for (const Unit& u : units) {
        stats.water_km2 += u.km2;
        if (u.zone >= 0) stats.features_km2 += u.km2;
    }

    // 4. The rest joins the zone it shares the longest boundary with. Units
    //    share exact vertices (they come from the same clipping), so an edge
    //    whose two ends belong to a unit lies on that unit's boundary.
    std::unordered_map<VKey, std::vector<std::uint32_t>, VKeyHash> owners;
    for (std::uint32_t i = 0; i < units.size(); ++i) {
        for (const geo::Polygon& p : units[i].geometry) {
            auto add_ring = [&](const geo::Ring& ring) {
                for (const LonLat& v : ring) {
                    auto& list = owners[vkey(v)];
                    if (list.empty() || list.back() != i) list.push_back(i);
                }
            };
            add_ring(p.outer);
            for (const geo::Ring& h : p.holes) add_ring(h);
        }
    }
    std::vector<std::uint32_t> pending;
    for (std::uint32_t i = 0; i < units.size(); ++i) {
        if (units[i].zone < 0) pending.push_back(i);
    }
    std::stable_sort(pending.begin(), pending.end(), [&](std::uint32_t a, std::uint32_t b) { return units[a].km2 > units[b].km2; });
    // Vertices of assigned units on a 0.01 degree grid, for pieces that touch
    // a zone without sharing an exact edge (different rounding of the same coast).
    std::unordered_map<VKey, std::vector<std::pair<LonLat, int>>, VKeyHash> near_grid;
    auto cell_of = [](LonLat p) { return VKey{static_cast<long long>(std::floor(p.lon * 100)), static_cast<long long>(std::floor(p.lat * 100))}; };
    auto index_unit = [&](std::uint32_t i) {
        for (const geo::Polygon& p : units[i].geometry) {
            for (const LonLat& v : p.outer) near_grid[cell_of(v)].push_back({v, units[i].zone});
            for (const geo::Ring& h : p.holes) {
                for (const LonLat& v : h) near_grid[cell_of(v)].push_back({v, units[i].zone});
            }
        }
    };
    for (std::uint32_t i = 0; i < units.size(); ++i) {
        if (units[i].zone >= 0) index_unit(i);
    }
    auto nearest_zone = [&](std::uint32_t i) {
        std::map<int, int> votes;
        for (const geo::Polygon& p : units[i].geometry) {
            for (const LonLat& v : p.outer) {
                const VKey c = cell_of(v);
                for (long long dx = -1; dx <= 1; ++dx) {
                    for (long long dy = -1; dy <= 1; ++dy) {
                        const auto it = near_grid.find({c.first + dx, c.second + dy});
                        if (it == near_grid.end()) continue;
                        for (const auto& [q, zone] : it->second) {
                            if (km_between(v, q) <= 0.1) ++votes[zone];
                        }
                    }
                }
            }
        }
        int best = -1, best_votes = 0;
        for (const auto& [zone, n] : votes) {
            if (n > best_votes) {
                best = zone;
                best_votes = n;
            }
        }
        return best;
    };
    for (bool progress = true; progress && !pending.empty();) {
        progress = false;
        std::vector<std::uint32_t> still;
        for (const std::uint32_t i : pending) {
            std::map<int, double> by_zone;
            for (const geo::Polygon& p : units[i].geometry) {
                auto scan = [&](const geo::Ring& ring) {
                    for (std::size_t k = 0; k < ring.size(); ++k) {
                        const LonLat a = ring[k], b = ring[(k + 1) % ring.size()];
                        const auto& oa = owners[vkey(a)];
                        const auto& ob = owners[vkey(b)];
                        for (const std::uint32_t j : oa) {
                            if (j == i || units[j].zone < 0) continue;
                            if (std::find(ob.begin(), ob.end(), j) != ob.end()) by_zone[units[j].zone] += km_between(a, b);
                        }
                    }
                };
                scan(p.outer);
                for (const geo::Ring& h : p.holes) scan(h);
            }
            int best = -1;
            double best_km = 0;
            for (const auto& [zone, km] : by_zone) {
                if (km > best_km) {
                    best = zone;
                    best_km = km;
                }
            }
            if (best < 0) best = nearest_zone(i);
            if (best >= 0) {
                units[i].zone = best;
                index_unit(i);
                stats.residue_km2 += units[i].km2;
                ++stats.residue_pieces;
                progress = true;
            } else {
                still.push_back(i);
            }
        }
        pending = std::move(still);
    }
    // What is left is water enclosed by land at 1:10m (lagoons and fjords
    // closed at this scale, salt lakes): not navigable sea, left out and
    // counted; the largest are listed for review.
    for (const std::uint32_t i : pending) {
        stats.unassigned_km2 += units[i].km2;
        ++stats.unassigned_pieces;
        if (units[i].km2 >= 100.0) {
            Issue& issue = r.add(Level::Review, "generate.enclosed_water", set, "",
                                 std::to_string(units[i].km2).substr(0, 8) +
                                     " km2 of water enclosed by land at 1:10m (lagoon, closed fjord or salt lake): not part of any sea zone");
            issue.at = geo::interior_point(units[i].geometry.front());
            issue.value = units[i].km2;
            issue.unit = "km2";
        }
    }

    // 5. Zone shapes: union of their units, cleaned.
    std::vector<geo::MultiPolygon> shapes(rules.size());
    for (std::size_t z = 0; z < rules.size(); ++z) {
        geo::MultiPolygon all;
        for (const Unit& u : units) {
            if (u.zone == static_cast<int>(z)) append(all, u.geometry);
        }
        if (all.empty()) continue;
        const geo::MultiPolygon merged_shape = geo::clip_union(normalized(all));
        shapes[z] = clean_zone(merged_shape);
        // The cleanup removes slivers of centimetres to metres: the area must
        // not move by more than 10 parts per million.
        if (const double before = geo::area_km2(merged_shape), after = geo::area_km2(shapes[z]); std::abs(before - after) > std::max(1.0, before * 1e-5)) {
            r.add(Level::Warning, "generate.cleanup_area", set, rules[z].id,
                  "cleaning the zone changed its area from " + std::to_string(before) + " to " + std::to_string(after) + " km2");
        }
    }
    // Zones are disjoint: a small part (under 100 km2) lying inside another
    // zone is a duplicate left by the clipping and is dropped (counted).
    std::size_t dropped = 0;
    double dropped_km2 = 0;
    std::vector<geo::Bounds> shape_boxes;
    for (const geo::MultiPolygon& s : shapes) shape_boxes.push_back(s.empty() ? geo::Bounds{} : geo::bounds_of(s));
    for (std::size_t z = 0; z < shapes.size(); ++z) {
        geo::MultiPolygon kept;
        for (const geo::Polygon& part : shapes[z]) {
            const double km2 = geo::polygon_area_km2(part);
            bool inside_other = false;
            if (km2 < 100.0) {
                const LonLat at = geo::interior_point(part);
                for (std::size_t w = 0; w < shapes.size() && !inside_other; ++w) {
                    if (w == z || shapes[w].empty() || !shape_boxes[w].contains(at)) continue;
                    for (const geo::Polygon& other : shapes[w]) {
                        if (geo::polygon_area_km2(other) < 100.0 && w > z) continue;  // two small duplicates: keep the first zone's
                        if (geo::point_in_polygon(at, other)) {
                            inside_other = true;
                            break;
                        }
                    }
                }
            }
            if (inside_other) {
                ++dropped;
                dropped_km2 += km2;
            } else {
                kept.push_back(part);
            }
        }
        shapes[z] = std::move(kept);
    }
    if (dropped > 0) {
        r.note("duplicate pieces dropped (inside another zone): " + std::to_string(dropped) + ", " + std::to_string(dropped_km2).substr(0, 8) + " km2");
    }

    // 6. Provinces.
    std::set<std::string> produced;
    for (std::size_t z = 0; z < rules.size(); ++z) {
        const SeaZoneRule& rule = rules[z];
        std::set<std::string> feature_names(rule.features.begin(), rule.features.end());
        for (const Unit& u : units) {
            if (u.zone == static_cast<int>(z) && u.feature >= 0) feature_names.insert(features[static_cast<std::size_t>(u.feature)].name);
        }
        if (d.find_retired(rule.id) != nullptr) {
            r.add(Level::Error, "id.reused", set, rule.id, "sea zone uses a retired id");
            continue;
        }
        if (taken_ids.contains(rule.id)) {
            r.add(Level::Error, "id.duplicate", set, rule.id, "id already used by another set");
            continue;
        }
        produced.insert(rule.id);
        const geo::MultiPolygon& shape = shapes[z];
        if (shape.empty()) {
            r.add(Level::Warning, "generate.empty", set, rule.id, "the zone received no water");
            continue;
        }
        std::string listed;
        for (const std::string& f : rule.features) listed += (listed.empty() ? "" : ", ") + f;
        std::string merged;
        for (const std::string& f : feature_names) {
            if (std::find(rule.features.begin(), rule.features.end(), f) == rule.features.end()) {
                merged += (merged.empty() ? "" : ", ") + f;
            }
        }
        if (merged.size() > 400) merged = merged.substr(0, 397) + "...";
        const sources::Citation ref{std::string(kCoastSourceId),
                                    "ne_10m_geography_marine_polys: " + listed + "; ne_10m_land + ne_10m_minor_islands (coasts)",
                                    "zone=" + rule.id, "", options.coast_version};
        std::string note = "Sea zone from the water of Natural Earth marine features (" + listed + ")";
        if (rule.seed) note += ", split among several zones by Voronoi cells of their seeds (gameplay convention, not an official limit)";
        if (!merged.empty()) note += "; smaller features joined: " + merged;
        note += ". Coasts from Natural Earth 1:10m land. Conventional subdivision, not a legal or historical boundary.";
        if (!rule.note.empty()) note += " " + rule.note;
        SeaInfo info;
        info.category = rule.category;
        info.features.assign(feature_names.begin(), feature_names.end());
        info.isolated = rule.isolated;
        info.isolation_note = rule.isolated ? rule.note : std::string();
        const std::string hash = geometry_hash(shape);
        HistoryEvent event{options.today,
                           options.by,
                           HistoryAction::Generated,
                           std::nullopt,
                           std::nullopt,
                           options.note.empty() ? "generated from Natural Earth marine features (sea_zones)" : options.note,
                           hash,
                           "aeternum_provinces generate (sea_zones)"};
        std::vector<NameVariant> names;
        if (!rule.name_en.empty()) names.push_back({"en", rule.name_en});
        Province* existing = d.find(rule.id);
        if (existing != nullptr) {
            if (!is_regenerable(*existing)) {
                continue;  // preserved (listed above)
            }
            existing->name = rule.name;
            existing->names = names;
            existing->region_id = rule.region_id;
            existing->sea = info;
            existing->notes = note;
            existing->source_refs = {ref};
            if (existing->revision.geometry_hash == hash && geometry_hash(existing->geometry) == hash) {
                existing->area_km2 = geo::area_km2(shape);  // derived value: kept current
                result.unchanged.push_back(rule.id);
                continue;
            }
            existing->geometry = shape;
            existing->raw_geometry = closed_rings(shape);
            existing->geometry_type = "MultiPolygon";
            existing->area_km2 = geo::area_km2(shape);
            existing->revision.geometry_hash = hash;
            existing->revision.history.push_back(event);
            derive_dates(*existing);
            result.updated.push_back(rule.id);
            continue;
        }
        Province p;
        p.id = rule.id;
        p.name = rule.name;
        p.names = names;
        p.kind = ProvinceKind::Sea;
        p.sea = info;
        p.region_id = rule.region_id;
        p.boundary_status = sources::ReviewStatus::Draft;
        p.generation_method = GenerationMethod::Automatic;
        p.geometry_source = GeometrySource::GeneratedDraft;
        p.source_refs = {ref};
        p.notes = note;
        p.geometry = shape;
        p.raw_geometry = closed_rings(shape);
        p.geometry_type = "MultiPolygon";
        p.area_km2 = geo::area_km2(shape);
        p.revision.geometry_hash = hash;
        p.revision.history.push_back(event);
        derive_dates(p);
        d.provinces.push_back(std::move(p));
        result.created.push_back(rule.id);
    }
    // Automatic zones no longer listed are retired (ids are never reused).
    std::vector<std::string> retire;
    for (const Province& p : d.provinces) {
        if (p.kind == ProvinceKind::Sea && is_regenerable(p) && !produced.contains(p.id)) retire.push_back(p.id);
    }
    for (const std::string& id : retire) {
        const Province* p = d.find(id);
        RetiredProvince t;
        t.id = id;
        t.name = p->name;
        t.at = options.today;
        t.by = options.by;
        t.reason = RetireReason::Retire;
        t.note = "sea zone no longer listed in set.json";
        t.last_geometry_hash = p->revision.geometry_hash;
        d.retired.push_back(std::move(t));
        std::erase_if(d.provinces, [&](const Province& q) { return q.id == id; });
        result.retired.push_back(id);
    }
    std::sort(d.provinces.begin(), d.provinces.end(), [](const Province& a, const Province& b) { return a.id < b.id; });

    auto fmt = [](double v) { return std::to_string(static_cast<long long>(std::llround(v))); };
    r.note("parameters: method sea_zones, " + std::to_string(rules.size()) + " zones from " + std::to_string(features.size()) +
           " Natural Earth marine features");
    r.note("water " + fmt(stats.water_km2) + " km2: in listed features " + fmt(stats.features_km2) + " km2, joined to a neighbour " +
           fmt(stats.residue_km2) + " km2 in " + std::to_string(stats.residue_pieces) + " pieces, enclosed by land (left out) " +
           fmt(stats.unassigned_km2) + " km2 in " + std::to_string(stats.unassigned_pieces) + " pieces");
    if (stats_out != nullptr) *stats_out = stats;
    return result;
}

}  // namespace aeternum::provinces

#include "provinces/repair.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <nlohmann/json.hpp>
#include <set>

#include "geo/geometry.hpp"
#include "provinces/checks.hpp"
#include "provinces/io.hpp"
#include "provinces/report.hpp"

namespace aeternum::provinces {

namespace {

using geo::LonLat;
using VKey = std::pair<long long, long long>;
VKey vkey(LonLat p) { return {std::llround(p.lon * 1e7), std::llround(p.lat * 1e7)}; }

double km_between(LonLat a, LonLat b) {
    const double x = (b.lon - a.lon) * std::cos((a.lat + b.lat) * 0.5 * 3.14159265358979 / 180.0) * 111.32;
    return std::hypot(x, (b.lat - a.lat) * 110.574);
}

// Length of the edges of `g` whose both ends are vertices of `other`.
double shared_length(const geo::MultiPolygon& g, const std::set<VKey>& other) {
    double total = 0;
    auto ring = [&](const geo::Ring& r) {
        for (std::size_t k = 0; k < r.size(); ++k) {
            const LonLat u = r[k], v = r[(k + 1) % r.size()];
            if (other.contains(vkey(u)) && other.contains(vkey(v))) total += km_between(u, v);
        }
    };
    for (const geo::Polygon& p : g) {
        ring(p.outer);
        for (const geo::Ring& h : p.holes) ring(h);
    }
    return total;
}

std::set<VKey> vertex_set(const geo::MultiPolygon& g) {
    std::set<VKey> out;
    for (const geo::Polygon& p : g) {
        for (const LonLat& v : p.outer) out.insert(vkey(v));
        for (const geo::Ring& h : p.holes) {
            for (const LonLat& v : h) out.insert(vkey(v));
        }
    }
    return out;
}

std::size_t geometry_errors(const Dataset& d, const Province& p) {
    Dataset one;
    one.set = d.set;
    one.provinces = {p};
    Report r;
    check_integrity(one, r);
    std::size_t n = 0;
    for (const Issue& i : r.issues()) n += i.level == Level::Error && i.code.rfind("geometry.", 0) == 0 ? 1u : 0u;
    return n;
}

// Rings that cross themselves or each other: the shape is ambiguous and only a
// person can say which one was meant, so the province is left untouched.
bool crossing_rings(const Dataset& d, const Province& p) {
    Dataset one;
    one.set = d.set;
    one.provinces = {p};
    Report r;
    check_integrity(one, r);
    for (const Issue& i : r.issues()) {
        if (i.code == "geometry.self_intersection" || i.code.rfind("geometry.hole_", 0) == 0 || i.code == "geometry.parts_overlap") {
            return true;
        }
    }
    return false;
}

// All vertices on one line (a bow-tie has zero signed area but is not degenerate).
bool collinear(const geo::Ring& r) {
    for (std::size_t i = 2; i < r.size(); ++i) {
        const double cross = (r[1].lon - r[0].lon) * (r[i].lat - r[0].lat) - (r[1].lat - r[0].lat) * (r[i].lon - r[0].lon);
        if (std::abs(cross) >= 1e-12) return false;
    }
    return true;
}

}  // namespace

RepairResult plan_repairs(const Dataset& input, const RepairOptions& options) {
    RepairResult result;
    result.dataset = input;
    Dataset& d = result.dataset;
    std::vector<geo::Bounds> boxes;
    for (const Province& p : d.provinces) boxes.push_back(geo::bounds_of(p.geometry));
    for (std::size_t idx = 0; idx < d.provinces.size(); ++idx) {
        Province& p = d.provinces[idx];
        geo::MultiPolygon g = p.geometry;
        std::vector<std::string> ops;
        auto fix_ring = [&](geo::Ring& r, bool hole) {
            // Consecutive duplicates.
            geo::Ring out;
            for (const LonLat& v : r) {
                if (out.empty() || out.back() != v) out.push_back(v);
            }
            if (out.size() > 1 && out.front() == out.back()) out.pop_back();
            if (out.size() != r.size()) ops.push_back("remove_duplicate_vertices");
            // Exact zero-width spikes A-B-A.
            bool spiked = false;
            for (bool again = true; again && out.size() >= 4;) {
                again = false;
                for (std::size_t k = 0; k < out.size(); ++k) {
                    const std::size_t prev = (k + out.size() - 1) % out.size(), next = (k + 1) % out.size();
                    if (vkey(out[prev]) == vkey(out[next])) {
                        const std::size_t a = std::max(k, next), b = std::min(k, next);
                        out.erase(out.begin() + static_cast<std::ptrdiff_t>(a));
                        out.erase(out.begin() + static_cast<std::ptrdiff_t>(b));
                        spiked = again = true;
                        break;
                    }
                }
            }
            if (spiked) ops.push_back("remove_spikes");
            const double area = geo::signed_area_deg2(out);
            if ((!hole && area < 0) || (hole && area > 0)) {
                std::reverse(out.begin(), out.end());
                ops.push_back("normalize_orientation");
            }
            r = std::move(out);
        };
        for (geo::Polygon& polygon : g) {
            fix_ring(polygon.outer, false);
            for (geo::Ring& h : polygon.holes) fix_ring(h, true);
            const std::size_t holes = polygon.holes.size();
            polygon.holes.erase(std::remove_if(polygon.holes.begin(), polygon.holes.end(),
                                               [](const geo::Ring& h) { return h.size() < 3 || collinear(h); }),
                                polygon.holes.end());
            if (polygon.holes.size() != holes) ops.push_back("drop_degenerate_rings");
        }
        const std::size_t parts = g.size();
        g.erase(std::remove_if(g.begin(), g.end(),
                               [](const geo::Polygon& q) { return q.outer.size() < 3 || collinear(q.outer); }),
                g.end());
        if (g.size() != parts) ops.push_back("drop_degenerate_rings");
        // A ring written open in the file (no closing point) is repaired by writing it again.
        bool unclosed = false;
        for (const geo::Polygon& q : p.raw_geometry) {
            unclosed = unclosed || (q.outer.size() > 1 && q.outer.front() != q.outer.back());
            for (const geo::Ring& h : q.holes) unclosed = unclosed || (h.size() > 1 && h.front() != h.back());
        }
        if (unclosed) ops.push_back("close_rings");
        if (ops.empty()) continue;
        {
            // Still crossing after the safe fixes (a zero-width spike alone is not):
            // left to a person.
            Province fixed = p;
            fixed.geometry = g;
            fixed.raw_geometry = closed_rings(g);
            if (crossing_rings(d, fixed)) continue;
        }
        std::sort(ops.begin(), ops.end());
        ops.erase(std::unique(ops.begin(), ops.end()), ops.end());

        RepairAction action;
        action.set = d.set.id;
        action.province = p.id;
        action.operations = ops;
        action.area_before_km2 = geo::area_km2(p.geometry);
        action.area_after_km2 = g.empty() ? 0.0 : geo::area_km2(g);
        action.hash_before = geometry_hash(p.geometry);
        action.hash_after = g.empty() ? std::string() : geometry_hash(g);
        const bool protected_status = p.boundary_status == sources::ReviewStatus::Verified || p.boundary_status == sources::ReviewStatus::InReview;
        if (g.empty()) {
            action.rejected = "the repair would leave the province without geometry";
        } else if (protected_status && !(options.include_verified && !options.reason.empty())) {
            action.rejected = std::string(sources::to_string(p.boundary_status)) +
                              " province: repairs need --include-verified and --reason (and a backup is always written)";
        } else if (std::abs(action.area_after_km2 - action.area_before_km2) >
                   std::max(options.max_area_change_km2, action.area_before_km2 * options.max_area_change_fraction)) {
            action.rejected = "area would change by " + std::to_string(action.area_after_km2 - action.area_before_km2) + " km2";
        } else {
            // Shared borders with every neighbour must keep their length.
            for (std::size_t j = 0; j < d.provinces.size() && action.rejected.empty(); ++j) {
                if (j == idx || !boxes[j].expanded(0.001).intersects(boxes[idx])) continue;
                const std::set<VKey> other = vertex_set(d.provinces[j].geometry);
                const double before = shared_length(p.geometry, other), after = shared_length(g, other);
                if (std::abs(before - after) > options.max_border_change_km) {
                    action.rejected = "the border with '" + d.provinces[j].id + "' would change by " +
                                      std::to_string((after - before) * 1000.0) + " m";
                }
            }
            if (action.rejected.empty()) {
                Province candidate = p;
                candidate.geometry = g;
                candidate.raw_geometry = closed_rings(g);
                if (geometry_errors(d, candidate) > geometry_errors(d, p)) action.rejected = "the repaired geometry has more errors";
            }
        }
        if (!action.rejected.empty()) {
            result.actions.push_back(action);
            continue;
        }
        // Accept: geometry, history; a changed shape reopens a review.
        const std::string note = "automatic safe repair: " + [&] {
            std::string s;
            for (const std::string& o : ops) s += (s.empty() ? "" : ", ") + o;
            return s;
        }() + (options.reason.empty() ? std::string() : " (" + options.reason + ")");
        p.geometry = g;
        p.raw_geometry = closed_rings(g);
        p.geometry_type = "MultiPolygon";
        if (action.hash_after != action.hash_before) {
            if (p.boundary_status == sources::ReviewStatus::Verified || p.boundary_status == sources::ReviewStatus::InReview) {
                p.revision.history.push_back({options.today, options.by, HistoryAction::Review, p.boundary_status,
                                              sources::ReviewStatus::NeedsRevision, "geometry changed by a repair: " + note,
                                              action.hash_after, "aeternum_provinces repair"});
                p.boundary_status = sources::ReviewStatus::NeedsRevision;
            }
            p.area_km2 = action.area_after_km2;
        }
        p.revision.history.push_back({options.today, options.by, HistoryAction::Repair, std::nullopt, std::nullopt, note,
                                      action.hash_after, "aeternum_provinces repair"});
        p.revision.geometry_hash = action.hash_after;
        derive_dates(p);
        action.applied = true;
        result.actions.push_back(action);
    }
    return result;
}

std::string repair_log_json(const std::vector<RepairAction>& actions, const std::string& backup) {
    nlohmann::ordered_json root;
    root["schema"] = "aeternum-repair-log/1";
    root["backup"] = backup;
    nlohmann::ordered_json list = nlohmann::ordered_json::array();
    for (const RepairAction& a : actions) {
        nlohmann::ordered_json j;
        j["set"] = a.set;
        j["province"] = a.province;
        j["operations"] = a.operations;
        j["area_before_km2"] = a.area_before_km2;
        j["area_after_km2"] = a.area_after_km2;
        j["area_change_km2"] = a.area_after_km2 - a.area_before_km2;
        j["hash_before"] = a.hash_before;
        j["hash_after"] = a.hash_after;
        j["applied"] = a.applied;
        if (!a.rejected.empty()) j["rejected"] = a.rejected;
        list.push_back(j);
    }
    root["actions"] = list;
    return root.dump(1, '\t') + "\n";
}

}  // namespace aeternum::provinces

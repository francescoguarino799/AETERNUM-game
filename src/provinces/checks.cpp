#include "provinces/checks.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <numbers>
#include <set>
#include <unordered_map>

#include "geo/clip.hpp"
#include "geo/geometry.hpp"
#include "provinces/io.hpp"
#include "provinces/spatial.hpp"
#include "sources/validator.hpp"
#include "world/ids.hpp"

namespace aeternum::provinces {

namespace {

using geo::LonLat;
using sources::ReviewStatus;

bool is_full_date(const std::string& s) { return s.size() == 10 && sources::is_valid_date(s); }

// ---------------------------------------------------------------------------
// Integrity of one raw ring (as written in the file).

void check_ring(const Dataset& d, const Province& p, int polygon, int ring_index, const geo::Ring& raw, bool hole,
                Report& report) {
    const std::string& set = d.set.id;
    auto add = [&](Level level, const char* code, std::string message, int vertex = -1,
                   std::optional<LonLat> at = std::nullopt) {
        Issue& i = report.add(level, code, set, p.id, std::move(message));
        i.polygon = polygon;
        i.ring = ring_index;
        i.vertex = vertex;
        i.at = at;
    };
    if (raw.size() < 4) {
        add(Level::Error, "geometry.ring_too_short", "a ring needs at least 4 positions (3 distinct + closing)");
        return;
    }
    if (raw.front() != raw.back()) add(Level::Error, "geometry.ring_unclosed", "first and last position differ (GeoJSON rings must be closed)");
    for (std::size_t i = 0; i < raw.size(); ++i) {
        const LonLat q = raw[i];
        if (!std::isfinite(q.lon) || !std::isfinite(q.lat)) {
            add(Level::Error, "geometry.non_finite", "non-finite coordinate", static_cast<int>(i));
        } else if (q.lon < -180.0 || q.lon > 180.0 || q.lat < -90.0 || q.lat > 90.0) {
            add(Level::Error, "geometry.out_of_range", "coordinate outside lon [-180,180] / lat [-90,90]",
                static_cast<int>(i), q);
        }
        if (i + 1 < raw.size()) {
            if (raw[i + 1] == q && i + 2 < raw.size()) {
                add(Level::Warning, "geometry.duplicate_vertex", "consecutive duplicate vertex", static_cast<int>(i + 1), q);
            }
            if (std::abs(raw[i + 1].lon - q.lon) > 180.0) {
                add(Level::Error, "geometry.antimeridian_crossing",
                    "edge jumps across the antimeridian: split the polygon at +/-180", static_cast<int>(i), q);
            }
        }
    }
    // Open ring without duplicates for the remaining tests.
    geo::Ring ring;
    for (const LonLat& q : raw) {
        if (ring.empty() || ring.back() != q) ring.push_back(q);
    }
    if (ring.size() >= 2 && ring.front() == ring.back()) ring.pop_back();
    if (ring.size() < 3) {
        add(Level::Error, "geometry.degenerate_ring", "fewer than 3 distinct vertices");
        return;
    }
    // Degenerate = all vertices on one line. Not "zero signed area": a
    // self-intersecting bow-tie has zero signed area and real surface, and must
    // reach the self-intersection test below.
    bool collinear = true;
    for (std::size_t i = 2; i < ring.size() && collinear; ++i) {
        const double cross = (ring[1].lon - ring[0].lon) * (ring[i].lat - ring[0].lat) -
                             (ring[1].lat - ring[0].lat) * (ring[i].lon - ring[0].lon);
        collinear = std::abs(cross) < 1e-12;
    }
    if (collinear) {
        add(Level::Error, "geometry.degenerate_ring", "ring has no area (all vertices aligned)");
        return;
    }
    const double area = geo::signed_area_deg2(ring);
    if ((!hole && area < 0) || (hole && area > 0)) {
        add(Level::Warning, "geometry.orientation",
            std::string(hole ? "hole" : "outer ring") + " is " + (area < 0 ? "clockwise" : "counter-clockwise") +
                "; the project convention (RFC 7946) is outer counter-clockwise, holes clockwise");
    }
    // Self-intersections between non-adjacent edges (sweep, spatial.hpp).
    const std::size_t n = ring.size();
    for (const RingCrossing& c : ring_self_intersections(ring, 5)) {
        add(Level::Error, "geometry.self_intersection",
            "edges " + std::to_string(c.i) + "-" + std::to_string((c.i + 1) % n) + " and " + std::to_string(c.j) + "-" +
                std::to_string((c.j + 1) % n) + " intersect",
            static_cast<int>(c.i), c.at);
    }
}

// True when two rings cross, or touch at more than one point. Touching at a
// single shared vertex is valid (OGC simple features: a hole may meet its
// outer ring at one point, e.g. an enclave on the province border).
bool rings_cross(const geo::Ring& a, const geo::Ring& b, LonLat& where) {
    std::vector<LonLat> touches;
    for (std::size_t i = 0; i < a.size(); ++i) {
        const LonLat a1 = a[i], a2 = a[(i + 1) % a.size()];
        for (std::size_t j = 0; j < b.size(); ++j) {
            const LonLat b1 = b[j], b2 = b[(j + 1) % b.size()];
            const auto hit = segments_intersect(a1, a2, b1, b2);
            if (!hit) continue;
            const bool at_shared_vertex = (*hit == a1 || *hit == a2) && (*hit == b1 || *hit == b2);
            if (!at_shared_vertex) {
                where = *hit;
                return true;
            }
            if (std::find(touches.begin(), touches.end(), *hit) == touches.end()) touches.push_back(*hit);
            if (touches.size() > 1) {
                where = *hit;
                return true;
            }
        }
    }
    return false;
}

}  // namespace

std::string_view to_string(AdjacencyType type) {
    switch (type) {
        case AdjacencyType::LandBorder: return "land_border";
        case AdjacencyType::PointContact: return "point_contact";
        case AdjacencyType::SeaContact: return "sea_contact";
        case AdjacencyType::Strait: return "strait";
        case AdjacencyType::Naval: return "naval";
        case AdjacencyType::StraitCandidate: return "strait_candidate";
        case AdjacencyType::Proximity: return "proximity";
    }
    return "?";
}

geo::MultiPolygon land_in_extent(const geo::MultiPolygon& land, const geo::MultiPolygon& extent) {
    const geo::Bounds box = geo::bounds_of(extent);
    geo::MultiPolygon near;
    for (const geo::Polygon& p : land) {
        if (geo::bounds_of(p).intersects(box)) near.push_back(p);
    }
    return geo::clip_intersection(near, extent);
}

// ---------------------------------------------------------------------------

void check_integrity(const Dataset& d, Report& report) {
    const std::string& set = d.set.id;
    std::set<std::string> ids;
    std::set<std::string> region_ids;
    for (const Region& r : d.set.regions) {
        if (!world::is_valid_key(r.id)) report.add(Level::Error, "schema.bad_id", set, "", "region id '" + r.id + "' must be snake_case");
        if (!region_ids.insert(r.id).second) report.add(Level::Error, "schema.duplicate_id", set, "", "duplicate region '" + r.id + "'");
    }
    std::set<std::string> retired_ids;
    for (const RetiredProvince& r : d.retired) {
        if (!is_valid_province_id(r.id)) report.add(Level::Error, "schema.bad_id", set, r.id, "retired id must be lowercase snake_case");
        if (!retired_ids.insert(r.id).second) report.add(Level::Error, "schema.duplicate_id", set, r.id, "id retired twice");
        if (!is_full_date(r.at)) report.add(Level::Error, "lineage.bad_date", set, r.id, "retired 'at' must be YYYY-MM-DD");
        if (r.by.empty()) report.add(Level::Error, "lineage.no_author", set, r.id, "retired without 'by'");
    }
    std::set<std::string> active_ids;
    for (const Province& p : d.provinces) active_ids.insert(p.id);
    for (const RetiredProvince& r : d.retired) {
        if (active_ids.contains(r.id)) {
            report.add(Level::Error, "id.reused", set, r.id, "a retired id is used again by an active province; give it a new id");
        }
        const bool needs_successor = r.reason != RetireReason::Retire;
        if (needs_successor && r.successors.empty()) {
            report.add(Level::Error, "lineage.no_successor", set, r.id,
                       std::string(to_string(r.reason)) + " needs at least one successor id");
        }
        if (r.reason == RetireReason::Split && r.successors.size() == 1) {
            report.add(Level::Warning, "lineage.split_into_one", set, r.id, "split into a single province: use 'replace'");
        }
        for (const std::string& s : r.successors) {
            if (s == r.id) {
                report.add(Level::Error, "lineage.self", set, r.id, "a province cannot succeed itself");
            } else if (!active_ids.contains(s) && !retired_ids.contains(s)) {
                report.add(Level::Error, "lineage.unknown_successor", set, r.id, "successor '" + s + "' does not exist in the set");
            } else if (const Province* successor = d.find(s);
                       successor != nullptr && std::find(successor->predecessors.begin(), successor->predecessors.end(),
                                                         r.id) == successor->predecessors.end()) {
                report.add(Level::Error, "lineage.not_linked", set, s, "successor of '" + r.id + "' does not list it in 'predecessors'");
            }
        }
    }
    for (const Province& p : d.provinces) {
        if (!is_valid_province_id(p.id)) {
            report.add(Level::Error, "schema.bad_id", set, p.id, "province id must be lowercase snake_case");
        }
        if (!ids.insert(p.id).second) report.add(Level::Error, "schema.duplicate_id", set, p.id, "duplicate province id");
        if (p.name.empty()) report.add(Level::Error, "schema.required", set, p.id, "empty name");
        std::set<std::string> langs;
        for (const NameVariant& n : p.names) {
            if (!is_valid_lang_tag(n.lang)) {
                report.add(Level::Error, "schema.bad_lang", set, p.id, "names: '" + n.lang + "' is not a language tag (it, la, de-CH)");
            }
            if (!langs.insert(n.lang).second) report.add(Level::Error, "schema.duplicate_lang", set, p.id, "names: '" + n.lang + "' twice");
            if (n.name.empty()) report.add(Level::Error, "schema.required", set, p.id, "names: empty name for '" + n.lang + "'");
        }
        for (const std::string& pred : p.predecessors) {
            const RetiredProvince* r = d.find_retired(pred);
            if (r == nullptr) {
                report.add(Level::Error, "lineage.unknown_predecessor", set, p.id,
                           "predecessor '" + pred + "' is not a retired id of this set");
            } else if (std::find(r->successors.begin(), r->successors.end(), p.id) == r->successors.end()) {
                report.add(Level::Error, "lineage.not_linked", set, p.id, "retired '" + pred + "' does not list it as a successor");
            }
        }
        if (p.kind == ProvinceKind::Lake) {
            report.add(Level::Review, "kind.not_supported", set, p.id, "lake zone stored but not drawn or validated yet");
        }
        if (p.kind == ProvinceKind::Sea && !p.sea) report.add(Level::Error, "sea.missing_info", set, p.id, "sea zone without 'sea' attributes");
        if (p.kind != ProvinceKind::Sea && p.sea) report.add(Level::Error, "sea.on_land", set, p.id, "'sea' attributes on a zone that is not a sea zone");
        // Technical dates: written from the history, so a mismatch means a hand edit.
        Province dated = p;
        derive_dates(dated);
        const bool dates_present = !p.revision.created_at.empty() && !p.revision.modified_at.empty();  // else schema.required
        if (dates_present &&
            (p.revision.created_at != dated.revision.created_at || p.revision.modified_at != dated.revision.modified_at)) {
            report.add(Level::Error, "metadata.dates_mismatch", set, p.id,
                       "created_at/modified_at (" + p.revision.created_at + ", " + p.revision.modified_at +
                           ") disagree with the history (" + dated.revision.created_at + ", " + dated.revision.modified_at + ")");
        }
        if (p.revision.history.empty()) {
            report.add(Level::Warning, "metadata.unknown", set, p.id, "no history: creation date and author are unknown");
        }
        if (!p.region_id.empty() && !region_ids.contains(p.region_id)) {
            report.add(Level::Error, "schema.unknown_region", set, p.id, "region '" + p.region_id + "' is not declared in set.json");
        }
        if (p.continent_id.empty() && p.kind == ProvinceKind::Land) {  // sea zones belong to basins, not continents
            report.add(Level::Warning, "schema.no_continent", set, p.id, "continent_id not set");
        } else if (!p.continent_id.empty() && std::find(std::begin(kContinents), std::end(kContinents), p.continent_id) == std::end(kContinents)) {
            report.add(Level::Error, "schema.unknown_continent", set, p.id, "unknown continent_id '" + p.continent_id + "'");
        }
        const bool automatic_ok = p.geometry_source == GeometrySource::GeneratedDraft ||
                                  (p.geometry_source == GeometrySource::ModernReference && d.set.generation_method == "admin_units");
        if (p.generation_method == GenerationMethod::Automatic && !automatic_ok) {
            report.add(Level::Error, "schema.inconsistent_method", set, p.id,
                       "an automatic geometry must be generated_draft (or modern_reference in an admin_units set)");
        }
        if (p.generation_method != GenerationMethod::Automatic && p.geometry_source == GeometrySource::GeneratedDraft) {
            report.add(Level::Warning, "schema.inconsistent_method", set, p.id,
                       "a manual geometry should say what it is (gameplay_approximation, modern_reference, historical_reconstruction, adopted_dataset)");
        }

        if (p.geometry_type != "Polygon" && p.geometry_type != "MultiPolygon") {
            report.add(Level::Error, "geometry.type", set, p.id, "geometry must be Polygon or MultiPolygon (got '" + p.geometry_type + "')");
        }
        if (p.raw_geometry.empty()) {
            report.add(Level::Error, "geometry.empty", set, p.id, "empty geometry");
            continue;
        }
        for (std::size_t k = 0; k < p.raw_geometry.size(); ++k) {
            const geo::Polygon& raw = p.raw_geometry[k];
            check_ring(d, p, static_cast<int>(k), 0, raw.outer, false, report);
            for (std::size_t h = 0; h < raw.holes.size(); ++h) {
                check_ring(d, p, static_cast<int>(k), static_cast<int>(h + 1), raw.holes[h], true, report);
            }
            // Holes must lie inside their outer ring, without crossing it or each other.
            const geo::Polygon& open = p.geometry[k];
            for (std::size_t h = 0; h < open.holes.size(); ++h) {
                const geo::Ring& hole = open.holes[h];
                if (hole.size() < 3) continue;
                LonLat where{};
                auto add = [&](const char* code, const std::string& message) {
                    Issue& i = report.add(Level::Error, code, set, p.id, message);
                    i.polygon = static_cast<int>(k);
                    i.ring = static_cast<int>(h + 1);
                    i.at = where;
                };
                if (rings_cross(hole, open.outer, where)) {
                    add("geometry.hole_crosses_outer", "hole crosses the outer ring or touches it at more than one point");
                } else if (!geo::point_in_ring(geo::interior_point(geo::Polygon{hole, {}}), open.outer)) {
                    where = hole.front();
                    add("geometry.hole_outside", "hole lies outside its outer ring");
                }
                for (std::size_t g = h + 1; g < open.holes.size(); ++g) {
                    if (rings_cross(hole, open.holes[g], where) ||
                        geo::point_in_ring(geo::interior_point(geo::Polygon{open.holes[g], {}}), hole)) {
                        add("geometry.holes_overlap", "holes " + std::to_string(h + 1) + " and " + std::to_string(g + 1) + " overlap");
                    }
                }
            }
        }
        // Parts of a multipolygon must not overlap each other.
        for (std::size_t a = 0; a < p.geometry.size(); ++a) {
            for (std::size_t b = a + 1; b < p.geometry.size(); ++b) {
                if (!geo::bounds_of(p.geometry[a]).intersects(geo::bounds_of(p.geometry[b]))) continue;
                const auto overlap = geo::clip_intersection(normalized({p.geometry[a]}), normalized({p.geometry[b]}));
                if (pieces_km2(overlap) > 0.01) {
                    Issue& i = report.add(Level::Error, "geometry.parts_overlap", set, p.id,
                                          "parts " + std::to_string(a) + " and " + std::to_string(b) + " of the multipolygon overlap");
                    i.at = representative(overlap);
                }
            }
        }
        if (p.area_km2) {
            const double actual = km2(p.geometry);
            if (actual > 0 && std::abs(*p.area_km2 - actual) > actual * 0.005 + 0.1) {
                report.add(Level::Warning, "metadata.area_mismatch", set, p.id,
                           "stored area_km2 " + std::to_string(static_cast<long long>(*p.area_km2)) +
                               " differs from the geometry (" + std::to_string(static_cast<long long>(actual)) + ")");
            }
        }
    }

    // Seeds and links in set.json.
    std::set<std::string> seed_ids;
    for (const Seed& s : d.set.seeds) {
        if (!seed_ids.insert(s.id).second) report.add(Level::Error, "schema.duplicate_id", set, s.id, "duplicate seed");
        if (!geo::point_in_multipolygon(s.seed, d.set.extent)) {
            report.add(Level::Error, "seed.outside_extent", set, s.id, "seed lies outside the set extent");
        }
        const Province* p = d.find(s.id);
        if (p == nullptr) {
            report.add(Level::Warning, "seed.without_province", set, s.id, "seed has no province yet (run generate)");
        } else if (!p->geometry.empty() && !geo::point_in_multipolygon(s.seed, p->geometry)) {
            Issue& i = report.add(Level::Warning, "seed.outside_province", set, s.id,
                                  "seed is not inside its province (coastal seed or moved boundary)");
            i.at = s.seed;
        }
    }
    for (const Province& p : d.provinces) {
        if (d.set.generation_method == "voronoi_land" && p.generation_method == GenerationMethod::Automatic && !seed_ids.contains(p.id)) {
            report.add(Level::Warning, "seed.missing", set, p.id, "automatic province without a seed cannot be regenerated");
        }
    }
    std::set<std::pair<std::string, std::string>> links;
    for (const Link& l : d.set.links) {
        if (d.find(l.a) == nullptr || d.find(l.b) == nullptr || l.a == l.b) {
            report.add(Level::Error, "links.unknown_province", set, l.a, "link " + l.a + " - " + l.b + " refers to a missing province");
        }
        if (!links.insert(std::minmax(l.a, l.b)).second) {
            report.add(Level::Error, "links.duplicate", set, l.a, "link " + l.a + " - " + l.b + " is declared twice");
        }
    }
}

void check_revisions(const Dataset& d, const std::string& today, Report& report) {
    const std::string& set = d.set.id;
    for (const Province& p : d.provinces) {
        const std::string current = geometry_hash(p.geometry);
        const bool verified = p.boundary_status == ReviewStatus::Verified;
        if (p.revision.geometry_hash.empty()) {
            report.add(Level::Error, "revision.missing_hash", set, p.id, "no recorded geometry hash (run 'aeternum_provinces record-edits')");
        } else if (p.revision.geometry_hash != current) {
            if (verified) {
                report.add(Level::Error, "geometry.verified_modified", set, p.id,
                           "a verified geometry was changed without a new review; run 'record-edits' (it returns to needs_revision)");
            } else {
                report.add(Level::Error, "geometry.unrecorded_edit", set, p.id,
                           "geometry changed since the last recorded edit; run 'aeternum_provinces record-edits'");
            }
        }
        if (verified && p.revision.verified_geometry_hash != current && p.revision.geometry_hash == current) {
            report.add(Level::Error, "geometry.verified_modified", set, p.id, "the approved geometry differs from the current one");
        }

        // Replay the history.
        ReviewStatus status = ReviewStatus::Draft;
        std::string last_date;
        std::string last_hash;
        const HistoryEvent* verifying = nullptr;
        for (std::size_t i = 0; i < p.revision.history.size(); ++i) {
            const HistoryEvent& e = p.revision.history[i];
            const std::string where = "history step " + std::to_string(i + 1);
            if (!is_full_date(e.at)) {
                report.add(Level::Error, "revision.bad_date", set, p.id, where + ": 'at' must be YYYY-MM-DD");
            } else {
                if (!last_date.empty() && e.at < last_date) report.add(Level::Error, "revision.bad_date", set, p.id, where + ": dates go backwards");
                if (!today.empty() && e.at > today) report.add(Level::Error, "revision.bad_date", set, p.id, where + ": date in the future");
                last_date = e.at;
            }
            if (e.by.empty()) report.add(Level::Error, "revision.no_author", set, p.id, where + ": 'by' is empty");
            if (e.action == HistoryAction::Review) {
                if (!e.from || !e.to) {
                    report.add(Level::Error, "revision.bad_review", set, p.id, where + ": a review step needs 'from' and 'to'");
                    continue;
                }
                if (*e.from != status) {
                    report.add(Level::Error, "revision.broken_history", set, p.id,
                               where + ": starts from '" + std::string(sources::to_string(*e.from)) + "' but the status was '" +
                                   std::string(sources::to_string(status)) + "'");
                }
                if (!sources::is_transition_allowed(*e.from, *e.to)) {
                    report.add(Level::Error, "revision.bad_transition", set, p.id,
                               where + ": '" + std::string(sources::to_string(*e.from)) + "' -> '" +
                                   std::string(sources::to_string(*e.to)) + "' is not allowed");
                }
                if (*e.to == ReviewStatus::Verified) {
                    verifying = &e;
                    if (!sources::is_human_reviewer(e.by)) {
                        report.add(Level::Error, "revision.not_human", set, p.id,
                                   where + ": only a person (github:<user> or person:<name>) can verify, got '" + e.by + "'");
                    }
                }
                status = *e.to;
            } else if (status == ReviewStatus::Verified &&
                       (e.action == HistoryAction::Edit || e.action == HistoryAction::Generated)) {
                report.add(Level::Error, "revision.edit_while_verified", set, p.id,
                           where + ": geometry edited while verified without reopening the review");
            }
            if (!e.geometry_hash.empty()) last_hash = e.geometry_hash;
        }
        if (status != p.boundary_status) {
            report.add(Level::Error, "revision.status_mismatch", set, p.id,
                       "boundary_status is '" + std::string(sources::to_string(p.boundary_status)) + "' but the history ends at '" +
                           std::string(sources::to_string(status)) + "'");
        }
        if (!p.revision.history.empty() && !last_hash.empty() && last_hash != p.revision.geometry_hash) {
            report.add(Level::Error, "revision.hash_mismatch", set, p.id, "the last history entry records a different geometry hash");
        }
        if (verified) {
            if (verifying == nullptr) {
                report.add(Level::Error, "revision.verified_without_review", set, p.id, "verified without a review step in the history");
            } else {
                if (verifying->geometry_hash != p.revision.verified_geometry_hash) {
                    report.add(Level::Error, "revision.hash_mismatch", set, p.id, "verified_geometry_hash differs from the approving review");
                }
                if (p.generation_method == GenerationMethod::Automatic && verifying->note.empty()) {
                    report.add(Level::Error, "revision.automatic_without_note", set, p.id,
                               "an automatic geometry can be verified only with a reviewer note explaining the check");
                }
            }
        }
        if (p.boundary_status == ReviewStatus::InReview && p.generation_method == GenerationMethod::Automatic) {
            report.add(Level::Review, "review.automatic_geometry", set, p.id,
                       "automatic draft under review: the reviewer must judge the boundary itself, not only the checks");
        }
    }
}

void check_sources(const Dataset& d, const sources::Registry& registry, Report& report) {
    const std::string& set = d.set.id;
    for (const Province& p : d.provinces) {
        bool historical = false;
        bool modern = false;
        for (const sources::Citation& c : p.source_refs) {
            const sources::Source* s = registry.find(c.source);
            if (s == nullptr) {
                report.add(Level::Error, "sources.unknown", set, p.id, "source '" + c.source + "' is not in data/sources/registry.json");
                continue;
            }
            if (c.citation.empty()) {
                report.add(Level::Warning, "sources.no_citation", set, p.id, "reference to '" + c.source + "' has no precise citation");
            }
            if (s->usage == sources::Usage::Excluded || s->license.status == sources::LicenseStatus::VerifiedIncompatible) {
                report.add(Level::Error, "sources.incompatible", set, p.id, "source '" + c.source + "' is excluded or incompatible");
            }
            if (p.boundary_status == ReviewStatus::Verified && s->license.status != sources::LicenseStatus::VerifiedCompatible) {
                report.add(Level::Error, "sources.unverified_licence", set, p.id,
                           "verified geometry relies on '" + c.source + "' whose licence is not verified compatible");
            }
            for (const std::string& type : s->data_types) {
                historical = historical || type.rfind("historical", 0) == 0;
                modern = modern || type.rfind("modern", 0) == 0;
            }
        }
        const bool claims_history = p.geometry_source == GeometrySource::HistoricalReconstruction ||
                                    p.geometry_source == GeometrySource::AdoptedDataset;
        if (claims_history && !historical) {
            report.add(Level::Error, "sources.historical_missing", set, p.id,
                       std::string(to_string(p.geometry_source)) + " needs at least one historical source in source_refs");
        }
        if (p.geometry_source == GeometrySource::ModernReference && !modern) {
            report.add(Level::Error, "sources.modern_missing", set, p.id,
                       "modern_reference needs a modern administrative or cartographic source in source_refs");
        }
        if (p.geometry_source == GeometrySource::ModernReference && p.boundary_status == ReviewStatus::Verified) {
            report.add(Level::Review, "sources.modern_verified", set, p.id,
                       "approved for the game as a modern reference: it is not a 1444 border unless a historical source says so");
        }
        if (p.source_refs.empty()) {
            report.add(Level::Warning, "sources.none", set, p.id, "no source_refs (at least the coastline reference is expected)");
        }
        if ((p.geometry_source == GeometrySource::GameplayApproximation || p.generation_method != GenerationMethod::Automatic) &&
            p.notes.empty()) {
            report.add(Level::Warning, "sources.manual_without_notes", set, p.id, "manual geometry without notes explaining the choices");
        }
    }
}

namespace {

// Land borders of topological data (administrative units): two provinces
// border where they share edges. An edge of A counts when both its ends are
// vertices of B; the shared length is the larger of the two directions, so a
// collinear vertex dropped on one side by a union does not hide the border.
std::vector<Adjacency> shared_edge_adjacency(const Dataset& d, const Tolerances& t) {
    using VKey = std::pair<long long, long long>;
    struct VHash {
        std::size_t operator()(const VKey& k) const {
            return std::hash<long long>{}(k.first) ^ (std::hash<long long>{}(k.second) << 1);
        }
    };
    auto key = [](LonLat p) { return VKey{std::llround(p.lon * 1e7), std::llround(p.lat * 1e7)}; };
    std::unordered_map<VKey, std::vector<std::uint32_t>, VHash> owners;
    auto rings_of = [](const geo::Polygon& p, auto&& fn) {
        fn(p.outer);
        for (const geo::Ring& h : p.holes) fn(h);
    };
    for (std::uint32_t i = 0; i < d.provinces.size(); ++i) {
        for (const geo::Polygon& polygon : d.provinces[i].geometry) {
            rings_of(polygon, [&](const geo::Ring& ring) {
                for (const LonLat& v : ring) {
                    auto& list = owners[key(v)];
                    if (list.empty() || list.back() != i) list.push_back(i);
                }
            });
        }
    }
    std::map<std::pair<std::uint32_t, std::uint32_t>, double> directed;
    // Touching pairs, each with its smallest shared vertex (a deterministic
    // place to show a point contact; the hash map has no stable order).
    std::map<std::pair<std::uint32_t, std::uint32_t>, VKey> touching;
    for (const auto& [k, list] : owners) {
        for (std::size_t a = 0; a < list.size(); ++a) {
            for (std::size_t b = a + 1; b < list.size(); ++b) {
                auto [it, inserted] = touching.emplace(std::pair{std::min(list[a], list[b]), std::max(list[a], list[b])}, k);
                if (!inserted) it->second = std::min(it->second, k);
            }
        }
    }
    const double to_km = 111.32;
    for (std::uint32_t i = 0; i < d.provinces.size(); ++i) {
        for (const geo::Polygon& polygon : d.provinces[i].geometry) {
            rings_of(polygon, [&](const geo::Ring& ring) {
                for (std::size_t k = 0; k < ring.size(); ++k) {
                    const LonLat u = ring[k], v = ring[(k + 1) % ring.size()];
                    const auto& ou = owners[key(u)];
                    if (ou.size() < 2) continue;
                    const auto& ov = owners[key(v)];
                    const double len = std::hypot((v.lon - u.lon) * std::cos((u.lat + v.lat) * 0.5 * std::numbers::pi / 180.0),
                                                  v.lat - u.lat) * to_km;
                    for (const std::uint32_t j : ou) {
                        if (j != i && std::find(ov.begin(), ov.end(), j) != ov.end()) directed[{i, j}] += len;
                    }
                }
            });
        }
    }
    std::vector<Adjacency> out;
    for (const auto& [pair, vertex] : touching) {
        const auto ab = directed.find({pair.first, pair.second});
        const auto ba = directed.find({pair.second, pair.first});
        const double shared = std::max(ab == directed.end() ? 0.0 : ab->second, ba == directed.end() ? 0.0 : ba->second);
        Adjacency adj{d.provinces[pair.first].id, d.provinces[pair.second].id,
                      shared >= t.shared_border_min_km ? AdjacencyType::LandBorder : AdjacencyType::PointContact, shared, 0.0,
                      LonLat{static_cast<double>(vertex.first) * 1e-7, static_cast<double>(vertex.second) * 1e-7}};
        out.push_back(adj);
    }
    // Declared links are taken as declared (no distance check without sampling).
    for (const Link& l : d.set.links) {
        if (d.find(l.a) == nullptr || d.find(l.b) == nullptr) continue;
        out.push_back(Adjacency{l.a, l.b, l.type == LinkType::Strait ? AdjacencyType::Strait : AdjacencyType::Naval, 0.0, 0.0, std::nullopt});
    }
    return out;
}

}  // namespace

std::vector<Adjacency> compute_adjacency(const Dataset& d, const Tolerances& t, const geo::MultiPolygon* land) {
    if (d.set.adjacency == AdjacencyMode::SharedEdges) return shared_edge_adjacency(d, t);
    std::vector<Adjacency> out;
    const geo::Bounds extent = geo::bounds_of(d.set.extent);
    const KmFrame frame((extent.min_lat + extent.max_lat) * 0.5);
    std::vector<SegmentIndex> indices;
    std::vector<geo::Bounds> bounds;
    indices.reserve(d.provinces.size());
    for (const Province& p : d.provinces) {
        indices.emplace_back(p.geometry, frame, 2.0);
        bounds.push_back(geo::bounds_of(p.geometry));
    }
    std::vector<geo::Polygon> land_near;
    if (land != nullptr) {
        for (const geo::Polygon& poly : *land) {
            if (geo::bounds_of(poly).intersects(extent.expanded(1.0))) land_near.push_back(poly);
        }
    }
    auto on_land = [&](LonLat q) {
        for (const geo::Polygon& poly : land_near) {
            if (geo::bounds_of(poly).contains(q) && geo::point_in_polygon(q, poly)) return true;
        }
        return false;
    };
    const double margin_deg = t.strait_max_km / 80.0;  // generous: 1 degree is at least ~80 km here

    for (std::size_t i = 0; i < d.provinces.size(); ++i) {
        for (std::size_t j = i + 1; j < d.provinces.size(); ++j) {
            if (!bounds[i].expanded(margin_deg).intersects(bounds[j])) continue;
            const SegmentIndex& b = indices[j];
            double shared = 0.0, shared_on_sea = 0.0, gap = std::numeric_limits<double>::infinity();
            for (const Segment& s : indices[i].segments()) {
                const double len = std::hypot(s.b.x - s.a.x, s.b.y - s.a.y);
                // Samples every ~200 m: the shared length is the fraction of
                // samples lying on the other boundary. A contact at one corner
                // therefore weighs about one sample, not a share of the edge.
                const int steps = std::max(4, static_cast<int>(std::ceil(len / 0.2)));
                int close = 0;
                for (int k = 0; k <= steps; ++k) {
                    const double f = static_cast<double>(k) / steps;
                    const geo::Vec2 q{s.a.x + (s.b.x - s.a.x) * f, s.a.y + (s.b.y - s.a.y) * f};
                    const double dist = b.distance(q, t.contact_km);
                    if (dist <= t.contact_km) ++close;
                    gap = std::min(gap, dist);
                }
                const double part = len * close / (steps + 1);
                shared += part;
                if (part > 0 && land != nullptr) {
                    const LonLat mid{(s.a.x + s.b.x) * 0.5 / frame.kx, (s.a.y + s.b.y) * 0.5 / frame.ky};
                    if (!on_land(mid)) shared_on_sea += part;
                }
            }
            Adjacency adj{d.provinces[i].id, d.provinces[j].id, AdjacencyType::LandBorder, shared, 0.0, std::nullopt};
            const bool touching = shared > 0.0 || gap <= t.contact_km;
            if (touching) {
                if (land != nullptr && shared > 0 && shared_on_sea >= 0.8 * shared) adj.type = AdjacencyType::SeaContact;
                else if (shared >= t.shared_border_min_km) adj.type = AdjacencyType::LandBorder;
                else adj.type = AdjacencyType::PointContact;
            } else {
                // Without land data a sea gap cannot be told from a land gap.
                if (land == nullptr) continue;
                // Closest pair of boundary points, up to the strait limit.
                double best = std::numeric_limits<double>::infinity();
                geo::Vec2 pa{}, pb{};
                for (const Segment& s : indices[i].segments()) {
                    const auto [dist, point] = b.nearest(s.a, t.strait_max_km);
                    if (dist < best) { best = dist; pa = s.a; pb = point; }
                }
                for (const Segment& s : b.segments()) {
                    const auto [dist, point] = indices[i].nearest(s.a, t.strait_max_km);
                    if (dist < best) { best = dist; pa = point; pb = s.a; }
                }
                if (best > t.strait_max_km) continue;
                // A strait is water between the two provinces: if land lies in
                // between (another province, a gap on land), it is not one.
                bool water = true;
                for (int k = 1; k <= 4 && water; ++k) {
                    const double f = k / 5.0;
                    const LonLat q{(pa.x + (pb.x - pa.x) * f) / frame.kx, (pa.y + (pb.y - pa.y) * f) / frame.ky};
                    water = !on_land(q);
                }
                if (!water) continue;
                adj.type = AdjacencyType::StraitCandidate;
                adj.gap_km = best;
            }
            for (const Link& l : d.set.links) {
                if (std::minmax(l.a, l.b) != std::minmax(adj.a, adj.b)) continue;
                if (adj.type == AdjacencyType::StraitCandidate) adj.type = l.type == LinkType::Strait ? AdjacencyType::Strait : AdjacencyType::Naval;
            }
            out.push_back(adj);
        }
    }
    // Declared naval links between distant provinces are kept as declared.
    for (const Link& l : d.set.links) {
        const bool present = std::any_of(out.begin(), out.end(), [&](const Adjacency& a) {
            return std::minmax(a.a, a.b) == std::minmax(l.a, l.b);
        });
        if (!present && l.type == LinkType::Naval && d.find(l.a) && d.find(l.b)) {
            out.push_back(Adjacency{l.a, l.b, AdjacencyType::Naval, 0.0, 0.0, std::nullopt});
        }
    }
    return out;
}

void check_adjacency(const Dataset& d, const std::vector<Adjacency>& adjacency, Report& report, bool land_known) {
    const std::string& set = d.set.id;
    for (const Adjacency& a : adjacency) {
        switch (a.type) {
            case AdjacencyType::PointContact: {
                Issue& issue = report.add(Level::Review, "adjacency.point_contact", set, a.a,
                                          "touches '" + a.b + "' only at a point or along " + std::to_string(a.shared_km).substr(0, 4) +
                                              " km: not counted as a land border");
                issue.other = a.b;
                issue.at = a.at;
                break;
            }
            case AdjacencyType::SeaContact:
                report.add(Level::Error, "adjacency.over_sea", set, a.a,
                           "boundary with '" + a.b + "' runs over water: provinces may border only on land");
                break;
            case AdjacencyType::StraitCandidate:
                report.add(Level::Review, "adjacency.strait_candidate", set, a.a,
                           "separated from '" + a.b + "' by " + std::to_string(a.gap_km).substr(0, 4) +
                               " km of sea: declare a strait link in set.json or leave unconnected");
                break;
            default:
                break;
        }
    }
    for (const Link& l : d.set.links) {
        const auto it = std::find_if(adjacency.begin(), adjacency.end(), [&](const Adjacency& a) {
            return std::minmax(a.a, a.b) == std::minmax(l.a, l.b);
        });
        if (l.type != LinkType::Strait || !land_known || d.set.adjacency == AdjacencyMode::SharedEdges) continue;
        if (it == adjacency.end()) {
            report.add(Level::Error, "links.strait_too_wide", set, l.a,
                       "declared strait " + l.a + " - " + l.b + " but the provinces are farther apart than the strait limit");
        } else if (it->type == AdjacencyType::LandBorder) {
            report.add(Level::Warning, "links.strait_on_land", set, l.a,
                       "declared strait " + l.a + " - " + l.b + " but the provinces already share a land border");
        }
    }
}

CoverageSummary check_coverage(const Dataset& d, const geo::MultiPolygon& land, const Tolerances& t, Report& report) {
    const std::string& set = d.set.id;
    CoverageSummary summary;
    const geo::MultiPolygon set_land = land_in_extent(land, d.set.extent);
    summary.land_km2 = km2(set_land);

    std::vector<geo::MultiPolygon> shapes;
    geo::MultiPolygon all;
    for (const Province& p : d.provinces) {
        shapes.push_back(normalized(p.geometry));
        all.insert(all.end(), shapes.back().begin(), shapes.back().end());
    }
    const geo::MultiPolygon covered = geo::clip_union(all);
    summary.covered_km2 = km2(geo::clip_intersection(covered, set_land));

    // Whole-set operations, then attribution of each piece to its province:
    // a world set has thousands of provinces, too many for per-province clips
    // against the extent and the land.
    std::vector<geo::Bounds> bounds;
    double sum_km2 = 0;
    for (std::size_t i = 0; i < d.provinces.size(); ++i) {
        const Province& p = d.provinces[i];
        const double area = km2(shapes[i]);
        sum_km2 += area;
        bounds.push_back(geo::bounds_of(shapes[i]));
        const std::string status(sources::to_string(p.boundary_status));
        summary.km2_by_status[status] += area;
        summary.count_by_status[status] += 1;
        (p.generation_method == GenerationMethod::Automatic ? summary.automatic_km2 : summary.manual_km2) += area;
    }
    auto owner_of = [&](const geo::Polygon& piece) -> std::optional<std::size_t> {
        const LonLat q = geo::interior_point(piece);
        for (std::size_t i = 0; i < shapes.size(); ++i) {
            if (bounds[i].contains(q) && geo::point_in_multipolygon(q, shapes[i])) return i;
        }
        return std::nullopt;
    };
    std::vector<double> outside_km2(shapes.size(), 0), sea_km2(shapes.size(), 0);
    std::vector<std::optional<LonLat>> outside_at(shapes.size()), sea_at(shapes.size());
    for (const geo::Polygon& piece : geo::clip_difference(covered, d.set.extent)) {
        if (const auto i = owner_of(piece)) {
            outside_km2[*i] += piece_km2(piece);
            if (!outside_at[*i]) outside_at[*i] = geo::interior_point(piece);
        }
    }
    for (const geo::Polygon& piece : geo::clip_difference(geo::clip_intersection(covered, d.set.extent), set_land)) {
        if (const auto i = owner_of(piece)) {
            sea_km2[*i] += piece_km2(piece);
            if (!sea_at[*i]) sea_at[*i] = geo::interior_point(piece);
        }
    }
    for (std::size_t i = 0; i < d.provinces.size(); ++i) {
        const Province& p = d.provinces[i];
        const double area = km2(shapes[i]);
        if (outside_km2[i] > t.outside_extent_km2) {
            Issue& issue = report.add(Level::Error, "coverage.outside_extent", set, p.id,
                                      std::to_string(outside_km2[i]).substr(0, 8) + " km2 lie outside the set extent");
            issue.at = outside_at[i];
        }
        if (area > 0 && sea_km2[i] > t.sea_warning_km2 && sea_km2[i] > area * t.sea_warning_fraction) {
            const bool severe = sea_km2[i] > area * t.sea_error_fraction;
            Issue& issue = report.add(severe ? Level::Error : Level::Warning, "coverage.over_sea", set, p.id,
                                      std::to_string(static_cast<long long>(sea_km2[i])) + " km2 (" +
                                          std::to_string(static_cast<int>(sea_km2[i] / area * 100)) +
                                          "%) of the province lie over water according to Natural Earth 1:10m");
            issue.at = sea_at[i];
        }
    }
    // Overlaps: the union is smaller than the sum only if provinces overlap;
    // only then the pairs are searched.
    if (sum_km2 - km2(covered) > t.overlap_km2) {
        for (std::size_t i = 0; i < d.provinces.size(); ++i) {
            for (std::size_t j = i + 1; j < d.provinces.size(); ++j) {
                if (!bounds[i].intersects(bounds[j])) continue;
                const geo::MultiPolygon overlap = geo::clip_intersection(shapes[i], shapes[j]);
                if (pieces_km2(overlap) > t.overlap_km2) {
                    Issue& issue = report.add(Level::Error, "relations.overlap", set, d.provinces[i].id,
                                              "overlaps '" + d.provinces[j].id + "' by " +
                                                  std::to_string(pieces_km2(overlap)).substr(0, 8) + " km2");
                    issue.at = representative(overlap);
                }
            }
        }
    }

    // Land inside the extent not covered by any province. A world set can
    // have thousands of small pieces: the largest are reported one by one, the
    // rest in one summary line.
    geo::MultiPolygon gaps;
    for (const geo::Polygon& piece : geo::clip_difference(set_land, covered)) {
        if (piece_km2(piece) > t.gap_km2) gaps.push_back(piece);
    }
    std::sort(gaps.begin(), gaps.end(), [](const geo::Polygon& a, const geo::Polygon& b) { return piece_km2(a) > piece_km2(b); });
    constexpr std::size_t kListed = 60;
    double unlisted_km2 = 0;
    std::size_t unlisted = 0;
    for (std::size_t g = 0; g < gaps.size(); ++g) {
        const geo::Polygon& piece = gaps[g];
        const double area = piece_km2(piece);
        summary.gap_km2 += area;
        summary.gap_pieces += 1;
        if (g >= kListed || !t.list_gaps) {
            unlisted_km2 += area;
            ++unlisted;
            continue;
        }
        // A whole landmass without province = unassigned island.
        bool island = false;
        for (const geo::Polygon& mass : set_land) {
            if (geo::bounds_of(mass).contains(geo::interior_point(piece)) &&
                std::abs(piece_km2(mass) - area) < std::max(0.05, area * 0.01)) {
                island = true;
            }
        }
        const Level level = d.set.coverage == Coverage::CompleteLand ? Level::Error : Level::Warning;
        Issue& issue = report.add(level, island ? "coverage.unassigned_island" : "coverage.gap", set, "",
                                  std::to_string(area).substr(0, 8) + " km2 of land " +
                                      (island ? "(a whole island) " : "") + "belong to no province");
        issue.at = geo::interior_point(piece);
    }
    if (unlisted > 0 && t.list_gaps) {
        report.add(d.set.coverage == Coverage::CompleteLand ? Level::Error : Level::Warning, "coverage.gap_summary", set, "",
                   std::to_string(unlisted) + " further uncovered land pieces, " + std::to_string(static_cast<long long>(unlisted_km2)) +
                       " km2 in total (see the coverage report)");
    }
    return summary;
}

void check_across_sets(const std::vector<Dataset>& datasets, Report& report) {
    std::map<std::string, std::string> owner;
    for (const Dataset& d : datasets) {
        for (const Province& p : d.provinces) {
            const auto [it, inserted] = owner.emplace(p.id, d.set.id);
            if (!inserted && it->second != d.set.id) {
                report.add(Level::Error, "schema.duplicate_id", d.set.id, p.id, "id also used in set '" + it->second + "'");
            }
        }
        for (const RetiredProvince& r : d.retired) {
            const auto [it, inserted] = owner.emplace(r.id, d.set.id);
            if (!inserted && it->second != d.set.id) {
                report.add(Level::Error, "id.reused", d.set.id, r.id, "retired id is used by set '" + it->second + "'");
            }
        }
    }
    // Land sets must not overlap; a sea set covers the water of the whole
    // world by design and is not compared with them.
    for (std::size_t a = 0; a < datasets.size(); ++a) {
        if (datasets[a].set.generation_method == "sea_zones") continue;
        for (std::size_t b = a + 1; b < datasets.size(); ++b) {
            if (datasets[b].set.generation_method == "sea_zones") continue;
            const auto overlap = geo::clip_intersection(datasets[a].set.extent, datasets[b].set.extent);
            if (pieces_km2(overlap) > 0.01) {
                report.add(Level::Error, "schema.extent_overlap", datasets[a].set.id, "",
                           "extent overlaps set '" + datasets[b].set.id + "'");
            }
        }
    }
}

ValidationResult validate_dataset(const Dataset& d, const CheckOptions& options) {
    ValidationResult result;
    check_integrity(d, result.report);
    check_revisions(d, options.today, result.report);
    if (options.registry != nullptr) check_sources(d, *options.registry, result.report);
    // Geographic checks here are about land provinces; sea zones are checked
    // by check_maritime (maritime.hpp), across every set.
    Dataset land_only;
    const bool mixed = std::any_of(d.provinces.begin(), d.provinces.end(),
                                   [](const Province& p) { return p.kind != ProvinceKind::Land; });
    if (mixed) {
        land_only.dir = d.dir;
        land_only.set = d.set;
        for (const Province& p : d.provinces) {
            if (p.kind == ProvinceKind::Land) land_only.provinces.push_back(p);
        }
    }
    const Dataset& land_set = mixed ? land_only : d;
    if (!land_set.provinces.empty()) {
        result.adjacency = compute_adjacency(land_set, options.tolerances, options.land);
        check_adjacency(land_set, result.adjacency, result.report, options.land != nullptr);
        if (options.land != nullptr) result.coverage = check_coverage(land_set, *options.land, options.tolerances, result.report);
    }
    result.report.apply_exceptions(d.set);

    // Summary lines.
    std::set<std::string> with_errors;
    for (const Issue& i : result.report.issues()) {
        if (i.level == Level::Error && !i.province.empty()) with_errors.insert(i.province);
    }
    std::size_t land_borders = 0, straits = 0;
    for (const Adjacency& a : result.adjacency) {
        land_borders += a.type == AdjacencyType::LandBorder ? 1u : 0u;
        straits += a.type == AdjacencyType::Strait ? 1u : 0u;
    }
    std::size_t by_source[kGeometrySourceCount] = {};
    for (const Province& p : d.provinces) by_source[static_cast<std::size_t>(p.geometry_source)] += 1;
    Report& r = result.report;
    r.note("set " + d.set.id + " (" + std::string(to_string(d.set.coverage)) + "): " + std::to_string(d.provinces.size()) +
           " provinces, " + std::to_string(land_borders) + " land borders, " + std::to_string(straits) + " declared straits");
    std::string sources_line = "  geometry source:";
    for (std::size_t i = 0; i < kGeometrySourceCount; ++i) {
        sources_line += std::string(i ? ", " : " ") + std::string(to_string(static_cast<GeometrySource>(i))) + " " +
                        std::to_string(by_source[i]);
    }
    r.note(sources_line);
    if (result.coverage) {
        CoverageSummary& c = *result.coverage;
        c.provinces_with_errors = with_errors.size();
        bool all_verified = !d.provinces.empty();
        for (const Province& p : d.provinces) all_verified = all_verified && p.boundary_status == ReviewStatus::Verified;
        c.fully_verified = all_verified && with_errors.empty() && (c.gap_km2 == 0.0 || d.set.coverage == Coverage::Partial);
        auto fmt = [](double v) { return std::to_string(static_cast<long long>(std::llround(v))); };
        r.note("  land in extent " + fmt(c.land_km2) + " km2, covered " + fmt(c.covered_km2) + " km2, gaps " + fmt(c.gap_km2) +
               " km2 in " + std::to_string(c.gap_pieces) + " pieces");
        std::string statuses = "  by boundary status:";
        for (const auto& [status, area] : c.km2_by_status) {
            statuses += " " + status + " " + std::to_string(c.count_by_status[status]) + " (" + fmt(area) + " km2)";
        }
        r.note(statuses);
        r.note("  automatic " + fmt(c.automatic_km2) + " km2, manual " + fmt(c.manual_km2) + " km2; provinces with errors: " +
               std::to_string(c.provinces_with_errors));
        r.note(std::string("  region fully verified: ") + (c.fully_verified ? "yes" : "no") +
               " (verified means approved for the game; historical accuracy is claimed only by historical_reconstruction)");
    }
    return result;
}

}  // namespace aeternum::provinces

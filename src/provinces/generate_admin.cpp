// generation.method "admin_units": provisional provinces from modern
// administrative units (see admin_units.hpp and docs/world.md).

#include <algorithm>
#include <map>
#include <set>

#include "geo/clip.hpp"
#include "geo/geometry.hpp"
#include "provinces/generate.hpp"
#include "provinces/io.hpp"

namespace aeternum::provinces {

namespace {

bool is_regenerable(const Province& p) {
    return p.generation_method == GenerationMethod::Automatic && p.boundary_status == sources::ReviewStatus::Draft;
}

std::string units_of(const Province& p) {
    for (const sources::Citation& c : p.source_refs) {
        if (c.locator.rfind("units=", 0) == 0) return c.locator.substr(6);
    }
    return {};
}

}  // namespace

std::set<std::string> admin_units_used(const Dataset& d) {
    std::set<std::string> codes;
    for (const Province& p : d.provinces) {
        const std::string list = units_of(p);
        std::size_t start = 0;
        while (start < list.size()) {
            const std::size_t end = std::min(list.find(',', start), list.size());
            codes.insert(list.substr(start, end - start));
            start = end + 1;
        }
    }
    return codes;
}

GenerateResult generate_admin_units(const Dataset& input, const std::vector<AdminUnit>& units,
                                    const std::set<std::string>& excluded_codes, const std::set<std::string>& taken_ids,
                                    const GenerateOptions& options) {
    GenerateResult result;
    result.dataset = input;
    Dataset& d = result.dataset;
    Report& r = result.report;
    const std::string& set = d.set.id;
    std::map<std::string, std::size_t> index;
    for (std::size_t i = 0; i < units.size(); ++i) index[units[i].code] = i;

    std::vector<AdminGroup> groups;
    if (!d.set.assign.empty()) {
        for (const auto& [id, codes] : d.set.assign) {
            AdminGroup g;
            g.id = id;
            g.rule = "assigned";
            for (const std::string& c : codes) {
                const auto it = index.find(c);
                if (it == index.end()) {
                    r.add(Level::Error, "generate.unknown_unit", set, id, "unit '" + c + "' is not in the admin dataset");
                    continue;
                }
                if (excluded_codes.contains(c)) {
                    r.add(Level::Error, "generate.unit_taken", set, id, "unit '" + c + "' is already used by another set");
                    continue;
                }
                g.units.push_back(it->second);
                g.area_km2 += units[it->second].area_km2;
            }
            if (g.units.empty()) continue;
            const AdminUnit& u = units[g.units.front()];
            g.country = u.country;
            g.continent_id = u.continent_id;
            g.name = u.name_it.empty() ? u.name : u.name_it;
            groups.push_back(std::move(g));
        }
        std::set<std::size_t> seen;
        for (const AdminGroup& g : groups) {
            for (const std::size_t i : g.units) {
                if (!seen.insert(i).second) {
                    r.add(Level::Error, "generate.unit_twice", set, g.id, "unit '" + units[i].code + "' is assigned twice");
                }
            }
        }
    } else if (d.set.admin_rules) {
        std::vector<bool> excluded(units.size(), false);
        for (std::size_t i = 0; i < units.size(); ++i) excluded[i] = excluded_codes.contains(units[i].code);
        groups = group_admin_units(units, excluded, *d.set.admin_rules, r);
    } else {
        r.add(Level::Error, "generate.no_rules", set, "", "generation.method admin_units needs 'assign' or 'rules'");
        return result;
    }

    // With rules, the region of a province is its modern country: it groups
    // the provinces on the map (thicker borders) and is labelled as modern.
    const bool country_regions = d.set.assign.empty();
    std::map<std::string, std::string> regions;
    std::map<std::string, std::string> id_by_key;
    for (const Province& p : d.provinces) {
        const std::string key = units_of(p);
        if (!key.empty()) id_by_key[key] = p.id;
    }
    std::set<std::string> produced;
    for (AdminGroup& g : groups) {
        const std::string key = group_key(units, g.units);
        if (d.set.assign.empty()) {
            // Stable ids: the province that already holds exactly these units keeps its id.
            if (const auto it = id_by_key.find(key); it != id_by_key.end()) {
                g.id = it->second;
            } else {
                const std::string base = g.id;
                for (int n = 2; d.find(g.id) != nullptr || d.find_retired(g.id) != nullptr || taken_ids.contains(g.id) ||
                                produced.contains(g.id);
                     ++n) {
                    g.id = base + "_" + std::to_string(n);
                }
            }
        }
        if (d.find_retired(g.id) != nullptr) {
            r.add(Level::Error, "id.reused", set, g.id, "generated group uses a retired id");
            continue;
        }
        produced.insert(g.id);
        const std::string region_id = country_regions ? slug(g.country) : std::string();
        if (country_regions) regions[region_id] = g.country_name + " (moderno)";
        geo::MultiPolygon shape;
        if (g.units.size() == 1) {
            shape = units[g.units.front()].geometry;
        } else {
            geo::MultiPolygon all;
            for (const std::size_t i : g.units) {
                for (geo::Polygon polygon : units[i].geometry) {
                    geo::normalize_orientation(polygon);
                    all.push_back(std::move(polygon));
                }
            }
            shape = split_pinches(geo::clip_union(all));
        }
        shape = snap_to_file_grid(shape);
        if (shape.empty()) {
            r.add(Level::Warning, "generate.empty", set, g.id, "the units have no area");
            continue;
        }
        std::string names;
        for (const std::size_t i : g.units) names += (names.empty() ? "" : ", ") + units[i].name;
        if (names.size() > 300) names = names.substr(0, 297) + "...";
        const sources::Citation ref{std::string(kCoastSourceId), "ne_10m_admin_1_states_provinces: " + names, "units=" + key, "",
                                    options.coast_version};
        const std::string note = "Provisional province from modern administrative units (Natural Earth admin-1 1:10m, rule: " +
                                 g.rule + "): " + names +
                                 ". Modern boundaries used as a geographic reference; not a 1444 border.";
        const std::string hash = geometry_hash(shape);
        HistoryEvent event{options.today,
                           options.by,
                           HistoryAction::Generated,
                           std::nullopt,
                           std::nullopt,
                           options.note.empty() ? "generated from modern administrative units (admin_units, rule " + g.rule + ")"
                                                : options.note,
                           hash,
                           "aeternum_provinces generate (admin_units)"};
        Province* existing = d.find(g.id);
        if (existing != nullptr) {
            const bool regenerable =
                is_regenerable(*existing) || (options.include_manual && existing->boundary_status != sources::ReviewStatus::Verified &&
                                              existing->boundary_status != sources::ReviewStatus::InReview);
            if (!regenerable) {
                result.preserved.push_back(g.id);
                continue;
            }
            if (country_regions) existing->region_id = region_id;
            if (existing->revision.geometry_hash == hash && units_of(*existing) == key && geometry_hash(existing->geometry) == hash) {
                result.unchanged.push_back(g.id);
                continue;
            }
            existing->geometry = shape;
            existing->raw_geometry = closed_rings(shape);
            existing->geometry_type = "MultiPolygon";
            existing->area_km2 = geo::area_km2(shape);
            existing->generation_method = GenerationMethod::Automatic;
            existing->geometry_source = GeometrySource::ModernReference;
            existing->source_refs = {ref};
            existing->notes = note;
            if (existing->continent_id.empty()) existing->continent_id = g.continent_id;
            existing->revision.geometry_hash = hash;
            existing->revision.history.push_back(event);
            derive_dates(*existing);
            result.updated.push_back(g.id);
            continue;
        }
        Province p;
        p.id = g.id;
        p.name = g.name;
        p.region_id = region_id;
        p.continent_id = g.continent_id;
        p.boundary_status = sources::ReviewStatus::Draft;
        p.generation_method = GenerationMethod::Automatic;
        p.geometry_source = GeometrySource::ModernReference;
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
        result.created.push_back(g.id);
    }
    // Automatic drafts the rules no longer produce are retired (Phase 2.1 id
    // rules): their units now belong to other provinces, which become their
    // successors. Manual or reviewed provinces are never retired here.
    std::map<std::string, std::string> owner_of_unit;  // unit code -> produced province id
    for (const Province& p : d.provinces) {
        if (!produced.contains(p.id)) continue;
        const std::string list = units_of(p);
        for (std::size_t start = 0; start < list.size();) {
            const std::size_t end = std::min(list.find(',', start), list.size());
            owner_of_unit[list.substr(start, end - start)] = p.id;
            start = end + 1;
        }
    }
    std::vector<std::string> retire;
    for (const Province& p : d.provinces) {
        if (!produced.contains(p.id) && is_regenerable(p) && !units_of(p).empty()) retire.push_back(p.id);
    }
    for (const std::string& id : retire) {
        const Province* p = d.find(id);
        std::set<std::string> successors;
        const std::string list = units_of(*p);
        for (std::size_t start = 0; start < list.size();) {
            const std::size_t end = std::min(list.find(',', start), list.size());
            if (const auto it = owner_of_unit.find(list.substr(start, end - start)); it != owner_of_unit.end()) successors.insert(it->second);
            start = end + 1;
        }
        RetiredProvince tomb;
        tomb.id = p->id;
        tomb.name = p->name;
        tomb.at = options.today;
        tomb.by = options.by;
        tomb.reason = successors.empty() ? RetireReason::Retire : (successors.size() > 1 ? RetireReason::Split : RetireReason::Merge);
        tomb.successors.assign(successors.begin(), successors.end());
        tomb.note = "units regrouped by the admin_units rules (aeternum_provinces generate)";
        tomb.last_geometry_hash = p->revision.geometry_hash;
        for (const std::string& s : successors) {
            Province* q = d.find(s);
            if (std::find(q->predecessors.begin(), q->predecessors.end(), id) == q->predecessors.end()) q->predecessors.push_back(id);
        }
        d.retired.push_back(std::move(tomb));
        d.provinces.erase(std::find_if(d.provinces.begin(), d.provinces.end(), [&](const Province& q) { return q.id == id; }));
        result.retired.push_back(id);
    }
    for (const Province& p : d.provinces) {
        if (!produced.contains(p.id) && is_regenerable(p)) result.orphaned.push_back(p.id);
    }
    if (country_regions) {
        d.set.regions.clear();
        for (const auto& [id, name] : regions) d.set.regions.push_back({id, name});
    }
    r.note("parameters: method admin_units, dataset " + d.set.admin_dataset + ", " +
           (d.set.assign.empty() ? std::string("rules") : std::string("explicit assignment")) +
           ", units excluded (used by other sets): " + std::to_string(excluded_codes.size()));
    r.note("generated: " + std::to_string(result.created.size()) + " new, " + std::to_string(result.updated.size()) +
           " updated, " + std::to_string(result.unchanged.size()) + " unchanged; preserved (manual or reviewed): " +
           std::to_string(result.preserved.size()) + "; retired (units regrouped): " + std::to_string(result.retired.size()) +
           "; automatic provinces no longer produced: " + std::to_string(result.orphaned.size()));
    for (const std::string& id : result.orphaned) {
        r.add(Level::Warning, "generate.orphan", set, id, "automatic province is no longer produced by the units and was left unchanged");
    }
    return result;
}

}  // namespace aeternum::provinces

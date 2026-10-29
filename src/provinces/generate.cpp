#include "provinces/generate.hpp"

#include <algorithm>
#include <cmath>

#include "geo/clip.hpp"
#include "geo/geometry.hpp"
#include "provinces/checks.hpp"
#include "provinces/io.hpp"
#include "world/partition.hpp"

namespace aeternum::provinces {

namespace {

bool is_regenerable(const Province& p) {
    return p.generation_method == GenerationMethod::Automatic && p.boundary_status == sources::ReviewStatus::Draft;
}

}  // namespace

GenerateResult generate_drafts(const Dataset& input, const geo::MultiPolygon& land, const GenerateOptions& options) {
    GenerateResult result;
    result.dataset = input;
    Dataset& d = result.dataset;
    Report& r = result.report;
    const std::string& set = d.set.id;

    // Protected geometries keep their land.
    geo::MultiPolygon protected_area;
    for (const Province& p : d.provinces) {
        if (is_regenerable(p)) continue;
        result.preserved.push_back(p.id);
        for (geo::Polygon polygon : p.geometry) {
            geo::normalize_orientation(polygon);
            protected_area.push_back(std::move(polygon));
        }
    }
    geo::MultiPolygon available = land_in_extent(land, d.set.extent);
    if (!protected_area.empty()) available = geo::clip_difference(available, geo::clip_union(protected_area));

    // By default all seeds compete, including those of protected provinces: a
    // corrected province does not silently let its neighbours grow into its
    // area. fill_around_protected is the explicit opposite choice.
    world::ProvinceSet input_set;
    input_set.id = set;
    input_set.extent = d.set.extent;
    std::vector<std::size_t> seed_of;  // partition index -> index in d.set.seeds
    for (std::size_t i = 0; i < d.set.seeds.size(); ++i) {
        const Seed& s = d.set.seeds[i];
        const Province* owner = d.find(s.id);
        if (options.fill_around_protected && owner != nullptr && !is_regenerable(*owner)) continue;
        input_set.provinces.push_back({s.id, s.name.empty() ? s.id : s.name, s.seed});
        seed_of.push_back(i);
    }
    geo::IssueLog log;
    const std::vector<world::ProvinceShape> shapes = world::partition_provinces(input_set, available, log);
    for (const geo::Issue& issue : log.items()) {
        r.add(issue.severity == geo::Severity::Error ? Level::Error : Level::Warning, issue.code, set, "", issue.message);
    }

    for (const world::ProvinceShape& shape : shapes) {
        const Seed& seed = d.set.seeds[seed_of[shape.definition]];
        Province* existing = d.find(seed.id);
        if (existing != nullptr && !is_regenerable(*existing)) continue;  // preserved
        if (shape.geometry.empty()) {
            r.add(Level::Warning, "generate.empty", set, seed.id, "the seed received no land (all of it is protected or closer to other seeds)");
            continue;
        }
        const std::string hash = geometry_hash(shape.geometry);
        HistoryEvent event{options.today, options.by, HistoryAction::Generated, std::nullopt, std::nullopt,
                           options.note.empty() ? "draft generated from seeds (voronoi_land) over Natural Earth 1:10m land" : options.note,
                           hash, "aeternum_provinces generate"};
        if (existing == nullptr && d.find_retired(seed.id) != nullptr) {
            r.add(Level::Error, "id.reused", set, seed.id, "seed uses a retired id: give the new province a new id");
            continue;
        }
        if (existing == nullptr) {
            Province p;
            p.id = seed.id;
            p.name = seed.name.empty() ? seed.id : seed.name;
            p.region_id = seed.region_id;
            p.continent_id = d.set.continent_id;
            p.boundary_status = sources::ReviewStatus::Draft;
            p.generation_method = GenerationMethod::Automatic;
            p.geometry_source = GeometrySource::GeneratedDraft;
            p.source_refs.push_back(sources::Citation{std::string(kCoastSourceId),
                                                      "ne_10m_land + ne_10m_minor_islands: coastline and islands", "", "",
                                                      options.coast_version});
            p.notes = "Automatic draft: coasts from Natural Earth, inland borders are Voronoi cells of the seeds. Not a historical border.";
            p.geometry = shape.geometry;
            p.raw_geometry = closed_rings(shape.geometry);
            p.geometry_type = "MultiPolygon";
            p.area_km2 = geo::area_km2(p.geometry);
            p.revision.geometry_hash = hash;
            p.revision.history.push_back(event);
            derive_dates(p);
            d.provinces.push_back(std::move(p));
            result.created.push_back(seed.id);
        } else if (existing->revision.geometry_hash == hash && geometry_hash(existing->geometry) == hash) {
            result.unchanged.push_back(seed.id);
        } else {
            if (options.note.empty()) event.note = "draft regenerated from seeds (voronoi_land)";
            existing->geometry = shape.geometry;
            existing->raw_geometry = closed_rings(shape.geometry);
            existing->geometry_type = "MultiPolygon";
            existing->area_km2 = geo::area_km2(existing->geometry);
            existing->revision.geometry_hash = hash;
            existing->revision.history.push_back(event);
            result.updated.push_back(seed.id);
        }
    }
    for (const Province& p : d.provinces) {
        const bool has_seed = std::any_of(d.set.seeds.begin(), d.set.seeds.end(), [&](const Seed& s) { return s.id == p.id; });
        if (is_regenerable(p) && !has_seed) result.orphaned.push_back(p.id);
    }

    r.note("parameters: method voronoi_land, seeds " + std::to_string(d.set.seeds.size()) +
           ", land Natural Earth 1:10m land + minor islands, distance scaled by cos(latitude) at the extent centre");
    r.note("generated: " + std::to_string(result.created.size()) + " new, " + std::to_string(result.updated.size()) +
           " updated, " + std::to_string(result.unchanged.size()) + " unchanged; preserved (manual or not draft): " +
           std::to_string(result.preserved.size()) + "; automatic drafts without seed: " + std::to_string(result.orphaned.size()));
    for (const std::string& id : result.orphaned) {
        r.add(Level::Warning, "generate.orphan", set, id, "automatic draft has no seed any more and was left unchanged");
    }
    return result;
}

}  // namespace aeternum::provinces

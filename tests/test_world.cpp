// World provinces (Phase 2.2): provisional provinces from modern
// administrative units, stable ids, geometry repairs, world coverage on the
// real data, selection on every continent, and the cartographic layer
// (atlas colours, group borders, labels, calendar).

#include <gtest/gtest.h>

#include <map>
#include <set>

#include "game/cartography.hpp"
#include "game/map_query.hpp"
#include "geo/geometry.hpp"
#include "provinces/admin_units.hpp"
#include "provinces/checks.hpp"
#include "provinces/generate.hpp"
#include "provinces/io.hpp"
#include "test_support.hpp"
#include "world/world_map_io.hpp"

using namespace aeternum;
using namespace aeternum::provinces;

namespace {

AdminUnit unit(const std::string& code, const std::string& country, const std::string& region, geo::Polygon shape,
               const std::string& name = "") {
    AdminUnit u;
    u.code = code;
    u.name = name.empty() ? code : name;
    u.region = region;
    u.country = country;
    u.country_name = country;
    u.continent_id = "europe";
    u.geometry = {std::move(shape)};
    u.area_km2 = geo::area_km2(u.geometry);
    return u;
}

// A 6x1 strip of 1-degree cells (~12 000 km2 each at the equator) in country AAA,
// a tiny cell (0.1 degree) in the same country, and a small country BBB.
std::vector<AdminUnit> sample_units() {
    std::vector<AdminUnit> u;
    for (int i = 0; i < 6; ++i) u.push_back(unit("AAA-" + std::to_string(i), "AAA", i < 3 ? "West" : "East", test::square(i, 0, 1)));
    u.push_back(unit("AAA-tiny", "AAA", "East", test::square(6, 0, 0.1)));
    u.push_back(unit("BBB-1", "BBB", "", test::square(20, 0, 0.2)));
    u.push_back(unit("BBB-2", "BBB", "", test::square(20.2, 0, 0.2)));
    return u;
}

const world::WorldMap* real_map() {
    static std::optional<world::WorldMap> map = [] {
        std::string error;
        return world::read_world_map(test::source_dir() / "data/geo/build/world.aegeo", error);
    }();
    return map ? &*map : nullptr;
}

}  // namespace

// --- grouping rules -------------------------------------------------------------------

TEST(AdminUnits, RulesGroupByCountryRegionAndNeighbour) {
    const auto units = sample_units();
    Report r;
    const auto groups = group_admin_units(units, std::vector<bool>(units.size(), false), AdminRules{}, r);
    std::map<std::string, const AdminGroup*> by_id;
    for (const AdminGroup& g : groups) by_id[g.id] = &g;
    // BBB (about 980 km2 in total) is smaller than small_country_km2: one province.
    ASSERT_EQ(std::count_if(groups.begin(), groups.end(), [](const AdminGroup& g) { return g.country == "BBB"; }), 1);
    // The tiny AAA cell joins its land neighbour (AAA-5), the only one it shares an edge with.
    const auto with_tiny = std::find_if(groups.begin(), groups.end(), [&](const AdminGroup& g) {
        return std::any_of(g.units.begin(), g.units.end(), [&](std::size_t i) { return units[i].code == "AAA-tiny"; });
    });
    ASSERT_NE(with_tiny, groups.end());
    ASSERT_EQ(with_tiny->units.size(), 2u);
    EXPECT_EQ(with_tiny->rule, "merged");
    EXPECT_EQ(with_tiny->name, "AAA-5") << "the merged province keeps the name of its largest unit";
    // Large units stay one unit = one province.
    EXPECT_EQ(std::count_if(groups.begin(), groups.end(), [](const AdminGroup& g) { return g.rule == "unit"; }), 5);
    std::set<std::string> ids;
    for (const AdminGroup& g : groups) EXPECT_TRUE(ids.insert(g.id).second) << g.id;
    for (const AdminGroup& g : groups) EXPECT_TRUE(is_valid_province_id(g.id)) << g.id;
}

TEST(AdminUnits, FragmentedCountryIsGroupedByItsRegions) {
    std::vector<AdminUnit> units;
    // Twenty 0.3-degree cells (~1 100 km2) in two administrative regions.
    for (int i = 0; i < 20; ++i) {
        units.push_back(unit("CCC-" + std::to_string(i), "CCC", i < 10 ? "Nord" : "Sud", test::square(0.3 * (i % 10), i < 10 ? 0.3 : 0.0, 0.3)));
    }
    Report r;
    const auto groups = group_admin_units(units, std::vector<bool>(units.size(), false), AdminRules{}, r);
    ASSERT_EQ(groups.size(), 2u);
    EXPECT_EQ(groups[0].rule, "region");
    EXPECT_EQ(groups[0].id, "ccc_nord");
    EXPECT_EQ(groups[1].id, "ccc_sud");
}

TEST(AdminUnits, RegroupedDraftsAreRetiredWithSuccessors) {
    const auto units = sample_units();
    Dataset d;
    d.set.id = "w";
    d.set.generation_method = "admin_units";
    d.set.admin_rules = AdminRules{};
    GenerateOptions options;
    options.today = "2026-10-23";
    const GenerateResult first = generate_admin_units(d, units, {}, {}, options);
    // New rules: all of AAA becomes one province.
    Dataset next = first.dataset;
    next.set.admin_rules->country_mode = {{"AAA", "country"}};
    const GenerateResult second = generate_admin_units(next, units, {}, {}, options);
    EXPECT_FALSE(second.report.has_errors());
    EXPECT_EQ(second.retired.size(), 6u) << "the six AAA provinces of the first run";
    ASSERT_EQ(second.dataset.retired.size(), 6u);
    const RetiredProvince& r = second.dataset.retired.front();
    EXPECT_EQ(r.reason, RetireReason::Merge);
    ASSERT_EQ(r.successors.size(), 1u);
    const Province* successor = second.dataset.find(r.successors.front());
    ASSERT_NE(successor, nullptr);
    EXPECT_EQ(successor->predecessors.size(), 6u);
    Report integrity;
    check_integrity(second.dataset, integrity);
    EXPECT_EQ(integrity.count("id.reused"), 0u);
    EXPECT_EQ(integrity.count("lineage.not_linked"), 0u);
}

TEST(AdminUnits, ExplicitCountryModeWins) {
    auto units = sample_units();
    AdminRules rules;
    rules.country_mode = {{"AAA", "country"}};
    Report r;
    const auto groups = group_admin_units(units, std::vector<bool>(units.size(), false), rules, r);
    EXPECT_EQ(std::count_if(groups.begin(), groups.end(), [](const AdminGroup& g) { return g.country == "AAA"; }), 1);
}

// --- generation: ids, protection, exclusion ---------------------------------------------

TEST(AdminUnits, RegenerationKeepsIdsAndProtectsReviewedProvinces) {
    const auto units = sample_units();
    Dataset d;
    d.set.id = "w";
    d.set.generation_method = "admin_units";
    d.set.admin_rules = AdminRules{};
    GenerateOptions options;
    options.today = "2026-10-23";
    GenerateResult first = generate_admin_units(d, units, {}, {}, options);
    ASSERT_FALSE(first.report.has_errors());
    ASSERT_EQ(first.created.size(), first.dataset.provinces.size());
    for (const Province& p : first.dataset.provinces) {
        EXPECT_EQ(p.geometry_source, GeometrySource::ModernReference);
        EXPECT_EQ(p.generation_method, GenerationMethod::Automatic);
        EXPECT_EQ(p.boundary_status, sources::ReviewStatus::Draft);
        ASSERT_FALSE(p.source_refs.empty());
        EXPECT_EQ(p.source_refs.front().locator.rfind("units=", 0), 0u) << "the unit list is the stable key";
        EXPECT_EQ(p.source_refs.front().dataset_version, "5.1.2");
        EXPECT_NE(p.notes.find("not a 1444 border"), std::string::npos);
    }
    // A person edits one province; its id must survive a regeneration and its shape stay.
    Dataset edited = first.dataset;
    Province& manual = edited.provinces.front();
    manual.generation_method = GenerationMethod::Manual;
    const std::string manual_hash = manual.revision.geometry_hash;
    // Renaming the id-giving unit must not change any id.
    auto renamed = units;
    for (AdminUnit& u : renamed) u.name = "Renamed " + u.name;
    const GenerateResult second = generate_admin_units(edited, renamed, {}, {}, options);
    ASSERT_EQ(second.dataset.provinces.size(), first.dataset.provinces.size());
    for (std::size_t i = 0; i < first.dataset.provinces.size(); ++i) {
        EXPECT_EQ(second.dataset.provinces[i].id, first.dataset.provinces[i].id);
    }
    EXPECT_EQ(second.preserved.size(), 1u);
    EXPECT_EQ(second.dataset.find(manual.id)->revision.geometry_hash, manual_hash);
    EXPECT_EQ(second.created.size(), 0u);

    // Units used by another set are skipped; assignment mode reports unknown units.
    std::set<std::string> excluded{"BBB-1", "BBB-2"};
    const GenerateResult without_b = generate_admin_units(d, units, excluded, {}, options);
    for (const Province& p : without_b.dataset.provinces) EXPECT_EQ(p.source_refs.front().citation.find("BBB"), std::string::npos);
    Dataset assigned = d;
    assigned.set.admin_rules.reset();
    assigned.set.assign = {{"ovest", {"AAA-0", "AAA-1"}}, {"altro", {"ZZZ-9"}}};
    const GenerateResult a = generate_admin_units(assigned, units, {}, {}, options);
    EXPECT_EQ(a.report.count("generate.unknown_unit"), 1u);
    ASSERT_NE(a.dataset.find("ovest"), nullptr);
    EXPECT_NEAR(geo::area_km2(a.dataset.find("ovest")->geometry), units[0].area_km2 + units[1].area_km2, 1.0);
}

// --- geometry repairs ------------------------------------------------------------------

TEST(AdminUnits, PinchesSplitAndSpikesRemoved) {
    // A ring that passes twice through (2,2): a square with a square hole touching it.
    geo::Polygon pinched;
    pinched.outer = {{0, 0}, {4, 0}, {4, 4}, {2, 2}, {3, 1}, {1, 1}, {2, 2}, {0, 4}};
    const geo::MultiPolygon split = split_pinches({pinched});
    double area = 0;
    for (const geo::Polygon& p : split) area += geo::polygon_area_deg2(p);
    // 16 (square) - 4 (notch to the pinch at (2,2)) - 1 (the loop, now a hole).
    EXPECT_NEAR(area, 11.0, 1e-9) << "the loop becomes a hole, not extra land";
    Report r;
    Dataset d;
    d.set.id = "t";
    Province p;
    p.id = "p";
    p.name = "P";
    p.continent_id = "europe";
    p.geometry = split;
    p.raw_geometry = closed_rings(split);
    p.geometry_type = "MultiPolygon";
    d.provinces = {p};
    check_integrity(d, r);
    EXPECT_EQ(r.count("geometry.self_intersection"), 0u);

    geo::Polygon spike;
    spike.outer = {{0, 0}, {2, 0}, {2, 2}, {1, 2}, {1, 5}, {1.0000004, 2}, {0, 2}};
    const geo::MultiPolygon clean = snap_to_file_grid({spike});
    ASSERT_EQ(clean.size(), 1u);
    EXPECT_LT(clean[0].outer.size(), spike.outer.size()) << "the zero-width spike to (1,5) is removed";
    for (const geo::LonLat& v : clean[0].outer) EXPECT_LT(v.lat, 3.0);
}

TEST(AdminUnits, SlugsAreAsciiSnakeCase) {
    EXPECT_EQ(slug("Valle d'Aosta/Vallée d'Aoste"), "valle_d_aosta_vallee_d_aoste");
    EXPECT_EQ(slug("Île-de-France"), "ile_de_france");
    EXPECT_EQ(slug("Łódź"), "lodz");
}

// --- the real world data ------------------------------------------------------------------

TEST(WorldProvinces, RealSetsCoverEveryContinentWithValidIds) {
    Report load;
    std::vector<Dataset> sets;
    for (const auto& dir : dataset_dirs(test::source_dir() / "data/world/provinces")) {
        if (auto d = load_dataset(dir, load)) sets.push_back(std::move(*d));
    }
    resolve_extents(sets, load);
    EXPECT_FALSE(load.has_errors());
    ASSERT_GE(sets.size(), 2u);
    std::map<std::string, std::size_t> by_continent;
    std::set<std::string> ids;
    std::size_t total = 0;
    for (const Dataset& d : sets) {
        Report r;
        check_integrity(d, r);
        EXPECT_FALSE(r.has_errors()) << d.set.id;
        for (const Province& p : d.provinces) {
            ++total;
            ++by_continent[p.continent_id];
            EXPECT_TRUE(ids.insert(p.id).second) << "duplicate id " << p.id;
            EXPECT_NE(p.boundary_status, sources::ReviewStatus::Verified) << p.id << ": nothing is approved yet";
            EXPECT_NE(p.geometry_source, GeometrySource::HistoricalReconstruction) << p.id;
        }
    }
    EXPECT_GT(total, 2500u);
    for (const char* c : {"europe", "africa", "asia", "north_america", "south_america", "oceania"}) {
        EXPECT_GT(by_continent[c], 50u) << c;
    }
    Report across;
    check_across_sets(sets, across);
    EXPECT_FALSE(across.has_errors());
}

TEST(WorldProvinces, ProvincesAreSelectableOnEveryContinent) {
    const world::WorldMap* map = real_map();
    if (map == nullptr) GTEST_SKIP() << "run aeternum_import first";
    const game::MapQuery query(*map);
    const struct {
        const char* what;
        geo::LonLat at;
        const char* continent;
    } places[] = {
        {"Paris", {2.35, 48.86}, "europe"},     {"Rome", {12.50, 41.90}, "europe"},       {"Kinshasa", {15.30, -4.30}, "africa"},
        {"Beijing", {116.40, 39.90}, "asia"},   {"Delhi", {77.20, 28.60}, "asia"},       {"Washington", {-77.03, 38.90}, "north_america"},
        {"Mexico City", {-99.13, 19.43}, "north_america"}, {"Brasilia", {-47.90, -15.80}, "south_america"},
        {"Sydney", {151.20, -33.87}, "oceania"}, {"Reykjavik", {-21.90, 64.14}, "europe"}, {"Madagascar", {46.9, -18.9}, "africa"},
    };
    for (const auto& p : places) {
        const game::PickResult pick = query.pick(p.at);
        ASSERT_EQ(pick.kind, game::PickKind::Province) << p.what;
        ASSERT_TRUE(pick.province.has_value()) << p.what;
        EXPECT_EQ(map->provinces[*pick.province].continent, p.continent) << p.what;
    }
    // The open ocean is not a province.
    EXPECT_NE(query.pick({-30.0, 30.0}).kind, game::PickKind::Province);
}

TEST(WorldProvinces, LandAreaIsCoveredOnTheImportedMap) {
    const world::WorldMap* map = real_map();
    if (map == nullptr) GTEST_SKIP() << "run aeternum_import first";
    double provinces = 0, land = 0;
    for (const auto& f : map->layer(world::layer_id::kProvinces)->features) provinces += f.area_km2;
    for (const auto& f : map->layer(world::layer_id::kLand10m)->features) land += f.area_km2;
    EXPECT_NEAR(provinces / land, 1.0, 0.01) << "provinces cover the 1:10m land (minor islands overlap land_10m a little)";
    EXPECT_GT(map->labels.size(), 50u);
    EXPECT_NE(map->layer(world::layer_id::kRelief), nullptr);
    EXPECT_NE(map->layer(world::layer_id::kGraticule), nullptr);
}

// --- cartography ---------------------------------------------------------------------------

TEST(Cartography, NeighboursNeverShareAColourAndBordersFollowGroups) {
    const world::WorldMap* map = real_map();
    if (map == nullptr) GTEST_SKIP() << "run aeternum_import first";
    const game::ProvinceEdges edges = game::shared_province_edges(*map);
    std::size_t pairs = 0;
    for (const auto& n : edges.neighbours) pairs += n.size();
    EXPECT_GT(pairs / 2, 5000u) << "shared edges found between neighbouring provinces";
    const auto colors = game::atlas_colors(*map, edges);
    std::size_t clashes = 0;
    for (std::size_t f = 0; f < edges.neighbours.size(); ++f) {
        for (const std::uint32_t g : edges.neighbours[f]) clashes += colors[f] == colors[g] ? 1u : 0u;
    }
    EXPECT_EQ(clashes, 0u);
    const auto keys = game::group_keys(*map, nullptr, false);
    const auto borders = game::group_borders(edges, keys);
    EXPECT_GT(borders.size(), 1000u);
    EXPECT_EQ(borders.size() % 2, 0u);
    EXPECT_LT(borders.size(), edges.segments.size() * 2) << "only some shared edges separate two groups";
}

TEST(Cartography, LabelsDependOnZoomAndNeverOverlap) {
    const world::WorldMap* map = real_map();
    if (map == nullptr) GTEST_SKIP() << "run aeternum_import first";
    const auto world_view = game::label_candidates(*map, 4.4);
    EXPECT_TRUE(std::any_of(world_view.begin(), world_view.end(), [](const auto& c) { return c.kind == game::LabelKind::Continent; }));
    auto provinces = [](const std::vector<game::LabelCandidate>& list) {
        return std::count_if(list.begin(), list.end(), [](const auto& c) { return c.kind == game::LabelKind::Province; });
    };
    const auto close = game::label_candidates(*map, 120.0);
    EXPECT_LT(provinces(world_view), 60) << "at world zoom only the giant provinces (Antarctica, Greenland, Sakha) are named";
    EXPECT_GT(provinces(close), provinces(world_view) * 10);
    EXPECT_FALSE(std::any_of(close.begin(), close.end(), [](const auto& c) { return c.kind == game::LabelKind::Continent; }));
    EXPECT_TRUE(std::any_of(close.begin(), close.end(), [](const auto& c) { return c.kind == game::LabelKind::Province; }));
    EXPECT_TRUE(std::any_of(world_view.begin(), world_view.end(), [](const auto& c) { return c.text == "OCEANO ATLANTICO"; }));
    EXPECT_TRUE(std::any_of(map->labels.begin(), map->labels.end(), [](const auto& l) { return l.text == "Appennini"; }))
        << "documented correction of a Natural Earth name";

    const std::vector<game::ScreenBox> boxes{{0, 0, 10, 10}, {5, 5, 15, 15}, {20, 0, 30, 10}};
    const auto kept = game::place_labels(boxes, {1.0, 2.0, 0.5}, 0.0f);
    EXPECT_EQ(kept, (std::vector<std::size_t>{1, 2})) << "the higher priority wins an overlap";
    EXPECT_EQ(game::to_upper("Città d'Italia"), "CITTÀ D'ITALIA");
}


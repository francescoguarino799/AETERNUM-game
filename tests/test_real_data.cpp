// Integration tests on the real imported planet (data/geo/build/world.aegeo).
// They are skipped, with an explanation, when the data has not been fetched
// and imported; CI fetches and imports before running them.

#include <gtest/gtest.h>

#include <optional>
#include <set>

#include "game/map_query.hpp"
#include "geo/clip.hpp"
#include "geo/geometry.hpp"
#include "importer/pipeline.hpp"
#include "map/picking.hpp"
#include "test_support.hpp"
#include "world/campaign.hpp"
#include "world/world_map_io.hpp"

using namespace aeternum;

namespace {

const world::WorldMap* planet() {
    static std::optional<world::WorldMap> map;
    static bool tried = false;
    if (!tried) {
        tried = true;
        std::string error;
        map = world::read_world_map(test::source_dir() / "data/geo/build/world.aegeo", error);
    }
    return map ? &*map : nullptr;
}

#define REQUIRE_PLANET()                                                                                   \
    const world::WorldMap* world_map = planet();                                                           \
    if (world_map == nullptr) {                                                                            \
        GTEST_SKIP() << "real data not imported: run scripts/fetch_natural_earth and aeternum_import first"; \
    }

}  // namespace

TEST(RealData, CacheIsCurrentForTheCheckedInSources) {
    REQUIRE_PLANET();
    const importer::Paths paths{test::source_dir()};
    EXPECT_EQ(world_map->fingerprint, importer::compute_fingerprint(paths))
        << "data/geo/build/world.aegeo is stale: re-run aeternum_import";
    EXPECT_EQ(world_map->source_summary, "Natural Earth 5.1.2");
}

TEST(RealData, AllLayersArePresentAndSeparate) {
    REQUIRE_PLANET();
    for (const auto id : {world::layer_id::kLand110m, world::layer_id::kLand50m, world::layer_id::kLand10m,
                          world::layer_id::kLakes50m, world::layer_id::kLakes10m, world::layer_id::kRivers50m,
                          world::layer_id::kRivers10m, world::layer_id::kMarine, world::layer_id::kModernBorders,
                          world::layer_id::kModernCountries, world::layer_id::kProvinces}) {
        const geo::MapLayer* layer = world_map->layer(id);
        ASSERT_NE(layer, nullptr) << id;
        EXPECT_FALSE(layer->features.empty()) << id;
    }
}

TEST(RealData, LandAreaMatchesTheEarth) {
    REQUIRE_PLANET();
    // Earth's land area is ~148.9 million km2 including inland water; Natural
    // Earth land excludes the Caspian (~0.37M). Allow 3% for the spherical model.
    for (const auto id : {world::layer_id::kLand110m, world::layer_id::kLand50m, world::layer_id::kLand10m}) {
        double total = 0;
        for (const auto& f : world_map->layer(id)->features) total += f.area_km2;
        EXPECT_NEAR(total / 1e6, 148.5, 148.5 * 0.03) << id;
    }
}

TEST(RealData, KnownPlacesAreLandAndKnownSeasAreWater) {
    REQUIRE_PLANET();
    const map::FeatureIndex land(*world_map->layer(world::layer_id::kLand10m), 1.0);
    struct Place {
        const char* name;
        geo::LonLat at;
        bool is_land;
    };
    const Place places[] = {
        {"Tokyo", {139.69, 35.69}, true},        {"Manila", {120.98, 14.60}, true},
        {"Jakarta", {106.85, -6.21}, true},      {"Honolulu", {-157.86, 21.31}, true},
        {"Reykjavik", {-21.94, 64.15}, true},    {"Havana", {-82.37, 23.11}, true},
        {"Viti Levu (Fiji)", {178.0, -17.8}, true}, {"Chukotka west of 180", {-175.0, 66.0}, true},
        {"Chukotka east of 180", {175.0, 66.0}, true}, {"Greenland ice", {-40.0, 72.0}, true},
        {"Antarctic plateau", {0.0, -85.0}, true}, {"Near the South Pole", {45.0, -89.9}, true},
        {"Cape Town", {18.42, -33.92}, true},    {"Lima", {-77.04, -12.05}, true},
        {"Central Pacific", {-150.0, 0.0}, false}, {"Ionian Sea", {18.0, 36.0}, false},
        {"North Atlantic", {-40.0, 40.0}, false}, {"Arctic Ocean", {0.0, 88.0}, false},
        {"Tasman Sea", {160.0, -40.0}, false},
    };
    for (const Place& p : places) {
        EXPECT_EQ(land.pick(p.at).has_value(), p.is_land) << p.name;
    }
}

TEST(RealData, LakesSeasAndContinentsAreQueryable) {
    REQUIRE_PLANET();
    const game::MapQuery query(*world_map);
    EXPECT_EQ(query.pick({33.0, -1.0}).kind, game::PickKind::Lake) << "Lake Victoria";
    EXPECT_EQ(query.pick({10.65, 45.6}).kind, game::PickKind::Lake) << "Lake Garda";
    // Open Mediterranean: a sea zone of the navigation network (Phase 2.4).
    const auto med = query.pick({18.0, 35.0});
    ASSERT_EQ(med.kind, game::PickKind::SeaZone);
    ASSERT_TRUE(med.sea_zone.has_value());
    EXPECT_EQ(world_map->sea_zones[*med.sea_zone].basin, "Mediterraneo e Mar Nero");
    const auto country = query.modern_country({2.35, 48.86});
    ASSERT_TRUE(country.has_value());
    EXPECT_EQ(world_map->layer(world::layer_id::kModernCountries)->features[*country].category, "Europe");
}

TEST(RealData, ManySmallIslandsSurvive) {
    REQUIRE_PLANET();
    std::size_t minor = 0;
    for (const auto& f : world_map->layer(world::layer_id::kLand10m)->features) minor += f.category == "Minor island";
    EXPECT_GT(minor, 2000u) << "ne_10m_minor_islands polygons";
    EXPECT_GT(world_map->layer(world::layer_id::kLand10m)->features.size(), 9000u);
}

TEST(RealData, NothingCrossesTheAntimeridian) {
    REQUIRE_PLANET();
    for (const auto& layer : world_map->layers) {
        for (const auto& ring : layer.rings) {
            for (std::uint32_t i = 1; i < ring.count; ++i) {
                const geo::LonLat a = layer.vertex(ring.first + i - 1);
                const geo::LonLat b = layer.vertex(ring.first + i);
                // An edge along a pole (lat +/-90) may legitimately span 360
                // degrees: it is the bottom of the Antarctic cap, not a wrap.
                if (std::abs(a.lat) == 90.0 && a.lat == b.lat) continue;
                ASSERT_LE(std::abs(b.lon - a.lon), 180.0) << layer.id << " has an edge jumping across the planet";
            }
        }
    }
}

TEST(RealData, PilotProvincesAreConsistent) {
    REQUIRE_PLANET();
    const geo::MapLayer* layer = world_map->layer(world::layer_id::kProvinces);
    ASSERT_EQ(layer->features.size(), world_map->provinces.size());
    const map::FeatureIndex index(*layer, 0.5);
    std::set<std::string> ids;
    double pilot_total = 0;
    std::size_t pilot = 0;
    for (std::uint32_t i = 0; i < world_map->provinces.size(); ++i) {
        const world::ProvinceRecord& p = world_map->provinces[i];
        EXPECT_TRUE(ids.insert(p.id).second) << "duplicate " << p.id;
        EXPECT_EQ(layer->features[p.feature].key, p.id);
        EXPECT_GT(p.area_km2, 0.0) << p.id;
        EXPECT_EQ(index.pick(p.label_point), p.feature) << p.id << " label point is inside its own shape";
        for (const std::uint32_t n : p.neighbors) {
            const auto& other = world_map->provinces[n].neighbors;
            EXPECT_NE(std::find(other.begin(), other.end(), i), other.end()) << "adjacency is symmetric";
        }
        if (p.set_id != "italia_pilota") continue;
        ++pilot;
        EXPECT_GT(p.area_km2, 100.0) << p.id;
        EXPECT_EQ(p.continent, "europe") << p.id;
        pilot_total += p.area_km2;
    }
    EXPECT_EQ(pilot, 46u);
    // Italy (~301,000 km2) plus Corsica, Savoie, Haute-Savoie and Alpes-Maritimes.
    EXPECT_GT(pilot_total, 315'000.0);
    EXPECT_LT(pilot_total, 335'000.0);
}

TEST(RealData, KnownPilotAdjacencies) {
    REQUIRE_PLANET();
    auto index_of = [&](const char* id) {
        for (std::uint32_t i = 0; i < world_map->provinces.size(); ++i) {
            if (world_map->provinces[i].id == id) return static_cast<int>(i);
        }
        return -1;
    };
    auto adjacent = [&](const char* a, const char* b) {
        const auto& n = world_map->provinces[static_cast<std::size_t>(index_of(a))].neighbors;
        return std::find(n.begin(), n.end(), static_cast<std::uint32_t>(index_of(b))) != n.end();
    };
    EXPECT_TRUE(adjacent("venezia", "padova"));
    EXPECT_TRUE(adjacent("milano", "como"));
    EXPECT_TRUE(adjacent("napoli", "terra_di_lavoro"));
    EXPECT_TRUE(adjacent("val_di_mazara", "val_demone"));
    EXPECT_FALSE(adjacent("val_demone", "calabria_ultra")) << "Strait of Messina is sea";
    EXPECT_FALSE(adjacent("corsica", "logudoro")) << "Strait of Bonifacio is sea";
    EXPECT_FALSE(adjacent("milano", "napoli"));
}

TEST(RealData, PilotProvincesDoNotOverlap) {
    REQUIRE_PLANET();
    // Rebuild geometry from the layer rings and check pairwise intersections.
    const geo::MapLayer* layer = world_map->layer(world::layer_id::kProvinces);
    std::vector<geo::MultiPolygon> shapes;
    for (const auto& f : layer->features) {
        geo::MultiPolygon shape;
        for (std::uint32_t r = f.ring_first; r < f.ring_first + f.ring_count; ++r) {
            const auto& ring = layer->rings[r];
            geo::Ring points;
            for (std::uint32_t v = ring.first; v < ring.first + ring.count; ++v) points.push_back(layer->vertex(v));
            if (!ring.hole) shape.push_back({points, {}});
            else shape.back().holes.push_back(points);
        }
        shapes.push_back(std::move(shape));
    }
    for (std::size_t a = 0; a < shapes.size(); ++a) {
        for (std::size_t b = a + 1; b < shapes.size(); ++b) {
            if (!geo::bounds_of(shapes[a]).intersects(geo::bounds_of(shapes[b]))) continue;
            EXPECT_LT(geo::area_km2(geo::clip_intersection(shapes[a], shapes[b])), 0.5)
                << layer->features[a].key << " / " << layer->features[b].key;
        }
    }
}

TEST(RealData, DemoCampaignValidatesAgainstTheRealMap) {
    REQUIRE_PLANET();
    geo::IssueLog log;
    const auto campaign = world::load_campaign(test::source_dir() / "data/campaigns/demo_1444/campaign.json", log);
    ASSERT_TRUE(campaign.has_value());
    world::validate_campaign(*campaign, *world_map, log);
    EXPECT_EQ(log.error_count(), 0u);
}

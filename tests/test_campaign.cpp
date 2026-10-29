#include <gtest/gtest.h>

#include "geo/layer_builder.hpp"
#include "test_support.hpp"
#include "world/campaign.hpp"
#include "provinces/io.hpp"

using namespace aeternum;

namespace {

world::WorldMap two_provinces() {
    world::WorldMap map;
    geo::IssueLog log;
    geo::LayerBuilder builder("provinces", geo::LayerKind::Fill);
    builder.add_polygons("alpha", "Alpha", "set", {test::square(0, 0, 1)}, log);
    builder.add_polygons("beta", "Beta", "set", {test::square(1, 0, 1)}, log);
    map.layers.push_back(builder.finish());
    for (std::uint32_t i = 0; i < 2; ++i) {
        world::ProvinceRecord p;
        p.id = i == 0 ? "alpha" : "beta";
        p.name = i == 0 ? "Alpha" : "Beta";
        p.feature = i;
        map.provinces.push_back(p);
    }
    return map;
}

constexpr const char* kValid = R"({
    "id": "test_1444", "name": "Test", "status": "demo", "start_date": "1444-01-01",
    "nations": [ {"tag": "AAA", "name": "Alpha State", "color": "#4a7282", "government": "republic"} ],
    "provinces": {
        "alpha": {"owner": "AAA", "culture": "veneta", "religion": "cattolica", "base_tax": 3},
        "beta": {"population": null}
    }})";

}  // namespace

TEST(Campaign, ParsesNationsAndOptionalProvinceData) {
    geo::IssueLog log;
    const auto campaign = world::parse_campaign(kValid, "test", log);
    ASSERT_TRUE(campaign.has_value());
    ASSERT_EQ(campaign->nations.size(), 1u);
    EXPECT_EQ(campaign->nations[0].color, (std::array<std::uint8_t, 3>{0x4a, 0x72, 0x82}));
    const world::ProvinceState* alpha = campaign->state("alpha");
    ASSERT_NE(alpha, nullptr);
    EXPECT_EQ(alpha->owner, "AAA");
    EXPECT_EQ(alpha->base_tax, 3);
    EXPECT_FALSE(alpha->population.has_value()) << "unknown stays unknown";
    EXPECT_TRUE(campaign->state("beta")->owner.empty());
    world::validate_campaign(*campaign, two_provinces(), log);
    EXPECT_EQ(log.error_count(), 0u);
}

TEST(Campaign, ValidationCatchesBrokenReferences) {
    geo::IssueLog log;
    const auto campaign = world::parse_campaign(R"({
        "id": "test_1444", "name": "Test", "status": "demo", "start_date": "1444-01-01",
        "nations": [ {"tag": "AAA", "name": "A", "color": "#000000"}, {"tag": "AAA", "name": "B", "color": "#ffffff"},
                     {"tag": "bad", "name": "C", "color": "#123456"} ],
        "provinces": {
            "alpha": {"owner": "ZZZ"},
            "atlantis": {"owner": "AAA"},
            "beta": {"base_tax": 500, "population": -1}
        }})",
                                                 "test", log);
    ASSERT_TRUE(campaign.has_value());
    world::validate_campaign(*campaign, two_provinces(), log);
    EXPECT_EQ(log.count("campaign.duplicate_tag"), 1u);
    EXPECT_EQ(log.count("campaign.bad_tag"), 1u);
    EXPECT_EQ(log.count("campaign.unknown_owner"), 1u);
    EXPECT_EQ(log.count("campaign.unknown_province"), 1u);
    EXPECT_EQ(log.count("campaign.development_range"), 1u);
    EXPECT_EQ(log.count("campaign.population_range"), 1u);
}

TEST(Campaign, BadColorsAndTypesAreReported) {
    geo::IssueLog log;
    const auto campaign = world::parse_campaign(R"({
        "id": "test_1444", "name": "Test", "status": "demo", "start_date": "1444-01-01",
        "nations": [ {"tag": "AAA", "name": "A", "color": "blue"} ],
        "provinces": { "alpha": {"base_tax": "three"} }})",
                                                 "test", log);
    ASSERT_TRUE(campaign.has_value());
    EXPECT_EQ(log.count("campaign.nation"), 1u);
    EXPECT_EQ(log.count("campaign.province"), 1u);
}

TEST(Campaign, StructuralErrorsStopLoading) {
    geo::IssueLog log;
    EXPECT_FALSE(world::parse_campaign(R"({"id": "x"})", "test", log).has_value());
    EXPECT_FALSE(world::parse_campaign("not json", "test", log).has_value());
    EXPECT_EQ(log.count("campaign.structure"), 1u);
    EXPECT_EQ(log.count("campaign.syntax"), 1u);
}

TEST(Campaign, DemoCampaignMatchesTheRealProvinceSet) {
    geo::IssueLog log;
    const auto campaign = world::load_campaign(test::source_dir() / "data/campaigns/demo_1444/campaign.json", log);
    ASSERT_TRUE(campaign.has_value());
    EXPECT_EQ(log.error_count(), 0u);
    EXPECT_EQ(campaign->status, "demo");
    EXPECT_EQ(campaign->nations.size(), 13u);
    EXPECT_EQ(campaign->provinces.size(), 46u);
    provinces::Report report;
    const auto set = provinces::load_dataset(test::source_dir() / "data/world/provinces/italia_pilota", report);
    ASSERT_TRUE(set.has_value());
    ASSERT_EQ(set->provinces.size(), 46u);
    for (const auto& p : set->provinces) EXPECT_NE(campaign->state(p.id), nullptr) << p.id << " has campaign data";
}

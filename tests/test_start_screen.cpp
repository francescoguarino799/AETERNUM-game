// Start screen (docs/start-screen.md): the catalogue of every nation of the
// scenario, search, filters, the conditions to start, recommended nations and
// the random choice, on the real 1444 campaign.

#include <gtest/gtest.h>

#include <algorithm>
#include <set>

#include "game/emblems.hpp"
#include "game/start_screen.hpp"
#include "heraldry/heraldry.hpp"
#include "test_support.hpp"
#include "world/campaign.hpp"

using namespace aeternum;

namespace {

world::Campaign campaign(const char* id = "world_1444") {
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns" / id / "campaign.json", log);
    EXPECT_TRUE(c.has_value());
    return c ? *c : world::Campaign{};
}

heraldry::Registry registry() {
    geo::IssueLog log;
    auto r = heraldry::load_registry(test::source_dir() / "data/heraldry/heraldry.json", log);
    EXPECT_TRUE(r.has_value());
    return r ? *r : heraldry::Registry{};
}

std::vector<std::string> tags(const game::NationCatalog& cat, const std::vector<std::size_t>& idx) {
    std::vector<std::string> out;
    for (const std::size_t i : idx) out.push_back(cat.entries()[i].tag);
    return out;
}

}  // namespace

TEST(StartScreen, TheCatalogueHasEveryNationOfTheScenarioIncompleteOnesToo) {
    const world::Campaign c = campaign();
    const game::NationCatalog cat = game::NationCatalog::build(c);
    ASSERT_EQ(cat.entries().size(), c.nations.size()) << "every nation, none hidden";
    std::set<std::string> listed;
    for (const auto& e : cat.entries()) listed.insert(e.tag);
    for (const world::Nation& n : c.nations) EXPECT_TRUE(listed.contains(n.tag)) << n.tag;
    // Alphabetical (accents ignored).
    for (std::size_t i = 1; i < cat.entries().size(); ++i)
        EXPECT_LE(game::fold_for_search(cat.entries()[i - 1].name), game::fold_for_search(cat.entries()[i].name));
    // The counts of the data, measured, not assumed: 300 nations, 41 without provinces.
    std::size_t without = 0;
    for (const auto& e : cat.entries()) without += e.provinces == 0 ? 1 : 0;
    EXPECT_EQ(cat.entries().size(), 300u);
    EXPECT_EQ(without, 41u);
    EXPECT_EQ(cat.playable_count(), 259u);
}

TEST(StartScreen, ANationWithoutTerritoryIsListedButCannotStart) {
    const world::Campaign c = campaign();
    const game::NationCatalog cat = game::NationCatalog::build(c);
    const game::NationEntry* blocked = nullptr;
    for (const auto& e : cat.entries())
        if (e.provinces == 0) {
            blocked = &e;
            break;
        }
    ASSERT_NE(blocked, nullptr);
    EXPECT_FALSE(blocked->playable);
    EXPECT_NE(blocked->blocked_reason.find("nessuna provincia"), std::string::npos);
    const world::Nation* n = c.nation(blocked->tag);
    ASSERT_NE(n, nullptr);
    EXPECT_FALSE(game::can_start_with(c, *n).ok);
    EXPECT_TRUE(game::can_start_with(c, *c.nation("VEN")).ok);
    // Missing data stay missing: never filled in.
    for (const auto& e : cat.entries()) {
        const world::Nation* m = c.nation(e.tag);
        EXPECT_EQ(e.capital, m->capital_name) << e.tag;
    }
}

TEST(StartScreen, SearchByNameTagAndCapitalIgnoresCaseAndAccents) {
    const world::Campaign c = campaign();
    const game::NationCatalog cat = game::NationCatalog::build(c);
    game::StartFilter f;
    f.query = "venezia";
    auto found = tags(cat, cat.filter(f));
    EXPECT_NE(std::find(found.begin(), found.end(), "VEN"), found.end());
    f.query = "REPUBBLICA di VENEZIA";
    EXPECT_EQ(tags(cat, cat.filter(f)), std::vector<std::string>{"VEN"});
    f.query = "ven";  // the tag
    found = tags(cat, cat.filter(f));
    EXPECT_NE(std::find(found.begin(), found.end(), "VEN"), found.end());
    f.query = "valladolid";  // the capital
    EXPECT_EQ(tags(cat, cat.filter(f)), std::vector<std::string>{"CAS"});
    f.query = "zzzz nessuno";
    EXPECT_TRUE(cat.filter(f).empty()) << "no result: an empty list, the screen says so";
    f.query.clear();
    EXPECT_EQ(cat.filter(f).size(), 300u);
    EXPECT_EQ(game::fold_for_search("Città Łódź Ærø ßÉ"), "citta lodz aero sse");
}

TEST(StartScreen, FiltersUseOnlyValuesOfTheData) {
    const world::Campaign c = campaign();
    const game::NationCatalog cat = game::NationCatalog::build(c);
    const auto regions = cat.regions();
    EXPECT_EQ(regions.size(), 7u) << "the census macro-regions of the dataset";
    game::StartFilter f;
    f.region = "europe";
    const auto europe = cat.filter(f);
    EXPECT_EQ(europe.size(), 142u);
    for (const std::size_t i : europe) EXPECT_EQ(cat.entries()[i].region, "europe");
    f = {};
    f.type = "republic";
    for (const std::size_t i : cat.filter(f)) EXPECT_EQ(cat.entries()[i].type, "republic");
    f = {};
    f.territory = game::StartFilter::Territory::WithoutTerritory;
    EXPECT_EQ(cat.filter(f).size(), 41u);
    f = {};
    f.playable_only = true;
    EXPECT_EQ(cat.filter(f).size(), cat.playable_count());
    f.region = "europe";
    f.query = "ducato";
    for (const std::size_t i : cat.filter(f)) {
        EXPECT_TRUE(cat.entries()[i].playable);
        EXPECT_NE(cat.entries()[i].search_key.find("ducato"), std::string::npos);
    }
}

TEST(StartScreen, RecommendedNationsFollowTheStatedCriterion) {
    const world::Campaign c = campaign();
    const game::NationCatalog cat = game::NationCatalog::build(c);
    const heraldry::Registry reg = registry();
    geo::IssueLog log;
    const auto rules = game::load_start_screen_rules(test::source_dir() / "data/rules/start_screen.json", log);
    ASSERT_TRUE(rules.has_value());
    const auto rec = game::recommended_nations(cat, &reg, *rules);
    ASSERT_FALSE(rec.empty());
    EXPECT_LE(rec.size(), rules->recommended_count);
    std::size_t last = SIZE_MAX;
    for (const std::string& tag : rec) {
        const game::NationEntry* e = cat.find(tag);
        ASSERT_NE(e, nullptr);
        EXPECT_TRUE(e->playable);
        EXPECT_GE(e->provinces, rules->min_provinces);
        EXPECT_LE(e->provinces, last) << "the largest first";
        last = e->provinces;
        const game::CardSymbol sym = game::card_symbol(&reg, e->entity);
        EXPECT_TRUE(sym.present) << tag << ": no placeholder put forward";
        EXPECT_EQ(sym.historical, heraldry::HistoricalStatus::DocumentedReconstruction) << tag;
    }
    EXPECT_TRUE(game::recommended_nations(cat, nullptr, *rules).empty()) << "without symbols, nothing is recommended";
}

TEST(StartScreen, RandomNationIsPlayableAndReproducible) {
    const world::Campaign c = campaign();
    const game::NationCatalog cat = game::NationCatalog::build(c);
    std::set<std::string> seen;
    for (std::uint64_t seed = 0; seed < 200; ++seed) {
        const std::string tag = game::random_nation(cat, seed);
        ASSERT_FALSE(tag.empty());
        EXPECT_TRUE(cat.find(tag)->playable) << tag;
        EXPECT_EQ(game::random_nation(cat, seed), tag) << "same seed, same nation";
        seen.insert(tag);
    }
    EXPECT_GT(seen.size(), 50u) << "spread over the playable nations";
    EXPECT_TRUE(game::random_nation(game::NationCatalog::build(world::Campaign{}), 1).empty());
}

TEST(StartScreen, OtherScenariosWorkTheSameWay) {
    const world::Campaign demo = campaign("demo_1444");
    const game::NationCatalog cat = game::NationCatalog::build(demo);
    EXPECT_EQ(cat.entries().size(), demo.nations.size());
    EXPECT_GT(cat.playable_count(), 0u);
}

TEST(StartScreen, IncompleteNationsReportListsWithoutCorrecting) {
    const world::Campaign c = campaign();
    const game::NationCatalog cat = game::NationCatalog::build(c);
    const heraldry::Registry reg = registry();
    const std::string md = game::incomplete_nations_report(c, cat, &reg);
    EXPECT_NE(md.find("| Senza territorio (non avviabili) | 41 |"), std::string::npos);
    EXPECT_NE(md.find("| Avviabili (hanno province) | 259 |"), std::string::npos);
}

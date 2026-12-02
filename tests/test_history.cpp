// Historical dataset (src/history, docs/history.md): the twenty checks the
// project requires for the 1444 population of the world, on small synthetic
// datasets, followed by integration tests on the real data/history/1444.

#include <gtest/gtest.h>

#include <algorithm>
#include <fstream>
#include <iterator>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <set>

#include "game/map_query.hpp"
#include "game/politics.hpp"
#include "game/state_card.hpp"
#include "history/history.hpp"
#include "sources/parse.hpp"
#include "sources/validator.hpp"
#include "test_support.hpp"
#include "world/campaign.hpp"

using namespace aeternum;
using nlohmann::json;

namespace {

// --- a small world: two macroregions, four provinces, four entities ----------

constexpr const char* kEntities = R"({"start_date": "1444-01-01", "entities": [
  {"id": "alfa", "tag": "ALF", "name": "Regno di Alfa", "entity_type": "kingdom", "macroregion": "m1", "subregion": "s1",
   "start_date": "1300", "capital": {"province_id": "p_a1", "name": "Alfopoli"}, "ruler_id": "r_alfa",
   "culture_ids": ["c1"], "religion_ids": ["rel1"], "language_ids": ["l1"], "confidence": "high",
   "sources": [{"source": "wikipedia_en", "citation": "Alfa"}]},
  {"id": "beta", "tag": "BET", "name": "Ducato di Beta", "entity_type": "duchy", "macroregion": "m1", "subregion": "s1",
   "start_date": "1200", "overlord_id": "alfa", "status": "disputed", "sources": [{"source": "wikipedia_en", "citation": "Beta"}]},
  {"id": "gamma", "tag": "GAM", "name": "Lega di Gamma", "entity_type": "league", "macroregion": "m2", "subregion": "s2",
   "start_date": "1444-03-02", "sources": [{"source": "wikipedia_en", "citation": "Gamma"}]},
  {"id": "delta", "tag": "DEL", "name": "Regno di Delta", "entity_type": "kingdom", "macroregion": "m2", "subregion": "s2",
   "start_date": "1100", "end_date": "1441", "sources": [{"source": "wikipedia_en", "citation": "Delta"}]}
]})";

constexpr const char* kRulers = R"({"start_date": "1444-01-01", "rulers": [
  {"id": "r_alfa", "name": "Alfonso", "entity_id": "alfa", "title": "re", "reign_start": "1430", "reign_end": "1450",
   "sources": [{"source": "wikipedia_en", "citation": "Alfonso"}]}
]})";

constexpr const char* kRelations = R"({"start_date": "1444-01-01", "relations": [
  {"id": "vassal.beta.alfa", "type": "vassal", "a": "beta", "b": "alfa", "since": "1400", "sources": [{"source": "wikipedia_en", "citation": "Beta"}]},
  {"id": "war.alfa.delta", "type": "war", "a": "alfa", "b": "delta", "since": "1430", "sources": [{"source": "wikipedia_en", "citation": "Delta"}]}
]})";

constexpr const char* kTerritory = R"({"start_date": "1444-01-01", "rules": [
  {"id": "t.alfa.region.aaa", "match": {"region": "aaa"}, "owner": "alfa", "owner_status": "attributed", "confidence": "high",
   "basis": "test", "sources": [{"source": "wikipedia_en", "citation": "Alfa"}]},
  {"id": "t.alfa.p_a2", "provinces": ["p_a2"], "owner": "alfa", "owner_status": "uncertain", "controller": "beta",
   "claims": ["beta", "alfa"], "confidence": "low", "sources": [{"source": "wikipedia_en", "citation": "Beta"}]},
  {"id": "t.beta.region.bbb", "match": {"region": "bbb"}, "owner": "beta", "owner_status": "attributed", "local_authority": "alfa",
   "confidence": "medium", "sources": [{"source": "wikipedia_en", "citation": "Beta"}]},
  {"id": "t.none.region.ccc", "match": {"region": "ccc"}, "owner_status": "no_polity_identified", "peoples": ["pop1"],
   "gap": "gap1", "sources": [{"source": "wikipedia_en", "citation": "Popolo"}]}
]})";

constexpr const char* kPeoples = R"({"start_date": "1444-01-01", "peoples": [
  {"id": "pop1", "name": "Popolo Uno", "macroregion": "m2", "subregion": "s2", "sources": [{"source": "wikipedia_en", "citation": "Popolo"}]}
]})";

constexpr const char* kCultures = R"({"cultures": [{"id": "c1", "name": "Cultura Uno"}]})";
constexpr const char* kReligions = R"({"religions": [{"id": "rel1", "name": "Religione Uno"}]})";
constexpr const char* kLanguages = R"({"languages": [{"id": "l1", "name": "Lingua Uno"}]})";
constexpr const char* kRegions = R"({"macroregions": [
  {"id": "m1", "name": "Macro Uno", "subregions": [{"id": "s1", "name": "Sub Uno", "countries": ["aaa", "bbb"], "inventory": "examined"}]},
  {"id": "m2", "name": "Macro Due", "subregions": [{"id": "s2", "name": "Sub Due", "countries": ["ccc"], "inventory": "partial"}]}
]})";
constexpr const char* kGaps = R"({"gaps": [{"id": "gap1", "macroregion": "m2", "subregion": "s2", "description": "Chi governa ccc?", "status": "open"}]})";
constexpr const char* kCitations = R"({"checked_at": "2026-10-26T10:00:00Z", "articles": {
  "Alfa": {"resolved_title": "Alfa", "pageid": 1, "lastrevid": 11, "url": "https://en.wikipedia.org/?curid=1"},
  "Beta": {"resolved_title": "Beta", "pageid": 2, "lastrevid": 12, "url": "https://en.wikipedia.org/?curid=2"},
  "Gamma": {"resolved_title": "Gamma", "pageid": 3, "lastrevid": 13, "url": "https://en.wikipedia.org/?curid=3"},
  "Delta": {"resolved_title": "Delta", "pageid": 4, "lastrevid": 14, "url": "https://en.wikipedia.org/?curid=4"},
  "Alfonso": {"resolved_title": "Alfonso", "pageid": 5, "lastrevid": 15, "url": "https://en.wikipedia.org/?curid=5"},
  "Popolo": {"resolved_title": "Popolo", "pageid": 6, "lastrevid": 16, "url": "https://en.wikipedia.org/?curid=6"}
}})";

history::Dataset parse_all(geo::IssueLog& log, const char* territory = kTerritory, const char* entities = kEntities,
                           const char* relations = kRelations) {
    history::Dataset ds;
    history::parse_into(ds, "entities", entities, "entities", log);
    history::parse_into(ds, "rulers", kRulers, "rulers", log);
    history::parse_into(ds, "relations", relations, "relations", log);
    history::parse_into(ds, "territory", territory, "territory", log);
    history::parse_into(ds, "peoples", kPeoples, "peoples", log);
    history::parse_into(ds, "cultures", kCultures, "cultures", log);
    history::parse_into(ds, "religions", kReligions, "religions", log);
    history::parse_into(ds, "languages", kLanguages, "languages", log);
    history::parse_into(ds, "regions", kRegions, "regions", log);
    history::parse_into(ds, "gaps", kGaps, "gaps", log);
    history::parse_into(ds, "citations", kCitations, "citations", log);
    return ds;
}

history::Dataset sample() {
    geo::IssueLog log;
    history::Dataset ds = parse_all(log);
    EXPECT_EQ(log.error_count(), 0u);
    return ds;
}

std::vector<history::ProvinceInfo> provinces() {
    return {{"p_a1", "A uno", "aaa", "test"}, {"p_a2", "A due", "aaa", "test"}, {"p_b1", "B uno", "bbb", "test"},
            {"p_c1", "C uno", "ccc", "test"}};
}

geo::IssueLog validate(const history::Dataset& ds, const sources::Registry* registry = nullptr) {
    geo::IssueLog log;
    history::ValidationOptions options;
    options.registry = registry;
    history::validate_dataset(ds, provinces(), options, log);
    return log;
}

bool has_code(const geo::IssueLog& log, std::string_view code) {
    return std::any_of(log.items().begin(), log.items().end(), [&](const geo::Issue& i) { return i.code == code; });
}

const history::Attribution& attribution(const std::vector<history::Attribution>& all, std::string_view id) {
    return *std::find_if(all.begin(), all.end(), [&](const history::Attribution& a) { return a.province_id == id; });
}

std::string replace(std::string text, const std::string& from, const std::string& to) {
    const auto at = text.find(from);
    EXPECT_NE(at, std::string::npos) << from;
    if (at != std::string::npos) text.replace(at, from.size(), to);
    return text;
}

sources::Registry registry_with_wikipedia() {
    sources::Registry r;
    sources::Source s;
    s.id = "wikipedia_en";
    s.title = "Wikipedia";
    s.license.status = sources::LicenseStatus::VerifiedCompatible;
    s.usage = sources::Usage::InUse;
    r.sources.push_back(s);
    return r;
}

}  // namespace

// 1. ID uniqueness ------------------------------------------------------------
TEST(History, T01_IdsAndTagsAreUnique) {
    EXPECT_FALSE(validate(sample()).has_errors());
    history::Dataset ds = sample();
    ds.entities.push_back(ds.entities.front());
    const auto log = validate(ds);
    EXPECT_TRUE(has_code(log, "history.duplicate_id"));
    EXPECT_TRUE(has_code(log, "history.duplicate_tag"));
    history::Dataset bad = sample();
    bad.entities[0].id = "Alfa Regno";
    EXPECT_TRUE(has_code(validate(bad), "history.bad_id"));
}

// 2. references to entities that do not exist ----------------------------------
TEST(History, T02_ReferencesToMissingEntitiesAreErrors) {
    history::Dataset ds = sample();
    ds.entities[1].overlord_id = "omega";
    ds.rules[2].local_authority = "omega";
    ds.rulers[0].entity_id = "omega";
    const auto log = validate(ds);
    EXPECT_GE(std::count_if(log.items().begin(), log.items().end(),
                            [](const geo::Issue& i) { return i.code == "history.unknown_entity"; }),
              3);
}

// 3. dates ---------------------------------------------------------------------
TEST(History, T03_DatesAreValidated) {
    EXPECT_TRUE(history::parse_partial_date("1444").has_value());
    EXPECT_TRUE(history::parse_partial_date("1443-11").has_value());
    EXPECT_TRUE(history::parse_partial_date("1444-03-02").has_value());
    for (const char* bad : {"", "1444-13", "1444-02-", "14x4", "1444-1-1-1", "-1444", "1444-00-05"}) {
        EXPECT_FALSE(history::parse_partial_date(bad).has_value()) << bad;
    }
    history::Dataset ds = sample();
    ds.entities[0].start_date = "milletrecento";
    EXPECT_TRUE(has_code(validate(ds), "history.bad_date"));
    history::Dataset reversed = sample();
    reversed.entities[0].end_date = "1200";
    EXPECT_TRUE(has_code(validate(reversed), "history.bad_period"));
}

// 4. start date and existence ----------------------------------------------------
TEST(History, T04_ExistenceOnTheStartDate) {
    EXPECT_TRUE(history::active_on("1443-11", "", "1444-01-01"));
    EXPECT_TRUE(history::active_on("1444-01-01", "", "1444-01-01"));
    EXPECT_TRUE(history::active_on("", "", "1444-01-01")) << "unknown founding: no bound";
    EXPECT_TRUE(history::active_on("1300", "1444", "1444-01-01")) << "ends during 1444: still there on 1 January";
    EXPECT_FALSE(history::active_on("1444", "", "1444-01-01")) << "founded some time in 1444: not placeable before 1 January";
    EXPECT_FALSE(history::active_on("1444-03-02", "", "1444-01-01"));
    EXPECT_FALSE(history::active_on("1100", "1441", "1444-01-01"));
}

// 5. entities that ended before 1444 ---------------------------------------------
TEST(History, T05_EntitiesEndedBefore1444AreLeftOut) {
    const history::Dataset ds = sample();
    const auto result = history::build_world_campaign(ds, provinces(), {});
    EXPECT_EQ(result.campaign.nation("DEL"), nullptr);
    // a relation with an ended entity is not in force
    EXPECT_TRUE(std::none_of(result.campaign.relations.begin(), result.campaign.relations.end(),
                             [](const world::Relation& r) { return r.a == "DEL" || r.b == "DEL"; }));
    history::Dataset owning = sample();
    owning.rules[0].owner = "delta";
    EXPECT_TRUE(has_code(validate(owning), "history.inactive_entity"));
    const json cov = json::parse(result.coverage_json);
    EXPECT_EQ(cov["entities"]["ended_before_start"], 1);
}

// 6. entities founded after the start date ------------------------------------------
TEST(History, T06_EntitiesFoundedAfterTheStartAreFlagged) {
    const history::Dataset ds = sample();
    const auto result = history::build_world_campaign(ds, provinces(), {});
    EXPECT_EQ(result.campaign.nation("GAM"), nullptr) << "founded on 1444-03-02";
    EXPECT_EQ(json::parse(result.coverage_json)["entities"]["founded_after_start"], 1);
    history::Dataset claiming = sample();
    claiming.rules[3].claims = {"gamma"};
    EXPECT_TRUE(has_code(validate(claiming), "history.inactive_entity")) << "a future entity cannot even claim territory";
}

// 7. no province assigned to a missing entity ----------------------------------------
TEST(History, T07_NoProvinceIsAssignedToAMissingEntity) {
    const auto result = history::build_world_campaign(sample(), provinces(), {});
    for (const auto& [id, s] : result.campaign.provinces) {
        if (!s.owner.empty()) EXPECT_NE(result.campaign.nation(s.owner), nullptr) << id;
        if (!s.controller.empty()) EXPECT_NE(result.campaign.nation(s.controller), nullptr) << id;
    }
    history::Dataset ds = sample();
    ds.rules[0].owner = "omega";
    EXPECT_TRUE(has_code(validate(ds), "history.unknown_entity"));
    geo::IssueLog log;
    const auto parsed = world::parse_campaign(result.campaign_json, "campaign", log);
    ASSERT_TRUE(parsed.has_value());
    world::Campaign broken = *parsed;
    broken.provinces["p_a1"].owner = "ZZZ";
    world::WorldMap map;
    world::validate_campaign(broken, map, log);
    EXPECT_TRUE(has_code(log, "campaign.unknown_owner"));
}

// 8. provinces without a certain owner ------------------------------------------------
TEST(History, T08_ProvincesWithoutACertainOwner) {
    const auto all = history::resolve(sample(), provinces());
    EXPECT_EQ(attribution(all, "p_a2").owner_status, history::OwnerStatus::Uncertain);
    EXPECT_EQ(attribution(all, "p_c1").owner_status, history::OwnerStatus::NoPolityIdentified);
    EXPECT_TRUE(attribution(all, "p_c1").owner.empty());
    history::Dataset ds = sample();
    ds.rules[3].owner = "alfa";  // no_polity_identified cannot have an owner
    EXPECT_TRUE(has_code(validate(ds), "history.rule_owner_status"));
    history::Dataset no_owner = sample();
    no_owner.rules[0].owner.clear();  // attributed needs an owner
    EXPECT_TRUE(has_code(validate(no_owner), "history.rule_without_owner"));
    // The map washes uncertain holdings and keeps parchment for no polity.
    const auto result = history::build_world_campaign(sample(), provinces(), {});
    const auto sure = game::political_color(result.campaign, *result.campaign.state("p_a1"));
    const auto doubt = game::political_color(result.campaign, *result.campaign.state("p_a2"));
    const auto none = game::political_color(result.campaign, *result.campaign.state("p_c1"));
    EXPECT_NE(sure, doubt);
    EXPECT_NE(sure, none);
    EXPECT_TRUE(result.campaign.state("p_a2")->uncertain());
}

// 9. capital and entity ------------------------------------------------------------
TEST(History, T09_CapitalIsConsistentWithItsEntity) {
    const auto result = history::build_world_campaign(sample(), provinces(), {});
    ASSERT_NE(result.campaign.nation("ALF"), nullptr);
    EXPECT_EQ(result.campaign.nation("ALF")->capital, "p_a1");
    EXPECT_EQ(result.campaign.state("p_a1")->owner, "ALF");
    history::Dataset missing = sample();
    missing.entities[0].capital->province_id = "p_zz";
    EXPECT_TRUE(has_code(validate(missing), "history.unknown_province"));
    history::Dataset elsewhere = sample();
    elsewhere.entities[0].capital->province_id = "p_c1";
    const auto log = validate(elsewhere);
    EXPECT_TRUE(has_code(log, "history.capital_elsewhere")) << "a capital held by nobody is suspicious";
    EXPECT_FALSE(log.has_errors()) << "but not impossible (an exiled court)";
}

// 10. source references ------------------------------------------------------------
TEST(History, T10_SourceReferencesMustBeTraceable) {
    const sources::Registry registry = registry_with_wikipedia();
    EXPECT_FALSE(validate(sample(), &registry).has_errors());
    history::Dataset unknown = sample();
    unknown.entities[0].sources.push_back({"libro_inventato", "p. 12", "", "", ""});
    EXPECT_TRUE(has_code(validate(unknown, &registry), "history.unknown_source"));
    history::Dataset unchecked = sample();
    unchecked.entities[0].sources[0].citation = "Articolo mai verificato";
    EXPECT_TRUE(has_code(validate(unchecked, &registry), "history.unchecked_citation"));
    history::Dataset empty = sample();
    empty.rulers[0].sources.clear();
    EXPECT_TRUE(has_code(validate(empty, &registry), "history.no_source"));
}

// 11. provenance of the main claims -------------------------------------------------
TEST(History, T11_MainClaimsHaveProvenance) {
    const auto result = history::build_world_campaign(sample(), provinces(), {});
    const json prov = json::parse(result.provenance_json);
    std::set<std::pair<std::string, std::string>> claims;
    for (const json& c : prov["claims"]) {
        claims.emplace(c["subject"], c["field"]);
        EXPECT_EQ(c["review"]["status"], "draft") << "the build never verifies anything";
        if (c["kind"] == "interpretation" || c["kind"] == "attested") EXPECT_FALSE(c["sources"].empty()) << c["id"];
    }
    for (const char* p : {"p_a1", "p_a2", "p_b1", "p_c1"}) EXPECT_TRUE(claims.contains({std::string("province:") + p, "attribution"})) << p;
    EXPECT_TRUE(claims.contains({"province:p_a1", "owner"}));
    EXPECT_TRUE(claims.contains({"province:p_a2", "controller"}));
    EXPECT_TRUE(claims.contains({"province:p_b1", "local_authority"}));
    EXPECT_TRUE(claims.contains({"nation:ALF", "capital"}));
    EXPECT_TRUE(claims.contains({"nation:ALF", "ruler"}));
    EXPECT_TRUE(claims.contains({"nation:BET", "overlord"}));
    // The provenance file passes the project's provenance validator against the campaign.
    const auto dir = test::temp_dir("history_t11");
    test::write_file(dir / "campaign.json", result.campaign_json);
    geo::IssueLog log;
    const auto subjects = sources::campaign_subjects(dir / "campaign.json", log);
    const auto file = sources::parse_provenance(result.provenance_json, "world.json", log);
    ASSERT_TRUE(subjects && file);
    sources::validate_provenance(*file, registry_with_wikipedia(), &*subjects, {}, log);
    for (const auto& i : log.items()) ADD_FAILURE() << i.code << " " << i.message;
}

// 12. contradictory sources ----------------------------------------------------------
TEST(History, T12_DisagreementsArePreservedNotHidden) {
    const auto result = history::build_world_campaign(sample(), provinces(), {});
    EXPECT_EQ(result.campaign.nation("BET")->status, "disputed") << "a disputed entity stays disputed";
    const json prov = json::parse(result.provenance_json);
    const json* owner = nullptr;
    for (const json& c : prov["claims"]) {
        if (c["id"] == "world_1444.p_a2.owner") owner = &c;
    }
    ASSERT_NE(owner, nullptr);
    ASSERT_EQ((*owner)["alternatives"].size(), 1u) << "the competing claimant is kept";
    EXPECT_EQ((*owner)["alternatives"][0]["value"], "BET");
    EXPECT_FALSE((*owner)["rationale"].get<std::string>().empty()) << "the choice is explained";
    EXPECT_EQ((*owner)["confidence"], "low");
}

// 13. stable ids after regeneration -----------------------------------------------------
TEST(History, T13_IdsAreStableWhenTheDatasetGrows) {
    const auto first = history::build_world_campaign(sample(), provinces(), {});
    const auto again = history::build_world_campaign(sample(), provinces(), {});
    EXPECT_EQ(first.campaign_json, again.campaign_json) << "the build is deterministic";
    EXPECT_EQ(first.provenance_json, again.provenance_json);
    // A new entity and a new rule elsewhere leave everything else untouched.
    geo::IssueLog log;
    std::string entities = replace(kEntities, R"(  {"id": "gamma")",
                                   R"(  {"id": "epsilon", "tag": "EPS", "name": "Epsilon", "entity_type": "city_state", "macroregion": "m2",
   "subregion": "s2", "start_date": "1250", "sources": [{"source": "wikipedia_en", "citation": "Gamma"}]},
  {"id": "gamma")");
    std::string territory = replace(kTerritory, R"(  {"id": "t.none.region.ccc")",
                                    R"(  {"id": "t.epsilon.p_c1", "provinces": ["p_c1"], "owner": "epsilon", "owner_status": "attributed",
   "sources": [{"source": "wikipedia_en", "citation": "Gamma"}]},
  {"id": "t.none.region.ccc")");
    const history::Dataset grown = parse_all(log, territory.c_str(), entities.c_str());
    ASSERT_EQ(log.error_count(), 0u);
    const auto second = history::build_world_campaign(grown, provinces(), {});
    for (const char* tag : {"ALF", "BET"}) {
        ASSERT_NE(second.campaign.nation(tag), nullptr);
        EXPECT_EQ(second.campaign.nation(tag)->color, first.campaign.nation(tag)->color) << "colours follow the tag, not the order";
        EXPECT_EQ(second.campaign.nation(tag)->entity_id, first.campaign.nation(tag)->entity_id);
    }
    for (const char* p : {"p_a1", "p_a2", "p_b1"}) {
        EXPECT_EQ(second.campaign.state(p)->owner, first.campaign.state(p)->owner) << p;
        EXPECT_EQ(second.campaign.state(p)->rule, first.campaign.state(p)->rule) << p;
    }
    EXPECT_EQ(second.campaign.state("p_c1")->owner, "EPS");
}

// 14. manual corrections survive regeneration ------------------------------------------
TEST(History, T14_ManualCorrectionsArePreserved) {
    geo::IssueLog log;
    history::Dataset ds = sample();
    history::parse_into(ds, "overrides", R"({"provinces": {"p_b1": {"owner": "alfa", "confidence": "medium",
        "by": "github:revisore", "at": "2026-10-26", "reason": "corretto su fonte secondaria"}}})", "overrides", log);
    ASSERT_EQ(log.error_count(), 0u);
    EXPECT_FALSE(validate(ds).has_errors());
    const auto all = history::resolve(ds, provinces());
    const auto& b = attribution(all, "p_b1");
    EXPECT_EQ(b.owner, "alfa") << "the correction wins over the rule";
    EXPECT_TRUE(b.overridden);
    EXPECT_NE(b.notes.find("github:revisore"), std::string::npos);
    const auto result = history::build_world_campaign(ds, provinces(), {});
    EXPECT_EQ(result.campaign.state("p_b1")->owner, "ALF");
    EXPECT_EQ(json::parse(result.coverage_json)["provinces"]["manual_overrides"], 1);
    // Regenerating the rules (a new dataset parse) keeps the override file's effect.
    history::Dataset regenerated = sample();
    regenerated.province_overrides = ds.province_overrides;
    EXPECT_EQ(history::build_world_campaign(regenerated, provinces(), {}).campaign_json, result.campaign_json);
    // An override must name its author and real entities.
    history::Dataset bad = sample();
    history::parse_into(bad, "overrides", R"({"provinces": {"p_b1": {"owner": "alfa", "at": "2026-10-26", "reason": "x"}}})",
                        "overrides", log);
    EXPECT_TRUE(has_code(log, "history.structure"));
}

// 15. serialisation and reload ----------------------------------------------------------
TEST(History, T15_CampaignSerialisesAndReloads) {
    const auto result = history::build_world_campaign(sample(), provinces(), {});
    geo::IssueLog log;
    const auto loaded = world::parse_campaign(result.campaign_json, "campaign", log);
    ASSERT_TRUE(loaded.has_value());
    EXPECT_EQ(log.error_count(), 0u);
    ASSERT_EQ(loaded->nations.size(), result.campaign.nations.size());
    const world::Nation* alfa = loaded->nation("ALF");
    ASSERT_NE(alfa, nullptr);
    EXPECT_EQ(alfa->capital, "p_a1");
    EXPECT_EQ(alfa->ruler, "Alfonso, re");
    EXPECT_EQ(alfa->entity_id, "alfa");
    EXPECT_EQ(alfa->cultures, std::vector<std::string>{"Cultura Uno"});
    EXPECT_EQ(alfa->color, result.campaign.nation("ALF")->color);
    const world::ProvinceState* a2 = loaded->state("p_a2");
    ASSERT_NE(a2, nullptr);
    EXPECT_EQ(a2->owner, "ALF");
    EXPECT_EQ(a2->controller, "BET");
    EXPECT_EQ(a2->attribution, "uncertain");
    EXPECT_EQ(a2->rule, "t.alfa.p_a2");
    EXPECT_EQ(loaded->relations.size(), result.campaign.relations.size());
    // and the dataset itself reloads from disk
    const auto dir = test::temp_dir("history_t15");
    for (const auto& [kind, text] : std::vector<std::pair<std::string, const char*>>{
             {"entities", kEntities}, {"rulers", kRulers}, {"relations", kRelations}, {"territory", kTerritory},
             {"peoples", kPeoples}, {"cultures", kCultures}, {"religions", kReligions}, {"languages", kLanguages},
             {"regions", kRegions}, {"gaps", kGaps}, {"citations", kCitations}}) {
        test::write_file(dir / (kind + ".json"), text);
    }
    const auto from_disk = history::load_dataset(dir, log);
    ASSERT_TRUE(from_disk.has_value());
    EXPECT_EQ(history::build_world_campaign(*from_disk, provinces(), {}).campaign_json, result.campaign_json);
}

// 16. relations with missing references ------------------------------------------------
TEST(History, T16_RelationsWithMissingReferences) {
    history::Dataset ds = sample();
    ds.relations[0].b = "omega";
    EXPECT_TRUE(has_code(validate(ds), "history.unknown_entity"));
    history::Dataset self = sample();
    self.relations[0].b = self.relations[0].a;
    EXPECT_TRUE(has_code(validate(self), "history.self_relation"));
    geo::IssueLog log;
    history::Dataset typo = sample();
    history::parse_into(typo, "relations", R"({"relations": [{"id": "x", "type": "friendship", "a": "alfa", "b": "beta"}]})", "r", log);
    EXPECT_TRUE(has_code(log, "history.structure")) << "relation types are a closed list";
    const auto result = history::build_world_campaign(sample(), provinces(), {});
    ASSERT_EQ(result.campaign.relations.size(), 1u) << "the war with the ended Delta is not in force";
    EXPECT_EQ(result.campaign.relations[0].type, "vassal");
}

// 17. control, sovereignty and claims -------------------------------------------------
TEST(History, T17_ControlSovereigntyAndClaimsStayApart) {
    const auto all = history::resolve(sample(), provinces());
    const auto& a2 = attribution(all, "p_a2");
    EXPECT_EQ(a2.owner, "alfa");
    EXPECT_EQ(a2.controller, "beta");
    EXPECT_EQ(a2.claims, std::vector<std::string>{"beta"}) << "a claim on one's own province is dropped";
    const auto& b1 = attribution(all, "p_b1");
    EXPECT_EQ(b1.owner, "beta");
    EXPECT_EQ(b1.local_authority, "alfa");
    const auto result = history::build_world_campaign(sample(), provinces(), {});
    EXPECT_EQ(result.campaign.state("p_a2")->owner, "ALF") << "claims never change the holder";
    EXPECT_EQ(result.campaign.state("p_a2")->controller, "BET") << "control is kept apart from sovereignty";
    EXPECT_EQ(result.campaign.state("p_a2")->claims, std::vector<std::string>{"BET"});
    EXPECT_EQ(result.campaign.state("p_b1")->local_authority, "ALF");
    EXPECT_EQ(result.campaign.nation("BET")->overlord, "ALF") << "dependency is a relation of entities, not of provinces";
}

// 18. state, people and culture are different things ----------------------------------
TEST(History, T18_StatesPeoplesAndCulturesAreDistinct) {
    history::Dataset people_as_owner = sample();
    people_as_owner.rules[0].owner = "pop1";
    EXPECT_TRUE(has_code(validate(people_as_owner), "history.unknown_entity")) << "a people is not a state";
    history::Dataset culture_as_people = sample();
    culture_as_people.rules[3].peoples = {"c1"};
    EXPECT_TRUE(has_code(validate(culture_as_people), "history.unknown_people")) << "a culture is not a people";
    history::Dataset people_as_culture = sample();
    people_as_culture.entities[0].culture_ids = {"pop1"};
    EXPECT_TRUE(has_code(validate(people_as_culture), "history.unknown_culture"));
    const auto result = history::build_world_campaign(sample(), provinces(), {});
    const world::ProvinceState* c1 = result.campaign.state("p_c1");
    EXPECT_TRUE(c1->owner.empty());
    EXPECT_EQ(c1->peoples, std::vector<std::string>{"Popolo Uno"});
    EXPECT_TRUE(c1->culture.empty()) << "the province's population culture is not inferred from anything";
}

// 19. data for every macroregion ---------------------------------------------------------
TEST(History, T19_EveryMacroregionHasData) {
    history::Dataset ds = sample();
    for (const history::MacroRegion& m : ds.regions) {
        const bool data = std::any_of(ds.entities.begin(), ds.entities.end(), [&](const auto& e) { return e.macroregion == m.id; }) ||
                          std::any_of(ds.peoples.begin(), ds.peoples.end(), [&](const auto& p) { return p.macroregion == m.id; });
        EXPECT_TRUE(data) << m.id;
    }
    for (const auto& p : provinces()) EXPECT_FALSE(history::census_of(ds, p).empty()) << p.id;
    ds.regions[1].subregions[0].countries.clear();  // ccc falls outside the census
    EXPECT_TRUE(has_code(validate(ds), "history.outside_census"));
    history::Dataset holes = sample();
    holes.rules.pop_back();  // nothing says what is in ccc
    EXPECT_TRUE(has_code(validate(holes), "history.unresolved_province"));
}

// 20. coverage report ----------------------------------------------------------------------
TEST(History, T20_CoverageReportIsGenerated) {
    const auto result = history::build_world_campaign(sample(), provinces(), {});
    const json cov = json::parse(result.coverage_json);
    EXPECT_EQ(cov["provinces"]["provinces"], 4);
    EXPECT_EQ(cov["provinces"]["attributed"], 2);
    EXPECT_EQ(cov["provinces"]["uncertain"], 1);
    EXPECT_EQ(cov["provinces"]["no_polity_identified"], 1);
    ASSERT_EQ(cov["macroregions"].size(), 2u);
    EXPECT_EQ(cov["macroregions"][1]["gaps"][0], "gap1");
    EXPECT_EQ(cov["macroregions"][1]["partially_examined"].size(), 1u) << "unexamined areas are listed";
    EXPECT_EQ(cov["citations"]["checked_against_api"], cov["citations"]["wikipedia_articles"]);
    ASSERT_EQ(result.macro_reports.size(), 2u);
    EXPECT_NE(result.macro_reports[1].second.find("Chi governa ccc?"), std::string::npos);
    EXPECT_NE(result.coverage_md.find("Macro Uno"), std::string::npos);
    EXPECT_NE(result.coverage_md.find("Macro Due"), std::string::npos);
}

// --- further unit checks ---------------------------------------------------------------------

TEST(History, VerifiedNeedsAHumanReview) {
    history::Dataset ds = sample();
    ds.entities[0].status = history::Status::Verified;
    EXPECT_TRUE(has_code(validate(ds), "history.verified_without_review")) << "the pipeline cannot verify by itself";
}

TEST(History, ChangesBetweenBuildsAreRecorded) {
    const auto before = history::build_world_campaign(sample(), provinces(), {});
    EXPECT_NE(history::campaign_changes(before.campaign, before.campaign).find("Nessuna differenza"), std::string::npos);
    history::Dataset ds = sample();
    ds.rules[2].owner = "alfa";
    const auto after = history::build_world_campaign(ds, provinces(), {});
    const std::string changes = history::campaign_changes(before.campaign, after.campaign);
    EXPECT_NE(changes.find("`p_b1`: titolare BET → ALF"), std::string::npos) << changes;
}

TEST(History, StateCardShowsWhatIsKnownAndSaysWhatIsNot) {
    const auto result = history::build_world_campaign(sample(), provinces(), {});
    world::WorldMap map;
    for (const auto& p : provinces()) {
        world::ProvinceRecord r;
        r.id = p.id;
        r.name = p.name;
        r.feature = static_cast<std::uint32_t>(map.provinces.size());
        map.provinces.push_back(r);
    }
    auto card_of = [&](std::uint32_t province) {
        game::StateSelection s;
        s.province = province;
        game::refresh_selection(s, result.campaign, map);
        return game::build_state_card(result.campaign, map, nullptr, s);
    };
    auto value = [](const game::StateCard& c, const char* label) -> std::string {
        const game::CardRow* r = game::find_row(c, label);
        return r == nullptr ? std::string("<absent>") : r->value + (r->note.empty() ? "" : " | " + r->note);
    };
    const auto alfa = card_of(0);
    EXPECT_EQ(alfa.title, "Regno di Alfa");
    EXPECT_EQ(value(alfa, "Capitale"), "Alfopoli | nella provincia A uno");
    EXPECT_EQ(value(alfa, "Nome"), "Alfonso | Dato incerto") << "low confidence in the data is shown, not hidden";
    EXPECT_EQ(value(alfa, "Titolo"), "re");
    EXPECT_EQ(value(alfa, "In carica"), "1430 – 1450");
    EXPECT_EQ(value(alfa, "Erede"), game::kNotDocumented) << "no heir in the data: none invented";
    EXPECT_EQ(value(alfa, "Province"), "2 | 1 incerte");
    EXPECT_EQ(value(alfa, "Signore di"), "Ducato di Beta | dal 1400, Dato incerto");
    EXPECT_EQ(value(alfa, "Lingue"), "Lingua Uno | dell'amministrazione o della corte");
    const auto beta = card_of(2);
    EXPECT_EQ(beta.title, "Ducato di Beta");
    EXPECT_EQ(value(beta, "Capitale"), game::kNotDocumented);
    EXPECT_NE(value(beta, "Nome").find(game::kNotDocumented), std::string::npos);
    EXPECT_NE(value(beta, "Verifica").find("conteso"), std::string::npos);
    const auto none = card_of(3);
    EXPECT_FALSE(none.is_state);
    EXPECT_EQ(none.title, "C uno");
}

TEST(History, EntityColoursAreDeterministicAndMuted) {
    EXPECT_EQ(history::entity_color("VEN"), history::entity_color("VEN"));
    EXPECT_NE(history::entity_color("VEN"), history::entity_color("GEN"));
    for (const char* tag : {"AAA", "VEN", "MAM", "INC", "TIM"}) {
        const auto c = history::entity_color(tag);
        const int hi = std::max({c[0], c[1], c[2]}), lo = std::min({c[0], c[1], c[2]});
        EXPECT_LT(hi - lo, 130) << tag << ": no saturated colours";
        EXPECT_GT(hi, 90) << tag;
    }
}

// --- integration: the real dataset and the campaign the game loads -----------------------------

namespace {

struct Real {
    std::optional<history::Dataset> dataset;
    std::vector<history::ProvinceInfo> provinces;
    std::optional<sources::Registry> registry;
};

const Real& real() {
    static Real r = [] {
        Real out;
        geo::IssueLog log;
        out.dataset = history::load_dataset(test::source_dir() / "data/history/1444", log);
        out.provinces = history::load_world_provinces(test::source_dir(), log);
        out.registry = sources::load_registry(test::source_dir() / "data/sources/registry.json", log);
        return out;
    }();
    return r;
}

}  // namespace

TEST(HistoryRealData, DatasetValidatesWithoutErrors) {
    const Real& r = real();
    ASSERT_TRUE(r.dataset && r.registry);
    EXPECT_EQ(r.provinces.size(), 2934u) << "every land province of mondo and italia_pilota";
    geo::IssueLog log;
    history::ValidationOptions options;
    options.registry = &*r.registry;
    history::validate_dataset(*r.dataset, r.provinces, options, log);
    for (const auto& i : log.items()) {
        if (i.severity == geo::Severity::Error) ADD_FAILURE() << i.code << " " << i.message;
    }
}

TEST(HistoryRealData, CheckedInCampaignIsTheBuildOfTheDataset) {
    const Real& r = real();
    ASSERT_TRUE(r.dataset);
    const auto result = history::build_world_campaign(*r.dataset, r.provinces, {});
    std::ifstream in(test::source_dir() / "data/campaigns/world_1444/campaign.json", std::ios::binary);
    const std::string on_disk((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    EXPECT_EQ(on_disk, result.campaign_json) << "run: aeternum_history build";
}

TEST(HistoryRealData, GameLoadsTheWorldCampaign) {
    geo::IssueLog log;
    const auto campaign = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    ASSERT_TRUE(campaign.has_value());
    EXPECT_EQ(log.error_count(), 0u);
    EXPECT_EQ(campaign->start_date, "1444-01-01");
    EXPECT_EQ(campaign->provinces.size(), 2934u);
    EXPECT_GT(campaign->nations.size(), 250u);
    EXPECT_FALSE(campaign->relations.empty());
    for (const world::Nation& n : campaign->nations) {
        EXPECT_NE(n.status, "verified") << n.tag << ": nothing is verified by the import";
        EXPECT_FALSE(n.sources.empty()) << n.tag;
    }
    std::size_t uncertain = 0;
    for (const auto& [id, s] : campaign->provinces) {
        EXPECT_FALSE(s.attribution.empty()) << id;
        EXPECT_NE(s.attribution, "unresolved") << id;
        EXPECT_FALSE(s.sources.empty()) << id;
        uncertain += s.attribution == "uncertain" ? 1u : 0u;
    }
    EXPECT_GT(uncertain, 0u) << "uncertainty is shown, not hidden";
}

TEST(HistoryRealData, KnownHoldersOn1January1444) {
    geo::IssueLog log;
    const auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    ASSERT_TRUE(c.has_value());
    auto owner_entity = [&](const char* province) -> std::string {
        const world::ProvinceState* s = c->state(province);
        if (s == nullptr) return "?";
        const world::Nation* n = c->nation(s->owner);
        return n == nullptr ? std::string() : n->entity_id;
    };
    EXPECT_EQ(owner_entity("venezia"), "venezia");
    EXPECT_EQ(owner_entity("tur_istanbul"), "bizantino");
    EXPECT_EQ(owner_entity("fra_gironde"), "inghilterra") << "Guyenne is English until 1453";
    EXPECT_EQ(owner_entity("esp_granada"), "granada");
    EXPECT_EQ(owner_entity("egy_al_qahirah"), "mamelucchi");
    EXPECT_EQ(owner_entity("chn_beijing"), "ming");
    EXPECT_EQ(owner_entity("mex_distrito_federal"), "triplice_alleanza");
    EXPECT_EQ(owner_entity("per_cusco"), "inca");
    EXPECT_EQ(owner_entity("usa_ohio"), "") << "no state is invented where none is documented";
    // entities founded after the start date are not in the campaign
    for (const world::Nation& n : c->nations) {
        EXPECT_NE(n.entity_id, "lega_alessio") << "League of Lezhë: 2 March 1444";
        EXPECT_NE(n.entity_id, "langah_multan") << "founded 1445";
        EXPECT_NE(n.entity_id, "mayapan") << "fell before 1444 in our reading";
    }
    // the Serbian Despotate is under Ottoman occupation: owner Ottoman, Serbian claim
    const world::ProvinceState* serbia = c->state("srb_sumadijski");
    ASSERT_NE(serbia, nullptr);
    const world::Nation* despot = nullptr;
    for (const world::Nation& n : c->nations) if (n.entity_id == "serbia") despot = &n;
    ASSERT_NE(despot, nullptr);
    EXPECT_NE(std::find(serbia->claims.begin(), serbia->claims.end(), despot->tag), serbia->claims.end());
}

TEST(HistoryRealData, AllMacroregionsAreCovered) {
    const Real& r = real();
    ASSERT_TRUE(r.dataset);
    std::map<std::string, std::size_t> provinces_per_macro;
    for (const auto& p : r.provinces) {
        const std::string key = history::census_of(*r.dataset, p);
        ASSERT_FALSE(key.empty()) << p.id;
        ++provinces_per_macro[key.substr(0, key.find('/'))];
    }
    for (const history::MacroRegion& m : r.dataset->regions) {
        EXPECT_GT(provinces_per_macro[m.id], 0u) << m.id;
        const bool data = std::any_of(r.dataset->entities.begin(), r.dataset->entities.end(), [&](const auto& e) { return e.macroregion == m.id; }) ||
                          std::any_of(r.dataset->peoples.begin(), r.dataset->peoples.end(), [&](const auto& p) { return p.macroregion == m.id; }) ||
                          m.id == "remote";  // uninhabited islands: rules only
        EXPECT_TRUE(data) << m.id;
    }
}

// Phase 5.3: model of political organisations and forms of authority.
//
// The fixture tests/fixtures/research/organizations_synthetic_p53.json is SYNTHETIC:
// its entities, claims and source are invented to exercise the 18 cases of the
// brief (docs/history/POLITICAL_ORGANIZATIONS_SCHEMA.md §9). Nothing here is history.

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <nlohmann/json.hpp>
#include <set>
#include <sstream>

#include "sources/parse.hpp"
#include "sources/research.hpp"
#include "sources/validator.hpp"
#include "test_support.hpp"

using namespace aeternum;
using namespace aeternum::sources;
using nlohmann::json;

namespace {

std::string read_text(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}

std::filesystem::path fixture_path() { return test::source_dir() / "tests/fixtures/research/organizations_synthetic_p53.json"; }
json fixture() { return json::parse(read_text(fixture_path())); }

ValidationOptions today() {
    ValidationOptions o;
    o.today = "2026-12-16";
    return o;
}

Registry registry() {
    const json r{{"schema", "aeternum-sources/1"},
                 {"sources",
                  json::array({{{"id", "test_src"},
                                {"title", "SYNTHETIC TEST SOURCE (not a real publication)"},
                                {"creator", "Test author"},
                                {"url", "https://example.org/test"},
                                {"license",
                                 {{"name", "CC0 1.0 (synthetic test)"},
                                  {"spdx", "CC0-1.0"},
                                  {"status", "verified_compatible"},
                                  {"attribution_required", "no"},
                                  {"redistribution_allowed", "yes"},
                                  {"share_alike_required", "no"},
                                  {"evidence",
                                   json::array({{{"url", "https://example.org/terms"},
                                                 {"quote", "synthetic terms"},
                                                 {"checked_at", "2026-12-01"},
                                                 {"checked_by", "github:test-reviewer"}}})}}},
                                {"data_type", json::array({"historical_entities"})},
                                {"historical_period", {{"from", "1300"}, {"to", "1600"}}},
                                {"geographic_coverage", "test region"},
                                {"usage", "candidate"},
                                {"review", {{"status", "draft"}, {"history", json::array()}}}}})}};
    geo::IssueLog log;
    auto parsed = parse_registry(r.dump(), "registry", log);
    EXPECT_TRUE(parsed.has_value());
    return parsed.value_or(Registry{});
}

const std::set<std::string> kProvinces{"p_a", "p_b", "p_c"};

ResearchFile parse(const json& j, geo::IssueLog& log) {
    auto f = parse_research(j.dump(), "fixture", log);
    EXPECT_TRUE(f.has_value());
    return f.value_or(ResearchFile{});
}

geo::IssueLog check(const json& j) {
    geo::IssueLog log;
    const ResearchFile f = parse(j, log);
    validate_research({f}, registry(), kProvinces, today(), log);
    return log;
}

std::string first_error(const geo::IssueLog& log) {
    for (const auto& i : log.items()) {
        if (i.severity == geo::Severity::Error) return i.code + ": " + i.message;
    }
    return "";
}

json& claim_of(json& j, const std::string& id) {
    for (json& c : j["claims"]) {
        if (c["id"] == "synthetic." + id) return c;
    }
    ADD_FAILURE() << "no claim " << id;
    static json none;
    return none;
}

json& entity_of(json& j, const std::string& id) {
    for (json& e : j["entities"]) {
        if (e["id"] == "synthetic." + id) return e;
    }
    ADD_FAILURE() << "no entity " << id;
    static json none;
    return none;
}

// Applies a change to the fixture and validates it.
geo::IssueLog mutated(const std::function<void(json&)>& change) {
    json j = fixture();
    change(j);
    return check(j);
}

const ResearchClaim* find_claim(const ResearchFile& f, const std::string& id) {
    for (const ResearchClaim& c : f.claims) {
        if (c.id == "synthetic." + id) return &c;
    }
    return nullptr;
}

}  // namespace

// The 18 cases of the brief are all representable, without errors and without forcing.
TEST(PoliticalOrganizations53, P53_00_TheSyntheticCasesAreValid) {
    const geo::IssueLog log = check(fixture());
    EXPECT_EQ(log.error_count(), 0u) << first_error(log);
}

// 1. Ids are unique.
TEST(PoliticalOrganizations53, P53_01_IdsAreUnique) {
    const geo::IssueLog log = mutated([](json& j) { j["entities"].push_back(j["entities"][0]); });
    EXPECT_GE(log.count("research.duplicate_id"), 1u);
}

// 2. Relations point to existing entities, never to the subject itself.
TEST(PoliticalOrganizations53, P53_02_RelationsAreReferentiallyValid) {
    EXPECT_EQ(mutated([](json& j) { claim_of(j, "confederate_a.member")["relation"]["object"] = "synthetic.nowhere"; })
                  .count("organization.unknown_object"),
              1u);
    EXPECT_EQ(mutated([](json& j) { claim_of(j, "confederate_a.member")["relation"]["object"] = "synthetic.confederate_a"; })
                  .count("organization.self_relation"),
              1u);
    EXPECT_EQ(mutated([](json& j) { claim_of(j, "confederate_a.member")["relation"].erase("object"); }).count("organization.unknown_object"),
              1u);
    EXPECT_EQ(mutated([](json& j) { claim_of(j, "merging_a.merger")["relation"]["type"] = "dissolved"; }).count("organization.bad_relation"),
              1u)
        << "a dissolution concerns the subject alone";
}

// 3. The forms of authority are the 5.1 catalogue; a community is not one of them.
TEST(PoliticalOrganizations53, P53_03_AuthorityFormsAreValid) {
    EXPECT_EQ(mutated([](json& j) { claim_of(j, "central.form")["characteristic"]["values"] = {"tyranny_of_the_test"}; })
                  .count("organization.bad_value"),
              1u);
    EXPECT_EQ(mutated([](json& j) { claim_of(j, "central.form")["characteristic"]["values"] = {"people"}; }).count("organization.bad_value"),
              1u);
    EXPECT_TRUE(is_political_kind("chiefdom"));
    EXPECT_TRUE(is_political_kind("political_organization"));
    EXPECT_FALSE(is_political_kind("people"));
    EXPECT_FALSE(is_political_kind("territory"));
}

// 4. Organisation types are a closed, extensible list ('other').
TEST(PoliticalOrganizations53, P53_04_OrganizationTypesAreValid) {
    EXPECT_EQ(mutated([](json& j) { claim_of(j, "city.type")["characteristic"]["values"] = {"polis"}; }).count("organization.bad_value"), 1u);
    EXPECT_EQ(mutated([](json& j) { claim_of(j, "city.type")["characteristic"]["values"] = {"other"}; }).error_count(), 0u);
    EXPECT_EQ(mutated([](json& j) { claim_of(j, "city.type").erase("characteristic"); }).count("organization.no_value"), 1u);
}

// 5. Several forms of authority and several types at once, each value once.
TEST(PoliticalOrganizations53, P53_05_SeveralFormsAtOnce) {
    geo::IssueLog log;
    const ResearchFile f = parse(fixture(), log);
    const ResearchClaim* legitimacy = find_claim(f, "dynastic_religious.legitimacy");
    ASSERT_NE(legitimacy, nullptr);
    ASSERT_TRUE(legitimacy->characteristic.has_value());
    EXPECT_EQ(legitimacy->characteristic->values, (std::vector<std::string>{"dynastic", "religious"}));
    EXPECT_EQ(mutated([](json& j) { claim_of(j, "dynastic_religious.legitimacy")["characteristic"]["values"] = {"dynastic", "dynastic"}; })
                  .count("organization.duplicate_value"),
              1u);
}

// 6, 7, 16. Organisations without territory, without capital, without exclusive territory.
TEST(PoliticalOrganizations53, P53_06_NonTerritorialAndWithoutCapital) {
    geo::IssueLog log;
    const ResearchFile f = parse(fixture(), log);
    std::map<std::string, std::set<std::string>> types;
    std::map<std::string, bool> exclusive;
    for (const ResearchClaim& c : f.claims) {
        types[c.subject].insert(c.information_type);
        if (c.territory && c.territory->exclusive) exclusive[c.subject] = true;
    }
    EXPECT_FALSE(types["synthetic.trade_network"].contains("territorial_relation")) << "an organisation without territory";
    for (const auto& [subject, set] : types) EXPECT_FALSE(set.contains("capital")) << subject << ": no capital is ever required";
    EXPECT_TRUE(types["synthetic.community"].contains("territorial_relation"));
    EXPECT_FALSE(exclusive["synthetic.community"]) << "shared, not exclusive";
}

// 8. Overlapping authorities: jurisdictions never exclude anyone.
TEST(PoliticalOrganizations53, P53_08_OverlappingAuthorities) {
    EXPECT_TRUE(is_non_exclusive(TerritorialRelation::Jurisdiction));
    EXPECT_TRUE(is_non_exclusive(TerritorialRelation::Claimed));
    EXPECT_EQ(mutated([](json& j) { claim_of(j, "religious.jurisdiction")["territory"]["exclusive"] = true; })
                  .count("research.exclusive_relation"),
              1u);
    EXPECT_EQ(mutated([](json& j) { claim_of(j, "religious.jurisdiction")["territory"].erase("competences"); })
                  .count("organization.no_competences"),
              1u);
    // Two authorities over the same population, with different competences (case 9).
    geo::IssueLog log;
    const ResearchFile f = parse(fixture(), log);
    std::map<std::string, std::vector<std::string>> over_people;
    for (const ResearchClaim& c : f.claims) {
        if (c.relation && c.relation->type == "authority_over" && c.relation->object == "synthetic.people") {
            over_people[c.subject] = c.relation->competences;
        }
    }
    EXPECT_EQ(over_people.size(), 2u);
    EXPECT_NE(over_people["synthetic.central"], over_people["synthetic.religious"]);
}

// 9. Effective control and claim are different relations (case 10).
TEST(PoliticalOrganizations53, P53_09_ControlIsNotClaim) {
    EXPECT_EQ(parse_territorial_relation("claimed"), TerritorialRelation::Claimed);
    EXPECT_NE(parse_territorial_relation("claimed"), parse_territorial_relation("sovereignty"));
    geo::IssueLog log;
    const ResearchFile f = parse(fixture(), log);
    const ResearchClaim* claimed = find_claim(f, "dynastic_religious.claimed");
    const ResearchClaim* control = find_claim(f, "dynastic_religious.control");
    ASSERT_TRUE(claimed && control);
    EXPECT_EQ(claimed->provinces.size(), 3u);
    EXPECT_EQ(control->provinces.size(), 1u) << "controls less than it claims";
    EXPECT_TRUE(control->territory->discontinuous);
}

// 10. A cultural community is not a political organisation.
TEST(PoliticalOrganizations53, P53_10_CommunityIsNotOrganization) {
    EXPECT_EQ(mutated([](json& j) { claim_of(j, "people.presence")["information_type"] = "organization_type";
                                    claim_of(j, "people.presence")["characteristic"] = {{"values", {"state"}}}; })
                  .count("organization.not_political"),
              1u);
    EXPECT_EQ(mutated([](json& j) { claim_of(j, "people.presence")["territory"]["relation"] = "control"; })
                  .count("organization.not_political"),
              1u)
        << "a people does not control a territory: an organisation does";
    EXPECT_EQ(mutated([](json& j) { claim_of(j, "subordinate.subordination")["relation"]["object"] = "synthetic.people"; })
                  .count("organization.not_political"),
              1u)
        << "only 'authority_over' may concern a community";
}

// 11. A state is one possible form, not the default: and a generic organisation proves no state.
TEST(PoliticalOrganizations53, P53_11_StateIsOneFormAmongOthers) {
    geo::IssueLog log;
    const ResearchFile f = parse(fixture(), log);
    int states = 0;
    for (const ResearchClaim& c : f.claims) {
        if (c.information_type == "organization_type" && c.characteristic) {
            for (const std::string& v : c.characteristic->values) states += v == "state" ? 1 : 0;
        }
    }
    EXPECT_EQ(states, 1) << "one state among 23 synthetic entities, all valid";
    // The 5.2 census refuses a generic organisation as evidence of a centralized state.
    json j = fixture();
    j["census"] = json::array({{{"province", "p_a"},
                                {"geography", {{"continent", "africa"}, {"macroregion", "m"}, {"subregion", "s"}}},
                                {"classifications", json::array({{{"category", "centralized_state"},
                                                                  {"claims", {"synthetic.city.control"}}}})},
                                {"presence", {{"status", "probable"}, {"claims", {"synthetic.city.control"}}}},
                                {"precision", "approximate_area"},
                                {"confidence", "medium"},
                                {"research_needs", "synthetic"},
                                {"status", "draft"},
                                {"revision", 1},
                                {"history", json::array({{{"revision", 1}, {"from", "draft"}, {"to", "draft"}, {"by", "github:a"},
                                                          {"at", "2026-12-01"}, {"note", "synthetic"}}})}}});
    entity_of(j, "city")["kind"] = "political_organization";
    EXPECT_EQ(check(j).count("census.subject_kind"), 1u) << "a generic organisation is not evidence of a centralized state";
}

// 12. Relations are bounded in time.
TEST(PoliticalOrganizations53, P53_12_RelationsHaveAPeriod) {
    EXPECT_EQ(mutated([](json& j) { claim_of(j, "subordinate.subordination")["period"] = {{"from", "1480"}, {"to", "1420"}, {"precision", "year"}}; })
                  .count("research.bad_period"),
              1u);
    EXPECT_EQ(mutated([](json& j) { claim_of(j, "subordinate.subordination").erase("period"); }).count("research.no_period"), 1u);
}

// 13. Uncertain dates: bounds, not invented precision.
TEST(PoliticalOrganizations53, P53_13_UncertainDates) {
    geo::IssueLog log;
    const ResearchFile f = parse(fixture(), log);
    const ResearchClaim* c = find_claim(f, "uncertain_dates.existence");
    ASSERT_NE(c, nullptr);
    EXPECT_EQ(c->period->precision, "approximate");
    EXPECT_EQ(c->period->earliest, "1380");
    EXPECT_NE(c->confidence.chronology, c->confidence.existence) << "chronology and existence are judged separately";
    EXPECT_EQ(mutated([](json& j) { claim_of(j, "uncertain_dates.existence")["period"]["earliest"] = "1420"; }).count("research.bad_period"), 1u);
}

// 14. Controversies and alternatives are kept.
TEST(PoliticalOrganizations53, P53_14_ControversiesAreKept) {
    geo::IssueLog log;
    const ResearchFile f = parse(fixture(), log);
    const ResearchClaim* c = find_claim(f, "uncertain_dates.existence");
    ASSERT_NE(c, nullptr);
    EXPECT_TRUE(c->controversy.has_value());
    EXPECT_EQ(c->alternatives.size(), 1u);
    EXPECT_GE(mutated([](json& j) { claim_of(j, "uncertain_dates.existence").erase("alternatives"); }).count("research.bad_controversy"), 1u);
}

// 15. Provenance per characteristic: each one is a claim with its own sources.
TEST(PoliticalOrganizations53, P53_15_ProvenancePerCharacteristic) {
    geo::IssueLog log;
    const ResearchFile f = parse(fixture(), log);
    std::set<std::string> aspects;
    for (const ResearchClaim& c : f.claims) {
        if (c.subject == "synthetic.transforming") {
            aspects.insert(c.information_type);
            EXPECT_FALSE(c.sources.empty()) << c.id;
        }
    }
    EXPECT_EQ(aspects, (std::set<std::string>{"decision_making", "institution", "succession"}));
    const geo::IssueLog no_source = mutated([](json& j) { claim_of(j, "transforming.succession")["sources"] = json::array(); });
    EXPECT_EQ(no_source.count("research.no_sources"), 1u) << "only the unsupported characteristic is flagged";
}

// 16. Technical validation is not historical validation.
TEST(PoliticalOrganizations53, P53_16_ValidIsNotApproved) {
    geo::IssueLog log;
    const ResearchFile f = parse(fixture(), log);
    for (const ResearchClaim& c : f.claims) EXPECT_NE(c.status, ResearchStatus::ApprovedForIntegration) << c.id;
    const geo::IssueLog by_machine = mutated([](json& j) {
        json& c = claim_of(j, "central.type");
        c["status"] = "documented";
        c["category"] = "documented";
        c["revision"] = 3;
        c["sources"][0]["locator"] = {{"page", "1"}};
        c["history"].push_back({{"revision", 3}, {"from", "researching"}, {"to", "documented"}, {"by", "assistant:claude"},
                                {"at", "2026-12-03"}, {"note", "synthetic"}});
    });
    EXPECT_EQ(by_machine.count("research.not_human"), 1u);
}

// 17. The model lives in aeternum-research/1: unknown fields are reported.
TEST(PoliticalOrganizations53, P53_17_SchemaCompatibility) {
    const json j = fixture();
    EXPECT_EQ(j["schema"], "aeternum-research/1");
    const geo::IssueLog log = mutated([](json& j) { claim_of(j, "central.type")["characteristic"]["capital"] = "x"; });
    EXPECT_EQ(log.count("schema.unknown_field"), 1u);
    EXPECT_EQ(mutated([](json& j) { claim_of(j, "people.presence")["relation"] = {{"type", "alliance"}}; }).count("organization.unexpected_relation"),
              1u);
    EXPECT_EQ(mutated([](json& j) { claim_of(j, "people.presence")["characteristic"] = {{"values", {"state"}}}; })
                  .count("organization.unexpected_value"),
              1u);
}

// 18, 23. A file of phase 5.1 (no new fields) needs no migration: same ids, same meaning.
TEST(PoliticalOrganizations53, P53_18_Phase51FilesNeedNoMigration) {
    for (const auto* id : {"sovereignty", "control", "influence", "dependency", "tributary", "inhabited", "frequented", "seasonal_use",
                           "local_authority", "shared", "contested", "undocumented"}) {
        const auto r = parse_territorial_relation(id);
        ASSERT_TRUE(r.has_value()) << id;
        EXPECT_EQ(to_string(*r), id);
    }
    json old = fixture();
    json kept = json::array();
    for (json& c : old["claims"]) {
        const bool territorial = c.contains("territory");
        if (c.contains("characteristic") || c.contains("relation")) continue;
        if (territorial && (c["territory"].contains("competences") || c["territory"]["relation"] == "claimed")) continue;
        if (territorial) c["territory"].erase("discontinuous");
        kept.push_back(c);
    }
    old["claims"] = kept;
    for (json& e : old["entities"]) e.erase("description");
    EXPECT_GT(kept.size(), 3u);
    const geo::IssueLog log = check(old);
    EXPECT_EQ(log.error_count(), 0u) << first_error(log);
}

// 19. The 5.2 census and the whole checked-in research layer still validate.
TEST(PoliticalOrganizations53, P53_19_CensusStillValid) {
    const RepositoryReport report = validate_repository(test::source_dir(), today());
    EXPECT_EQ(report.log.error_count(), 0u);
}

// 20. Deterministic serialization of the fixture.
TEST(PoliticalOrganizations53, P53_20_FixtureIsCanonical) {
    const std::string text = read_text(fixture_path());
    EXPECT_EQ(json::parse(text).dump(2) + "\n", text);
}

// 21. Characteristics and relations cannot change without a new revision.
TEST(PoliticalOrganizations53, P53_21_NoSilentOverwrite) {
    geo::IssueLog plog;
    const ResearchFile before = parse(fixture(), plog);
    for (const auto& change : std::vector<std::function<void(json&)>>{
             [](json& j) { claim_of(j, "central.type")["characteristic"]["values"] = {"other"}; },
             [](json& j) { claim_of(j, "subordinate.subordination")["relation"]["degree"] = "full"; },
             [](json& j) { claim_of(j, "religious.jurisdiction")["territory"]["competences"] = {"religion"}; },
             [](json& j) { claim_of(j, "dynastic_religious.control")["territory"]["discontinuous"] = false; }}) {
        json j = fixture();
        change(j);
        geo::IssueLog log;
        compare_research_versions(before, parse(j, plog), log);
        EXPECT_EQ(log.count("research.silent_change"), 1u);
    }
    geo::IssueLog same;
    compare_research_versions(before, parse(fixture(), plog), same);
    EXPECT_EQ(same.error_count(), 0u);
}

// 22. Revision history is kept; a transformation is a new claim, not a rewrite.
TEST(PoliticalOrganizations53, P53_22_HistoryIsKept) {
    geo::IssueLog plog;
    const ResearchFile before = parse(fixture(), plog);
    json j = fixture();
    claim_of(j, "transforming.council")["history"][0]["note"] = "rewritten";
    geo::IssueLog log;
    compare_research_versions(before, parse(j, plog), log);
    EXPECT_EQ(log.count("research.history_rewritten"), 1u);
    json removed = fixture();
    removed["claims"].erase(removed["claims"].begin());
    geo::IssueLog gone;
    compare_research_versions(before, parse(removed, plog), gone);
    EXPECT_EQ(gone.count("research.claim_deleted"), 1u);
}

// 24. Nothing creates owners or states: the scenario is untouched and no
// historical organisation entered the checked-in research layer.
TEST(PoliticalOrganizations53, P53_24_NoAutomaticOwnersOrStates) {
    const json campaign = json::parse(read_text(test::source_dir() / "data/campaigns/world_1444/campaign.json"));
    int unowned = 0;
    for (const auto& [id, p] : campaign["provinces"].items()) unowned += p.value("owner", "").empty() ? 1 : 0;
    EXPECT_EQ(unowned, 1217);
    geo::IssueLog log;
    for (const auto& e : std::filesystem::directory_iterator(test::source_dir() / "data/history/research")) {
        const auto f = load_research(e.path(), log);
        ASSERT_TRUE(f.has_value());
        for (const HistoricalEntity& x : f->entities) EXPECT_FALSE(is_political_kind(x.kind)) << x.id;
        for (const ResearchClaim& c : f->claims) {
            EXPECT_FALSE(c.characteristic.has_value()) << c.id;
            EXPECT_FALSE(c.relation.has_value()) << c.id;
        }
    }
}

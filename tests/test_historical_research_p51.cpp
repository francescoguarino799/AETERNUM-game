// Phase 5.1: historical methodology, source registry fields and the research layer.
//
// Every record here is SYNTHETIC test data: no source, entity, date or claim
// below describes a real publication or a real society. Identifiers are built
// to be valid (the ISBN check digits are computed, 10.5555 is the Crossref test
// prefix) and are not real bibliographic identifiers.

#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include "sources/parse.hpp"
#include "sources/research.hpp"
#include "sources/validator.hpp"
#include "test_support.hpp"

using namespace aeternum;
using namespace aeternum::sources;
using nlohmann::json;

namespace {

json licence(const std::string& status) {
    json l{{"name", status == "verified_compatible" ? "CC0 1.0 (synthetic test)" : "All rights reserved (synthetic test)"},
           {"status", status},
           {"attribution_required", status == "verified_compatible" ? "no" : "unknown"},
           {"redistribution_allowed", status == "verified_compatible" ? "yes" : "unknown"},
           {"share_alike_required", status == "verified_compatible" ? "no" : "unknown"}};
    if (status == "verified_compatible") {
        l["spdx"] = "CC0-1.0";
        l["evidence"] = json::array({{{"url", "https://example.org/test-terms"},
                                      {"quote", "synthetic test terms: released under CC0"},
                                      {"checked_at", "2026-12-01"},
                                      {"checked_by", "github:test-reviewer"}}});
    }
    return l;
}

json source(const std::string& id, const std::string& cls, const std::string& type, const std::string& medium,
            const std::string& licence_status = "unknown") {
    json s{{"id", id},
           {"title", "SYNTHETIC TEST SOURCE " + id + " (not a real publication)"},
           {"creator", "Test author"},
           {"source_class", cls},
           {"source_type", type},
           {"medium", medium},
           {"languages", json::array({"it"})},
           {"license", licence(licence_status)},
           {"data_type", json::array({"historical_entities"})},
           {"historical_period", {{"from", "1400"}, {"to", "1500"}}},
           {"geographic_coverage", "test region"},
           {"usage", "candidate"},
           {"review", {{"status", "draft"}, {"history", json::array()}}}};
    if (medium == "digital" || medium == "mixed") s["url"] = "https://example.org/" + id;
    return s;
}

// A print monograph, an archival document, a digital dataset and an article that
// repeats the monograph (not an independent source).
std::vector<json> base_sources() {
    json monograph = source("test_monograph", "secondary", "monograph", "print");
    monograph["publisher"] = "Test press";
    monograph["publication_date"] = "1999";
    monograph["edition"] = "1";
    monograph["isbn"] = "978-0-00-000000-2";
    monograph["limitations"] = "synthetic: covers the coast only";
    json archive = source("test_archive_doc", "primary", "archival_document", "archival");
    archive["archive"] = {{"institution", "Synthetic test archive"}, {"fonds", "Fonds A"}, {"series", "S1"}, {"unit", "U7"}, {"shelfmark", "T-001"}};
    json dataset = source("test_dataset", "support", "dataset", "digital", "verified_compatible");
    dataset["accessed_at"] = "2026-12-01";
    dataset["content_updated_at"] = "2026-11-20";
    json article = source("test_article", "secondary", "journal_article", "digital");
    article["doi"] = "10.5555/test.0001";
    article["depends_on"] = json::array({"test_monograph"});
    return {monograph, archive, dataset, article};
}

json registry_json(std::vector<json> extra = {}) {
    std::vector<json> all = base_sources();
    for (json& e : extra) all.push_back(std::move(e));
    return json{{"schema", "aeternum-sources/1"}, {"sources", all}};
}

ValidationOptions today() {
    ValidationOptions o;
    o.today = "2026-12-16";
    return o;
}

geo::IssueLog check_registry(const json& j) {
    geo::IssueLog log;
    if (auto r = parse_registry(j.dump(), "registry", log)) validate_registry(*r, today(), log);
    return log;
}

Registry registry_of(const json& j) {
    geo::IssueLog log;
    auto r = parse_registry(j.dump(), "registry", log);
    EXPECT_TRUE(r.has_value());
    EXPECT_EQ(log.error_count(), 0u) << (log.items().empty() ? "" : log.items().front().message);
    return r.value_or(Registry{});
}

json event(int revision, const std::string& from, const std::string& to, const std::string& by, const std::string& at,
           const std::string& note = "synthetic test step") {
    return json{{"revision", revision}, {"from", from}, {"to", to}, {"by", by}, {"at", at}, {"note", note}};
}

// A claim under research: documented category, one source with a page.
json claim(const std::string& id = "test.claim.1", const std::string& subject = "test.polity_a") {
    return json{{"id", id},
                {"summary", "SYNTHETIC TEST CLAIM, not a historical statement"},
                {"subject", subject},
                {"information_type", "existence"},
                {"category", "documented"},
                {"period", {{"from", "1440"}, {"to", "1450"}, {"precision", "year"}}},
                {"sources", json::array({{{"source", "test_monograph"}, {"locator", {{"page", "12"}}}}})},
                {"confidence", {{"overall", "medium"}}},
                {"status", "researching"},
                {"revision", 2},
                {"history", json::array({event(1, "draft", "draft", "github:author", "2026-12-01", "created"),
                                         event(2, "draft", "researching", "github:author", "2026-12-02", "research started")})}};
}

// Appends a step to the history and moves the claim there.
void step(json& c, const std::string& to, const std::string& by, const std::string& at = "2026-12-05") {
    const int revision = c["revision"].get<int>() + 1;
    c["history"].push_back(event(revision, c["status"].get<std::string>(), to, by, at));
    c["status"] = to;
    c["revision"] = revision;
}

json entity(const std::string& id, const std::string& kind) {
    return json{{"id", id},
                {"kind", kind},
                {"names", json::array({{{"form", "Testname"},
                                        {"type", "endonym"},
                                        {"language", "und"},
                                        {"sources", json::array({{{"source", "test_archive_doc"}, {"locator", {{"document", "doc 3"}}}}})}}})}};
}

json research_json(std::vector<json> claims, std::vector<json> entities = {}) {
    if (entities.empty()) {
        entities = {entity("test.polity_a", "confederation"), entity("test.community_b", "community_without_permanent_center")};
    }
    return json{{"schema", "aeternum-research/1"}, {"region", "synthetic test region"}, {"entities", entities}, {"claims", claims}};
}

ResearchFile research_of(const json& j, geo::IssueLog& log) {
    auto f = parse_research(j.dump(), "research", log);
    EXPECT_TRUE(f.has_value());
    return f.value_or(ResearchFile{});
}

geo::IssueLog check(const json& research, const json& registry = registry_json(), std::set<std::string> provinces = {}) {
    geo::IssueLog log;
    const Registry reg = registry_of(registry);
    const ResearchFile file = research_of(research, log);
    validate_research({file}, reg, provinces, today(), log);
    return log;
}

std::string first_message(const geo::IssueLog& log) { return log.items().empty() ? "" : log.items().front().message; }

}  // namespace

// --- 1-4: sources ------------------------------------------------------------------

TEST(HistoricalResearch51, P51_01_SourceWithCompleteMetadata) {
    const auto log = check_registry(registry_json());
    EXPECT_EQ(log.error_count(), 0u) << first_message(log);
    const Registry r = registry_of(registry_json());
    const Source* m = r.find("test_monograph");
    ASSERT_NE(m, nullptr);
    EXPECT_EQ(m->source_class, SourceClass::Secondary);
    EXPECT_EQ(m->medium, Medium::Print);
    EXPECT_EQ(m->isbn, "978-0-00-000000-2");
    EXPECT_EQ(m->languages, std::vector<std::string>{"it"});
    const Source* a = r.find("test_archive_doc");
    ASSERT_NE(a, nullptr);
    ASSERT_TRUE(a->archive.has_value());
    EXPECT_EQ(a->archive->shelfmark, "T-001");
    EXPECT_EQ(r.find("test_article")->depends_on, std::vector<std::string>{"test_monograph"});
}

TEST(HistoricalResearch51, P51_02_PrintSourceWithoutIdentifiersButWithPaperReferences) {
    json print = source("test_print_plain", "primary", "chronicle", "print");  // no URL, ISBN or DOI
    EXPECT_EQ(check_registry(registry_json({print})).error_count(), 0u);
    json archival = source("test_archival_bad", "primary", "archival_document", "archival");  // no institution
    EXPECT_EQ(check_registry(registry_json({archival})).count("registry.archive"), 1u);
    json isbn = source("test_bad_isbn", "secondary", "monograph", "print");
    isbn["isbn"] = "978-0-00-000000-3";  // wrong check digit
    EXPECT_EQ(check_registry(registry_json({isbn})).count("registry.bad_isbn"), 1u);
    json wrong_type = source("test_wrong_type", "support", "chronicle", "print");
    EXPECT_EQ(check_registry(registry_json({wrong_type})).count("registry.bad_source_type"), 1u);
    EXPECT_TRUE(is_valid_isbn("0-00-000000-0"));
    EXPECT_TRUE(is_valid_isbn("9780000000002"));
    EXPECT_FALSE(is_valid_isbn("12345"));
}

TEST(HistoricalResearch51, P51_03_DigitalSourceWithUrl) {
    json digital = source("test_web", "institutional", "library", "digital");
    digital["doi"] = "10.5555/test.0002";
    digital["languages"] = json::array({"en", "zh-Hant", "nah"});
    EXPECT_EQ(check_registry(registry_json({digital})).error_count(), 0u);
    json no_url = source("test_no_url", "support", "dataset", "digital");
    no_url.erase("url");
    EXPECT_EQ(check_registry(registry_json({no_url})).count("schema.required"), 1u) << "a digital source needs a URL";
    json bad = source("test_bad_ids", "support", "dataset", "digital");
    bad["doi"] = "doi:10.5555/x";
    bad["languages"] = json::array({"Italian"});
    const auto log = check_registry(registry_json({bad}));
    EXPECT_EQ(log.count("registry.bad_doi"), 1u);
    EXPECT_EQ(log.count("registry.bad_language"), 1u);
}

TEST(HistoricalResearch51, P51_04_SourceWithoutAVerifiableLicence) {
    // Facts read from a source whose licence is unknown: allowed (consultation).
    EXPECT_EQ(check(research_json({claim()})).error_count(), 0u);
    // Copying its material into AETERNUM: refused until the licence is verified.
    json copying = claim();
    copying["incorporates_material"] = true;
    EXPECT_EQ(check(research_json({copying})).count("research.unlicensed_material"), 1u);
    json from_dataset = claim();
    from_dataset["incorporates_material"] = true;
    from_dataset["sources"] = json::array({{{"source", "test_dataset"}, {"locator", {{"resource_id", "row 4"}}}}});
    EXPECT_EQ(check(research_json({from_dataset})).count("research.unlicensed_material"), 0u) << "CC0, verified";
}

// --- 5-7: claims and their sources --------------------------------------------------

TEST(HistoricalResearch51, P51_05_ClaimLinkedToAValidSource) {
    const auto log = check(research_json({claim()}));
    EXPECT_EQ(log.error_count(), 0u) << first_message(log);
    EXPECT_EQ(log.warning_count(), 0u) << first_message(log);
}

TEST(HistoricalResearch51, P51_06_ClaimWithoutSource) {
    json c = claim();
    c["sources"] = json::array();
    EXPECT_EQ(check(research_json({c})).count("research.no_sources"), 1u);
    json draft = claim();
    draft["sources"] = json::array();
    draft["status"] = "draft";
    draft["revision"] = 1;
    draft["history"] = json::array({event(1, "draft", "draft", "github:author", "2026-12-01", "created")});
    const auto log = check(research_json({draft}));
    EXPECT_EQ(log.error_count(), 0u) << "a draft may still lack sources: " << first_message(log);
    EXPECT_EQ(log.count("research.no_sources"), 1u) << "as a warning";
}

TEST(HistoricalResearch51, P51_07_ClaimCitingAnUnknownSourceId) {
    json c = claim();
    c["sources"][0]["source"] = "test_does_not_exist";
    EXPECT_EQ(check(research_json({c})).count("research.unknown_source"), 1u);
}

// --- 8-9: time -----------------------------------------------------------------------

TEST(HistoricalResearch51, P51_08_PrecisePeriod) {
    json c = claim();
    c["period"] = {{"from", "1444-01-01"}, {"to", "1444-01-01"}, {"precision", "day"}, {"event_date", "1444-01-01"}};
    EXPECT_EQ(check(research_json({c})).error_count(), 0u);
    c["period"]["to"] = "1444";  // written as a year while the precision says day
    EXPECT_EQ(check(research_json({c})).count("research.bad_period"), 1u);
}

TEST(HistoricalResearch51, P51_09_UncertainPeriod) {
    json c = claim();
    c["period"] = {{"from", "1440"}, {"to", "1460"}, {"precision", "approximate"}, {"earliest", "1430"}, {"latest", "1470"},
                   {"note", "synthetic: known only from a later source"}};
    EXPECT_EQ(check(research_json({c})).error_count(), 0u);
    c["period"] = {{"precision", "unknown"}, {"earliest", "1400"}, {"latest", "1500"}};
    EXPECT_EQ(check(research_json({c})).error_count(), 0u) << "only bounds, no invented dates";
    c["period"] = {{"from", "1460"}, {"to", "1440"}, {"precision", "year"}, {"earliest", "1465"}};
    EXPECT_EQ(check(research_json({c})).count("research.bad_period"), 2u) << "from after to; earliest after from";
    c["period"] = {{"from", "1440"}, {"precision", "unknown"}};
    EXPECT_EQ(check(research_json({c})).count("research.bad_period"), 1u) << "unknown precision with an exact date";
    c.erase("period");
    EXPECT_EQ(check(research_json({c})).count("research.no_period"), 1u);
}

// --- 10-12: several sources, controversies, confidence ------------------------------

TEST(HistoricalResearch51, P51_10_ClaimWithSeveralSources) {
    json c = claim();
    c["sources"] = json::array({{{"source", "test_monograph"}, {"locator", {{"page", "12"}}}},
                                {{"source", "test_archive_doc"}, {"locator", {{"shelfmark", "T-001"}}}}});
    c["confidence"]["overall"] = "high";
    auto log = check(research_json({c}));
    EXPECT_EQ(log.error_count(), 0u) << first_message(log);
    EXPECT_EQ(log.count("research.dependent_sources"), 0u) << "two independent sources";
    c["sources"][1] = {{"source", "test_article"}, {"locator", {{"page", "4"}}}};
    log = check(research_json({c}));
    EXPECT_EQ(log.count("research.dependent_sources"), 1u) << "the article repeats the monograph";
}

TEST(HistoricalResearch51, P51_11_ControversialClaim) {
    json c = claim();
    c["category"] = "reconstruction";
    c["alternatives"] = json::array({{{"id", "b"},
                                      {"summary", "SYNTHETIC alternative reading"},
                                      {"sources", json::array({{{"source", "test_archive_doc"}, {"locator", {{"document", "doc 9"}}}}})},
                                      {"method", "synthetic: reads the document literally"}}});
    c["controversy"] = {{"status", "open"},
                        {"reasons", "synthetic: two readings of one document"},
                        {"unknowns", "synthetic: the author of the document"}};
    step(c, "disputed", "github:author");
    auto log = check(research_json({c}));
    EXPECT_EQ(log.error_count(), 0u) << first_message(log);

    json no_controversy = c;
    no_controversy.erase("controversy");
    EXPECT_GE(check(research_json({no_controversy})).count("research.bad_controversy"), 1u);
    json no_alternative = c;
    no_alternative["alternatives"] = json::array();
    EXPECT_GE(check(research_json({no_alternative})).count("research.bad_controversy"), 1u);
    json consensus = claim();
    consensus["alternatives"] = c["alternatives"];
    consensus["controversy"] = {{"status", "consensus"}, {"reasons", "synthetic"}};
    EXPECT_EQ(check(research_json({consensus})).count("research.bad_controversy"), 1u) << "a consensus is described";
}

TEST(HistoricalResearch51, P51_12_InsufficientConfidence) {
    json gap = claim();
    gap["category"] = "unknown";
    gap["information_type"] = "ruler";
    gap["sources"] = json::array();
    gap["confidence"]["overall"] = "insufficient";
    step(gap, "approved_for_integration", "github:reviewer");
    auto log = check(research_json({gap}));
    EXPECT_EQ(log.error_count(), 0u) << "an explicit gap can be integrated as a gap: " << first_message(log);

    json documented = claim();
    documented["confidence"]["overall"] = "insufficient";
    step(documented, "documented", "github:reviewer");
    EXPECT_EQ(check(research_json({documented})).count("research.insufficient"), 1u);

    json hypothesis = claim();
    hypothesis["category"] = "hypothesis";
    EXPECT_EQ(check(research_json({hypothesis})).count("research.confidence_category"), 1u) << "medium is too much";
    EXPECT_FALSE(parse_confidence("87%").has_value()) << "no invented percentages";
}

// --- 13-14: territory -------------------------------------------------------------------

TEST(HistoricalResearch51, P51_13_ReconstructionOverSeveralProvinces) {
    const std::set<std::string> map{"test_p1", "test_p2", "test_p3"};
    json c = claim();
    c["category"] = "territorial_inference";
    c["information_type"] = "territorial_extent";
    c["method"] = "synthetic: distribution of finds";
    c["area"] = "synthetic coastal plain";
    c["provinces"] = json::array({{{"province", "test_p1"}, {"fit", "exact"}}, {{"province", "test_p2"}, {"fit", "partial"}}});
    c["territory"] = {{"relation", "sovereignty"}, {"exclusive", false}, {"localization", "approximate"}, {"boundary", "fuzzy"}};
    auto log = check(research_json({c}), registry_json(), map);
    EXPECT_EQ(log.error_count(), 0u) << first_message(log);

    json unknown = c;
    unknown["provinces"].push_back({{"province", "test_p9"}, {"fit", "uncertain"}});
    EXPECT_EQ(check(research_json({unknown}), registry_json(), map).count("research.unknown_province"), 1u);
    json forced = c;
    forced["territory"]["localization"] = "regional";
    EXPECT_EQ(check(research_json({forced}), registry_json(), map).count("research.forced_mapping"), 1u)
        << "a regional description is not mapped exactly onto a province";
    json bare = c;
    bare.erase("territory");
    EXPECT_EQ(check(research_json({bare}), registry_json(), map).count("research.no_territory"), 1u);
}

TEST(HistoricalResearch51, P51_14_NonExclusiveTerritorialRelations) {
    json tribute = claim("test.claim.tribute", "test.polity_a");
    tribute["category"] = "reconstruction";
    tribute["information_type"] = "territorial_relation";
    tribute["provinces"] = json::array({{{"province", "test_p1"}, {"fit", "approximate"}}});
    tribute["territory"] = {{"relation", "tributary"}, {"exclusive", false}, {"localization", "approximate"},
                            {"boundary", "unknown"}, {"overlaps", json::array({"test.community_b"})}};
    json seasonal = claim("test.claim.seasonal", "test.community_b");
    seasonal["category"] = "reconstruction";
    seasonal["information_type"] = "territorial_relation";
    seasonal["provinces"] = json::array({{{"province", "test_p1"}, {"fit", "approximate"}}});
    seasonal["territory"] = {{"relation", "seasonal_use"}, {"exclusive", false}, {"localization", "regional"},
                             {"boundary", "fuzzy"}, {"overlaps", json::array({"test.polity_a"})}};
    auto log = check(research_json({tribute, seasonal}), registry_json(), {"test_p1"});
    EXPECT_EQ(log.error_count(), 0u) << "two relations on one area are allowed: " << first_message(log);
    tribute["territory"]["exclusive"] = true;
    EXPECT_EQ(check(research_json({tribute, seasonal}), registry_json(), {"test_p1"}).count("research.exclusive_relation"), 1u);
    EXPECT_TRUE(is_non_exclusive(TerritorialRelation::Contested));
    EXPECT_FALSE(is_non_exclusive(TerritorialRelation::Sovereignty));
}

// --- 15-16: updates without silent overwrites ----------------------------------------

TEST(HistoricalResearch51, P51_15_UpdatedSource) {
    json second = source("test_monograph_2nd", "secondary", "monograph", "print");
    second["edition"] = "2";
    second["supersedes"] = "test_monograph";
    const json registry = registry_json({second});
    EXPECT_EQ(check_registry(registry).error_count(), 0u);
    EXPECT_EQ(check(research_json({claim()}), registry).count("research.older_edition"), 1u)
        << "the claim still cites the first edition: a warning, not a silent change";
    json updated = claim();
    updated["sources"][0]["source"] = "test_monograph_2nd";
    EXPECT_EQ(check(research_json({updated}), registry).count("research.older_edition"), 0u);
    json dangling = source("test_dangling", "secondary", "monograph", "print");
    dangling["supersedes"] = "test_missing";
    EXPECT_EQ(check_registry(registry_json({dangling})).count("registry.bad_reference"), 1u);
}

TEST(HistoricalResearch51, P51_16_EditingAClaimKeepsItsHistory) {
    geo::IssueLog parse_log;
    const ResearchFile before = research_of(research_json({claim()}), parse_log);

    json edited = claim();
    edited["summary"] = "SYNTHETIC TEST CLAIM, corrected";
    step(edited, "researching", "github:author", "2026-12-06");  // a content revision with its reason
    geo::IssueLog log;
    compare_research_versions(before, research_of(research_json({edited}), parse_log), log);
    EXPECT_EQ(log.error_count(), 0u) << first_message(log);
    EXPECT_EQ(check(research_json({edited})).error_count(), 0u);

    json silent = claim();
    silent["summary"] = "SYNTHETIC TEST CLAIM, overwritten";
    geo::IssueLog silent_log;
    compare_research_versions(before, research_of(research_json({silent}), parse_log), silent_log);
    EXPECT_EQ(silent_log.count("research.silent_change"), 1u);

    json rewritten = edited;
    rewritten["history"][0]["note"] = "changed afterwards";
    geo::IssueLog rewritten_log;
    compare_research_versions(before, research_of(research_json({rewritten}), parse_log), rewritten_log);
    EXPECT_EQ(rewritten_log.count("research.history_rewritten"), 1u);

    geo::IssueLog deleted_log;
    compare_research_versions(before, research_of(research_json({}), parse_log), deleted_log);
    EXPECT_EQ(deleted_log.count("research.claim_deleted"), 1u);

    // A verified claim is not edited in place: it goes back through needs_revision.
    json documented = claim();
    step(documented, "documented", "github:reviewer");
    step(documented, "documented", "github:author", "2026-12-07");
    EXPECT_EQ(check(research_json({documented})).count("research.bad_transition"), 1u);

    // Replacing a claim keeps the old one, pointing to the new one.
    json old_claim = claim();
    step(old_claim, "documented", "github:reviewer");
    step(old_claim, "superseded", "github:reviewer", "2026-12-08");
    old_claim["superseded_by"] = "test.claim.2";
    const auto replaced = check(research_json({old_claim, claim("test.claim.2")}));
    EXPECT_EQ(replaced.error_count(), 0u) << first_message(replaced);
    old_claim["superseded_by"] = "test.claim.missing";
    EXPECT_EQ(check(research_json({old_claim, claim("test.claim.2")})).count("research.superseded"), 1u);
}

// --- rules that keep the labels honest --------------------------------------------------

TEST(HistoricalResearch51, P51_17_AnApproximationIsNeverADocumentedFact) {
    json approximation = claim();
    approximation["category"] = "approximation";
    approximation["notes"] = "synthetic: the map has one province where the society used several";
    step(approximation, "documented", "github:reviewer");
    const auto log = check(research_json({approximation}));
    EXPECT_EQ(log.count("research.presented_as_fact"), 1u);
    EXPECT_EQ(log.count("research.bad_transition"), 1u);
    EXPECT_FALSE(is_research_transition_allowed(ResearchStatus::Researching, ResearchStatus::ReconstructionVerified,
                                                EpistemicCategory::Hypothesis));
    EXPECT_TRUE(is_research_transition_allowed(ResearchStatus::Researching, ResearchStatus::ApprovedForIntegration,
                                               EpistemicCategory::Approximation));
    EXPECT_FALSE(is_research_transition_allowed(ResearchStatus::Superseded, ResearchStatus::Researching,
                                                EpistemicCategory::Documented));
}

TEST(HistoricalResearch51, P51_18_OnlyPeopleVerifyAndMajorClaimsNeedASecondPerson) {
    json by_assistant = claim();
    step(by_assistant, "documented", "assistant:claude");
    EXPECT_EQ(check(research_json({by_assistant})).count("research.not_human"), 1u);

    json major = claim();
    major["importance"] = "major";
    step(major, "documented", "github:reviewer");
    step(major, "approved_for_integration", "github:reviewer", "2026-12-09");
    EXPECT_EQ(check(research_json({major})).count("research.not_independent"), 1u);
    major["history"].back()["by"] = "github:second-reviewer";
    EXPECT_EQ(check(research_json({major})).error_count(), 0u) << "approved by a second person";
}

TEST(HistoricalResearch51, P51_19_NamesAreDocumentedNotInvented) {
    json e = entity("test.polity_a", "confederation");
    e["names"].push_back({{"form", "Outsidername"},
                          {"type", "exonym"},
                          {"language", "es"},
                          {"period", {{"from", "1520"}, {"precision", "year"}}},
                          {"sources", json::array({{{"source", "test_monograph"}, {"locator", {{"page", "40"}}}}})}});
    e["names"].push_back({{"form", "Test Confederation"}, {"type", "game_convention"},
                          {"rationale", "synthetic: the endonym is recorded only in a later source"}});
    const json entities{e, entity("test.community_b", "community_without_permanent_center")};
    EXPECT_EQ(check(research_json({claim()}, entities)).error_count(), 0u);

    json invented = e;
    invented["names"][0]["meaning"] = "people of the river";
    invented["names"][0]["sources"] = json::array();
    EXPECT_EQ(check(research_json({claim()}, {invented, entities[1]})).count("research.invented_etymology"), 1u);
    json no_reason = e;
    no_reason["names"][2].erase("rationale");
    no_reason["names"][1].erase("language");
    EXPECT_EQ(check(research_json({claim()}, {no_reason, entities[1]})).count("research.bad_name"), 2u);
}

TEST(HistoricalResearch51, P51_20_GameValuesMustAgreeWithTheirResearch) {
    json approximation = claim("test.claim.approx");
    approximation["category"] = "approximation";
    approximation["notes"] = "synthetic";
    json documented = claim("test.claim.doc");
    geo::IssueLog log;
    const ResearchFile research = research_of(research_json({approximation, documented}), log);

    const auto game = [](const std::string& kind, const std::string& research_id, const std::string& valid_from,
                         const std::string& distribution) {
        json g{{"schema", "aeternum-provenance/1"},
               {"dataset", "campaign:test"},
               {"target", "data/campaigns/test/campaign.json"},
               {"distribution", distribution},
               {"claims", json::array({{{"id", "test.game.1"},
                                        {"subject", "province:test_p1"},
                                        {"field", "owner"},
                                        {"kind", kind},
                                        {"valid_from", valid_from},
                                        {"research", json::array({research_id})},
                                        {"review", {{"status", "draft"}, {"history", json::array()}}}}})}};
        geo::IssueLog parse_log;
        return parse_provenance(g.dump(), "prov", parse_log).value();
    };
    const auto links = [&research](const ProvenanceFile& f) {
        geo::IssueLog l;
        validate_research_links(f, {research}, l);
        return l;
    };
    EXPECT_EQ(links(game("attested", "test.claim.approx", "1444", "development")).count("research.link_kind"), 1u)
        << "an approximation shipped as a documented fact";
    const auto fine = links(game("interpretation", "test.claim.doc", "1444", "development"));
    EXPECT_EQ(fine.error_count(), 0u) << first_message(fine);
    EXPECT_EQ(fine.count("research.link_not_approved"), 1u) << "a warning in development";
    EXPECT_EQ(links(game("interpretation", "test.claim.doc", "1444", "official")).count("research.link_not_approved"), 1u);
    EXPECT_TRUE(links(game("interpretation", "test.claim.doc", "1444", "official")).has_errors());
    EXPECT_EQ(links(game("interpretation", "test.claim.doc", "1500", "development")).count("research.link_period"), 1u)
        << "information of 1440-1450 is not moved to 1500";
    EXPECT_EQ(links(game("interpretation", "test.claim.none", "1444", "development")).count("research.link_unknown"), 1u);
}

TEST(HistoricalResearch51, P51_21_EntitiesAreNotOnlyStates) {
    for (const char* kind : {"confederation", "customary_system", "community_organization", "decentralized_polity",
                             "shared_authority", "community_without_permanent_center", "empire"}) {
        EXPECT_EQ(check(research_json({claim()}, {entity("test.polity_a", kind)})).count("research.bad_entity_kind"), 0u) << kind;
    }
    EXPECT_EQ(check(research_json({claim()}, {entity("test.polity_a", "nation_state")})).count("research.bad_entity_kind"), 1u);
    EXPECT_EQ(check(research_json({claim("test.claim.x", "test.nobody")})).count("research.unknown_subject"), 1u);
}

TEST(HistoricalResearch51, P51_22_TheCheckedInResearchLayerIsValidAndNothingIsApproved) {
    // Phase 5.1 added no research data; phase 5.2 added the census (draft and researching records only).
    ValidationOptions o;
    o.today = "2026-12-16";
    const RepositoryReport report = validate_repository(test::source_dir(), o);
    EXPECT_EQ(report.log.error_count(), 0u) << first_message(report.log);
    bool reported = false;
    for (const std::string& line : report.summary) {
        reported |= line.rfind("research: ", 0) == 0 && line.find("(0 approved for integration)") != std::string::npos;
    }
    EXPECT_TRUE(reported) << "no research claim is approved without a person";
}

// Phase 5.2: census and preliminary classification of the provinces without an owner.
//
// Two kinds of tests: the checked-in census (data/history/research/census_1444_*.json)
// against the real 1444 scenario, and the rules on SYNTHETIC records (provinces
// p_a, p_b, p_c; sources, entities and claims are test data, not history).

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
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

// --- the checked-in census ---------------------------------------------------

std::string read_text(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}

std::vector<std::filesystem::path> census_paths() {
    std::vector<std::filesystem::path> out;
    for (const auto& e : std::filesystem::directory_iterator(test::source_dir() / "data/history/research")) {
        if (e.path().filename().string().rfind("census_1444_", 0) == 0) out.push_back(e.path());
    }
    std::sort(out.begin(), out.end());
    return out;
}

std::vector<ResearchFile> checked_in(geo::IssueLog& log) {
    std::vector<ResearchFile> files;
    for (const auto& p : census_paths()) {
        if (auto f = load_research(p, log)) files.push_back(std::move(*f));
    }
    return files;
}

// Province -> owner ("" = none) of the 1444 scenario.
std::map<std::string, std::string> scenario_owners() {
    const json c = json::parse(read_text(test::source_dir() / "data/campaigns/world_1444/campaign.json"));
    std::map<std::string, std::string> out;
    for (const auto& [id, p] : c["provinces"].items()) out[id] = p.value("owner", "");
    return out;
}

// --- synthetic records ---------------------------------------------------------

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
                                {"historical_period", {{"from", "1400"}, {"to", "1500"}}},
                                {"geographic_coverage", "test region"},
                                {"usage", "candidate"},
                                {"review", {{"status", "draft"}, {"history", json::array()}}}}})}};
    geo::IssueLog log;
    auto parsed = parse_registry(r.dump(), "registry", log);
    EXPECT_TRUE(parsed.has_value());
    return parsed.value_or(Registry{});
}

json event(int revision, const std::string& from, const std::string& to, const std::string& by,
           const std::string& at = "2026-12-02") {
    return json{{"revision", revision}, {"from", from}, {"to", to}, {"by", by}, {"at", at}, {"note", "synthetic step"}};
}

json entity(const std::string& id, const std::string& kind) {
    return json{{"id", id},
                {"kind", kind},
                {"names", json::array({{{"form", "Test"}, {"type", "game_convention"}, {"rationale", "synthetic"}}})}};
}

// A claim under research about the given provinces.
json claim(const std::string& id, const std::string& subject, std::vector<std::string> provinces,
           const std::string& localization = "approximate", const std::string& fit = "approximate") {
    json links = json::array();
    for (const std::string& p : provinces) links.push_back({{"province", p}, {"fit", fit}});
    return json{{"id", id},
                {"summary", "SYNTHETIC TEST CLAIM, not a historical statement"},
                {"subject", subject},
                {"information_type", "territorial_relation"},
                {"category", "reconstruction"},
                {"period", {{"from", "1440"}, {"to", "1450"}, {"precision", "year"}}},
                {"provinces", links},
                {"territory", {{"relation", "inhabited"}, {"localization", localization}, {"boundary", "unknown"}}},
                {"sources", json::array({{{"source", "test_src"}, {"locator", {{"page", "1"}}}}})},
                {"confidence", {{"overall", "medium"}}},
                {"status", "researching"},
                {"revision", 2},
                {"history", json::array({event(1, "draft", "draft", "github:author", "2026-12-01"),
                                         event(2, "draft", "researching", "github:author")})}};
}

json absence_claim(const std::string& id, const std::string& province) {
    json c = claim(id, "test.place", {province}, "precise", "exact");
    c["information_type"] = "human_presence";
    c["territory"]["relation"] = "undocumented";
    return c;
}

// An inhabited province without an identified polity, resting on claim c.people.
json record(const std::string& province = "p_a") {
    return json{{"province", province},
                {"geography", {{"continent", "africa"}, {"macroregion", "test_macro"}, {"subregion", "test_sub"}}},
                {"classifications", json::array({{{"category", "inhabited_no_identified_polity"}, {"claims", {"c.people"}}}})},
                {"presence", {{"status", "probable"}, {"claims", {"c.people"}}}},
                {"precision", "approximate_area"},
                {"confidence", "medium"},
                {"research_needs", "synthetic: everything"},
                {"status", "draft"},
                {"revision", 1},
                {"history", json::array({event(1, "draft", "draft", "github:author", "2026-12-01")})}};
}

json undocumented(const std::string& province) {
    json r = record(province);
    r["classifications"] = json::array({{{"category", "undocumented"}, {"claims", json::array()}}});
    r["presence"] = {{"status", "not_verified"}, {"claims", json::array()}};
    r["precision"] = "uncertain";
    r["confidence"] = "insufficient";
    r["gaps"] = "synthetic: no source studied";
    return r;
}

json file_json(std::vector<json> census, std::vector<json> claims = {}) {
    if (claims.empty()) claims = {claim("c.people", "test.people", {"p_a", "p_b", "p_c"})};
    return json{{"schema", "aeternum-research/1"},
                {"region", "synthetic census"},
                {"entities", json::array({entity("test.people", "people"), entity("test.polity", "regional_authority"),
                                          entity("test.kingdom", "kingdom"), entity("test.place", "territory")})},
                {"claims", claims},
                {"census", census}};
}

ResearchFile parse_file(const json& j, geo::IssueLog& log, const std::string& path = "census") {
    auto f = parse_research(j.dump(), path, log);
    EXPECT_TRUE(f.has_value());
    return f.value_or(ResearchFile{});
}

const std::set<std::string> kKnown{"p_a", "p_b", "p_c", "p_owned"};
const std::set<std::string> kTargets{"p_a", "p_b", "p_c"};

// Validation of one synthetic file; coverage only when asked (the other records are absent).
geo::IssueLog check(const json& j, bool coverage = false) {
    geo::IssueLog log;
    const ResearchFile f = parse_file(j, log);
    validate_research({f}, registry(), kKnown, today(), log);
    if (coverage) validate_census_coverage({f}, kTargets, kKnown, log);
    return log;
}

std::string first(const geo::IssueLog& log) { return log.items().empty() ? "" : log.items().front().message; }

}  // namespace

// 1-2. Every province without an owner is censused, and only those.
TEST(ProvinceCensus52, P52_01_EveryTargetProvinceHasARecord) {
    geo::IssueLog log;
    const auto files = checked_in(log);
    ASSERT_EQ(log.error_count(), 0u) << first(log);
    std::set<std::string> targets, known, censused;
    for (const auto& [id, owner] : scenario_owners()) {
        known.insert(id);
        if (owner.empty()) targets.insert(id);
    }
    EXPECT_EQ(targets.size(), 1217u) << "the roadmap figure, verified against the scenario";
    for (const ResearchFile& f : files) {
        for (const CensusRecord& r : f.census) censused.insert(r.province);
    }
    EXPECT_EQ(censused, targets);
    validate_census_coverage(files, targets, known, log);
    EXPECT_EQ(log.error_count(), 0u) << first(log);
}

TEST(ProvinceCensus52, P52_02_RecordsMatchTheScenarioIds) {
    const auto owners = scenario_owners();
    geo::IssueLog log;
    std::size_t records = 0;
    for (const ResearchFile& f : checked_in(log)) {
        for (const CensusRecord& r : f.census) {
            ++records;
            const auto it = owners.find(r.province);
            ASSERT_NE(it, owners.end()) << r.province << " is not a province of the scenario";
            EXPECT_TRUE(it->second.empty()) << r.province << " has an owner";
        }
    }
    EXPECT_EQ(records, 1217u);
}

// 3. No province twice.
TEST(ProvinceCensus52, P52_03_DuplicateRecordsAreRejected) {
    geo::IssueLog log;
    const ResearchFile a = parse_file(file_json({record("p_a")}), log, "a.json");
    json other = file_json({record("p_a")});
    other["claims"] = json::array();
    other["entities"] = json::array();
    const ResearchFile b = parse_file(other, log, "b.json");
    validate_census_coverage({a, b}, kTargets, kKnown, log);
    EXPECT_EQ(log.count("census.duplicate"), 1u);
}

// 4. A record about a province that does not exist, or that has an owner.
TEST(ProvinceCensus52, P52_04_RecordsForUnknownOrOwnedProvincesAreRejected) {
    json ghost = record("p_ghost");
    EXPECT_EQ(check(file_json({ghost})).count("census.unknown_province"), 1u);
    json owned = undocumented("p_owned");
    geo::IssueLog log = check(file_json({owned}), true);
    EXPECT_EQ(log.count("census.not_target"), 1u);
}

// 5. A forgotten province is an error, never a silent gap.
TEST(ProvinceCensus52, P52_05_ForgottenProvincesAreReported) {
    const geo::IssueLog log = check(file_json({record("p_a"), undocumented("p_b")}), true);
    EXPECT_EQ(log.count("census.missing"), 1u) << "p_c";
}

// 6. Closed list of categories; incompatible combinations refused.
TEST(ProvinceCensus52, P52_06_ClassificationsAreValid) {
    EXPECT_EQ(check(file_json({record()})).error_count(), 0u) << first(check(file_json({record()})));
    json bad = record();
    bad["classifications"][0]["category"] = "tribe";
    EXPECT_EQ(check(file_json({bad})).count("census.bad_category"), 1u);
    json both = record();
    both["classifications"].push_back({{"category", "undocumented"}, {"claims", json::array()}});
    EXPECT_EQ(check(file_json({both})).count("census.contradiction"), 1u);
    json empty = record();
    empty["classifications"] = json::array();
    EXPECT_EQ(check(file_json({empty})).count("census.no_classification"), 1u);
}

// 7. The census is part of aeternum-research/1: same parser, same unknown-field rule.
TEST(ProvinceCensus52, P52_07_TheCensusIsPartOfTheResearchSchema) {
    geo::IssueLog log;
    json j = file_json({record()});
    j["census"][0]["owner"] = "XXX";
    const ResearchFile f = parse_file(j, log);
    EXPECT_EQ(f.census.size(), 1u);
    EXPECT_EQ(log.count("schema.unknown_field"), 1u) << "a census record has no owner field";
    json no_census = file_json({});
    no_census.erase("census");
    EXPECT_EQ(check(no_census).error_count(), 0u) << "the census section is optional";
}

// 8. References to claims resolve, and name this very province.
TEST(ProvinceCensus52, P52_08_ClaimReferencesResolve) {
    json missing = record();
    missing["classifications"][0]["claims"] = {"c.nowhere"};
    EXPECT_GE(check(file_json({missing})).count("census.unknown_claim"), 1u);
    json elsewhere = record("p_c");
    const json claims = json::array({claim("c.people", "test.people", {"p_a", "p_b"})});
    EXPECT_EQ(check(file_json({elsewhere}, {claims[0]})).count("census.claim_elsewhere"), 2u)
        << "classification and presence both cite a claim about other provinces";
}

// 9. An approximation of the game is never evidence about the past.
TEST(ProvinceCensus52, P52_09_AnApproximationIsNotEvidence) {
    json c = claim("c.people", "test.people", {"p_a"});
    c["category"] = "approximation";
    c["notes"] = "synthetic approximation";
    EXPECT_EQ(check(file_json({record()}, {c})).count("census.not_evidence"), 1u);
    json h = claim("c.people", "test.people", {"p_a"});
    h["category"] = "hypothesis";
    h["confidence"]["overall"] = "low";
    json r = record();
    r["confidence"] = "medium";
    EXPECT_GE(check(file_json({r}, {h})).count("census.confidence"), 1u) << "hypotheses give at most low confidence";
}

// 10. Several forms of organisation in one province, each with its own evidence.
TEST(ProvinceCensus52, P52_10_MultipleClassifications) {
    json r = record();
    r["classifications"].push_back({{"category", "distinct_authority"}, {"claims", {"c.polity"}}});
    const std::vector<json> claims{claim("c.people", "test.people", {"p_a"}), claim("c.polity", "test.polity", {"p_a"})};
    const geo::IssueLog ok = check(file_json({r}, claims));
    EXPECT_EQ(ok.error_count(), 0u) << first(ok);
    json wrong = record();
    wrong["classifications"].push_back({{"category", "indigenous_kingdom_or_empire"}, {"claims", {"c.polity"}}});
    EXPECT_EQ(check(file_json({wrong}, claims)).count("census.subject_kind"), 1u)
        << "a regional authority is not evidence of a kingdom";
    json twice = record();
    twice["classifications"].push_back(twice["classifications"][0]);
    EXPECT_EQ(check(file_json({twice})).count("census.duplicate_category"), 1u);
}

// 11. Documented absence is not missing information.
TEST(ProvinceCensus52, P52_11_AbsenceIsDocumentedNotInferred) {
    json silent = undocumented("p_a");
    silent["presence"]["status"] = "absence_documented";
    EXPECT_EQ(check(file_json({silent})).count("census.presence"), 1u) << "no sources is not 'uninhabited'";

    json g = record();
    g["classifications"] = json::array({{{"category", "documented_uninhabited"}, {"claims", {"c.absent"}}}});
    g["presence"] = {{"status", "absence_documented"}, {"claims", {"c.absent"}}};
    g["precision"] = "province";
    const json checked = absence_claim("c.absent", "p_a");
    EXPECT_EQ(check(file_json({g}, {checked})).error_count(), 0u) << first(check(file_json({g}, {checked})));
    json draft = absence_claim("c.absent", "p_a");
    draft["status"] = "draft";
    draft["revision"] = 1;
    draft["history"] = json::array({event(1, "draft", "draft", "github:author", "2026-12-01")});
    EXPECT_EQ(check(file_json({g}, {draft})).count("census.weak_absence"), 1u) << "an absence nobody checked";
    json weak = absence_claim("c.absent", "p_a");
    weak["confidence"]["overall"] = "low";
    EXPECT_GE(check(file_json({g}, {weak})).count("census.weak_absence"), 1u);
    EXPECT_EQ(check(file_json({undocumented("p_a")})).error_count(), 0u) << "unknown is a valid answer";
}

// 12. A record is never more precise than its sources.
TEST(ProvinceCensus52, P52_12_GeographicPrecisionFollowsTheSources) {
    const json regional = claim("c.people", "test.people", {"p_a", "p_b"}, "regional", "uncertain");
    json r = record();
    r["precision"] = "province";
    EXPECT_EQ(check(file_json({r}, {regional})).count("census.precision"), 1u);
    r["precision"] = "macroregion";
    r["confidence"] = "medium";
    EXPECT_EQ(check(file_json({r}, {regional})).error_count(), 0u);
    r["presence"]["status"] = "documented";
    EXPECT_EQ(check(file_json({r}, {regional})).count("census.presence_precision"), 1u)
        << "people in a region are not documented in each province";
    const json located = claim("c.people", "test.people", {"p_a"}, "approximate", "partial");
    r["precision"] = "approximate_area";
    EXPECT_EQ(check(file_json({r}, {located})).error_count(), 0u);
}

// 13. Controversies and alternatives are kept.
TEST(ProvinceCensus52, P52_13_ControversiesAndAlternativesAreKept) {
    json r = record();
    r["alternatives"] = json::array({{{"category", "distinct_authority"}, {"claims", {"c.polity"}}, {"note", "other reading"}}});
    r["controversy"] = {{"status", "open"}, {"reasons", "synthetic disagreement"}};
    const std::vector<json> claims{claim("c.people", "test.people", {"p_a"}), claim("c.polity", "test.polity", {"p_a"})};
    EXPECT_EQ(check(file_json({r}, claims)).error_count(), 0u) << first(check(file_json({r}, claims)));
    geo::IssueLog log;
    const ResearchFile f = parse_file(file_json({r}, claims), log);
    ASSERT_EQ(f.census.size(), 1u);
    EXPECT_EQ(f.census[0].alternatives.size(), 1u);
    EXPECT_TRUE(f.census[0].controversy.has_value());
    json disputed = record();
    disputed["status"] = "disputed";
    disputed["revision"] = 3;
    disputed["history"].push_back(event(2, "draft", "researching", "github:author"));
    disputed["history"].push_back(event(3, "researching", "disputed", "github:author"));
    EXPECT_EQ(check(file_json({disputed})).count("census.controversy"), 1u);
    json empty = record();
    empty["alternatives"] = json::array({{{"category", "distinct_authority"}, {"claims", json::array()}}});
    EXPECT_EQ(check(file_json({empty})).count("census.no_evidence"), 1u);
}

// 14. Unknown records: valid, explained, never confident.
TEST(ProvinceCensus52, P52_14_UndocumentedRecords) {
    json h = undocumented("p_a");
    EXPECT_EQ(check(file_json({h})).error_count(), 0u);
    h["confidence"] = "low";
    EXPECT_EQ(check(file_json({h})).count("census.confidence"), 1u);
    json silent = undocumented("p_a");
    silent.erase("gaps");
    EXPECT_EQ(check(file_json({silent})).count("census.no_gaps"), 1u);
    json lazy = undocumented("p_a");
    lazy.erase("research_needs");
    EXPECT_EQ(check(file_json({lazy})).count("census.no_research_needs"), 1u);
}

// 15. Serialization is deterministic: canonical files, stable order.
TEST(ProvinceCensus52, P52_15_SerializationIsCanonicalAndSorted) {
    const auto paths = census_paths();
    ASSERT_EQ(paths.size(), 8u);
    for (const auto& p : paths) {
        const std::string text = read_text(p);
        EXPECT_EQ(json::parse(text).dump(2) + "\n", text) << p.filename().string() << " is not in canonical form";
    }
    EXPECT_EQ(check(file_json({record("p_b"), record("p_a")})).count("census.order"), 1u);
}

// 16. Nothing is overwritten in silence, also across files.
TEST(ProvinceCensus52, P52_16_NoSilentOverwrite) {
    geo::IssueLog parse_log;
    const ResearchFile before = parse_file(file_json({record("p_a"), undocumented("p_b")}), parse_log, "x.json");

    json changed = file_json({record("p_a"), undocumented("p_b")});
    changed["census"][0]["confidence"] = "low";
    geo::IssueLog log;
    compare_research_sets({before}, {parse_file(changed, parse_log, "x.json")}, log);
    EXPECT_EQ(log.count("research.silent_change"), 1u);

    json revised = changed;
    revised["census"][0]["revision"] = 2;
    revised["census"][0]["history"].push_back(event(2, "draft", "draft", "github:author"));
    geo::IssueLog ok;
    compare_research_sets({before}, {parse_file(revised, parse_log, "x.json")}, ok);
    EXPECT_EQ(ok.error_count(), 0u) << first(ok);

    json removed = file_json({record("p_a")});
    geo::IssueLog gone;
    compare_research_sets({before}, {parse_file(removed, parse_log, "x.json")}, gone);
    EXPECT_EQ(gone.count("research.census_deleted"), 1u);

    // Moving a record to another file is not a deletion.
    json left = file_json({record("p_a")});
    json right = file_json({undocumented("p_b")});
    right["claims"] = json::array();
    right["entities"] = json::array();
    geo::IssueLog moved;
    compare_research_sets({before}, {parse_file(left, parse_log, "x.json"), parse_file(right, parse_log, "y.json")}, moved);
    EXPECT_EQ(moved.error_count(), 0u) << first(moved);
}

// 17. The history of records and claims is kept; approval needs people and verified claims.
TEST(ProvinceCensus52, P52_17_HistoryAndApproval) {
    geo::IssueLog parse_log;
    json r = record();
    r["revision"] = 2;
    r["history"].push_back(event(2, "draft", "researching", "github:author"));
    const ResearchFile before = parse_file(file_json({r}), parse_log);
    json rewritten = r;
    rewritten["history"][1]["note"] = "a different reason";
    geo::IssueLog log;
    compare_research_versions(before, parse_file(file_json({rewritten}), parse_log), log);
    EXPECT_EQ(log.count("research.history_rewritten"), 1u);

    json approved = r;
    approved["status"] = "approved_for_integration";
    approved["revision"] = 3;
    approved["history"].push_back(event(3, "researching", "approved_for_integration", "assistant:claude"));
    const geo::IssueLog by_machine = check(file_json({approved}));
    EXPECT_EQ(by_machine.count("research.not_human"), 1u);
    EXPECT_EQ(by_machine.count("research.not_independent"), 0u);
    EXPECT_EQ(by_machine.count("census.not_ready"), 1u) << "its claim is only under research";

    approved["history"][2]["by"] = "github:author";
    EXPECT_EQ(check(file_json({approved})).count("research.not_independent"), 1u) << "a second person approves";

    // With a verified claim and a second reviewer, the record can be approved.
    json verified = claim("c.people", "test.people", {"p_a", "p_b", "p_c"});
    verified["status"] = "reconstruction_verified";
    verified["revision"] = 3;
    verified["history"].push_back(event(3, "researching", "reconstruction_verified", "github:verifier"));
    approved["history"][2]["by"] = "github:second";
    const geo::IssueLog clean = check(file_json({approved}, {verified}));
    EXPECT_EQ(clean.error_count(), 0u) << first(clean);
}

// The checked-in census: absence only where a source was read, nothing approved, no owner.
TEST(ProvinceCensus52, P52_18_CheckedInCensusIsHonest) {
    geo::IssueLog log;
    std::map<std::string, int> categories, presence, status;
    for (const ResearchFile& f : checked_in(log)) {
        for (const CensusRecord& r : f.census) {
            for (const CensusClassification& c : r.classifications) ++categories[c.category];
            ++presence[r.presence];
            ++status[std::string(to_string(r.status))];
        }
    }
    EXPECT_EQ(categories["documented_uninhabited"], 5) << "only the five islands whose cited source states it";
    EXPECT_EQ(presence["absence_documented"], 5);
    EXPECT_EQ(presence["documented"], 0) << "no source places a community in a single province";
    EXPECT_EQ(status["approved_for_integration"], 0) << "approval is a person's decision";
    EXPECT_EQ(categories["inhabited_no_identified_polity"] + categories["documented_uninhabited"] + categories["undocumented"],
              1217);
}

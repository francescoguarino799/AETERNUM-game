// Source registry, provenance, review workflow and validator.

#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include "sources/parse.hpp"
#include "sources/validator.hpp"
#include "test_support.hpp"

using namespace aeternum;
using namespace aeternum::sources;
using nlohmann::json;

namespace {

json valid_source(const std::string& id = "test_source") {
    return json{
        {"id", id},
        {"title", "Test atlas"},
        {"creator", "Test institute"},
        {"url", "https://example.org/atlas"},
        {"accessed_at", "2026-10-01"},
        {"license",
         {{"name", "CC0 1.0"},
          {"spdx", "CC0-1.0"},
          {"url", "https://creativecommons.org/publicdomain/zero/1.0/"},
          {"status", "verified_compatible"},
          {"attribution_required", "no"},
          {"redistribution_allowed", "yes"},
          {"share_alike_required", "no"},
          {"evidence",
           json::array({{{"url", "https://example.org/terms"},
                         {"quote", "released under CC0"},
                         {"checked_at", "2026-10-01"},
                         {"checked_by", "github:someone"}}})}}},
        {"data_type", json::array({"historical_borders"})},
        {"historical_period", {{"from", "1400"}, {"to", "1821"}}},
        {"geographic_coverage", "Europe"},
        {"usage", "in_use"},
        {"review", {{"status", "draft"}, {"history", json::array()}}},
    };
}

json registry_with(std::vector<json> sources) {
    return json{{"schema", "aeternum-sources/1"}, {"sources", sources}};
}

json verified_review() {
    return json{{"status", "verified"},
                {"history", json::array({{{"from", "draft"}, {"to", "in_review"}, {"by", "github:author"}, {"at", "2026-10-02"}},
                                         {{"from", "in_review"}, {"to", "verified"}, {"by", "github:reviewer"}, {"at", "2026-10-03"}}})}};
}

json claim(const std::string& id, json sources, const std::string& kind = "attested") {
    return json{{"id", id},
                {"subject", "province:alpha"},
                {"field", "owner"},
                {"value", "AAA"},
                {"kind", kind},
                {"sources", std::move(sources)},
                {"review", {{"status", "draft"}, {"history", json::array()}}}};
}

json citation(const std::string& source, const std::string& where = "p. 12, map 3") {
    return json{{"source", source}, {"citation", where}};
}

json provenance_with(std::vector<json> claims, const std::string& distribution = "development") {
    return json{{"schema", "aeternum-provenance/1"},
                {"dataset", "campaign:test"},
                {"target", "data/campaigns/test/campaign.json"},
                {"distribution", distribution},
                {"claims", claims}};
}

SubjectIndex subjects() {
    SubjectIndex index;
    index.subjects["province:alpha"]["owner"] = "\"AAA\"";
    index.subjects["province:alpha"]["population"] = std::nullopt;
    return index;
}

ValidationOptions today() {
    ValidationOptions o;
    o.today = "2026-12-16";  // latest date recorded in the checked-in data (the 1444 census, phase 5.2)
    return o;
}

Registry parse_ok(const json& j) {
    geo::IssueLog log;
    auto registry = parse_registry(j.dump(), "test", log);
    EXPECT_TRUE(registry.has_value());
    EXPECT_EQ(log.error_count(), 0u) << (log.items().empty() ? "" : log.items().front().message);
    return registry.value_or(Registry{});
}

geo::IssueLog check_registry(const json& j, ValidationOptions options = today()) {
    geo::IssueLog log;
    if (auto registry = parse_registry(j.dump(), "test", log)) validate_registry(*registry, options, log);
    return log;
}

geo::IssueLog check_provenance(const json& registry_json, const json& provenance_json,
                               ValidationOptions options = today()) {
    geo::IssueLog log;
    const Registry registry = parse_ok(registry_json);
    const auto file = parse_provenance(provenance_json.dump(), "prov", log);
    const SubjectIndex index = subjects();
    if (file) validate_provenance(*file, registry, &index, options, log);
    return log;
}

}  // namespace

// --- registry ------------------------------------------------------------------

TEST(SourceRegistry, LoadsAValidRegistry) {
    const Registry registry = parse_ok(registry_with({valid_source()}));
    ASSERT_EQ(registry.sources.size(), 1u);
    const Source* s = registry.find("test_source");
    ASSERT_NE(s, nullptr);
    EXPECT_EQ(s->license.status, LicenseStatus::VerifiedCompatible);
    EXPECT_EQ(s->license.attribution_required, Tri::No);
    EXPECT_EQ(s->usage, Usage::InUse);
    EXPECT_EQ(s->historical_period.to, "1821");
    EXPECT_EQ(check_registry(registry_with({valid_source()})).items().size(), 0u);
}

TEST(SourceRegistry, DuplicateIdsAreErrors) {
    const auto log = check_registry(registry_with({valid_source("same"), valid_source("same")}));
    EXPECT_EQ(log.count("registry.duplicate_id"), 1u);
}

TEST(SourceRegistry, MissingRequiredFieldsAreErrors) {
    json s = valid_source();
    s.erase("creator");
    s.erase("license");
    s["title"] = "";
    const auto log = check_registry(registry_with({s}));
    EXPECT_GE(log.count("schema.required"), 3u);
}

TEST(SourceRegistry, OnlyKnownLicenceStatusesAreAccepted) {
    for (const char* status : {"verified_compatible", "verified_incompatible", "pending_review", "unknown"}) {
        EXPECT_TRUE(parse_license_status(status).has_value()) << status;
    }
    json s = valid_source();
    s["license"]["status"] = "probably_fine";
    EXPECT_EQ(check_registry(registry_with({s})).count("schema.enum"), 1u);
}

TEST(SourceRegistry, MalformedUrlsChecksumsAndDates) {
    json s = valid_source();
    s["url"] = "www.example.org";
    s["checksum"] = {{"algorithm", "sha256"}, {"value", "ABC"}};
    s["accessed_at"] = "2030-01-01";
    s["historical_period"] = {{"from", "1821"}, {"to", "1444"}};
    s["publication_date"] = "1444-02-30";
    const auto log = check_registry(registry_with({s}));
    EXPECT_EQ(log.count("registry.bad_url"), 1u);
    EXPECT_EQ(log.count("registry.bad_checksum"), 1u);
    EXPECT_EQ(log.count("registry.bad_period"), 1u);
    EXPECT_EQ(log.count("registry.bad_date"), 2u) << "future access date and impossible publication date";
}

TEST(SourceRegistry, VerifiedLicenceNeedsQuotedEvidence) {
    json s = valid_source();
    s["license"]["evidence"] = json::array();
    EXPECT_EQ(check_registry(registry_with({s})).count("license.no_evidence"), 1u);
}

TEST(SourceRegistry, CompatibleLicenceMustBeConsistent) {
    json nc = valid_source("nc");
    nc["license"]["spdx"] = "CC-BY-NC-4.0";
    json no_redistribution = valid_source("closed");
    no_redistribution["license"]["redistribution_allowed"] = "no";
    json unknown = valid_source("vague");
    unknown["license"]["redistribution_allowed"] = "unknown";
    EXPECT_EQ(check_registry(registry_with({nc, no_redistribution, unknown})).count("license.inconsistent"), 3u);
}

TEST(SourceRegistry, IncompatibleOrUnverifiedSourcesInUse) {
    json bad = valid_source("bad");
    bad["license"]["status"] = "verified_incompatible";
    bad["license"]["redistribution_allowed"] = "no";
    json pending = valid_source("pending");
    pending["license"]["status"] = "pending_review";
    pending["license"]["attribution_required"] = "unknown";
    const auto log = check_registry(registry_with({bad, pending}));
    EXPECT_EQ(log.count("license.incompatible_in_use"), 1u);
    EXPECT_EQ(log.count("license.unverified_in_use"), 1u);
    EXPECT_EQ(log.count("license.attribution_unknown"), 1u);
}

TEST(SourceRegistry, ApprovedSourceNeedsVerifiedLicence) {
    json s = valid_source();
    s["license"]["status"] = "pending_review";
    s["review"] = verified_review();
    EXPECT_EQ(check_registry(registry_with({s})).count("source.verified_without_license"), 1u);
}

TEST(SourceRegistry, ReleaseGateRequiresApprovedSources) {
    ValidationOptions release = today();
    release.release = true;
    EXPECT_EQ(check_registry(registry_with({valid_source()}), release).count("release.source_not_approved"), 1u);
    json approved = valid_source();
    approved["review"] = verified_review();
    EXPECT_EQ(check_registry(registry_with({approved}), release).error_count(), 0u);
}

TEST(SourceRegistry, UnknownFieldsAreReportedAsLikelyTypos) {
    json s = valid_source();
    s["licence_status"] = "verified_compatible";
    EXPECT_EQ(check_registry(registry_with({s})).count("schema.unknown_field"), 1u);
}

TEST(SourceRegistry, SyntaxErrorsAreReported) {
    geo::IssueLog log;
    EXPECT_FALSE(parse_registry("{ \"schema\": ", "broken", log).has_value());
    EXPECT_EQ(log.count("schema.syntax"), 1u);
    geo::IssueLog log2;
    (void)parse_registry(R"({"schema": "other/9", "sources": []})", "old", log2);
    EXPECT_EQ(log2.count("schema.version"), 1u);
}

// --- review workflow --------------------------------------------------------------

TEST(ReviewWorkflow, TransitionTable) {
    using R = ReviewStatus;
    EXPECT_TRUE(is_transition_allowed(R::Draft, R::InReview));
    EXPECT_FALSE(is_transition_allowed(R::Draft, R::Verified)) << "no shortcut to verified";
    EXPECT_TRUE(is_transition_allowed(R::InReview, R::Verified));
    EXPECT_TRUE(is_transition_allowed(R::InReview, R::NeedsRevision));
    EXPECT_TRUE(is_transition_allowed(R::InReview, R::Rejected));
    EXPECT_TRUE(is_transition_allowed(R::NeedsRevision, R::InReview));
    EXPECT_TRUE(is_transition_allowed(R::Verified, R::NeedsRevision));
    EXPECT_FALSE(is_transition_allowed(R::Verified, R::Draft));
    EXPECT_TRUE(is_transition_allowed(R::Rejected, R::Draft));
    EXPECT_FALSE(is_transition_allowed(R::Rejected, R::Verified));
}

TEST(ReviewWorkflow, HumanReviewers) {
    EXPECT_TRUE(is_human_reviewer("github:octocat"));
    EXPECT_TRUE(is_human_reviewer("person:Maria Rossi"));
    EXPECT_FALSE(is_human_reviewer("assistant:claude"));
    EXPECT_FALSE(is_human_reviewer("automation:ci"));
    EXPECT_FALSE(is_human_reviewer("github:"));
}

TEST(ReviewWorkflow, HistoryIsChecked) {
    geo::IssueLog log;
    Review skipped;
    skipped.status = ReviewStatus::Verified;
    skipped.history = {{ReviewStatus::Draft, ReviewStatus::Verified, "github:a", "2026-10-01", ""}};
    validate_review(skipped, "skip", today(), log);
    EXPECT_EQ(log.count("review.bad_transition"), 1u);

    Review by_assistant;
    by_assistant.status = ReviewStatus::Verified;
    by_assistant.history = {{ReviewStatus::Draft, ReviewStatus::InReview, "assistant:claude", "2026-10-01", ""},
                            {ReviewStatus::InReview, ReviewStatus::Verified, "assistant:claude", "2026-10-02", ""}};
    validate_review(by_assistant, "ai", today(), log);
    EXPECT_EQ(log.count("review.not_human"), 1u);

    Review mismatch;
    mismatch.status = ReviewStatus::Verified;
    mismatch.history = {{ReviewStatus::Draft, ReviewStatus::InReview, "github:a", "2026-10-05", ""}};
    validate_review(mismatch, "mismatch", today(), log);
    EXPECT_EQ(log.count("review.status_mismatch"), 1u);

    Review backwards;
    backwards.status = ReviewStatus::NeedsRevision;
    backwards.history = {{ReviewStatus::Draft, ReviewStatus::InReview, "github:a", "2026-10-05", ""},
                         {ReviewStatus::InReview, ReviewStatus::NeedsRevision, "github:b", "2026-10-01", ""}};
    validate_review(backwards, "dates", today(), log);
    EXPECT_EQ(log.count("review.bad_date"), 1u);

    Review no_history;
    no_history.status = ReviewStatus::InReview;
    validate_review(no_history, "empty", today(), log);
    EXPECT_EQ(log.count("review.no_history"), 1u);
}

TEST(ReviewWorkflow, ValidFullCycle) {
    Review review;
    review.status = ReviewStatus::Verified;
    review.history = {{ReviewStatus::Draft, ReviewStatus::InReview, "github:author", "2026-10-01", ""},
                      {ReviewStatus::InReview, ReviewStatus::NeedsRevision, "github:reviewer", "2026-10-02", "add page"},
                      {ReviewStatus::NeedsRevision, ReviewStatus::InReview, "github:author", "2026-10-03", ""},
                      {ReviewStatus::InReview, ReviewStatus::Verified, "github:reviewer", "2026-10-04", ""}};
    geo::IssueLog log;
    validate_review(review, "cycle", today(), log);
    EXPECT_EQ(log.items().size(), 0u);
}

// --- provenance ------------------------------------------------------------------

TEST(Provenance, ParsesClaimsWithSeveralSources) {
    json c = claim("alpha.owner", json::array({citation("test_source"), citation("other", "vol. 2, p. 40")}));
    c["confidence"] = "medium";
    c["valid_from"] = "1444";
    c["valid_to"] = "1454-04-09";
    geo::IssueLog log;
    const auto file = parse_provenance(provenance_with({c}).dump(), "prov", log);
    ASSERT_TRUE(file.has_value());
    ASSERT_EQ(file->claims.size(), 1u);
    EXPECT_EQ(file->claims[0].sources.size(), 2u);
    EXPECT_EQ(file->claims[0].kind, ClaimKind::Attested);
    EXPECT_EQ(file->claims[0].confidence, Confidence::Medium);
    EXPECT_EQ(file->claims[0].value, "\"AAA\"");
    const auto checked = check_provenance(registry_with({valid_source(), valid_source("other")}), provenance_with({c}));
    EXPECT_EQ(checked.error_count(), 0u);
}

TEST(Provenance, ReferencesToMissingSourcesAreErrors) {
    const auto log = check_provenance(registry_with({valid_source()}),
                                      provenance_with({claim("x", json::array({citation("nowhere")}))}));
    EXPECT_EQ(log.count("provenance.unknown_source"), 1u);
}

TEST(Provenance, FactsWithoutSources) {
    // A draft may still lack its source (warning); anything further along may not.
    const auto draft = check_provenance(registry_with({valid_source()}), provenance_with({claim("x", json::array())}));
    EXPECT_EQ(draft.count("provenance.no_source"), 1u);
    EXPECT_EQ(draft.error_count(), 0u);
    json submitted = claim("y", json::array());
    submitted["review"] = {{"status", "in_review"},
                           {"history", json::array({{{"from", "draft"}, {"to", "in_review"}, {"by", "github:a"}, {"at", "2026-10-01"}}})}};
    EXPECT_EQ(check_provenance(registry_with({valid_source()}), provenance_with({submitted})).error_count(), 1u);
}

TEST(Provenance, VerifiedNeedsEvidenceAndAPerson) {
    json no_citation = claim("a", json::array({json{{"source", "test_source"}}}));
    no_citation["review"] = verified_review();
    const auto log = check_provenance(registry_with({valid_source()}), provenance_with({no_citation}));
    EXPECT_GE(log.count("provenance.verified_without_evidence"), 1u);
    EXPECT_EQ(log.count("provenance.missing_citation"), 1u);

    json by_bot = claim("b", json::array({citation("test_source")}));
    by_bot["review"] = verified_review();
    by_bot["review"]["history"][1]["by"] = "automation:ci";
    const auto bot = check_provenance(registry_with({valid_source()}), provenance_with({by_bot}));
    EXPECT_EQ(bot.count("provenance.verified_without_reviewer"), 1u);

    json good = claim("c", json::array({citation("test_source")}));
    good["review"] = verified_review();
    EXPECT_EQ(check_provenance(registry_with({valid_source()}), provenance_with({good})).error_count(), 0u);
}

TEST(Provenance, DisagreeingSourcesNeedARationale) {
    json c = claim("x", json::array({citation("test_source")}));
    c["alternatives"] = json::array({{{"value", "BBB"}, {"sources", json::array({citation("other")})}, {"note", "later border"}}});
    const json registry = registry_with({valid_source(), valid_source("other")});
    EXPECT_EQ(check_provenance(registry, provenance_with({c})).count("provenance.disagreement_without_rationale"), 1u);
    c["rationale"] = "Source A is contemporary; source B reflects the 1454 peace.";
    EXPECT_EQ(check_provenance(registry, provenance_with({c})).error_count(), 0u);
}

TEST(Provenance, KindsAreDistinguished) {
    const json registry = registry_with({valid_source()});
    json design = claim("d", json::array(), "design_choice");
    EXPECT_EQ(check_provenance(registry, provenance_with({design})).count("provenance.design_without_rationale"), 1u);
    json unknown = claim("u", json::array(), "unknown");
    EXPECT_EQ(check_provenance(registry, provenance_with({unknown})).count("provenance.unknown_with_value"), 1u);
    json estimate = claim("e", json::array({citation("test_source")}), "estimate");
    EXPECT_EQ(check_provenance(registry, provenance_with({estimate})).count("provenance.estimate_without_method"), 1u);
    json interpretation = claim("i", json::array({citation("test_source")}), "interpretation");
    EXPECT_EQ(check_provenance(registry, provenance_with({interpretation})).count("provenance.no_confidence"), 1u);
}

TEST(Provenance, ClaimsMustMatchTheData) {
    const json registry = registry_with({valid_source()});
    json wrong = claim("w", json::array({citation("test_source")}));
    wrong["value"] = "ZZZ";
    EXPECT_EQ(check_provenance(registry, provenance_with({wrong})).count("provenance.value_mismatch"), 1u);
    json subject = claim("s", json::array({citation("test_source")}));
    subject["subject"] = "province:atlantis";
    EXPECT_EQ(check_provenance(registry, provenance_with({subject})).count("provenance.unknown_subject"), 1u);
    json field = claim("f", json::array({citation("test_source")}));
    field["field"] = "ownr";
    EXPECT_EQ(check_provenance(registry, provenance_with({field})).count("provenance.unknown_field"), 1u);
    json empty_field = claim("p", json::array({citation("test_source")}), "estimate");
    empty_field["field"] = "population";
    empty_field["value"] = 120000;
    empty_field["estimate_method"] = "hearth tax";
    EXPECT_EQ(check_provenance(registry, provenance_with({empty_field})).count("provenance.value_mismatch"), 1u);
}

TEST(Provenance, DuplicateClaimsAndBadPeriods) {
    json a = claim("same", json::array({citation("test_source")}));
    json b = claim("same", json::array({citation("test_source")}));
    b["valid_from"] = "1500";
    b["valid_to"] = "1444";
    const auto log = check_provenance(registry_with({valid_source()}), provenance_with({a, b}));
    EXPECT_EQ(log.count("provenance.duplicate_claim"), 1u);
    EXPECT_EQ(log.count("provenance.bad_period"), 1u);
}

TEST(Provenance, IncompatibleSourcesCannotShip) {
    json bad = valid_source("closed_atlas");
    bad["license"]["status"] = "verified_incompatible";
    bad["license"]["redistribution_allowed"] = "no";
    bad["usage"] = "excluded";
    const json registry = registry_with({valid_source(), bad});
    const json c = claim("x", json::array({citation("closed_atlas")}));
    const auto development = check_provenance(registry, provenance_with({c}, "development"));
    EXPECT_EQ(development.count("provenance.incompatible_source"), 1u);
    EXPECT_EQ(development.error_count(), 0u) << "only a warning while in development";
    const auto official = check_provenance(registry, provenance_with({c}, "official"));
    EXPECT_EQ(official.count("provenance.incompatible_source"), 1u);
    EXPECT_EQ(official.count("provenance.excluded_source"), 1u);
    EXPECT_GE(official.error_count(), 2u);
}

TEST(Provenance, PendingLicencesCannotShipEither) {
    json pending = valid_source("pending");
    pending["license"]["status"] = "pending_review";
    const auto log = check_provenance(registry_with({pending}),
                                      provenance_with({claim("x", json::array({citation("pending")}))}, "official"));
    EXPECT_EQ(log.count("provenance.unverified_licence"), 1u);
}

TEST(Provenance, ReleaseGateForOfficialContent) {
    ValidationOptions release = today();
    release.release = true;
    json p = provenance_with({claim("x", json::array({citation("test_source")}))}, "official");
    p["defaults"] = {{"kind", "design_choice"}, {"rationale", "placeholder"}, {"review", {{"status", "draft"}}}};
    const auto log = check_provenance(registry_with({valid_source()}), p, release);
    EXPECT_EQ(log.count("release.unverified_claim"), 2u) << "the claim and the defaults";
    EXPECT_EQ(log.count("release.default_claims"), 1u);
}

TEST(Provenance, MalformedMetadata) {
    geo::IssueLog log;
    json bad = provenance_with({claim("x", json::array())});
    bad["distribution"] = "everywhere";
    bad["claims"][0]["kind"] = "rumour";
    bad["claims"][0]["confidence"] = 0.8;
    bad["claims"][0].erase("review");
    (void)parse_provenance(bad.dump(), "bad", log);
    EXPECT_EQ(log.count("schema.enum"), 2u);
    EXPECT_EQ(log.count("schema.type"), 1u) << "confidence is a word from the scale, not a number";
    EXPECT_EQ(log.count("schema.required"), 1u);
}

// --- building blocks ----------------------------------------------------------------

TEST(SourceRules, Dates) {
    EXPECT_TRUE(is_valid_date("1444"));
    EXPECT_TRUE(is_valid_date("1444-11"));
    EXPECT_TRUE(is_valid_date("1444-02-29"));
    EXPECT_FALSE(is_valid_date("1445-02-29"));
    EXPECT_FALSE(is_valid_date("1444-13"));
    EXPECT_FALSE(is_valid_date("14440"));
    EXPECT_FALSE(is_valid_date("-500"));
    EXPECT_LT(compare_dates("1444", "1444-01-02"), 0);
    EXPECT_GT(compare_dates("1821-12-31", "1444"), 0);
}

TEST(SourceRules, UrlsAndChecksums) {
    EXPECT_TRUE(is_valid_url("https://www.naturalearthdata.com/about/terms-of-use/"));
    EXPECT_TRUE(is_valid_url("http://example.org"));
    EXPECT_FALSE(is_valid_url("ftp://example.org"));
    EXPECT_FALSE(is_valid_url("https://localhost/x"));
    EXPECT_FALSE(is_valid_url("https://exa mple.org"));
    EXPECT_TRUE(is_valid_checksum({"git-blob-sha1", "2d76878175b8054acd9c5a52917ee9ea59a36fc5"}));
    EXPECT_FALSE(is_valid_checksum({"git-blob-sha1", "2D76878175B8054ACD9C5A52917EE9EA59A36FC5"}));
    EXPECT_FALSE(is_valid_checksum({"md5", "d41d8cd98f00b204e9800998ecf8427e"}));
    EXPECT_TRUE(is_valid_source_id("natural_earth_5_1_2"));
    EXPECT_FALSE(is_valid_source_id("Natural-Earth"));
}

// --- the real repository --------------------------------------------------------------

TEST(SourceRepository, CheckedInDataPassesValidation) {
    const RepositoryReport report = validate_repository(test::source_dir(), today());
    for (const auto& issue : report.log.items()) {
        // The one expected notice: the Flags Repository metadata are CC BY-SA and the
        // derived data/heraldry/flags_repository.json keeps that licence (docs/heraldry.md).
        if (issue.code == "license.share_alike" && issue.message.find("'flags_repository'") != std::string::npos) continue;
        ADD_FAILURE() << issue.code << ": " << issue.message;
    }
    EXPECT_EQ(report.log.error_count(), 0u);
    EXPECT_EQ(report.summary.size(), 9u)
        << "registry + census (phase 5.2) + research layer (phase 5.1) + one line per provenance file (three campaigns, "
           "pilot, world, seas)";
}

TEST(SourceRepository, ReleaseGateBlocksUntilAMaintainerApproves) {
    ValidationOptions release = today();
    release.release = true;
    const RepositoryReport report = validate_repository(test::source_dir(), release);
    EXPECT_EQ(report.log.count("release.source_not_approved"), 11u)
        << "Natural Earth, ISTAT and the five other environment sources (ETOPO, GLO-90, WorldCover, Koppen-Geiger, GRWL) are in_review, "
           "Wikipedia, Wikidata, Wikimedia Commons and the Flags Repository are drafts: only CHELSA and ModE-RA are verified";
}

TEST(SourceRepository, ExistingDataIsDescribedHonestly) {
    geo::IssueLog log;
    const auto registry = load_registry(test::source_dir() / "data/sources/registry.json", log);
    ASSERT_TRUE(registry.has_value());
    for (const Source& s : registry->sources) {
        if (s.id == "chelsa_monthly" || s.id == "modera_valler2024") {
            EXPECT_EQ(s.review.status, ReviewStatus::Verified) << s.id << ": approved by the maintainer at the close of E3";
            EXPECT_EQ(s.license.status, LicenseStatus::VerifiedCompatible) << s.id;
            ASSERT_FALSE(s.review.history.empty()) << s.id;
            EXPECT_TRUE(is_human_reviewer(s.review.history.back().by)) << s.id;
        } else {
            EXPECT_NE(s.review.status, ReviewStatus::Verified) << s.id << ": nobody has approved it yet";
        }
        for (const LicenseEvidence& e : s.license.evidence) EXPECT_FALSE(e.quote.empty()) << s.id;
    }
    const Source* euratlas = registry->find("euratlas_periodis");
    ASSERT_NE(euratlas, nullptr);
    EXPECT_EQ(euratlas->license.status, LicenseStatus::VerifiedIncompatible);
    EXPECT_EQ(euratlas->usage, Usage::Excluded);
    const auto campaign = load_provenance(test::source_dir() / "data/provenance/campaigns/demo_1444.json", log);
    ASSERT_TRUE(campaign.has_value());
    ASSERT_TRUE(campaign->defaults.has_value());
    EXPECT_EQ(campaign->defaults->kind, ClaimKind::DesignChoice) << "prototype values are not historical facts";
    EXPECT_EQ(campaign->distribution, Distribution::Development);
}

TEST(SourceRepository, MissingOrOrphanProvenanceIsDetected) {
    const auto root = test::temp_dir("sources_repo");
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root / "data/sources");
    std::filesystem::create_directories(root / "data/geo");
    std::filesystem::create_directories(root / "data/campaigns/lonely");
    std::filesystem::create_directories(root / "data/provenance/campaigns");
    test::write_file(root / "data/sources/registry.json", registry_with({valid_source()}).dump());
    test::write_file(root / "data/geo/sources.json", R"({"source": "does_not_exist", "version": "1", "datasets": []})");
    test::write_file(root / "data/campaigns/lonely/campaign.json", R"({"provinces": {}})");
    test::write_file(root / "data/provenance/campaigns/ghost.json", provenance_with({}).dump());
    const RepositoryReport report = validate_repository(root, today());
    EXPECT_EQ(report.log.count("manifest.unknown_source"), 1u);
    EXPECT_EQ(report.log.count("provenance.missing_file"), 1u);
    EXPECT_EQ(report.log.count("provenance.orphan"), 1u);
}

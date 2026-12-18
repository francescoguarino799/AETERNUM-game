#pragma once
// Data model for the source registry (data/sources/registry.json) and for
// provenance files (data/provenance/**.json). See docs/data-sources-and-licensing.md.
//
// Every status is a closed enumeration: free text is only used for titles,
// citations, rationales and notes.

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace aeternum::sources {

// Outcome of checking the licence of a source.
enum class LicenseStatus { VerifiedCompatible, VerifiedIncompatible, PendingReview, Unknown };

// Answers that may not be known yet: never default an obligation to "no".
enum class Tri { Yes, No, Conditional, Unknown };

// Review workflow shared by sources and claims.
enum class ReviewStatus { Draft, InReview, Verified, NeedsRevision, Rejected };

// How a source relates to the project.
enum class Usage { InUse, Candidate, Excluded };

// Nature of a single claim.
enum class ClaimKind {
    Attested,        // stated by a source
    Interpretation,  // historiographical judgement built on sources
    Estimate,        // quantitative estimate (population, revenue, ...)
    DesignChoice,    // game design decision, not a historical statement
    Unknown,         // explicitly not known; carries no value
};

// Documented confidence scale (independent from the review status and from the
// nature of a claim). Insufficient (phase 5.1): the evidence does not support a
// reliable reconstruction at all.
enum class Confidence { High, Medium, Low, Insufficient };

// Phase 5.1: what kind of evidence a source is (docs/history/HISTORICAL_METHODOLOGY.md §3).
// No class is ranked above another: the weight of a source depends on the
// society, the period and the kind of information.
enum class SourceClass { Primary, Secondary, Institutional, Support };

// Phase 5.1: how the source is reached. Print and archival sources need no URL.
enum class Medium { Digital, Print, Archival, Mixed };

// Content shipped in official packages must satisfy the release rules.
enum class Distribution { Development, Official };

struct ReviewEvent {
    ReviewStatus from = ReviewStatus::Draft;
    ReviewStatus to = ReviewStatus::Draft;
    std::string by;    // "github:<user>" for people, "assistant:<name>" or "automation:<name>" otherwise
    std::string at;    // YYYY-MM-DD
    std::string note;
};

struct Review {
    ReviewStatus status = ReviewStatus::Draft;
    std::vector<ReviewEvent> history;
};

struct LicenseEvidence {
    std::string url;
    std::string quote;       // exact words of the terms that support the status
    std::string checked_at;  // YYYY-MM-DD
    std::string checked_by;
};

struct License {
    std::string name;  // as declared by the source
    std::string spdx;  // SPDX identifier when one exists (e.g. CC0-1.0), else empty
    std::string url;
    LicenseStatus status = LicenseStatus::Unknown;
    Tri attribution_required = Tri::Unknown;
    Tri redistribution_allowed = Tri::Unknown;
    Tri share_alike_required = Tri::Unknown;
    std::string attribution_text;
    std::string conditions;
    std::vector<LicenseEvidence> evidence;
};

struct Checksum {
    std::string algorithm;  // sha256 | sha1 | sha512 | git-blob-sha1
    std::string value;      // lowercase hex
};

struct Period {
    std::string from;  // YYYY[-MM[-DD]], empty = open / not applicable
    std::string to;
    std::string note;
};

// Phase 5.1: where an archival document is kept (all optional but the institution).
struct ArchiveReference {
    std::string institution;
    std::string fonds;
    std::string series;
    std::string unit;
    std::string shelfmark;
};

struct Source {
    std::string id;
    std::string title;
    std::string creator;
    std::string publisher;
    std::string url;  // required for digital sources only
    // Phase 5.1 bibliographic fields, all optional (older entries stay valid).
    std::optional<SourceClass> source_class;
    std::string source_type;  // closed list per class (validator)
    Medium medium = Medium::Digital;
    std::vector<std::string> languages;
    std::string edition;
    std::string isbn;  // checked digit by digit, never invented
    std::string doi;
    std::string content_updated_at;  // digital content revision date, when stated
    std::optional<ArchiveReference> archive;
    std::string limitations;
    std::string supersedes;               // id of the earlier edition this entry replaces
    std::vector<std::string> depends_on;  // sources this one repeats or derives from (not independent)
    std::string dataset_version;
    std::string accessed_at;
    std::string publication_date;
    License license;
    std::vector<std::string> data_types;
    Period historical_period;
    std::string geographic_coverage;
    std::optional<Checksum> checksum;
    std::string checksums_in;  // file holding per-file hashes when there are many
    std::string notes;
    Usage usage = Usage::Candidate;
    Review review;
};

struct Registry {
    std::vector<Source> sources;
    [[nodiscard]] const Source* find(std::string_view id) const {
        for (const Source& s : sources) {
            if (s.id == id) return &s;
        }
        return nullptr;
    }
};

struct Citation {
    std::string source;     // registry id
    std::string citation;   // enough to find the information again (page, table, feature, URL)
    std::string locator;    // optional finer locator
    std::string accessed_at;
    std::string dataset_version;  // optional: version of the source used (compared with the registry)
};

struct Alternative {
    std::optional<std::string> value;  // JSON text of the competing value
    std::vector<Citation> sources;
    std::string note;
};

struct Claim {
    std::string id;
    std::string subject;  // e.g. "province:venezia", "nation:VEN"
    std::string field;    // e.g. "owner"
    std::optional<std::string> value;  // JSON text; must match the data when present
    ClaimKind kind = ClaimKind::Unknown;
    std::vector<Citation> sources;
    std::string rationale;
    std::string valid_from;
    std::string valid_to;
    std::optional<Confidence> confidence;
    std::string estimate_method;  // for kind=estimate
    std::vector<Alternative> alternatives;  // disagreeing sources
    std::string notes;
    std::vector<std::string> research;  // phase 5.1: ids of the historical claims (data/history/research) behind it
    Review review;
};

struct ProvenanceFile {
    std::string path;      // for messages
    std::string dataset;   // "campaign:demo_1444", "province_set:italia_pilota"
    std::string target;    // repository-relative path of the data file
    Distribution distribution = Distribution::Development;
    std::optional<Claim> defaults;  // blanket description of fields without explicit claims
    std::vector<Claim> claims;
};

// --- names of enumerated values (the exact strings used in the JSON files) --

[[nodiscard]] std::string_view to_string(LicenseStatus v);
[[nodiscard]] std::string_view to_string(Tri v);
[[nodiscard]] std::string_view to_string(ReviewStatus v);
[[nodiscard]] std::string_view to_string(Usage v);
[[nodiscard]] std::string_view to_string(ClaimKind v);
[[nodiscard]] std::string_view to_string(Confidence v);
[[nodiscard]] std::string_view to_string(Distribution v);
[[nodiscard]] std::string_view to_string(SourceClass v);
[[nodiscard]] std::string_view to_string(Medium v);

[[nodiscard]] std::optional<LicenseStatus> parse_license_status(std::string_view s);
[[nodiscard]] std::optional<Tri> parse_tri(std::string_view s);
[[nodiscard]] std::optional<ReviewStatus> parse_review_status(std::string_view s);
[[nodiscard]] std::optional<Usage> parse_usage(std::string_view s);
[[nodiscard]] std::optional<ClaimKind> parse_claim_kind(std::string_view s);
[[nodiscard]] std::optional<Confidence> parse_confidence(std::string_view s);
[[nodiscard]] std::optional<Distribution> parse_distribution(std::string_view s);
[[nodiscard]] std::optional<SourceClass> parse_source_class(std::string_view s);
[[nodiscard]] std::optional<Medium> parse_medium(std::string_view s);

// --- review workflow ---------------------------------------------------------
//   draft          -> in_review
//   in_review      -> verified | needs_revision | rejected
//   needs_revision -> in_review | draft
//   verified       -> needs_revision        (new evidence reopens it)
//   rejected       -> draft                 (reopened with new material)
[[nodiscard]] bool is_transition_allowed(ReviewStatus from, ReviewStatus to);

// A reviewer identity that stands for a person ("github:<user>" or
// "person:<name>"). Assistants and automation can submit but never verify.
[[nodiscard]] bool is_human_reviewer(std::string_view by);

}  // namespace aeternum::sources

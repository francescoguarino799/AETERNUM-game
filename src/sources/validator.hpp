#pragma once
// Rules for the source registry and provenance files.
//
// Errors block CI; warnings are reported but do not fail. Automatic checks
// can prove that a record is structurally sound and internally consistent;
// they cannot prove that a licence is compatible or a historical claim true.
// Those judgements are recorded by people through the review workflow.

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "geo/issues.hpp"
#include "sources/model.hpp"

namespace aeternum::sources {

struct ValidationOptions {
    // Release gate: everything in official content must be approved.
    bool release = false;
    // "Today" for checks on dates (YYYY-MM-DD); empty = no future-date check.
    std::string today;
};

// The facts a provenance file may talk about: subject -> field -> current
// value in the data (JSON text), or nullopt when the field is allowed but empty.
struct SubjectIndex {
    std::map<std::string, std::map<std::string, std::optional<std::string>>> subjects;

    [[nodiscard]] bool has_subject(const std::string& subject) const { return subjects.contains(subject); }
    [[nodiscard]] std::size_t value_count() const;
};

// --- building blocks (exposed for tests) ------------------------------------

// "YYYY", "YYYY-MM" or "YYYY-MM-DD" with a real calendar date; years 1..9999.
[[nodiscard]] bool is_valid_date(const std::string& text);
// Compares two valid dates; a shorter date compares by its earliest day.
[[nodiscard]] int compare_dates(const std::string& a, const std::string& b);
[[nodiscard]] bool is_valid_url(const std::string& url);
[[nodiscard]] bool is_valid_checksum(const Checksum& checksum);
[[nodiscard]] bool is_valid_source_id(const std::string& id);
// Phase 5.1: bibliographic identifiers are checked, never invented.
[[nodiscard]] bool is_valid_isbn(const std::string& text);  // ISBN-10 or ISBN-13 with a correct check digit
[[nodiscard]] bool is_valid_doi(const std::string& text);   // 10.<registrant>/<suffix>
[[nodiscard]] bool is_valid_language_tag(const std::string& tag);  // BCP 47 shape (it, en, nah, zh-Hant)
[[nodiscard]] bool source_type_fits(SourceClass source_class, const std::string& type);

void validate_review(const Review& review, const std::string& context, const ValidationOptions& options,
                     geo::IssueLog& log);
void validate_registry(const Registry& registry, const ValidationOptions& options, geo::IssueLog& log);
void validate_provenance(const ProvenanceFile& file, const Registry& registry, const SubjectIndex* subjects,
                         const ValidationOptions& options, geo::IssueLog& log);

// Subjects of the data files the project knows how to describe. For a
// province set, pass its set.json; provinces.geojson next to it is read too.
[[nodiscard]] std::optional<SubjectIndex> campaign_subjects(const std::filesystem::path& campaign_json,
                                                            geo::IssueLog& log);
[[nodiscard]] std::optional<SubjectIndex> province_set_subjects(const std::filesystem::path& set_json,
                                                                geo::IssueLog& log);

// --- whole repository --------------------------------------------------------

struct RepositoryReport {
    geo::IssueLog log;
    std::vector<std::string> summary;  // human-readable coverage and status lines
};

// Validates data/sources/registry.json, the Natural Earth manifest reference
// and every provenance file; also checks that every campaign and province set
// has a provenance file.
[[nodiscard]] RepositoryReport validate_repository(const std::filesystem::path& root, const ValidationOptions& options);

// Attribution lines for every source in use (for credits and THIRD_PARTY.md).
[[nodiscard]] std::vector<std::string> attribution_lines(const Registry& registry);

}  // namespace aeternum::sources

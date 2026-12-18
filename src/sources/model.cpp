#include "sources/model.hpp"

#include <array>
#include <utility>

namespace aeternum::sources {

namespace {

template <typename E, std::size_t N>
std::string_view name_of(E value, const std::array<std::pair<E, std::string_view>, N>& table) {
    for (const auto& [v, name] : table) {
        if (v == value) return name;
    }
    return "?";
}

template <typename E, std::size_t N>
std::optional<E> value_of(std::string_view name, const std::array<std::pair<E, std::string_view>, N>& table) {
    for (const auto& [v, n] : table) {
        if (n == name) return v;
    }
    return std::nullopt;
}

constexpr std::array<std::pair<LicenseStatus, std::string_view>, 4> kLicense{{
    {LicenseStatus::VerifiedCompatible, "verified_compatible"},
    {LicenseStatus::VerifiedIncompatible, "verified_incompatible"},
    {LicenseStatus::PendingReview, "pending_review"},
    {LicenseStatus::Unknown, "unknown"},
}};
constexpr std::array<std::pair<Tri, std::string_view>, 4> kTri{{
    {Tri::Yes, "yes"}, {Tri::No, "no"}, {Tri::Conditional, "conditional"}, {Tri::Unknown, "unknown"},
}};
constexpr std::array<std::pair<ReviewStatus, std::string_view>, 5> kReview{{
    {ReviewStatus::Draft, "draft"},
    {ReviewStatus::InReview, "in_review"},
    {ReviewStatus::Verified, "verified"},
    {ReviewStatus::NeedsRevision, "needs_revision"},
    {ReviewStatus::Rejected, "rejected"},
}};
constexpr std::array<std::pair<Usage, std::string_view>, 3> kUsage{{
    {Usage::InUse, "in_use"}, {Usage::Candidate, "candidate"}, {Usage::Excluded, "excluded"},
}};
constexpr std::array<std::pair<ClaimKind, std::string_view>, 5> kKind{{
    {ClaimKind::Attested, "attested"},
    {ClaimKind::Interpretation, "interpretation"},
    {ClaimKind::Estimate, "estimate"},
    {ClaimKind::DesignChoice, "design_choice"},
    {ClaimKind::Unknown, "unknown"},
}};
constexpr std::array<std::pair<Confidence, std::string_view>, 4> kConfidence{{
    {Confidence::High, "high"}, {Confidence::Medium, "medium"}, {Confidence::Low, "low"},
    {Confidence::Insufficient, "insufficient"},
}};
constexpr std::array<std::pair<SourceClass, std::string_view>, 4> kSourceClass{{
    {SourceClass::Primary, "primary"},
    {SourceClass::Secondary, "secondary"},
    {SourceClass::Institutional, "institutional"},
    {SourceClass::Support, "support"},
}};
constexpr std::array<std::pair<Medium, std::string_view>, 4> kMedium{{
    {Medium::Digital, "digital"}, {Medium::Print, "print"}, {Medium::Archival, "archival"}, {Medium::Mixed, "mixed"},
}};
constexpr std::array<std::pair<Distribution, std::string_view>, 2> kDistribution{{
    {Distribution::Development, "development"}, {Distribution::Official, "official"},
}};

}  // namespace

std::string_view to_string(LicenseStatus v) { return name_of(v, kLicense); }
std::string_view to_string(Tri v) { return name_of(v, kTri); }
std::string_view to_string(ReviewStatus v) { return name_of(v, kReview); }
std::string_view to_string(Usage v) { return name_of(v, kUsage); }
std::string_view to_string(ClaimKind v) { return name_of(v, kKind); }
std::string_view to_string(Confidence v) { return name_of(v, kConfidence); }
std::string_view to_string(Distribution v) { return name_of(v, kDistribution); }
std::string_view to_string(SourceClass v) { return name_of(v, kSourceClass); }
std::string_view to_string(Medium v) { return name_of(v, kMedium); }

std::optional<LicenseStatus> parse_license_status(std::string_view s) { return value_of(s, kLicense); }
std::optional<Tri> parse_tri(std::string_view s) { return value_of(s, kTri); }
std::optional<ReviewStatus> parse_review_status(std::string_view s) { return value_of(s, kReview); }
std::optional<Usage> parse_usage(std::string_view s) { return value_of(s, kUsage); }
std::optional<ClaimKind> parse_claim_kind(std::string_view s) { return value_of(s, kKind); }
std::optional<Confidence> parse_confidence(std::string_view s) { return value_of(s, kConfidence); }
std::optional<Distribution> parse_distribution(std::string_view s) { return value_of(s, kDistribution); }
std::optional<SourceClass> parse_source_class(std::string_view s) { return value_of(s, kSourceClass); }
std::optional<Medium> parse_medium(std::string_view s) { return value_of(s, kMedium); }

bool is_transition_allowed(ReviewStatus from, ReviewStatus to) {
    using R = ReviewStatus;
    switch (from) {
        case R::Draft: return to == R::InReview;
        case R::InReview: return to == R::Verified || to == R::NeedsRevision || to == R::Rejected;
        case R::NeedsRevision: return to == R::InReview || to == R::Draft;
        case R::Verified: return to == R::NeedsRevision;
        case R::Rejected: return to == R::Draft;
    }
    return false;
}

bool is_human_reviewer(std::string_view by) {
    for (const std::string_view prefix : {std::string_view("github:"), std::string_view("person:")}) {
        if (by.size() > prefix.size() && by.substr(0, prefix.size()) == prefix) return true;
    }
    return false;
}

}  // namespace aeternum::sources

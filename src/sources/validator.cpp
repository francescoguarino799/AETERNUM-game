#include "sources/validator.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <fstream>
#include <nlohmann/json.hpp>
#include <set>
#include <sstream>

#include "sources/parse.hpp"

namespace aeternum::sources {

namespace {

using nlohmann::json;

struct DateParts {
    int year = 0, month = 0, day = 0;  // 0 = not given
};

std::optional<DateParts> parse_date(const std::string& text) {
    // YYYY | YYYY-MM | YYYY-MM-DD, digits only.
    if (text.size() != 4 && text.size() != 7 && text.size() != 10) return std::nullopt;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const bool dash = (i == 4 || i == 7);
        if (dash ? text[i] != '-' : !std::isdigit(static_cast<unsigned char>(text[i]))) return std::nullopt;
    }
    DateParts d;
    d.year = std::stoi(text.substr(0, 4));
    if (text.size() >= 7) d.month = std::stoi(text.substr(5, 2));
    if (text.size() == 10) d.day = std::stoi(text.substr(8, 2));
    if (d.year < 1) return std::nullopt;
    if (text.size() >= 7 && (d.month < 1 || d.month > 12)) return std::nullopt;
    if (text.size() == 10) {
        static constexpr std::array<int, 12> kDays{31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
        const bool leap = (d.year % 4 == 0 && d.year % 100 != 0) || d.year % 400 == 0;
        const int max = d.month == 2 && leap ? 29 : kDays[static_cast<std::size_t>(d.month - 1)];
        if (d.day < 1 || d.day > max) return std::nullopt;
    }
    return d;
}

bool is_full_date(const std::string& text) { return text.size() == 10 && is_valid_date(text); }

// Registry entries checked by a source's licence and use in official content.
bool ships_safely(const Source& s) {
    return s.license.status == LicenseStatus::VerifiedCompatible && s.usage != Usage::Excluded;
}

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

void check_date_field(const std::string& value, const std::string& what, const std::string& context, bool full,
                      const ValidationOptions& options, geo::IssueLog& log, const char* code) {
    if (value.empty()) return;
    if (full ? !is_full_date(value) : !is_valid_date(value)) {
        log.error(code, context + ": '" + what + "' is not a valid " + (full ? "YYYY-MM-DD" : "YYYY[-MM[-DD]]") +
                            " date: '" + value + "'");
        return;
    }
    if (!options.today.empty() && full && compare_dates(value, options.today) > 0) {
        log.error(code, context + ": '" + what + "' (" + value + ") is in the future");
    }
}

void check_citations(const std::vector<Citation>& citations, const Registry& registry, Distribution distribution,
                     bool strict, const std::string& context, const ValidationOptions& options, geo::IssueLog& log) {
    for (const Citation& c : citations) {
        const Source* source = registry.find(c.source);
        if (source == nullptr) {
            log.error("provenance.unknown_source", context + ": cites '" + c.source + "', which is not in the registry");
            continue;
        }
        if (c.citation.empty()) {
            const std::string message = context + ": citation of '" + c.source + "' has no precise reference";
            if (strict) log.error("provenance.missing_citation", message);
            else log.warn("provenance.missing_citation", message);
        }
        check_date_field(c.accessed_at, "accessed_at", context, true, options, log, "provenance.bad_date");
        if (source->usage == Usage::Excluded) {
            const std::string message = context + ": cites '" + c.source + "', which is excluded from the project";
            if (distribution == Distribution::Official) log.error("provenance.excluded_source", message);
            else log.warn("provenance.excluded_source", message);
        }
        if (source->license.status == LicenseStatus::VerifiedIncompatible) {
            const std::string message = context + ": source '" + c.source + "' has an incompatible licence";
            if (distribution == Distribution::Official) log.error("provenance.incompatible_source", message);
            else log.warn("provenance.incompatible_source", message);
        } else if (distribution == Distribution::Official && !ships_safely(*source)) {
            log.error("provenance.unverified_licence",
                      context + ": official content cites '" + c.source + "' whose licence is " +
                          std::string(to_string(source->license.status)));
        }
    }
}

bool needs_sources(ClaimKind kind) {
    return kind == ClaimKind::Attested || kind == ClaimKind::Interpretation || kind == ClaimKind::Estimate;
}

bool has_human_verification(const Review& review) {
    for (const ReviewEvent& e : review.history) {
        if (e.to == ReviewStatus::Verified && is_human_reviewer(e.by)) return true;
    }
    return false;
}

void validate_claim(const Claim& claim, const std::string& context, const Registry& registry, Distribution distribution,
                    const SubjectIndex* subjects, const ValidationOptions& options, bool is_default,
                    geo::IssueLog& log) {
    validate_review(claim.review, context + " review", options, log);
    const bool verified = claim.review.status == ReviewStatus::Verified;
    const bool draft = claim.review.status == ReviewStatus::Draft;

    if (!is_default && subjects != nullptr) {
        const auto subject = subjects->subjects.find(claim.subject);
        if (subject == subjects->subjects.end()) {
            log.error("provenance.unknown_subject", context + ": subject '" + claim.subject + "' is not in the data");
        } else {
            const auto field = subject->second.find(claim.field);
            if (field == subject->second.end()) {
                log.error("provenance.unknown_field",
                          context + ": '" + claim.subject + "' has no field '" + claim.field + "'");
            } else if (claim.value && field->second && json::parse(*claim.value) != json::parse(*field->second)) {
                log.error("provenance.value_mismatch", context + ": claim says " + *claim.value + " but the data has " +
                                                           *field->second);
            } else if (claim.value && !field->second) {
                log.error("provenance.value_mismatch",
                          context + ": claim gives a value but the field is empty in the data");
            }
        }
    }

    if (claim.kind == ClaimKind::Unknown && claim.value) {
        log.error("provenance.unknown_with_value", context + ": kind 'unknown' must not carry a value");
    }
    if (claim.kind == ClaimKind::DesignChoice && claim.rationale.empty()) {
        log.error("provenance.design_without_rationale", context + ": a design choice must explain its rationale");
    }
    if (needs_sources(claim.kind) && claim.sources.empty()) {
        const std::string message = context + ": kind '" + std::string(to_string(claim.kind)) + "' needs at least one source";
        if (draft) log.warn("provenance.no_source", message);
        else log.error("provenance.no_source", message);
    }
    if (claim.kind == ClaimKind::Estimate && claim.estimate_method.empty()) {
        log.warn("provenance.estimate_without_method", context + ": estimates should state how they were obtained");
    }
    if (claim.kind == ClaimKind::Interpretation && !claim.confidence) {
        log.warn("provenance.no_confidence", context + ": interpretations should state a confidence level");
    }
    if (!claim.alternatives.empty() && claim.rationale.empty()) {
        log.error("provenance.disagreement_without_rationale",
                  context + ": sources disagree but the choice is not explained in 'rationale'");
    }
    check_date_field(claim.valid_from, "valid_from", context, false, options, log, "provenance.bad_period");
    check_date_field(claim.valid_to, "valid_to", context, false, options, log, "provenance.bad_period");
    if (is_valid_date(claim.valid_from) && is_valid_date(claim.valid_to) &&
        compare_dates(claim.valid_from, claim.valid_to) > 0) {
        log.error("provenance.bad_period", context + ": valid_from is after valid_to");
    }

    check_citations(claim.sources, registry, distribution, verified, context, options, log);
    for (std::size_t i = 0; i < claim.alternatives.size(); ++i) {
        const std::string where = context + " alternative " + std::to_string(i);
        if (claim.alternatives[i].sources.empty()) {
            log.warn("provenance.alternative_without_source", where + ": a competing value should cite its source");
        }
        check_citations(claim.alternatives[i].sources, registry, distribution, false, where, options, log);
    }

    if (verified) {
        // Verification needs evidence, not just a well-formed file.
        if (needs_sources(claim.kind) && claim.sources.empty()) {
            log.error("provenance.verified_without_evidence", context + ": verified without any source");
        }
        for (const Citation& c : claim.sources) {
            if (registry.find(c.source) == nullptr || c.citation.empty()) {
                log.error("provenance.verified_without_evidence",
                          context + ": verified but citation of '" + c.source + "' cannot be traced");
            }
        }
        if (!has_human_verification(claim.review)) {
            log.error("provenance.verified_without_reviewer",
                      context + ": verified without a recorded human reviewer (github:<user> or person:<name>)");
        }
    }
    if (options.release && distribution == Distribution::Official && !verified) {
        log.error("release.unverified_claim", context + ": official content must be verified (status " +
                                                  std::string(to_string(claim.review.status)) + ")");
    }
}

std::string read_text(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}

std::optional<json> load_json(const std::filesystem::path& path, geo::IssueLog& log, const char* code) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        log.error(code, path.generic_string() + ": cannot open file");
        return std::nullopt;
    }
    try {
        return json::parse(read_text(path));
    } catch (const json::parse_error& e) {
        log.error(code, path.generic_string() + ": invalid JSON (" + e.what() + ")");
        return std::nullopt;
    }
}

std::optional<std::string> field_text(const json& object, const char* key) {
    if (!object.is_object() || !object.contains(key) || object[key].is_null()) return std::nullopt;
    return object[key].dump();
}

std::vector<std::filesystem::path> json_files(const std::filesystem::path& dir) {
    std::vector<std::filesystem::path> files;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (entry.is_regular_file() && entry.path().extension() == ".json") files.push_back(entry.path());
    }
    std::sort(files.begin(), files.end());
    return files;
}

}  // namespace

std::size_t SubjectIndex::value_count() const {
    std::size_t n = 0;
    for (const auto& [subject, fields] : subjects) {
        for (const auto& [field, value] : fields) n += value.has_value() ? 1u : 0u;
    }
    return n;
}

bool is_valid_date(const std::string& text) { return parse_date(text).has_value(); }

int compare_dates(const std::string& a, const std::string& b) {
    const DateParts x = parse_date(a).value_or(DateParts{});
    const DateParts y = parse_date(b).value_or(DateParts{});
    const std::array<int, 3> l{x.year, x.month, x.day};
    const std::array<int, 3> r{y.year, y.month, y.day};
    return l < r ? -1 : (r < l ? 1 : 0);
}

bool is_valid_url(const std::string& url) {
    std::size_t start = 0;
    if (url.rfind("https://", 0) == 0) start = 8;
    else if (url.rfind("http://", 0) == 0) start = 7;
    else return false;
    const std::size_t end = url.find_first_of("/?#", start);
    const std::string host = url.substr(start, end == std::string::npos ? std::string::npos : end - start);
    if (host.empty() || host.find('.') == std::string::npos || host.front() == '.' || host.back() == '.') return false;
    for (const char c : host) {
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-' || c == ':')) return false;
    }
    for (const char c : url) {
        if (std::isspace(static_cast<unsigned char>(c))) return false;
    }
    return true;
}

bool is_valid_checksum(const Checksum& checksum) {
    std::size_t expected = 0;
    if (checksum.algorithm == "sha256") expected = 64;
    else if (checksum.algorithm == "sha1" || checksum.algorithm == "git-blob-sha1") expected = 40;
    else if (checksum.algorithm == "sha512") expected = 128;
    else return false;
    if (checksum.value.size() != expected) return false;
    return std::all_of(checksum.value.begin(), checksum.value.end(),
                       [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

bool is_valid_source_id(const std::string& id) {
    if (id.empty() || id.size() > 80 || !(id[0] >= 'a' && id[0] <= 'z')) return false;
    return std::all_of(id.begin(), id.end(),
                       [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; });
}

void validate_review(const Review& review, const std::string& context, const ValidationOptions& options,
                     geo::IssueLog& log) {
    if (review.history.empty()) {
        if (review.status != ReviewStatus::Draft) {
            log.error("review.no_history", context + ": status '" + std::string(to_string(review.status)) +
                                               "' needs a history of how it was reached");
        }
        return;
    }
    ReviewStatus current = ReviewStatus::Draft;
    std::string last_date;
    for (std::size_t i = 0; i < review.history.size(); ++i) {
        const ReviewEvent& e = review.history[i];
        const std::string where = context + " step " + std::to_string(i + 1);
        if (e.from != current) {
            log.error("review.broken_history", where + ": starts from '" + std::string(to_string(e.from)) +
                                                   "' but the record was '" + std::string(to_string(current)) + "'");
        }
        if (!is_transition_allowed(e.from, e.to)) {
            log.error("review.bad_transition", where + ": '" + std::string(to_string(e.from)) + "' -> '" +
                                                   std::string(to_string(e.to)) + "' is not an allowed transition");
        }
        if (e.by.empty()) log.error("review.no_reviewer", where + ": 'by' is empty");
        if (e.to == ReviewStatus::Verified && !is_human_reviewer(e.by)) {
            log.error("review.not_human", where + ": only a person (github:<user> or person:<name>) can verify; got '" +
                                              e.by + "'");
        }
        if (!is_full_date(e.at)) {
            log.error("review.bad_date", where + ": 'at' must be YYYY-MM-DD");
        } else {
            if (!last_date.empty() && compare_dates(e.at, last_date) < 0) {
                log.error("review.bad_date", where + ": dates go backwards");
            }
            if (!options.today.empty() && compare_dates(e.at, options.today) > 0) {
                log.error("review.bad_date", where + ": date is in the future");
            }
            last_date = e.at;
        }
        current = e.to;
    }
    if (current != review.status) {
        log.error("review.status_mismatch", context + ": status is '" + std::string(to_string(review.status)) +
                                                "' but the history ends at '" + std::string(to_string(current)) + "'");
    }
}

void validate_registry(const Registry& registry, const ValidationOptions& options, geo::IssueLog& log) {
    std::set<std::string> ids;
    for (const Source& s : registry.sources) {
        const std::string where = "source '" + s.id + "'";
        if (!ids.insert(s.id).second) log.error("registry.duplicate_id", where + ": duplicate id");
        if (!is_valid_source_id(s.id)) log.error("registry.bad_id", where + ": id must be lowercase snake_case");
        if (!is_valid_url(s.url)) log.error("registry.bad_url", where + ": malformed url '" + s.url + "'");
        if (!s.license.url.empty() && !is_valid_url(s.license.url)) {
            log.error("registry.bad_url", where + ": malformed licence url '" + s.license.url + "'");
        }
        check_date_field(s.accessed_at, "accessed_at", where, true, options, log, "registry.bad_date");
        check_date_field(s.publication_date, "publication_date", where, false, options, log, "registry.bad_date");
        check_date_field(s.historical_period.from, "historical_period.from", where, false, options, log, "registry.bad_date");
        check_date_field(s.historical_period.to, "historical_period.to", where, false, options, log, "registry.bad_date");
        if (is_valid_date(s.historical_period.from) && is_valid_date(s.historical_period.to) &&
            compare_dates(s.historical_period.from, s.historical_period.to) > 0) {
            log.error("registry.bad_period", where + ": historical_period.from is after .to");
        }
        if (s.checksum && !is_valid_checksum(*s.checksum)) {
            log.error("registry.bad_checksum", where + ": checksum must be lowercase hex of the right length for '" +
                                                   s.checksum->algorithm + "'");
        }
        if (s.data_types.empty()) log.error("schema.required", where + ": 'data_type' must list at least one category");
        if (s.usage == Usage::InUse && s.accessed_at.empty()) {
            log.warn("registry.no_access_date", where + ": in use but 'accessed_at' is not recorded");
        }

        const License& l = s.license;
        const bool verified = l.status == LicenseStatus::VerifiedCompatible || l.status == LicenseStatus::VerifiedIncompatible;
        for (const LicenseEvidence& e : l.evidence) {
            if (!is_valid_url(e.url)) log.error("registry.bad_url", where + ": malformed evidence url '" + e.url + "'");
            check_date_field(e.checked_at, "evidence.checked_at", where, true, options, log, "registry.bad_date");
        }
        if (verified && l.evidence.empty()) {
            log.error("license.no_evidence", where + ": licence status '" + std::string(to_string(l.status)) +
                                                 "' requires quoted evidence from the terms");
        }
        if (l.status == LicenseStatus::VerifiedCompatible) {
            const std::string spdx = lower(l.spdx);
            if (l.redistribution_allowed == Tri::No || spdx.find("-nc") != std::string::npos ||
                spdx.find("-nd") != std::string::npos) {
                log.error("license.inconsistent",
                          where + ": marked compatible but forbids redistribution, commercial use or derivatives");
            }
            if (l.redistribution_allowed == Tri::Unknown) {
                log.error("license.inconsistent", where + ": marked compatible but redistribution is still unknown");
            }
        }
        if (s.usage == Usage::InUse && l.attribution_required == Tri::Yes && l.attribution_text.empty()) {
            log.warn("license.no_attribution_text", where + ": attribution is required but no text is recorded");
        }
        if (s.usage == Usage::InUse) {
            if (l.status == LicenseStatus::VerifiedIncompatible) {
                log.error("license.incompatible_in_use", where + ": in use but the licence is incompatible");
            } else if (l.status != LicenseStatus::VerifiedCompatible) {
                log.warn("license.unverified_in_use", where + ": in use with licence status '" +
                                                          std::string(to_string(l.status)) + "'");
            }
            if (l.attribution_required == Tri::Unknown) {
                log.warn("license.attribution_unknown", where + ": attribution obligations not yet established");
            }
            if (l.share_alike_required == Tri::Yes) {
                log.warn("license.share_alike", where + ": share-alike: derived data must keep the same licence");
            }
        }

        validate_review(s.review, where + " review", options, log);
        if (s.review.status == ReviewStatus::Verified && l.status != LicenseStatus::VerifiedCompatible) {
            log.error("source.verified_without_license",
                      where + ": approved for use but the licence is not verified compatible");
        }
        if (options.release && s.usage == Usage::InUse && s.review.status != ReviewStatus::Verified) {
            log.error("release.source_not_approved", where + ": in use in the release but its review status is '" +
                                                         std::string(to_string(s.review.status)) + "'");
        }
    }
}

void validate_provenance(const ProvenanceFile& file, const Registry& registry, const SubjectIndex* subjects,
                         const ValidationOptions& options, geo::IssueLog& log) {
    std::set<std::string> ids;
    if (file.defaults) {
        validate_claim(*file.defaults, file.path + " defaults", registry, file.distribution, nullptr, options, true, log);
        if (options.release && file.distribution == Distribution::Official) {
            log.error("release.default_claims",
                      file.path + ": official content cannot rely on blanket defaults; every fact needs its own claim");
        }
    }
    std::set<std::pair<std::string, std::string>> covered;
    for (const Claim& claim : file.claims) {
        const std::string where = file.path + " claim '" + claim.id + "'";
        if (!ids.insert(claim.id).second) log.error("provenance.duplicate_claim", where + ": duplicate claim id");
        validate_claim(claim, where, registry, file.distribution, subjects, options, false, log);
        covered.emplace(claim.subject, claim.field);
    }
    if (subjects != nullptr && options.release && file.distribution == Distribution::Official) {
        for (const auto& [subject, fields] : subjects->subjects) {
            for (const auto& [field, value] : fields) {
                if (value && !covered.contains({subject, field})) {
                    log.error("release.uncovered_field",
                              file.path + ": " + subject + "." + field + " has no provenance claim");
                }
            }
        }
    }
}

std::optional<SubjectIndex> campaign_subjects(const std::filesystem::path& campaign_json, geo::IssueLog& log) {
    const auto root = load_json(campaign_json, log, "provenance.unknown_target");
    if (!root || !root->is_object()) return std::nullopt;
    SubjectIndex index;
    auto& campaign = index.subjects["campaign"];
    for (const char* key : {"name", "start_date", "description"}) campaign[key] = field_text(*root, key);
    if (root->contains("nations") && (*root)["nations"].is_array()) {
        for (const json& nation : (*root)["nations"]) {
            if (!nation.is_object() || !nation.contains("tag") || !nation["tag"].is_string()) continue;
            auto& fields = index.subjects["nation:" + nation["tag"].get<std::string>()];
            for (const char* key : {"name", "color", "government", "capital", "overlord", "ruler"}) {
                fields[key] = field_text(nation, key);
            }
        }
    }
    if (root->contains("provinces") && (*root)["provinces"].is_object()) {
        for (const auto& [id, state] : (*root)["provinces"].items()) {
            auto& fields = index.subjects["province:" + id];
            for (const char* key : {"owner", "culture", "religion", "population", "base_tax", "base_production",
                                    "base_manpower", "controller", "local_authority", "attribution"}) {
                fields[key] = field_text(state, key);
            }
        }
    }
    return index;
}

std::optional<SubjectIndex> province_set_subjects(const std::filesystem::path& set_json, geo::IssueLog& log) {
    const auto root = load_json(set_json, log, "provenance.unknown_target");
    if (!root || !root->is_object()) return std::nullopt;
    // A province set is a directory: set.json (extent, seeds) and
    // provinces.geojson (official provinces). Geometries are described by
    // claims but never compared as values (they are too large and change
    // through the province review workflow, which has its own hashes).
    SubjectIndex index;
    auto& set = index.subjects["set"];
    set["name"] = field_text(*root, "name");
    set["extent"] = field_text(*root, "extent");
    if (root->contains("generation") && (*root)["generation"].is_object()) {
        set["generation"] = std::nullopt;  // rules described by claims, not compared as a value
        for (const json& s : (*root)["generation"].value("seeds", json::array())) {
            if (!s.is_object() || !s.contains("id") || !s["id"].is_string()) continue;
            index.subjects["province:" + s["id"].get<std::string>()]["seed"] = field_text(s, "seed");
        }
        // Sea zones (generation.method sea_zones): the seed that splits an ocean.
        for (const json& z : (*root)["generation"].value("zones", json::array())) {
            if (!z.is_object() || !z.contains("id") || !z["id"].is_string()) continue;
            if (z.contains("seed")) index.subjects["province:" + z["id"].get<std::string>()]["seed"] = field_text(z, "seed");
        }
    }
    // Straits of a sea set (docs/seas.md): position and connected zones.
    if (root->contains("straits") && (*root)["straits"].is_array()) {
        set["straits"] = std::nullopt;
        for (const json& s : (*root)["straits"]) {
            if (!s.is_object() || !s.contains("id") || !s["id"].is_string()) continue;
            auto& fields = index.subjects["strait:" + s["id"].get<std::string>()];
            fields["at"] = field_text(s, "at");
            fields["zones"] = field_text(s, "zones");
            fields["name"] = field_text(s, "name");
        }
    }
    const std::filesystem::path geojson = set_json.parent_path() / "provinces.geojson";
    if (std::filesystem::exists(geojson)) {
        if (const auto provinces = load_json(geojson, log, "provenance.unknown_target")) {
            for (const json& f : provinces->value("features", json::array())) {
                const json props = f.value("properties", json::object());
                if (!props.contains("id") || !props["id"].is_string()) continue;
                auto& fields = index.subjects["province:" + props["id"].get<std::string>()];
                for (const char* key : {"name", "region_id", "continent_id", "kind"}) fields[key] = field_text(props, key);
                if (props.contains("names") && props["names"].is_object()) {
                    for (const auto& [lang, value] : props["names"].items()) {
                        fields["names." + lang] = field_text(props["names"], lang.c_str());
                    }
                }
                fields["geometry"] = std::nullopt;
            }
            // Retired ids stay valid subjects: their history keeps its provenance.
            for (const json& r : provinces->value("retired", json::array())) {
                if (!r.is_object() || !r.contains("id") || !r["id"].is_string()) continue;
                auto& fields = index.subjects["province:" + r["id"].get<std::string>()];
                fields["name"] = field_text(r, "name");
                fields["geometry"] = std::nullopt;
            }
        }
    }
    return index;
}

RepositoryReport validate_repository(const std::filesystem::path& root, const ValidationOptions& options) {
    RepositoryReport report;
    geo::IssueLog& log = report.log;
    const auto registry = load_registry(root / "data/sources/registry.json", log);
    if (!registry) return report;
    validate_registry(*registry, options, log);
    std::size_t in_use = 0, approved = 0;
    for (const Source& s : registry->sources) {
        in_use += s.usage == Usage::InUse ? 1u : 0u;
        approved += s.review.status == ReviewStatus::Verified ? 1u : 0u;
    }
    report.summary.push_back("registry: " + std::to_string(registry->sources.size()) + " sources, " +
                             std::to_string(in_use) + " in use, " + std::to_string(approved) + " approved");

    // The geographic download manifest must point to an in-use registry entry.
    if (const auto manifest = load_json(root / "data/geo/sources.json", log, "manifest.invalid")) {
        const std::string source_id = manifest->value("source", "");
        const Source* source = registry->find(source_id);
        if (source == nullptr) {
            log.error("manifest.unknown_source", "data/geo/sources.json: 'source' must name a registry entry (got '" +
                                                     source_id + "')");
        } else {
            if (source->usage != Usage::InUse) {
                log.error("manifest.source_not_in_use", "data/geo/sources.json: source '" + source_id + "' is not marked in_use");
            }
            if (manifest->value("version", "") != source->dataset_version) {
                log.error("manifest.version_mismatch", "data/geo/sources.json: version differs from the registry entry");
            }
            if (!ships_safely(*source)) {
                log.error("manifest.unverified_licence",
                          "data/geo/sources.json: geographic data ships in every build; licence of '" + source_id +
                              "' must be verified compatible");
            }
            if (source->checksums_in != "data/geo/sources.json") {
                log.warn("manifest.checksums", "registry entry '" + source_id +
                                                   "' should point 'checksums_in' to data/geo/sources.json");
            }
        }
        if (manifest->contains("datasets") && (*manifest)["datasets"].is_array()) {
            for (const json& d : (*manifest)["datasets"]) {
                const Checksum checksum{"git-blob-sha1", d.value("git_blob_sha1", "")};
                if (!is_valid_checksum(checksum)) {
                    log.error("registry.bad_checksum", "data/geo/sources.json: dataset '" + d.value("id", "?") +
                                                           "' has a malformed git_blob_sha1");
                }
            }
        }
    }

    // Every historical/design dataset needs a provenance file, and every
    // provenance file must describe a real dataset.
    struct Target {
        std::string kind;
        std::filesystem::path data;
        std::filesystem::path provenance;
    };
    std::vector<Target> targets;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(root / "data/campaigns", ec)) {
        if (!entry.is_directory()) continue;
        const std::string id = entry.path().filename().string();
        targets.push_back({"campaign", entry.path() / "campaign.json", root / "data/provenance/campaigns" / (id + ".json")});
    }
    for (const auto& entry : std::filesystem::directory_iterator(root / "data/world/provinces", ec)) {
        if (!entry.is_directory() || !std::filesystem::exists(entry.path() / "set.json")) continue;
        const std::string id = entry.path().filename().string();
        targets.push_back({"province_set", entry.path() / "set.json", root / "data/provenance/province_sets" / (id + ".json")});
    }
    std::sort(targets.begin(), targets.end(), [](const Target& a, const Target& b) { return a.data < b.data; });
    std::set<std::filesystem::path> expected;
    for (const Target& t : targets) {
        expected.insert(t.provenance.lexically_normal());
        const std::string data_rel = std::filesystem::relative(t.data, root).generic_string();
        if (!std::filesystem::exists(t.provenance)) {
            log.error("provenance.missing_file", data_rel + ": no provenance file (expected " +
                                                     std::filesystem::relative(t.provenance, root).generic_string() + ")");
            continue;
        }
        const auto file = load_provenance(t.provenance, log);
        if (!file) continue;
        const auto subjects = t.kind == "campaign" ? campaign_subjects(t.data, log) : province_set_subjects(t.data, log);
        if (file->target != data_rel) {
            log.error("provenance.unknown_target", file->path + ": target must be '" + data_rel + "'");
        }
        validate_provenance(*file, *registry, subjects ? &*subjects : nullptr, options, log);

        std::size_t verified = 0;
        std::set<std::pair<std::string, std::string>> covered;
        for (const Claim& c : file->claims) {
            verified += c.review.status == ReviewStatus::Verified ? 1u : 0u;
            covered.emplace(c.subject, c.field);
        }
        std::size_t values = 0, explicit_values = 0;
        if (subjects) {
            for (const auto& [subject, fields] : subjects->subjects) {
                for (const auto& [field, value] : fields) {
                    if (!value) continue;
                    ++values;
                    explicit_values += covered.contains({subject, field}) ? 1u : 0u;
                }
            }
        }
        std::string line = data_rel + " [" + std::string(to_string(file->distribution)) + "]: " +
                           std::to_string(file->claims.size()) + " claims (" + std::to_string(verified) + " verified), " +
                           std::to_string(explicit_values) + "/" + std::to_string(values) + " values with an explicit claim";
        if (file->defaults) {
            line += "; others: " + std::string(to_string(file->defaults->kind)) + "/" +
                    std::string(to_string(file->defaults->review.status));
        }
        report.summary.push_back(line);
    }
    for (const char* kind : {"campaigns", "province_sets"}) {
        for (const auto& file : json_files(root / "data/provenance" / kind)) {
            if (!expected.contains(file.lexically_normal())) {
                log.error("provenance.orphan", std::filesystem::relative(file, root).generic_string() +
                                                   ": describes a dataset that does not exist");
            }
        }
    }
    return report;
}

std::vector<std::string> attribution_lines(const Registry& registry) {
    std::vector<std::string> lines;
    for (const Source& s : registry.sources) {
        if (s.usage != Usage::InUse) continue;
        std::string line = s.title + (s.dataset_version.empty() ? "" : " " + s.dataset_version) + " — " + s.creator +
                           " — licence: " + s.license.name + " (" + std::string(to_string(s.license.status)) + ")";
        if (!s.license.attribution_text.empty()) line += " — \"" + s.license.attribution_text + "\"";
        if (s.license.attribution_required == Tri::Unknown) line += " — attribution obligations: unknown";
        lines.push_back(line);
    }
    return lines;
}

}  // namespace aeternum::sources

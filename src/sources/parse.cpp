#include "sources/parse.hpp"

#include <fstream>
#include <initializer_list>
#include <nlohmann/json.hpp>
#include <set>
#include <sstream>

namespace aeternum::sources {

namespace {

using nlohmann::json;

// Collects structural errors for one object, with a readable context path.
class Reader {
public:
    Reader(const json& object, std::string context, geo::IssueLog& log)
        : object_(object), context_(std::move(context)), log_(log) {
        if (!object_.is_object()) error("schema.type", "must be an object");
    }

    [[nodiscard]] bool ok() const { return object_.is_object(); }
    [[nodiscard]] const std::string& context() const { return context_; }

    std::string text(const char* key, bool required) {
        seen_.insert(key);
        if (!ok() || !object_.contains(key) || object_[key].is_null()) {
            if (required) error("schema.required", std::string("missing required field '") + key + "'");
            return {};
        }
        if (!object_[key].is_string()) {
            error("schema.type", std::string("'") + key + "' must be a string");
            return {};
        }
        std::string value = object_[key].get<std::string>();
        if (required && value.empty()) error("schema.required", std::string("'") + key + "' must not be empty");
        return value;
    }

    template <typename E>
    E enumerated(const char* key, std::optional<E> (*parse)(std::string_view), E fallback, bool required) {
        const std::string value = text(key, required);
        if (value.empty()) return fallback;
        if (const std::optional<E> parsed = parse(value)) return *parsed;
        error("schema.enum", std::string("'") + key + "' has unknown value '" + value + "'");
        return fallback;
    }

    // Returns the raw JSON text of a value of any type (null = absent).
    std::optional<std::string> raw(const char* key) {
        seen_.insert(key);
        if (!ok() || !object_.contains(key) || object_[key].is_null()) return std::nullopt;
        return object_[key].dump();
    }

    const json* child(const char* key, json::value_t type, bool required) {
        seen_.insert(key);
        if (!ok() || !object_.contains(key) || object_[key].is_null()) {
            if (required) error("schema.required", std::string("missing required field '") + key + "'");
            return nullptr;
        }
        if (object_[key].type() != type) {
            error("schema.type", std::string("'") + key + "' has the wrong type");
            return nullptr;
        }
        return &object_[key];
    }

    std::vector<std::string> strings(const char* key, bool required) {
        std::vector<std::string> out;
        const json* list = child(key, json::value_t::array, required);
        if (list == nullptr) return out;
        for (const json& item : *list) {
            if (item.is_string()) out.push_back(item.get<std::string>());
            else error("schema.type", std::string("'") + key + "' must contain strings");
        }
        return out;
    }

    // Unknown keys are almost always typos of real ones: report them.
    void finish() {
        if (!ok()) return;
        for (const auto& [key, value] : object_.items()) {
            if (key.rfind("$", 0) == 0) continue;  // "$comment" style annotations are allowed
            if (!seen_.contains(key)) log_.warn("schema.unknown_field", context_ + ": unknown field '" + key + "'");
        }
    }

    void error(std::string_view code, const std::string& message) { log_.error(code, context_ + ": " + message); }

private:
    const json& object_;
    std::string context_;
    geo::IssueLog& log_;
    std::set<std::string> seen_;
};

Review read_review(const json& value, const std::string& context, geo::IssueLog& log) {
    Review review;
    Reader r(value, context, log);
    review.status = r.enumerated("status", &parse_review_status, ReviewStatus::Draft, true);
    if (const json* history = r.child("history", json::value_t::array, false)) {
        for (std::size_t i = 0; i < history->size(); ++i) {
            Reader e((*history)[i], context + ".history[" + std::to_string(i) + "]", log);
            ReviewEvent event;
            event.from = e.enumerated("from", &parse_review_status, ReviewStatus::Draft, true);
            event.to = e.enumerated("to", &parse_review_status, ReviewStatus::Draft, true);
            event.by = e.text("by", true);
            event.at = e.text("at", true);
            event.note = e.text("note", false);
            e.finish();
            review.history.push_back(std::move(event));
        }
    }
    r.finish();
    return review;
}

std::vector<Citation> read_citations(const json* list, const std::string& context, geo::IssueLog& log) {
    std::vector<Citation> out;
    if (list == nullptr) return out;
    for (std::size_t i = 0; i < list->size(); ++i) {
        Reader c((*list)[i], context + ".sources[" + std::to_string(i) + "]", log);
        Citation citation;
        citation.source = c.text("source", true);
        citation.citation = c.text("citation", false);
        citation.locator = c.text("locator", false);
        citation.accessed_at = c.text("accessed_at", false);
        c.finish();
        out.push_back(std::move(citation));
    }
    return out;
}

Claim read_claim(const json& value, const std::string& context, geo::IssueLog& log, bool is_default) {
    Claim claim;
    Reader r(value, context, log);
    claim.id = r.text("id", !is_default);
    claim.subject = r.text("subject", !is_default);
    claim.field = r.text("field", !is_default);
    claim.value = r.raw("value");
    claim.kind = r.enumerated("kind", &parse_claim_kind, ClaimKind::Unknown, true);
    claim.sources = read_citations(r.child("sources", json::value_t::array, false), context, log);
    claim.rationale = r.text("rationale", false);
    claim.valid_from = r.text("valid_from", false);
    claim.valid_to = r.text("valid_to", false);
    const std::string confidence = r.text("confidence", false);
    if (!confidence.empty()) {
        claim.confidence = parse_confidence(confidence);
        if (!claim.confidence) r.error("schema.enum", "'confidence' has unknown value '" + confidence + "'");
    }
    claim.estimate_method = r.text("estimate_method", false);
    if (const json* alternatives = r.child("alternatives", json::value_t::array, false)) {
        for (std::size_t i = 0; i < alternatives->size(); ++i) {
            const std::string where = context + ".alternatives[" + std::to_string(i) + "]";
            Reader a((*alternatives)[i], where, log);
            Alternative alternative;
            alternative.value = a.raw("value");
            alternative.sources = read_citations(a.child("sources", json::value_t::array, false), where, log);
            alternative.note = a.text("note", false);
            a.finish();
            claim.alternatives.push_back(std::move(alternative));
        }
    }
    claim.notes = r.text("notes", false);
    if (const json* review = r.child("review", json::value_t::object, true)) claim.review = read_review(*review, context + ".review", log);
    r.finish();
    return claim;
}

std::optional<json> parse_json(std::string_view text, std::string_view context, geo::IssueLog& log) {
    try {
        return json::parse(text.begin(), text.end());
    } catch (const json::parse_error& e) {
        log.error("schema.syntax", std::string(context) + ": invalid JSON (" + e.what() + ")");
        return std::nullopt;
    }
}

std::string read_file(const std::filesystem::path& path, geo::IssueLog& log, bool& ok) {
    std::ifstream file(path, std::ios::binary);
    ok = static_cast<bool>(file);
    if (!ok) {
        log.error("schema.missing_file", path.generic_string() + ": cannot open file");
        return {};
    }
    std::ostringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

}  // namespace

std::optional<Registry> parse_registry(std::string_view text, std::string_view context, geo::IssueLog& log) {
    const auto root = parse_json(text, context, log);
    if (!root) return std::nullopt;
    const std::size_t errors_before = log.error_count();
    Reader r(*root, std::string(context), log);
    if (r.text("schema", true) != kRegistrySchema && r.ok()) {
        r.error("schema.version", "expected schema '" + std::string(kRegistrySchema) + "'");
    }
    Registry registry;
    if (const json* list = r.child("sources", json::value_t::array, true)) {
        for (std::size_t i = 0; i < list->size(); ++i) {
            const json& entry = (*list)[i];
            const std::string id = entry.is_object() && entry.contains("id") && entry["id"].is_string()
                                       ? entry["id"].get<std::string>()
                                       : "#" + std::to_string(i);
            const std::string where = std::string(context) + " source '" + id + "'";
            Reader s(entry, where, log);
            Source source;
            source.id = s.text("id", true);
            source.title = s.text("title", true);
            source.creator = s.text("creator", true);
            source.publisher = s.text("publisher", false);
            source.url = s.text("url", true);
            source.dataset_version = s.text("dataset_version", false);
            source.accessed_at = s.text("accessed_at", false);
            source.publication_date = s.text("publication_date", false);
            source.data_types = s.strings("data_type", true);
            source.geographic_coverage = s.text("geographic_coverage", true);
            source.checksums_in = s.text("checksums_in", false);
            source.notes = s.text("notes", false);
            source.usage = s.enumerated("usage", &parse_usage, Usage::Candidate, true);
            if (const json* period = s.child("historical_period", json::value_t::object, true)) {
                Reader p(*period, where + ".historical_period", log);
                source.historical_period.from = p.text("from", false);
                source.historical_period.to = p.text("to", false);
                source.historical_period.note = p.text("note", false);
                p.finish();
            }
            if (const json* checksum = s.child("checksum", json::value_t::object, false)) {
                Reader c(*checksum, where + ".checksum", log);
                source.checksum = Checksum{c.text("algorithm", true), c.text("value", true)};
                c.finish();
            }
            if (const json* license = s.child("license", json::value_t::object, true)) {
                Reader l(*license, where + ".license", log);
                License& lic = source.license;
                lic.name = l.text("name", true);
                lic.spdx = l.text("spdx", false);
                lic.url = l.text("url", false);
                lic.status = l.enumerated("status", &parse_license_status, LicenseStatus::Unknown, true);
                lic.attribution_required = l.enumerated("attribution_required", &parse_tri, Tri::Unknown, true);
                lic.redistribution_allowed = l.enumerated("redistribution_allowed", &parse_tri, Tri::Unknown, true);
                lic.share_alike_required = l.enumerated("share_alike_required", &parse_tri, Tri::Unknown, true);
                lic.attribution_text = l.text("attribution_text", false);
                lic.conditions = l.text("conditions", false);
                if (const json* evidence = l.child("evidence", json::value_t::array, false)) {
                    for (std::size_t k = 0; k < evidence->size(); ++k) {
                        Reader e((*evidence)[k], where + ".license.evidence[" + std::to_string(k) + "]", log);
                        lic.evidence.push_back(
                            LicenseEvidence{e.text("url", true), e.text("quote", true), e.text("checked_at", true),
                                            e.text("checked_by", true)});
                        e.finish();
                    }
                }
                l.finish();
            }
            if (const json* review = s.child("review", json::value_t::object, true)) {
                source.review = read_review(*review, where + ".review", log);
            }
            s.finish();
            registry.sources.push_back(std::move(source));
        }
    }
    r.finish();
    if (log.error_count() > errors_before && registry.sources.empty()) return std::nullopt;
    return registry;
}

std::optional<ProvenanceFile> parse_provenance(std::string_view text, std::string_view context, geo::IssueLog& log) {
    const auto root = parse_json(text, context, log);
    if (!root) return std::nullopt;
    Reader r(*root, std::string(context), log);
    if (!r.ok()) return std::nullopt;
    if (r.text("schema", true) != kProvenanceSchema) {
        r.error("schema.version", "expected schema '" + std::string(kProvenanceSchema) + "'");
    }
    ProvenanceFile file;
    file.path = std::string(context);
    file.dataset = r.text("dataset", true);
    file.target = r.text("target", true);
    file.distribution = r.enumerated("distribution", &parse_distribution, Distribution::Development, true);
    if (const json* defaults = r.child("defaults", json::value_t::object, false)) {
        file.defaults = read_claim(*defaults, std::string(context) + " defaults", log, true);
    }
    if (const json* claims = r.child("claims", json::value_t::array, true)) {
        for (std::size_t i = 0; i < claims->size(); ++i) {
            const json& entry = (*claims)[i];
            const std::string id = entry.is_object() && entry.contains("id") && entry["id"].is_string()
                                       ? entry["id"].get<std::string>()
                                       : "#" + std::to_string(i);
            file.claims.push_back(read_claim(entry, std::string(context) + " claim '" + id + "'", log, false));
        }
    }
    r.finish();
    return file;
}

std::optional<Registry> load_registry(const std::filesystem::path& path, geo::IssueLog& log) {
    bool ok = false;
    const std::string text = read_file(path, log, ok);
    return ok ? parse_registry(text, path.filename().generic_string(), log) : std::nullopt;
}

std::optional<ProvenanceFile> load_provenance(const std::filesystem::path& path, geo::IssueLog& log) {
    bool ok = false;
    const std::string text = read_file(path, log, ok);
    if (!ok) return std::nullopt;
    auto file = parse_provenance(text, path.generic_string(), log);
    return file;
}

}  // namespace aeternum::sources

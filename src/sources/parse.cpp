#include "sources/parse.hpp"

#include "sources/research.hpp"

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

    bool flag(const char* key) {
        seen_.insert(key);
        if (!ok() || !object_.contains(key) || object_[key].is_null()) return false;
        if (!object_[key].is_boolean()) {
            error("schema.type", std::string("'") + key + "' must be true or false");
            return false;
        }
        return object_[key].get<bool>();
    }

    int integer(const char* key, bool required) {
        seen_.insert(key);
        if (!ok() || !object_.contains(key) || object_[key].is_null()) {
            if (required) error("schema.required", std::string("missing required field '") + key + "'");
            return 0;
        }
        if (!object_[key].is_number_integer()) {
            error("schema.type", std::string("'") + key + "' must be an integer");
            return 0;
        }
        return object_[key].get<int>();
    }

    double number(const char* key, bool required) {
        seen_.insert(key);
        if (!ok() || !object_.contains(key) || object_[key].is_null()) {
            if (required) error("schema.required", std::string("missing required field '") + key + "'");
            return 0;
        }
        if (!object_[key].is_number()) {
            error("schema.type", std::string("'") + key + "' must be a number");
            return 0;
        }
        return object_[key].get<double>();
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
    claim.research = r.strings("research", false);
    if (const json* review = r.child("review", json::value_t::object, true)) claim.review = read_review(*review, context + ".review", log);
    r.finish();
    return claim;
}

// --- research layer (phase 5.1) ----------------------------------------------

std::vector<ResearchCitation> read_research_citations(const json* list, const std::string& context, geo::IssueLog& log) {
    std::vector<ResearchCitation> out;
    if (list == nullptr) return out;
    for (std::size_t i = 0; i < list->size(); ++i) {
        const std::string where = context + ".sources[" + std::to_string(i) + "]";
        Reader c((*list)[i], where, log);
        ResearchCitation citation;
        citation.source = c.text("source", true);
        if (const json* locator = c.child("locator", json::value_t::object, false)) {
            Reader l(*locator, where + ".locator", log);
            Locator& loc = citation.locator;
            loc.page = l.text("page", false);
            loc.chapter = l.text("chapter", false);
            loc.section = l.text("section", false);
            loc.paragraph = l.text("paragraph", false);
            loc.document = l.text("document", false);
            loc.shelfmark = l.text("shelfmark", false);
            loc.url = l.text("url", false);
            loc.resource_id = l.text("resource_id", false);
            l.finish();
        }
        citation.note = c.text("note", false);
        c.finish();
        out.push_back(std::move(citation));
    }
    return out;
}

std::optional<ResearchPeriod> read_period(Reader& owner, const char* key, const std::string& context, geo::IssueLog& log) {
    const json* value = owner.child(key, json::value_t::object, false);
    if (value == nullptr) return std::nullopt;
    Reader p(*value, context + "." + key, log);
    ResearchPeriod period;
    period.from = p.text("from", false);
    period.to = p.text("to", false);
    period.precision = p.text("precision", true);
    period.earliest = p.text("earliest", false);
    period.latest = p.text("latest", false);
    period.event_date = p.text("event_date", false);
    period.note = p.text("note", false);
    p.finish();
    return period;
}

std::optional<Confidence> read_confidence(Reader& r, const char* key) {
    const std::string value = r.text(key, false);
    if (value.empty()) return std::nullopt;
    const std::optional<Confidence> parsed = parse_confidence(value);
    if (!parsed) r.error("schema.enum", std::string("'") + key + "' has unknown value '" + value + "'");
    return parsed;
}

std::vector<RevisionEvent> read_history(Reader& owner, const std::string& context, geo::IssueLog& log) {
    std::vector<RevisionEvent> out;
    const json* history = owner.child("history", json::value_t::array, false);
    if (history == nullptr) return out;
    for (std::size_t i = 0; i < history->size(); ++i) {
        Reader e((*history)[i], context + ".history[" + std::to_string(i) + "]", log);
        RevisionEvent event;
        event.revision = e.integer("revision", true);
        event.from = e.enumerated("from", &parse_research_status, ResearchStatus::Draft, true);
        event.to = e.enumerated("to", &parse_research_status, ResearchStatus::Draft, true);
        event.by = e.text("by", true);
        event.at = e.text("at", true);
        event.note = e.text("note", true);
        e.finish();
        out.push_back(std::move(event));
    }
    return out;
}

std::optional<Controversy> read_controversy(Reader& owner, const std::string& context, geo::IssueLog& log) {
    const json* value = owner.child("controversy", json::value_t::object, false);
    if (value == nullptr) return std::nullopt;
    Reader c(*value, context + ".controversy", log);
    Controversy out{c.text("status", true), c.text("reasons", false), c.text("consensus", false), c.text("unknowns", false),
                    c.text("dependencies", false)};
    c.finish();
    return out;
}

std::vector<CensusClassification> read_classifications(Reader& owner, const char* key, const std::string& context,
                                                       geo::IssueLog& log) {
    std::vector<CensusClassification> out;
    const json* list = owner.child(key, json::value_t::array, false);
    if (list == nullptr) return out;
    for (std::size_t i = 0; i < list->size(); ++i) {
        Reader c((*list)[i], context + "." + key + "[" + std::to_string(i) + "]", log);
        CensusClassification entry;
        entry.category = c.text("category", true);
        entry.claims = c.strings("claims", false);
        entry.note = c.text("note", false);
        c.finish();
        out.push_back(std::move(entry));
    }
    return out;
}

CensusRecord read_census_record(const json& value, const std::string& context, geo::IssueLog& log) {
    CensusRecord record;
    Reader r(value, context, log);
    record.province = r.text("province", true);
    record.name = r.text("name", false);
    if (const json* geography = r.child("geography", json::value_t::object, true)) {
        Reader g(*geography, context + ".geography", log);
        record.geography.continent = g.text("continent", true);
        record.geography.macroregion = g.text("macroregion", true);
        record.geography.subregion = g.text("subregion", true);
        record.geography.research_area = g.text("research_area", false);
        record.geography.modern_reference = g.text("modern_reference", false);
        record.geography.area_km2 = g.number("area_km2", false);
        record.geography.coastal = g.flag("coastal");
        g.finish();
    }
    if (const json* dataset = r.child("dataset_1444", json::value_t::object, false)) {
        Reader d(*dataset, context + ".dataset_1444", log);
        record.dataset_attribution = d.text("attribution", false);
        record.dataset_rule = d.text("rule", false);
        record.dataset_confidence = d.text("confidence", false);
        record.dataset_gap = d.text("gap", false);
        record.claimed_by = d.strings("claimed_by", false);
        d.finish();
    }
    record.classifications = read_classifications(r, "classifications", context, log);
    record.alternatives = read_classifications(r, "alternatives", context, log);
    if (const json* presence = r.child("presence", json::value_t::object, true)) {
        Reader p(*presence, context + ".presence", log);
        record.presence = p.text("status", true);
        record.presence_claims = p.strings("claims", false);
        p.finish();
    }
    record.precision = r.text("precision", true);
    const std::string confidence = r.text("confidence", true);
    if (!confidence.empty()) {
        record.confidence = parse_confidence(confidence);
        if (!record.confidence) r.error("schema.enum", "'confidence' has unknown value '" + confidence + "'");
    }
    record.controversy = read_controversy(r, context, log);
    record.research_needs = r.text("research_needs", false);
    record.gaps = r.text("gaps", false);
    record.status = r.enumerated("status", &parse_research_status, ResearchStatus::Draft, true);
    record.revision = r.integer("revision", true);
    record.history = read_history(r, context, log);
    record.notes = r.text("notes", false);
    r.finish();
    return record;
}

ResearchClaim read_research_claim(const json& value, const std::string& context, geo::IssueLog& log) {
    ResearchClaim claim;
    Reader r(value, context, log);
    claim.id = r.text("id", true);
    claim.summary = r.text("summary", true);
    claim.subject = r.text("subject", true);
    claim.information_type = r.text("information_type", true);
    claim.category = r.enumerated("category", &parse_epistemic_category, EpistemicCategory::Unknown, true);
    claim.period = read_period(r, "period", context, log);
    claim.area = r.text("area", false);
    if (const json* provinces = r.child("provinces", json::value_t::array, false)) {
        for (std::size_t i = 0; i < provinces->size(); ++i) {
            Reader p((*provinces)[i], context + ".provinces[" + std::to_string(i) + "]", log);
            claim.provinces.push_back(ProvinceLink{p.text("province", true), p.text("fit", true)});
            p.finish();
        }
    }
    if (const json* territory = r.child("territory", json::value_t::object, false)) {
        Reader t(*territory, context + ".territory", log);
        TerritorySpec spec;
        spec.relation = t.enumerated("relation", &parse_territorial_relation, TerritorialRelation::Undocumented, true);
        spec.exclusive = t.flag("exclusive");
        spec.localization = t.text("localization", true);
        spec.boundary = t.text("boundary", true);
        spec.overlaps = t.strings("overlaps", false);
        spec.competences = t.strings("competences", false);
        spec.discontinuous = t.flag("discontinuous");
        t.finish();
        claim.territory = std::move(spec);
    }
    if (const json* characteristic = r.child("characteristic", json::value_t::object, false)) {
        Reader c(*characteristic, context + ".characteristic", log);
        claim.characteristic = Characteristic{c.strings("values", false), c.text("label", false)};
        c.finish();
    }
    if (const json* relation = r.child("relation", json::value_t::object, false)) {
        Reader e(*relation, context + ".relation", log);
        EntityRelation rel;
        rel.type = e.text("type", true);
        rel.object = e.text("object", false);
        rel.nature = e.text("nature", false);
        rel.degree = e.text("degree", false);
        rel.competences = e.strings("competences", false);
        e.finish();
        claim.relation = std::move(rel);
    }
    claim.sources = read_research_citations(r.child("sources", json::value_t::array, false), context, log);
    if (const json* confidence = r.child("confidence", json::value_t::object, false)) {
        Reader c(*confidence, context + ".confidence", log);
        claim.confidence.overall = read_confidence(c, "overall");
        claim.confidence.existence = read_confidence(c, "existence");
        claim.confidence.location = read_confidence(c, "location");
        claim.confidence.chronology = read_confidence(c, "chronology");
        claim.confidence.authority_form = read_confidence(c, "authority_form");
        claim.confidence.extent = read_confidence(c, "extent");
        c.finish();
    }
    if (const json* alternatives = r.child("alternatives", json::value_t::array, false)) {
        for (std::size_t i = 0; i < alternatives->size(); ++i) {
            const std::string where = context + ".alternatives[" + std::to_string(i) + "]";
            Reader a((*alternatives)[i], where, log);
            Interpretation alt;
            alt.id = a.text("id", true);
            alt.summary = a.text("summary", true);
            alt.sources = read_research_citations(a.child("sources", json::value_t::array, false), where, log);
            alt.method = a.text("method", false);
            alt.note = a.text("note", false);
            a.finish();
            claim.alternatives.push_back(std::move(alt));
        }
    }
    claim.controversy = read_controversy(r, context, log);
    claim.method = r.text("method", false);
    claim.status = r.enumerated("status", &parse_research_status, ResearchStatus::Draft, true);
    claim.importance = r.enumerated("importance", &parse_importance, Importance::Standard, false);
    claim.superseded_by = r.text("superseded_by", false);
    claim.incorporates_material = r.flag("incorporates_material");
    claim.revision = r.integer("revision", true);
    claim.history = read_history(r, context, log);
    claim.notes = r.text("notes", false);
    r.finish();
    return claim;
}

HistoricalEntity read_entity(const json& value, const std::string& context, geo::IssueLog& log) {
    HistoricalEntity entity;
    Reader r(value, context, log);
    entity.id = r.text("id", true);
    entity.kind = r.text("kind", true);
    if (const json* names = r.child("names", json::value_t::array, false)) {
        for (std::size_t i = 0; i < names->size(); ++i) {
            const std::string where = context + ".names[" + std::to_string(i) + "]";
            Reader n((*names)[i], where, log);
            NameRecord name;
            name.form = n.text("form", true);
            name.type = n.text("type", true);
            name.language = n.text("language", false);
            name.script = n.text("script", false);
            name.period = read_period(n, "period", where, log);
            name.meaning = n.text("meaning", false);
            name.sources = read_research_citations(n.child("sources", json::value_t::array, false), where, log);
            name.rationale = n.text("rationale", false);
            n.finish();
            entity.names.push_back(std::move(name));
        }
    }
    entity.description = r.text("description", false);
    entity.notes = r.text("notes", false);
    r.finish();
    return entity;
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
            source.url = s.text("url", false);  // required for digital sources: checked by the validator
            const std::string source_class = s.text("source_class", false);
            if (!source_class.empty()) {
                source.source_class = parse_source_class(source_class);
                if (!source.source_class) s.error("schema.enum", "'source_class' has unknown value '" + source_class + "'");
            }
            source.source_type = s.text("source_type", false);
            source.medium = s.enumerated("medium", &parse_medium, Medium::Digital, false);
            source.languages = s.strings("languages", false);
            source.edition = s.text("edition", false);
            source.isbn = s.text("isbn", false);
            source.doi = s.text("doi", false);
            source.content_updated_at = s.text("content_updated_at", false);
            source.limitations = s.text("limitations", false);
            source.supersedes = s.text("supersedes", false);
            source.depends_on = s.strings("depends_on", false);
            if (const json* archive = s.child("archive", json::value_t::object, false)) {
                Reader a(*archive, where + ".archive", log);
                source.archive = ArchiveReference{a.text("institution", false), a.text("fonds", false),
                                                  a.text("series", false), a.text("unit", false),
                                                  a.text("shelfmark", false)};
                a.finish();
            }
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

std::optional<ResearchFile> parse_research(std::string_view text, std::string_view context, geo::IssueLog& log) {
    const auto root = parse_json(text, context, log);
    if (!root) return std::nullopt;
    Reader r(*root, std::string(context), log);
    if (!r.ok()) return std::nullopt;
    if (r.text("schema", true) != kResearchSchema) {
        r.error("schema.version", "expected schema '" + std::string(kResearchSchema) + "'");
    }
    ResearchFile file;
    file.path = std::string(context);
    file.region = r.text("region", true);
    if (const json* entities = r.child("entities", json::value_t::array, false)) {
        for (std::size_t i = 0; i < entities->size(); ++i) {
            file.entities.push_back(read_entity((*entities)[i], file.path + " entity #" + std::to_string(i), log));
        }
    }
    if (const json* claims = r.child("claims", json::value_t::array, true)) {
        for (std::size_t i = 0; i < claims->size(); ++i) {
            const json& entry = (*claims)[i];
            const std::string id = entry.is_object() && entry.contains("id") && entry["id"].is_string()
                                       ? entry["id"].get<std::string>()
                                       : "#" + std::to_string(i);
            file.claims.push_back(read_research_claim(entry, file.path + " claim '" + id + "'", log));
        }
    }
    if (const json* census = r.child("census", json::value_t::array, false)) {
        for (std::size_t i = 0; i < census->size(); ++i) {
            const json& entry = (*census)[i];
            const std::string id = entry.is_object() && entry.contains("province") && entry["province"].is_string()
                                       ? entry["province"].get<std::string>()
                                       : "#" + std::to_string(i);
            file.census.push_back(read_census_record(entry, file.path + " census '" + id + "'", log));
        }
    }
    r.finish();
    return file;
}

std::optional<ResearchFile> load_research(const std::filesystem::path& path, geo::IssueLog& log) {
    bool ok = false;
    const std::string text = read_file(path, log, ok);
    return ok ? parse_research(text, path.generic_string(), log) : std::nullopt;
}

}  // namespace aeternum::sources

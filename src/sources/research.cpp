#include "sources/research.hpp"

#include "sources/vocabulary.hpp"

#include <algorithm>
#include <array>
#include <map>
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

using C = EpistemicCategory;
using S = ResearchStatus;
using T = TerritorialRelation;

constexpr std::array<std::pair<C, std::string_view>, 8> kCategory{{
    {C::Documented, "documented"},
    {C::Reconstruction, "reconstruction"},
    {C::TerritorialInference, "territorial_inference"},
    {C::Estimate, "estimate"},
    {C::Hypothesis, "hypothesis"},
    {C::Approximation, "approximation"},
    {C::Original, "original"},
    {C::Unknown, "unknown"},
}};
constexpr std::array<std::pair<S, std::string_view>, 9> kStatus{{
    {S::Draft, "draft"},
    {S::Researching, "researching"},
    {S::Documented, "documented"},
    {S::ReconstructionVerified, "reconstruction_verified"},
    {S::Disputed, "disputed"},
    {S::NeedsRevision, "needs_revision"},
    {S::ApprovedForIntegration, "approved_for_integration"},
    {S::Rejected, "rejected"},
    {S::Superseded, "superseded"},
}};
constexpr std::array<std::pair<T, std::string_view>, 14> kRelation{{
    {T::Sovereignty, "sovereignty"},
    {T::Control, "control"},
    {T::Influence, "influence"},
    {T::Dependency, "dependency"},
    {T::Tributary, "tributary"},
    {T::Inhabited, "inhabited"},
    {T::Frequented, "frequented"},
    {T::SeasonalUse, "seasonal_use"},
    {T::LocalAuthority, "local_authority"},
    {T::Shared, "shared"},
    {T::Contested, "contested"},
    {T::Undocumented, "undocumented"},
    {T::Jurisdiction, "jurisdiction"},
    {T::Claimed, "claimed"},
}};
constexpr std::array<std::pair<Importance, std::string_view>, 2> kImportance{{
    {Importance::Standard, "standard"}, {Importance::Major, "major"},
}};

const std::set<std::string> kInformationTypes{
    "existence",  "location",           "chronology", "authority_form", "territorial_extent", "territorial_relation",
    "name",       "population",         "ruler",      "dynasty",        "capital",            "political_relation",
    "collective_identity", "claim",     "human_presence", "other",
    // Phase 5.3: characteristics of political organisations and their relations.
    "organization_type", "legitimacy", "power_distribution", "decision_making", "succession", "competence",
    "mobilization", "institution", "continuity"};
// Entity kinds, characteristic values and relation types live in the versioned
// catalogue (phase 5.3B, data/history/vocabulary/political_organizations.json).

// One rule for every closed value: active passes, deprecated warns, an alias or a
// replaced value is refused with its migration, unknown/incompatible use `code`.
// Returns true when the value is usable.
bool check_vocabulary(std::string_view set, const std::string& value, const std::string& what, std::string_view code,
                      const std::string& where, geo::IssueLog& log) {
    const ValueCheck r = check_value(default_vocabulary(), set, value);
    switch (r.status) {
        case ValueStatus::Active: return true;
        case ValueStatus::Deprecated:
            log.warn("vocabulary.deprecated", where + ": " + what + " '" + value + "' is deprecated" + (r.hint.empty() ? "" : ": " + r.hint));
            return true;
        case ValueStatus::Replaced:
            log.error("vocabulary.replaced", where + ": " + what + " '" + value + "' was replaced: " + r.hint);
            return false;
        case ValueStatus::Alias:
            log.error("vocabulary.alias", where + ": " + what + " '" + value + "' is an alias: " + r.hint);
            return false;
        case ValueStatus::Incompatible:
            log.error(code, where + ": unknown " + what + " '" + value + "' (" + r.hint + ", not of '" + std::string(set) + "')");
            return false;
        case ValueStatus::Unknown: break;
    }
    log.error(code, where + ": unknown " + what + " '" + value + "'");
    return false;
}
const std::set<std::string> kNameTypes{"endonym",        "exonym",    "contemporary_attestation", "historiographic",
                                       "transliteration", "variant", "game_convention"};
const std::set<std::string> kPrecisions{"day", "month", "year", "decade", "century", "approximate", "unknown"};
const std::set<std::string> kFits{"exact", "partial", "approximate", "uncertain"};
const std::set<std::string> kLocalizations{"precise", "approximate", "regional", "unknown"};
const std::set<std::string> kBoundaries{"defined", "fuzzy", "unknown"};

bool is_valid_research_id(const std::string& id) {
    if (id.empty() || id.size() > 120 || !((id[0] >= 'a' && id[0] <= 'z') || (id[0] >= '0' && id[0] <= '9'))) return false;
    for (const char c : id) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-';
        if (!ok) return false;
    }
    return true;
}

bool needs_sources(C category) {
    return category == C::Documented || category == C::Reconstruction || category == C::TerritorialInference ||
           category == C::Estimate || category == C::Hypothesis;
}

// A claim at one of these statuses has been judged by a person: it needs precise references.
bool is_judged(S status) {
    return status == S::Documented || status == S::ReconstructionVerified || status == S::ApprovedForIntegration ||
           status == S::Disputed;
}

bool needs_person(S to) {
    return to == S::Documented || to == S::ReconstructionVerified || to == S::ApprovedForIntegration || to == S::Superseded;
}

bool is_full_date(const std::string& text) { return text.size() == 10 && is_valid_date(text); }

// Compares two valid partial dates on their common precision: "1450" and
// "1450-06" are equal, so a period ending in 1450 still contains June 1450.
int compare_common(const std::string& a, const std::string& b) {
    const std::size_t n = std::min(a.size(), b.size());
    return a.compare(0, n, b, 0, n);
}

void check_citations(const std::vector<ResearchCitation>& citations, const Registry& registry, bool precise,
                     const std::string& where, geo::IssueLog& log) {
    for (const ResearchCitation& c : citations) {
        const Source* source = registry.find(c.source);
        if (source == nullptr) {
            log.error("research.unknown_source", where + ": cites '" + c.source + "', which is not in the registry");
            continue;
        }
        if (c.locator.empty()) {
            if (precise) {
                log.error("research.no_locator", where + ": the reference to '" + c.source +
                                                     "' has no page, section, document, shelfmark or URL");
            } else {
                log.warn("research.generic_citation", where + ": the reference to '" + c.source + "' cites the whole work");
            }
        }
        if (!c.locator.url.empty() && !is_valid_url(c.locator.url)) {
            log.error("research.bad_url", where + ": malformed locator url '" + c.locator.url + "'");
        }
        for (const Source& other : registry.sources) {
            if (other.supersedes == c.source) {
                log.warn("research.older_edition", where + ": cites '" + c.source + "', superseded by '" + other.id +
                                                       "': check the claim against the newer edition");
            }
        }
    }
}

void check_period(const ResearchPeriod& p, const std::string& where, geo::IssueLog& log) {
    if (!kPrecisions.contains(p.precision)) {
        log.error("research.bad_period", where + ": unknown precision '" + p.precision + "'");
    }
    for (const auto& [value, name] : {std::pair{&p.from, "from"}, std::pair{&p.to, "to"}, std::pair{&p.earliest, "earliest"},
                                      std::pair{&p.latest, "latest"}, std::pair{&p.event_date, "event_date"}}) {
        if (!value->empty() && !is_valid_date(*value)) {
            log.error("research.bad_period", where + ": '" + std::string(name) + "' is not YYYY, YYYY-MM or YYYY-MM-DD");
        }
    }
    if (p.precision == "unknown" && (!p.from.empty() || !p.to.empty())) {
        log.error("research.bad_period", where + ": precision 'unknown' cannot have exact 'from'/'to' (use earliest/latest)");
    }
    const std::map<std::string, std::size_t> lengths{{"day", 10}, {"month", 7}, {"year", 4}};
    if (const auto it = lengths.find(p.precision); it != lengths.end()) {
        for (const std::string* value : {&p.from, &p.to}) {
            if (!value->empty() && value->size() != it->second) {
                log.error("research.bad_period", where + ": precision '" + p.precision + "' but the date '" + *value +
                                                     "' is written with another precision");
            }
        }
    }
    const auto valid = [](const std::string& d) { return !d.empty() && is_valid_date(d); };
    if (valid(p.from) && valid(p.to) && compare_common(p.from, p.to) > 0) {
        log.error("research.bad_period", where + ": 'from' is after 'to'");
    }
    if (valid(p.earliest) && valid(p.from) && compare_common(p.earliest, p.from) > 0) {
        log.error("research.bad_period", where + ": 'earliest' is after 'from'");
    }
    if (valid(p.latest) && valid(p.to) && compare_common(p.to, p.latest) > 0) {
        log.error("research.bad_period", where + ": 'to' is after 'latest'");
    }
    if (valid(p.earliest) && valid(p.latest) && compare_common(p.earliest, p.latest) > 0) {
        log.error("research.bad_period", where + ": 'earliest' is after 'latest'");
    }
    const std::string& lo = valid(p.earliest) ? p.earliest : p.from;
    const std::string& hi = valid(p.latest) ? p.latest : p.to;
    if (valid(p.event_date) && ((valid(lo) && compare_common(p.event_date, lo) < 0) || (valid(hi) && compare_common(p.event_date, hi) > 0))) {
        log.error("research.bad_period", where + ": 'event_date' is outside the period");
    }
}

// Sources reduced to the ones they derive from: five books repeating one
// reconstruction count as one.
std::set<std::string> independent_roots(const std::vector<ResearchCitation>& citations, const Registry& registry) {
    std::set<std::string> roots;
    for (const ResearchCitation& c : citations) {
        std::vector<std::string> stack{c.source};
        std::set<std::string> seen;
        while (!stack.empty()) {
            const std::string id = stack.back();
            stack.pop_back();
            if (!seen.insert(id).second) continue;
            const Source* s = registry.find(id);
            if (s == nullptr || s->depends_on.empty()) {
                roots.insert(id);
                continue;
            }
            for (const std::string& parent : s->depends_on) stack.push_back(parent);
        }
    }
    return roots;
}

// The history of a claim or of a census record. allowed(from, to) is the
// workflow; what_moves names the record in the messages.
template <typename Allowed>
void check_history_of(const std::vector<RevisionEvent>& history, S status, int revision, bool major, Allowed allowed,
                      const std::string& what_moves, const std::string& where, const ValidationOptions& options,
                      geo::IssueLog& log) {
    if (history.empty()) {
        log.error("research.no_history", where + ": a record keeps its history from its creation (revision 1)");
        return;
    }
    S current = S::Draft;
    std::string last_date;
    std::string author = history.front().by;
    std::string verifier;
    for (std::size_t i = 0; i < history.size(); ++i) {
        const RevisionEvent& e = history[i];
        const std::string step = where + " revision " + std::to_string(e.revision);
        if (e.revision != static_cast<int>(i) + 1) {
            log.error("research.bad_revision", step + ": revisions must be numbered 1, 2, 3... (found " +
                                                   std::to_string(e.revision) + " at position " + std::to_string(i + 1) + ")");
        }
        if (e.from != current) {
            log.error("research.broken_history", step + ": starts from '" + std::string(to_string(e.from)) +
                                                     "' but the claim was '" + std::string(to_string(current)) + "'");
        }
        if (!(i == 0 && e.from == S::Draft && e.to == S::Draft) && !allowed(e.from, e.to)) {
            log.error("research.bad_transition", step + ": '" + std::string(to_string(e.from)) + "' -> '" +
                                                     std::string(to_string(e.to)) + "' is not allowed for " + what_moves);
        }
        if (e.by.empty()) log.error("research.no_reviewer", step + ": 'by' is empty");
        if (e.note.empty()) log.error("research.no_reason", step + ": every change records its reason in 'note'");
        if (e.from != e.to && needs_person(e.to) && !is_human_reviewer(e.by)) {
            log.error("research.not_human", step + ": only a person (github:<user> or person:<name>) can move a claim to '" +
                                                std::string(to_string(e.to)) + "'; got '" + e.by + "'");
        }
        if (e.from != e.to && (e.to == S::Documented || e.to == S::ReconstructionVerified)) verifier = e.by;
        if (e.from != e.to && e.to == S::ApprovedForIntegration && major &&
            (e.by == author || e.by == verifier)) {
            log.error("research.not_independent", step + ": a major claim is approved by a second person, not by its author "
                                                         "or by who verified it");
        }
        if (!is_full_date(e.at)) {
            log.error("research.bad_date", step + ": 'at' must be YYYY-MM-DD");
        } else {
            if (!last_date.empty() && compare_dates(e.at, last_date) < 0) log.error("research.bad_date", step + ": dates go backwards");
            if (!options.today.empty() && compare_dates(e.at, options.today) > 0) {
                log.error("research.bad_date", step + ": date is in the future");
            }
            last_date = e.at;
        }
        current = e.to;
    }
    if (current != status) {
        log.error("research.status_mismatch", where + ": status is '" + std::string(to_string(status)) +
                                                  "' but the history ends at '" + std::string(to_string(current)) + "'");
    }
    if (revision != history.back().revision) {
        log.error("research.bad_revision", where + ": 'revision' is " + std::to_string(revision) +
                                               " but the last history entry is revision " +
                                               std::to_string(history.back().revision));
    }
}

void check_history(const ResearchClaim& claim, const std::string& where, const ValidationOptions& options, geo::IssueLog& log) {
    check_history_of(
        claim.history, claim.status, claim.revision, claim.importance == Importance::Major,
        [&claim](S from, S to) { return is_research_transition_allowed(from, to, claim.category); },
        "a claim of category '" + std::string(to_string(claim.category)) + "'", where, options, log);
}

void validate_claim(const ResearchClaim& c, const std::string& where, const Registry& registry,
                    const std::set<std::string>& entities, const std::set<std::string>& known_provinces,
                    const ValidationOptions& options, geo::IssueLog& log) {
    const bool draft = c.status == S::Draft;
    if (!is_valid_research_id(c.id)) log.error("research.bad_id", where + ": id must be lowercase letters, digits, '_', '.', '-'");
    if (!entities.contains(c.subject)) {
        log.error("research.unknown_subject", where + ": subject '" + c.subject + "' is not a historical entity of the register");
    }
    if (!kInformationTypes.contains(c.information_type)) {
        log.error("research.bad_information_type", where + ": unknown information type '" + c.information_type + "'");
    }

    // Time (methodology §2.4): every statement refers to a declared period.
    if (c.period) {
        check_period(*c.period, where + ".period", log);
    } else if (draft) {
        log.warn("research.no_period", where + ": no period yet");
    } else {
        log.error("research.no_period", where + ": every statement refers to a period or a declared interval");
    }

    // Sources and references.
    const bool precise = is_judged(c.status);
    check_citations(c.sources, registry, precise, where, log);
    if (needs_sources(c.category) && c.sources.empty()) {
        if (draft) log.warn("research.no_sources", where + ": a '" + std::string(to_string(c.category)) + "' claim will need sources");
        else log.error("research.no_sources", where + ": a '" + std::string(to_string(c.category)) + "' claim needs at least one source");
    }
    if ((c.category == C::Approximation || c.category == C::Original) && c.notes.empty()) {
        log.error("research.no_rationale", where + ": an approximation or original content explains why in 'notes'");
    }
    if ((c.category == C::Estimate || c.category == C::TerritorialInference) && c.method.empty() && !draft) {
        log.error("research.no_method", where + ": an estimate or a territorial inference states its 'method'");
    }
    if (c.incorporates_material) {
        for (const ResearchCitation& citation : c.sources) {
            const Source* s = registry.find(citation.source);
            if (s != nullptr && s->license.status != LicenseStatus::VerifiedCompatible) {
                log.error("research.unlicensed_material", where + ": copies material from '" + citation.source +
                                                              "', whose licence is not verified compatible");
            }
        }
    }

    // Nature vs status: the label can never claim more than the evidence.
    if (c.status == S::Documented && c.category != C::Documented) {
        log.error("research.presented_as_fact", where + ": a '" + std::string(to_string(c.category)) +
                                                    "' claim cannot have the status 'documented'");
    }
    if (c.status == S::ReconstructionVerified && c.category != C::Reconstruction && c.category != C::TerritorialInference &&
        c.category != C::Estimate) {
        log.error("research.presented_as_fact", where + ": a '" + std::string(to_string(c.category)) +
                                                    "' claim cannot be a verified reconstruction");
    }

    // Confidence (§6), separate from the category.
    const std::optional<Confidence>& overall = c.confidence.overall;
    if (!overall && !draft && c.category != C::Unknown && c.category != C::Original) {
        log.error("research.no_confidence", where + ": the overall confidence is required once research starts");
    }
    if (c.category == C::Unknown && overall && *overall != Confidence::Insufficient) {
        log.error("research.confidence_category", where + ": an unknown is never more than 'insufficient'");
    }
    if (c.category == C::Hypothesis && overall && (*overall == Confidence::High || *overall == Confidence::Medium)) {
        log.error("research.confidence_category", where + ": a hypothesis has at most 'low' confidence");
    }
    if (overall && *overall == Confidence::Insufficient &&
        (c.status == S::Documented || c.status == S::ReconstructionVerified ||
         (c.status == S::ApprovedForIntegration && c.category != C::Unknown))) {
        log.error("research.insufficient", where + ": evidence declared insufficient cannot be verified or integrated");
    }
    if (overall && *overall == Confidence::High && c.sources.size() > 1 && independent_roots(c.sources, registry).size() == 1) {
        log.warn("research.dependent_sources", where + ": high confidence from " + std::to_string(c.sources.size()) +
                                                   " sources that all derive from one");
    }

    // Territory (§2.5, §8): never forced into one owner or one exact province.
    if ((c.information_type == "territorial_extent" || c.information_type == "territorial_relation" || !c.provinces.empty()) &&
        !c.territory && !draft) {
        log.error("research.no_territory", where + ": a territorial claim states the kind of relation ('territory')");
    }
    if (c.territory) {
        const TerritorySpec& t = *c.territory;
        if (t.exclusive && is_non_exclusive(t.relation)) {
            log.error("research.exclusive_relation", where + ": a '" + std::string(to_string(t.relation)) +
                                                         "' relation never excludes other authorities");
        }
        if (!kLocalizations.contains(t.localization)) {
            log.error("research.bad_territory", where + ": unknown localization '" + t.localization + "'");
        }
        if (!kBoundaries.contains(t.boundary)) log.error("research.bad_territory", where + ": unknown boundary '" + t.boundary + "'");
        for (const std::string& other : t.overlaps) {
            if (!entities.contains(other)) log.error("research.unknown_subject", where + ": overlaps unknown entity '" + other + "'");
        }
    }
    std::set<std::string> seen_provinces;
    for (const ProvinceLink& p : c.provinces) {
        if (!seen_provinces.insert(p.province).second) log.error("research.duplicate_province", where + ": province '" + p.province + "' twice");
        if (!kFits.contains(p.fit)) log.error("research.bad_fit", where + ": unknown fit '" + p.fit + "'");
        if (!known_provinces.empty() && !known_provinces.contains(p.province)) {
            log.error("research.unknown_province", where + ": province '" + p.province + "' is not on the world map");
        }
        if (p.fit == "exact" && c.territory && (c.territory->localization == "regional" || c.territory->localization == "unknown")) {
            log.error("research.forced_mapping", where + ": an '" + c.territory->localization +
                                                     "' location cannot be mapped exactly onto province '" + p.province + "'");
        }
    }

    // Disagreement (§7): recorded, never resolved by counting.
    std::set<std::string> alternative_ids;
    for (const Interpretation& a : c.alternatives) {
        const std::string at = where + " alternative '" + a.id + "'";
        if (!alternative_ids.insert(a.id).second) log.error("research.duplicate_id", at + ": duplicate alternative id");
        check_citations(a.sources, registry, precise, at, log);
        if (a.sources.empty()) log.error("research.no_sources", at + ": an interpretation names its sources");
    }
    if (c.controversy) {
        const Controversy& k = *c.controversy;
        if (k.status != "open" && k.status != "consensus") {
            log.error("research.bad_controversy", where + ": controversy status must be 'open' or 'consensus'");
        }
        if (k.reasons.empty()) log.error("research.bad_controversy", where + ": a controversy records its reasons");
        if (k.status == "consensus" && k.consensus.empty()) {
            log.error("research.bad_controversy", where + ": a consensus is described in 'consensus'");
        }
        if (c.alternatives.empty()) {
            log.error("research.bad_controversy", where + ": a controversy needs at least one alternative interpretation");
        }
    }
    if (c.status == S::Disputed && (!c.controversy || c.controversy->status != "open")) {
        log.error("research.bad_controversy", where + ": a disputed claim keeps an open controversy");
    }

    // Replacement: superseded claims stay, pointing to their successor.
    if (c.status == S::Superseded && c.superseded_by.empty()) {
        log.error("research.superseded", where + ": a superseded claim names its successor in 'superseded_by'");
    }
    if (c.status != S::Superseded && !c.superseded_by.empty()) {
        log.error("research.superseded", where + ": 'superseded_by' is set but the status is not 'superseded'");
    }
    if (c.superseded_by == c.id && !c.id.empty()) log.error("research.superseded", where + ": a claim cannot supersede itself");

    check_history(c, where, options, log);
}

void validate_entity(const HistoricalEntity& e, const std::string& where, const Registry& registry, geo::IssueLog& log) {
    if (!is_valid_research_id(e.id)) log.error("research.bad_id", where + ": id must be lowercase letters, digits, '_', '.', '-'");
    check_vocabulary("entity_kind", e.kind, "kind", "research.bad_entity_kind", where, log);
    if (e.names.empty()) log.warn("research.no_name", where + ": no documented name yet");
    for (std::size_t i = 0; i < e.names.size(); ++i) {
        const NameRecord& n = e.names[i];
        const std::string at = where + " name '" + n.form + "'";
        if (!kNameTypes.contains(n.type)) log.error("research.bad_name", at + ": unknown name type '" + n.type + "'");
        if (n.type != "game_convention" && n.language.empty()) {
            log.error("research.bad_name", at + ": a historical name states its language");
        }
        if (!n.language.empty() && !is_valid_language_tag(n.language)) {
            log.error("research.bad_name", at + ": '" + n.language + "' is not a language tag");
        }
        if (n.type == "game_convention" && n.rationale.empty()) {
            log.error("research.bad_name", at + ": the name chosen for the game explains the choice in 'rationale'");
        }
        if (!n.meaning.empty() && n.sources.empty()) {
            log.error("research.invented_etymology", at + ": a meaning is recorded only with a source");
        }
        if (n.type != "game_convention" && n.sources.empty()) log.warn("research.no_sources", at + ": no source for this name yet");
        if (n.period) check_period(*n.period, at + ".period", log);
        check_citations(n.sources, registry, false, at, log);
    }
}

// Everything a reader of the claim can see, except its history.
std::string fingerprint(const ResearchClaim& c) {
    std::string s;
    const auto add = [&s](const std::string& v) {
        s += v;
        s += '\x1f';
    };
    const auto add_citations = [&add](const std::vector<ResearchCitation>& list) {
        for (const ResearchCitation& x : list) {
            for (const std::string* v : {&x.source, &x.locator.page, &x.locator.chapter, &x.locator.section, &x.locator.paragraph,
                                         &x.locator.document, &x.locator.shelfmark, &x.locator.url, &x.locator.resource_id, &x.note}) {
                add(*v);
            }
        }
    };
    const auto add_confidence = [&add](const std::optional<Confidence>& v) { add(v ? std::string(to_string(*v)) : "-"); };
    add(c.summary);
    add(c.subject);
    add(c.information_type);
    add(std::string(to_string(c.category)));
    if (c.period) {
        for (const std::string* v : {&c.period->from, &c.period->to, &c.period->precision, &c.period->earliest, &c.period->latest,
                                     &c.period->event_date, &c.period->note}) {
            add(*v);
        }
    }
    add(c.area);
    for (const ProvinceLink& p : c.provinces) {
        add(p.province);
        add(p.fit);
    }
    if (c.territory) {
        add(std::string(to_string(c.territory->relation)));
        add(c.territory->exclusive ? "1" : "0");
        add(c.territory->localization);
        add(c.territory->boundary);
        for (const std::string& o : c.territory->overlaps) add(o);
        for (const std::string& o : c.territory->competences) add("competence:" + o);
        if (c.territory->discontinuous) add("discontinuous");
    }
    if (c.characteristic) {
        add("characteristic");
        for (const std::string& v : c.characteristic->values) add(v);
        add(c.characteristic->label);
    }
    if (c.relation) {
        add("relation");
        for (const std::string* v : {&c.relation->type, &c.relation->object, &c.relation->nature, &c.relation->degree}) add(*v);
        for (const std::string& v : c.relation->competences) add(v);
    }
    add_citations(c.sources);
    for (const auto* v : {&c.confidence.overall, &c.confidence.existence, &c.confidence.location, &c.confidence.chronology,
                          &c.confidence.authority_form, &c.confidence.extent}) {
        add_confidence(*v);
    }
    for (const Interpretation& a : c.alternatives) {
        add(a.id);
        add(a.summary);
        add_citations(a.sources);
        add(a.method);
        add(a.note);
    }
    if (c.controversy) {
        for (const std::string* v : {&c.controversy->status, &c.controversy->reasons, &c.controversy->consensus,
                                     &c.controversy->unknowns, &c.controversy->dependencies}) {
            add(*v);
        }
    }
    add(c.method);
    add(std::string(to_string(c.status)));
    add(c.importance == Importance::Major ? "major" : "standard");
    add(c.superseded_by);
    add(c.incorporates_material ? "1" : "0");
    add(c.notes);
    return s;
}

bool same_event(const RevisionEvent& a, const RevisionEvent& b) {
    return a.revision == b.revision && a.from == b.from && a.to == b.to && a.by == b.by && a.at == b.at && a.note == b.note;
}

// Phase 5.3: political organisations and forms of authority -------------------
// docs/history/POLITICAL_ORGANIZATIONS_SCHEMA.md. Vocabularies are closed so that
// typos are caught; 'other' keeps them open to forms not foreseen here. The values
// are in the catalogue; here only which information types use which vocabulary.

// Each is also the name of its vocabulary ('institution' takes the competences).
const std::set<std::string> kCharacteristicTypes{"organization_type", "authority_form", "legitimacy",
                                                 "power_distribution", "decision_making", "succession",
                                                 "competence", "mobilization", "institution"};
const std::set<std::string> kRelationTypes{"political_relation", "continuity"};
// Territorial relations that state an authority: a community as such does not hold them.
const std::set<T> kAuthorityRelations{T::Sovereignty, T::Control,      T::Dependency, T::Tributary,
                                      T::LocalAuthority, T::Jurisdiction, T::Claimed};

void check_competences(const std::vector<std::string>& list, const std::string& where, geo::IssueLog& log) {
    std::set<std::string> seen;
    for (const std::string& v : list) {
        check_vocabulary("competence", v, "competence", "organization.bad_value", where, log);
        if (!seen.insert(v).second) log.error("organization.duplicate_value", where + ": competence '" + v + "' twice");
    }
}

// What a claim may say about a political organisation; never what it must say:
// capital, ruler, dynasty, borders and population stay optional (model §3).
void validate_organization_aspects(const ResearchClaim& c, const std::string& where,
                                   const std::map<std::string, std::string>& entity_kinds, geo::IssueLog& log) {
    const bool draft = c.status == S::Draft;
    const auto kind_of = [&entity_kinds](const std::string& id) -> std::string {
        const auto it = entity_kinds.find(id);
        return it == entity_kinds.end() ? std::string() : it->second;
    };
    const std::string subject_kind = kind_of(c.subject);
    const auto not_political = [&](const std::string& what) {
        log.error("organization.not_political", where + ": '" + c.subject + "' is a '" + subject_kind + "', not a political " +
                                                    "organisation: it cannot have " + what);
    };

    if (kCharacteristicTypes.contains(c.information_type)) {
        if (!subject_kind.empty() && !is_political_kind(subject_kind)) not_political("'" + c.information_type + "'");
        if (!c.characteristic) {
            if (draft) log.warn("organization.no_value", where + ": a '" + c.information_type + "' claim will state its values");
            else log.error("organization.no_value", where + ": a '" + c.information_type + "' claim states its values ('characteristic')");
        } else {
            const Characteristic& ch = *c.characteristic;
            if (ch.values.empty() && c.information_type != "institution") {
                log.error("organization.no_value", where + ": 'characteristic.values' is empty");
            }
            if (c.information_type == "institution" && ch.label.empty()) {
                log.error("organization.no_value", where + ": an institution names the organ or office in 'characteristic.label'");
            }
            std::set<std::string> seen;
            for (const std::string& v : ch.values) {
                check_vocabulary(c.information_type, v, "value of '" + c.information_type + "'", "organization.bad_value", where, log);
                if (!seen.insert(v).second) log.error("organization.duplicate_value", where + ": value '" + v + "' twice");
            }
        }
    } else if (c.characteristic) {
        log.error("organization.unexpected_value", where + ": 'characteristic' belongs to the characteristics of an organisation, "
                                                           "not to '" + c.information_type + "'");
    }

    if (kRelationTypes.contains(c.information_type)) {
        if (!subject_kind.empty() && !is_political_kind(subject_kind)) not_political("political relations");
        if (!c.relation) {
            if (draft) log.warn("organization.no_relation", where + ": a '" + c.information_type + "' claim will name its relation");
            else log.error("organization.no_relation", where + ": a '" + c.information_type + "' claim names its relation ('relation')");
        } else {
            const EntityRelation& r = *c.relation;
            check_vocabulary(c.information_type, r.type, "relation of type '" + c.information_type + "'", "organization.bad_relation",
                             where, log);
            const bool without_object = r.type == "dissolved" || r.type == "inactive";
            if (without_object && !r.object.empty()) {
                log.error("organization.bad_relation", where + ": '" + r.type + "' concerns the subject alone: no 'object'");
            }
            if (!without_object) {
                const std::string object_kind = kind_of(r.object);
                if (r.object.empty()) {
                    log.error("organization.unknown_object", where + ": the relation names its 'object'");
                } else if (object_kind.empty()) {
                    log.error("organization.unknown_object", where + ": object '" + r.object + "' is not a historical entity");
                } else if (r.object == c.subject) {
                    log.error("organization.self_relation", where + ": an organisation has no relation with itself");
                } else if (object_kind == "territory" || (object_kind == "people" && r.type != "authority_over")) {
                    log.error("organization.not_political", where + ": object '" + r.object + "' is a '" + object_kind +
                                                                "': only 'authority_over' may concern a community");
                }
            }
            if (c.information_type == "political_relation" && r.nature.empty() && !draft) {
                log.error("organization.bad_relation", where + ": a political relation states whether it is formal, effective, "
                                                           "claimed or nominal ('nature')");
            }
            if (!r.nature.empty()) check_vocabulary("relation_nature", r.nature, "nature", "organization.bad_relation", where, log);
            if (!r.degree.empty()) check_vocabulary("relation_degree", r.degree, "degree", "organization.bad_relation", where, log);
            check_competences(r.competences, where + ".relation", log);
        }
    } else if (c.relation) {
        log.error("organization.unexpected_relation", where + ": 'relation' belongs to political_relation and continuity claims");
    }

    if (c.territory) {
        const TerritorySpec& t = *c.territory;
        check_competences(t.competences, where + ".territory", log);
        if (t.relation == T::Jurisdiction && t.competences.empty()) {
            log.error("organization.no_competences", where + ": a jurisdiction states the competences it covers");
        }
        if (kAuthorityRelations.contains(t.relation) && !subject_kind.empty() && !is_political_kind(subject_kind)) {
            not_political("a '" + std::string(to_string(t.relation)) + "' relation with a territory");
        }
    }
}

// Phase 5.2: census of the provinces without an owner -------------------------

const std::set<std::string> kCensusCategories{"centralized_state",
                                              "indigenous_kingdom_or_empire",
                                              "confederation_or_tribal",
                                              "decentralized_populations",
                                              "distinct_authority",
                                              "inhabited_no_identified_polity",
                                              "documented_uninhabited",
                                              "undocumented"};
const std::set<std::string> kPresence{"documented", "probable", "not_verified", "absence_documented", "insufficient"};
const std::map<std::string, int> kPrecisionRank{
    {"uncertain", 0}, {"generic", 1}, {"macroregion", 2}, {"approximate_area", 3}, {"province", 4}};
const std::set<std::string> kContinents{"europe",  "africa",       "asia", "north_america", "south_america",
                                        "oceania", "antarctica_and_remote_islands"};
// The 13 areas of the phase 5.1 inventory (docs/history/HISTORICAL_SOURCES_REGISTER.md §3).
const std::set<std::string> kResearchAreas{"mesoamerica_caribbean",  "andes",           "north_america",
                                           "rest_of_south_america",  "west_africa_sahel", "central_east_africa",
                                           "southern_africa_madagascar", "east_asia",      "south_asia",
                                           "southeast_asia",         "central_asia_siberia", "oceania",
                                           "arctic"};
// Entity kinds that can support each positive category (PROVINCE_CLASSIFICATION_RULES.md §3).
const std::map<std::string, std::set<std::string>> kCategoryKinds{
    {"centralized_state", {"centralized_state", "city_state"}},
    {"indigenous_kingdom_or_empire", {"kingdom", "empire"}},
    {"confederation_or_tribal", {"confederation", "chiefdom"}},
    {"decentralized_populations", {"decentralized_polity", "community_without_permanent_center"}},
    {"distinct_authority",
     {"regional_authority", "customary_system", "community_organization", "shared_authority", "religious_authority",
      "city_state", "other"}},
    {"inhabited_no_identified_polity", {"people", "community_organization", "community_without_permanent_center"}},
    {"documented_uninhabited", {"territory"}},
};

int localization_rank(const ResearchClaim& c) {
    if (!c.territory) return 0;
    const std::string& l = c.territory->localization;
    return l == "precise" ? 4 : l == "approximate" ? 3 : l == "regional" ? 2 : 0;
}

int confidence_rank(const std::optional<Confidence>& c) {
    if (!c) return -1;
    switch (*c) {
        case Confidence::Insufficient: return 0;
        case Confidence::Low: return 1;
        case Confidence::Medium: return 2;
        case Confidence::High: return 3;
    }
    return -1;
}

bool is_evidence(C c) {
    return c == C::Documented || c == C::Reconstruction || c == C::TerritorialInference || c == C::Estimate || c == C::Hypothesis;
}

bool is_judged_claim(S s) { return s == S::Documented || s == S::ReconstructionVerified || s == S::ApprovedForIntegration; }

const ProvinceLink* link_to(const ResearchClaim& c, const std::string& province) {
    for (const ProvinceLink& p : c.provinces) {
        if (p.province == province) return &p;
    }
    return nullptr;
}

void check_controversy(const std::optional<Controversy>& k, const std::string& where, geo::IssueLog& log) {
    if (!k) return;
    if (k->status != "open" && k->status != "consensus") {
        log.error("research.bad_controversy", where + ": controversy status is 'open' or 'consensus'");
    }
    if (k->status == "consensus" && k->consensus.empty()) {
        log.error("research.bad_controversy", where + ": a consensus is stated in 'consensus'");
    }
    if (k->reasons.empty()) log.error("research.bad_controversy", where + ": a controversy states its 'reasons'");
}

void validate_census_record(const CensusRecord& r, const std::string& where,
                            const std::map<std::string, const ResearchClaim*>& claims,
                            const std::map<std::string, std::string>& entity_kinds,
                            const std::set<std::string>& known_provinces, const ValidationOptions& options,
                            geo::IssueLog& log) {
    if (!known_provinces.empty() && !known_provinces.contains(r.province)) {
        log.error("census.unknown_province", where + ": province '" + r.province + "' is not on the world map");
    }
    if (!kContinents.contains(r.geography.continent)) {
        log.error("census.bad_geography", where + ": unknown continent '" + r.geography.continent + "'");
    }
    if (!r.geography.research_area.empty() && !kResearchAreas.contains(r.geography.research_area)) {
        log.error("census.bad_geography", where + ": unknown research area '" + r.geography.research_area + "'");
    }
    if (r.geography.area_km2 < 0) log.error("census.bad_geography", where + ": negative area");
    if (!kPresence.contains(r.presence)) log.error("census.bad_presence", where + ": unknown presence status '" + r.presence + "'");
    if (!kPrecisionRank.contains(r.precision)) {
        log.error("census.bad_precision", where + ": unknown precision '" + r.precision + "'");
    }
    if (r.classifications.empty()) {
        log.error("census.no_classification", where + ": a record without evidence is 'undocumented', never empty");
    }

    const auto find = [&](const std::string& id, const std::string& at) -> const ResearchClaim* {
        const auto it = claims.find(id);
        if (it == claims.end()) {
            log.error("census.unknown_claim", at + ": claim '" + id + "' does not exist");
            return nullptr;
        }
        const ResearchClaim* c = it->second;
        if (link_to(*c, r.province) == nullptr) {
            log.error("census.claim_elsewhere", at + ": claim '" + id + "' does not name province '" + r.province +
                                                    "': evidence about an area is not evidence about each of its parts");
        }
        if (c->status == S::Rejected || c->status == S::Superseded) {
            log.error("census.retired_claim", at + ": claim '" + id + "' is " + std::string(to_string(c->status)));
        }
        return c;
    };

    std::set<std::string> categories;
    bool undocumented = false, uninhabited = false, positive = false, only_hypotheses = true, all_judged = true;
    int best_localization = -1, best_confidence = -1;
    for (const CensusClassification& cl : r.classifications) {
        const std::string at = where + " classification '" + cl.category + "'";
        if (!kCensusCategories.contains(cl.category)) {
            log.error("census.bad_category", at + ": unknown category");
            continue;
        }
        if (!categories.insert(cl.category).second) log.error("census.duplicate_category", at + ": listed twice");
        if (cl.category == "undocumented") {
            undocumented = true;
            continue;
        }
        positive = true;
        uninhabited = uninhabited || cl.category == "documented_uninhabited";
        if (cl.claims.empty()) log.error("census.no_evidence", at + ": a classification rests on at least one claim");
        for (const std::string& id : cl.claims) {
            const ResearchClaim* c = find(id, at);
            if (c == nullptr) continue;
            if (!is_evidence(c->category)) {
                log.error("census.not_evidence", at + ": claim '" + id + "' is " + std::string(to_string(c->category)) +
                                                     ", not evidence about the past");
            }
            only_hypotheses = only_hypotheses && c->category == C::Hypothesis;
            all_judged = all_judged && is_judged_claim(c->status);
            const auto kind = entity_kinds.find(c->subject);
            const auto fits = kCategoryKinds.find(cl.category);
            if (kind != entity_kinds.end() && fits != kCategoryKinds.end() && !fits->second.contains(kind->second)) {
                log.error("census.subject_kind", at + ": claim '" + id + "' is about a '" + kind->second +
                                                     "', which does not support this category");
            }
            if (cl.category == "documented_uninhabited" &&
                (c->information_type != "human_presence" || c->status == S::Draft || confidence_rank(c->confidence.overall) < 2)) {
                log.error("census.weak_absence", at + ": absence needs a 'human_presence' claim that someone has checked "
                                                      "against its source (not a draft) with at least medium confidence");
            }
            best_localization = std::max(best_localization, localization_rank(*c));
            best_confidence = std::max(best_confidence, confidence_rank(c->confidence.overall));
        }
    }
    if (undocumented && categories.size() > 1) {
        log.error("census.contradiction", where + ": 'undocumented' excludes every other classification");
    }
    if (uninhabited && categories.size() > 1) {
        log.error("census.contradiction", where + ": a documented absence excludes every other classification");
    }

    // Presence: absence is documented, never inferred from silence.
    if (uninhabited && r.presence != "absence_documented") {
        log.error("census.presence", where + ": 'documented_uninhabited' requires presence 'absence_documented'");
    }
    if (r.presence == "absence_documented" && !uninhabited) {
        log.error("census.presence", where + ": 'absence_documented' needs the classification 'documented_uninhabited'; "
                                             "missing sources are 'insufficient' or 'not_verified'");
    }
    if (categories.contains("inhabited_no_identified_polity") && r.presence != "documented" && r.presence != "probable") {
        log.error("census.presence", where + ": an inhabited territory has presence 'documented' or 'probable'");
    }
    if ((r.presence == "documented" || r.presence == "probable") && r.presence_claims.empty()) {
        log.error("census.presence", where + ": presence '" + r.presence + "' cites its claims");
    }
    bool located = false;
    for (const std::string& id : r.presence_claims) {
        const ResearchClaim* c = find(id, where + " presence");
        if (c == nullptr || !c->territory) continue;
        const ProvinceLink* link = link_to(*c, r.province);
        const T rel = c->territory->relation;
        const bool present = rel != T::Undocumented && rel != T::Contested && rel != T::Influence && rel != T::Tributary;
        if (present && localization_rank(*c) >= 3 && link != nullptr && (link->fit == "exact" || link->fit == "partial")) {
            located = true;
        }
    }
    if (r.presence == "documented" && !located) {
        log.error("census.presence_precision", where + ": presence is 'documented' only by a claim located in this province "
                                                       "(precise or approximate localization, exact or partial fit)");
    }

    // Precision and confidence never exceed the evidence.
    if (positive) {
        const auto rank = kPrecisionRank.find(r.precision);
        if (rank != kPrecisionRank.end() && rank->second > best_localization) {
            log.error("census.precision", where + ": precision '" + r.precision + "' is finer than the claims it rests on");
        }
        if (r.confidence && confidence_rank(r.confidence) > best_confidence) {
            log.error("census.confidence", where + ": the record is more confident than the claims it rests on");
        }
        if (r.confidence && only_hypotheses && confidence_rank(r.confidence) > 1) {
            log.error("census.confidence", where + ": a classification resting on hypotheses has at most 'low' confidence");
        }
    }
    if (undocumented && r.confidence && *r.confidence != Confidence::Insufficient) {
        log.error("census.confidence", where + ": an undocumented province has confidence 'insufficient'");
    }
    if (undocumented && r.gaps.empty()) log.error("census.no_gaps", where + ": say what prevents a classification in 'gaps'");

    for (const CensusClassification& alt : r.alternatives) {
        const std::string at = where + " alternative '" + alt.category + "'";
        if (!kCensusCategories.contains(alt.category)) log.error("census.bad_category", at + ": unknown category");
        if (alt.claims.empty()) log.error("census.no_evidence", at + ": an alternative rests on at least one claim");
        for (const std::string& id : alt.claims) find(id, at);
    }
    check_controversy(r.controversy, where, log);

    const bool allowed_status = r.status == S::Draft || r.status == S::Researching || r.status == S::NeedsRevision ||
                                r.status == S::Disputed || r.status == S::ApprovedForIntegration;
    if (!allowed_status) {
        log.error("census.bad_status", where + ": a census record is draft, researching, needs_revision, disputed or "
                                               "approved_for_integration");
    }
    if (r.status == S::Disputed && (!r.controversy || r.controversy->status != "open")) {
        log.error("census.controversy", where + ": a disputed record documents an open controversy");
    }
    if (r.status == S::ApprovedForIntegration && positive && !all_judged) {
        log.error("census.not_ready", where + ": approved only when every claim it rests on has been verified by a person");
    }
    if (r.status != S::ApprovedForIntegration && r.research_needs.empty()) {
        log.error("census.no_research_needs", where + ": say what research is still needed in 'research_needs'");
    }
    check_history_of(r.history, r.status, r.revision, positive, &is_census_transition_allowed, "a census record", where,
                     options, log);
}

std::string fingerprint(const CensusRecord& r) {
    std::string s;
    const auto add = [&s](const std::string& v) {
        s += v;
        s += '\x1f';
    };
    const auto add_list = [&add](const std::vector<CensusClassification>& list) {
        for (const CensusClassification& c : list) {
            add(c.category);
            for (const std::string& id : c.claims) add(id);
            add(c.note);
        }
        add("|");
    };
    add(r.name);
    for (const std::string* v : {&r.geography.continent, &r.geography.macroregion, &r.geography.subregion,
                                 &r.geography.research_area, &r.geography.modern_reference}) {
        add(*v);
    }
    add(std::to_string(r.geography.area_km2));
    add(r.geography.coastal ? "1" : "0");
    for (const std::string* v : {&r.dataset_attribution, &r.dataset_rule, &r.dataset_confidence, &r.dataset_gap}) add(*v);
    for (const std::string& v : r.claimed_by) add(v);
    add_list(r.classifications);
    add_list(r.alternatives);
    add(r.presence);
    for (const std::string& v : r.presence_claims) add(v);
    add(r.precision);
    add(r.confidence ? std::string(to_string(*r.confidence)) : "-");
    if (r.controversy) {
        for (const std::string* v : {&r.controversy->status, &r.controversy->reasons, &r.controversy->consensus,
                                     &r.controversy->unknowns, &r.controversy->dependencies}) {
            add(*v);
        }
    }
    add(r.research_needs);
    add(r.gaps);
    add(std::string(to_string(r.status)));
    add(r.notes);
    return s;
}

// Phase 5.3B: temporal coherence -----------------------------------------------
// docs/history/POLITICAL_ORGANIZATIONS_TEMPORAL_VALIDATION.md. Reads the periods
// the claims already have; never changes a claim. Error = a contradiction certain
// on the widest declared bounds; Warning = possible; Info = unusual but explained
// by the uncertainty the data declares. Uncertainty never becomes certainty.

struct Span {
    std::string lo, hi;  // empty = not stated (never "forever")
};

std::string valid_or_empty(const std::string& d) { return !d.empty() && is_valid_date(d) ? d : std::string(); }

// from/to: the declared validity; the soft span widens it to earliest/latest.
Span firm_span(const ResearchPeriod& p) { return {valid_or_empty(p.from), valid_or_empty(p.to)}; }
Span soft_span(const ResearchPeriod& p) {
    const std::string e = valid_or_empty(p.earliest), l = valid_or_empty(p.latest);
    Span s = firm_span(p);
    if (!e.empty()) s.lo = e;
    if (!l.empty()) s.hi = l;
    return s;
}

bool before(const std::string& a, const std::string& b) { return !a.empty() && !b.empty() && compare_common(a, b) < 0; }
bool disjoint(const Span& x, const Span& y) { return before(x.hi, y.lo) || before(y.hi, x.lo); }
bool exceeds(const Span& outer, const Span& inner) { return before(inner.lo, outer.lo) || before(outer.hi, inner.hi); }
bool has_dates(const Span& s) { return !s.lo.empty() || !s.hi.empty(); }
std::string show(const Span& s) { return (s.lo.empty() ? "?" : s.lo) + ".." + (s.hi.empty() ? "?" : s.hi); }

bool is_live(const ResearchClaim& c) { return c.status != S::Rejected && c.status != S::Superseded && c.superseded_by.empty(); }

// The claim itself says its dating may be wrong.
bool declares_uncertainty(const ResearchClaim& c) {
    const auto low = [](const std::optional<Confidence>& k) { return k == Confidence::Low || k == Confidence::Insufficient; };
    return c.status == S::Disputed || (c.controversy && c.controversy->status == "open") || !c.alternatives.empty() ||
           low(c.confidence.chronology) || low(c.confidence.existence) ||
           (c.period && (c.period->precision == "approximate" || c.period->precision == "unknown"));
}

std::string continuity_date(const ResearchClaim& c) {
    if (!c.period) return {};
    const std::string e = valid_or_empty(c.period->event_date);
    return e.empty() ? valid_or_empty(c.period->from) : e;
}

struct Existence {
    Span firm, soft;
    bool uncertain = false;
    const ResearchClaim* claim = nullptr;  // the first existence claim
};

struct TemporalCheck {
    geo::IssueLog& log;

    void emit(geo::Severity severity, std::string_view code, const std::string& where, const std::string& org,
              const std::string& claim, const std::string& relation, const std::string& problem, const std::string& period,
              const std::string& reason, const std::string& suggestion) const {
        std::string text = where + ": organisation '" + org + "', claim '" + claim + "'";
        if (!relation.empty()) text += ", relation " + relation;
        text += ": " + problem + " [period " + period + "]. Why: " + reason + ". Suggestion: " + suggestion;
        if (severity == geo::Severity::Error) log.error(code, std::move(text));
        else if (severity == geo::Severity::Warning) log.warn(code, std::move(text));
        else log.info(code, std::move(text));
    }

    // A dated statement against the existence of an organisation.
    void against_existence(const ResearchClaim& c, const std::string& where, const std::string& org, const Existence& ex,
                           const Span& firm, const Span& soft, std::string_view code, const std::string& what,
                           const std::string& relation) const {
        const bool uncertain = ex.uncertain || declares_uncertainty(c);
        const std::string period = show(soft) + " vs existence of '" + org + "' " + show(ex.soft);
        if (disjoint(soft, ex.soft)) {
            emit(uncertain ? geo::Severity::Warning : geo::Severity::Error, code, where, c.subject, c.id, relation,
                 what + " lies outside the existence of '" + org + "'", period,
                 uncertain ? "even the widest bounds do not meet, but the dating is declared uncertain"
                           : "even the widest declared bounds do not meet",
                 "correct the period or the existence with a new revision, or declare the controversy");
        } else if (disjoint(firm, ex.firm)) {
            emit(geo::Severity::Info, code, where, c.subject, c.id, relation, what + " meets the existence of '" + org +
                 "' only within the declared uncertainty", period, "the from/to periods do not meet, earliest/latest do",
                 "nothing to do if the uncertainty is the real one");
        } else if (exceeds(ex.soft, soft)) {
            emit(geo::Severity::Warning, code, where, c.subject, c.id, relation,
                 what + " extends beyond the existence of '" + org + "'", period,
                 "part of the period falls where the organisation is not attested", "narrow the period or explain it in 'notes'");
        } else if (exceeds(ex.firm, firm)) {
            emit(geo::Severity::Info, code, where, c.subject, c.id, relation, what + " extends beyond the declared existence of '" +
                 org + "', within its earliest/latest", period, "allowed by the declared uncertainty", "nothing to do");
        }
    }
};

const std::set<std::string> kExclusiveCharacteristics{"power_distribution", "decision_making", "succession"};
const std::set<std::string> kNeutralValues{"unknown", "undetermined", "mixed", "other"};

void validate_temporal(const std::vector<ResearchFile>& files, geo::IssueLog& log) {
    struct Item {
        const ResearchClaim* claim;
        std::string where;
    };
    std::vector<Item> items;
    for (const ResearchFile& f : files) {
        for (const ResearchClaim& c : f.claims) {
            if (is_live(c)) items.push_back({&c, f.path + " claim '" + c.id + "'"});
        }
    }
    // Existence spans: the union of the live existence claims of each entity.
    std::map<std::string, Existence> existence;
    std::map<std::string, int> existence_count;
    for (const Item& it : items) {
        const ResearchClaim& c = *it.claim;
        if (c.information_type != "existence" || !c.period) continue;
        const Span f = firm_span(*c.period), s = soft_span(*c.period);
        if (!has_dates(s)) continue;
        const bool first = ++existence_count[c.subject] == 1;
        Existence& ex = existence[c.subject];
        const auto widen = [first](Span& into, const Span& add) {
            if (first) { into = add; return; }
            into.lo = (into.lo.empty() || add.lo.empty()) ? std::string() : (before(add.lo, into.lo) ? add.lo : into.lo);
            into.hi = (into.hi.empty() || add.hi.empty()) ? std::string() : (before(into.hi, add.hi) ? add.hi : into.hi);
        };
        widen(ex.firm, f);
        widen(ex.soft, s);
        ex.uncertain = ex.uncertain || declares_uncertainty(c) || !first;
        if (first) ex.claim = &c;
        if (!first) {
            TemporalCheck{log}.emit(geo::Severity::Info, "temporal.multiple_existence", it.where, c.subject, c.id, "",
                                    "more than one existence claim is live", show(ex.soft),
                                    "alternative datings are kept side by side", "the checks use their union");
        }
    }
    const TemporalCheck check{log};
    const auto existence_of = [&existence](const std::string& id) -> const Existence* {
        const auto it = existence.find(id);
        return it == existence.end() ? nullptr : &it->second;
    };
    // Dissolutions, for the claims dated after them.
    std::map<std::string, const Item*> dissolutions;
    for (const Item& it : items) {
        const ResearchClaim& c = *it.claim;
        if (c.information_type == "continuity" && c.relation && c.relation->type == "dissolved" && !continuity_date(c).empty()) {
            dissolutions.emplace(c.subject, &it);
        }
    }

    for (const Item& it : items) {
        const ResearchClaim& c = *it.claim;
        const Existence* own = existence_of(c.subject);
        const std::string rel = c.relation ? "'" + c.relation->type + "'" + (c.relation->object.empty() ? "" : " -> '" + c.relation->object + "'")
                                           : std::string();

        if (c.information_type == "continuity") {
            const std::string date = continuity_date(c);
            if (date.empty()) {
                check.emit(geo::Severity::Warning, "temporal.continuity_undated", it.where, c.subject, c.id, rel,
                           "a continuity event has no date", "?", "succession, merger, split and dissolution are events",
                           "give 'period.event_date' (or 'from'), with its precision");
                continue;
            }
            const Span at{date, date};
            if (own != nullptr) {
                check.against_existence(c, it.where, c.subject, *own, at, at, "temporal.continuity_outside_existence",
                                        "the continuity event", rel);
                // The organisation does not go on after it ends, merges or is succeeded.
                const std::string& type = c.relation ? c.relation->type : std::string();
                if ((type == "dissolved" || type == "merged_into" || type == "succeeded_by" || type == "split_into") &&
                    before(date, own->firm.hi)) {
                    const bool uncertain = own->uncertain || declares_uncertainty(c);
                    check.emit(uncertain ? geo::Severity::Warning : geo::Severity::Error,
                               "temporal.continues_after_end", it.where, c.subject, c.id, rel,
                               "the organisation still exists after '" + type + "'",
                               date + " vs existence " + show(own->soft),
                               "a dissolved, merged or succeeded organisation ends with the event",
                               "end the existence at the event, or use 'separated_from' / 'inactive' if it survives");
                }
            }
            const std::string& type = c.relation ? c.relation->type : std::string();
            const Existence* other = c.relation ? existence_of(c.relation->object) : nullptr;
            if (other != nullptr) {
                const bool uncertain = other->uncertain || declares_uncertainty(c);
                const std::string period = date + " vs existence of '" + c.relation->object + "' " + show(other->soft);
                if (before(other->soft.hi, date)) {
                    check.emit(uncertain ? geo::Severity::Warning : geo::Severity::Error, "temporal.continuity_object_gone", it.where,
                               c.subject, c.id, rel, "the other organisation had already ended", period,
                               "a successor, a merger partner or a parent exists at the event (the boundary itself is allowed)",
                               "check both datings");
                } else if (before(date, other->soft.lo)) {
                    const bool gap = type == "succeeded_by" || type == "split_into";
                    check.emit(gap ? geo::Severity::Warning : (uncertain ? geo::Severity::Warning : geo::Severity::Error),
                               gap ? "temporal.continuity_gap" : "temporal.continuity_object_gone", it.where, c.subject, c.id, rel,
                               gap ? "the successor appears only after the event" : "the other organisation does not exist yet",
                               period, gap ? "an interval between end and successor is possible (interregnum), but unusual"
                                           : "a merger or a separation needs the other party at the event",
                               gap ? "state the gap in 'notes' or date the successor" : "check both datings");
                }
            }
            continue;
        }

        if (!c.period) continue;
        const Span firm = firm_span(*c.period), soft = soft_span(*c.period);
        if (!has_dates(soft)) continue;

        if (c.information_type != "existence" && own != nullptr) {
            check.against_existence(c, it.where, c.subject, *own, firm, soft, "temporal.outside_existence",
                                    "'" + c.information_type + "'", rel);
        }
        if (c.information_type == "political_relation" && c.relation) {
            if (const Existence* other = existence_of(c.relation->object); other != nullptr) {
                check.against_existence(c, it.where, c.relation->object, *other, firm, soft, "temporal.relation_outside_existence",
                                        "the relation", rel);
            }
        }
        if (const auto d = dissolutions.find(c.subject); d != dissolutions.end() && d->second->claim != &c) {
            const ResearchClaim& end = *d->second->claim;
            const std::string date = continuity_date(end);
            // An existence lasting past the dissolution is reported by temporal.continues_after_end.
            if (before(date, soft.lo)) {
                const bool explained = !c.notes.empty() || !c.period->note.empty();
                const bool uncertain = declares_uncertainty(c) || declares_uncertainty(end);
                const geo::Severity severity = explained ? geo::Severity::Info
                                               : uncertain ? geo::Severity::Warning
                                                           : geo::Severity::Error;
                check.emit(severity, "temporal.after_dissolution", it.where, c.subject, c.id, rel,
                           "'" + c.information_type + "' is dated after the dissolution ('" + end.id + "')",
                           show(soft) + " vs dissolution " + date,
                           explained ? "the claim explains it in its notes" : "a dissolved organisation has no later characteristics",
                           explained ? "nothing to do if the explanation holds"
                                     : "date the claim before the dissolution or explain it (a revival is a new organisation)");
            }
        }
    }

    // Two incompatible values of an exclusive characteristic at the same time.
    for (std::size_t i = 0; i < items.size(); ++i) {
        const ResearchClaim& a = *items[i].claim;
        if (!kExclusiveCharacteristics.contains(a.information_type) || !a.characteristic || !a.period) continue;
        for (std::size_t j = i + 1; j < items.size(); ++j) {
            const ResearchClaim& b = *items[j].claim;
            if (b.subject != a.subject || b.information_type != a.information_type || !b.characteristic || !b.period) continue;
            std::set<std::string> va, vb;
            for (const std::string& v : a.characteristic->values) if (!kNeutralValues.contains(v)) va.insert(v);
            for (const std::string& v : b.characteristic->values) if (!kNeutralValues.contains(v)) vb.insert(v);
            if (va.empty() || vb.empty() || std::any_of(va.begin(), va.end(), [&vb](const std::string& v) { return vb.contains(v); })) continue;
            const Span sa = soft_span(*a.period), sb = soft_span(*b.period), fa = firm_span(*a.period), fb = firm_span(*b.period);
            const auto complete = [](const Span& s) { return !s.lo.empty() && !s.hi.empty(); };
            if (!complete(sa) || !complete(sb) || disjoint(sa, sb)) continue;
            const bool declared = declares_uncertainty(a) || declares_uncertainty(b);
            const bool certain = complete(fa) && complete(fb) && !disjoint(fa, fb) && !declared;
            check.emit(certain ? geo::Severity::Error : (declared ? geo::Severity::Info : geo::Severity::Warning),
                       "temporal.conflicting_characteristic", items[j].where, b.subject, b.id, "",
                       "'" + b.information_type + "' contradicts claim '" + a.id + "' in the same period",
                       show(sb) + " vs " + show(sa),
                       certain ? "both claims are firm, their values exclude each other and the periods overlap"
                               : (declared ? "the overlap is within declared uncertainty or controversy"
                                           : "the periods may overlap only within their earliest/latest bounds"),
                       "date the change between the two, or mark one claim disputed with alternatives");
        }
    }
}

}  // namespace

std::string_view to_string(EpistemicCategory v) { return name_of(v, kCategory); }
std::string_view to_string(ResearchStatus v) { return name_of(v, kStatus); }
std::string_view to_string(TerritorialRelation v) { return name_of(v, kRelation); }
std::optional<EpistemicCategory> parse_epistemic_category(std::string_view s) { return value_of(s, kCategory); }
std::optional<ResearchStatus> parse_research_status(std::string_view s) { return value_of(s, kStatus); }
std::optional<TerritorialRelation> parse_territorial_relation(std::string_view s) { return value_of(s, kRelation); }
std::optional<Importance> parse_importance(std::string_view s) { return value_of(s, kImportance); }

bool is_research_transition_allowed(ResearchStatus from, ResearchStatus to, EpistemicCategory category) {
    if (from == to) return from == S::Draft || from == S::Researching || from == S::NeedsRevision || from == S::Disputed;
    const bool reconstructed = category == C::Reconstruction || category == C::TerritorialInference || category == C::Estimate;
    // Approximations, original content, explicit unknowns and declared hypotheses are not
    // "verified as true": a person approves them as what they are.
    const bool approved_as_is = category == C::Approximation || category == C::Original || category == C::Unknown ||
                                category == C::Hypothesis;
    switch (from) {
        case S::Draft: return to == S::Researching || to == S::Rejected;
        case S::Researching:
            return (to == S::Documented && category == C::Documented) || (to == S::ReconstructionVerified && reconstructed) ||
                   (to == S::ApprovedForIntegration && approved_as_is) || to == S::Disputed || to == S::NeedsRevision ||
                   to == S::Rejected || to == S::Draft;
        case S::Documented:
        case S::ReconstructionVerified:
            return to == S::ApprovedForIntegration || to == S::NeedsRevision || to == S::Disputed || to == S::Superseded;
        case S::Disputed:
            return to == S::Researching || to == S::NeedsRevision || to == S::ApprovedForIntegration || to == S::Superseded ||
                   to == S::Rejected;
        case S::NeedsRevision: return to == S::Researching || to == S::Draft || to == S::Rejected;
        case S::ApprovedForIntegration: return to == S::NeedsRevision || to == S::Disputed || to == S::Superseded;
        case S::Rejected: return to == S::Draft;
        case S::Superseded: return false;
    }
    return false;
}

bool is_non_exclusive(TerritorialRelation relation) {
    return relation == T::Influence || relation == T::Tributary || relation == T::Inhabited || relation == T::Frequented ||
           relation == T::SeasonalUse || relation == T::Shared || relation == T::Contested || relation == T::Undocumented ||
           relation == T::Jurisdiction || relation == T::Claimed;
}

bool is_political_kind(std::string_view kind) {
    const VocabularyValue* v = default_vocabulary().value("entity_kind", kind);
    return v != nullptr && v->political.value_or(false);
}

void validate_research(const std::vector<ResearchFile>& files, const Registry& registry,
                       const std::set<std::string>& known_provinces, const ValidationOptions& options, geo::IssueLog& log) {
    std::set<std::string> entities;
    std::map<std::string, std::string> entity_kinds;
    std::map<std::string, const ResearchClaim*> claims;
    for (const ResearchFile& f : files) {
        if (f.region.empty()) log.error("schema.required", f.path + ": 'region' is empty");
        for (const HistoricalEntity& e : f.entities) {
            if (!entities.insert(e.id).second) log.error("research.duplicate_id", f.path + ": entity '" + e.id + "' is defined twice");
            entity_kinds.emplace(e.id, e.kind);
        }
        for (const ResearchClaim& c : f.claims) {
            if (!claims.emplace(c.id, &c).second) log.error("research.duplicate_id", f.path + ": claim '" + c.id + "' is defined twice");
        }
    }
    for (const ResearchFile& f : files) {
        for (const HistoricalEntity& e : f.entities) validate_entity(e, f.path + " entity '" + e.id + "'", registry, log);
        for (const ResearchClaim& c : f.claims) {
            const std::string where = f.path + " claim '" + c.id + "'";
            validate_claim(c, where, registry, entities, known_provinces, options, log);
            validate_organization_aspects(c, where, entity_kinds, log);
            if (!c.superseded_by.empty() && c.superseded_by != c.id) {
                const auto next = claims.find(c.superseded_by);
                if (next == claims.end()) {
                    log.error("research.superseded", where + ": successor '" + c.superseded_by + "' does not exist");
                } else if (next->second->status == S::Rejected) {
                    log.error("research.superseded", where + ": successor '" + c.superseded_by + "' was rejected");
                }
                // A chain of replacements must end.
                std::set<std::string> chain{c.id};
                for (const ResearchClaim* k = c.superseded_by.empty() ? nullptr : (next == claims.end() ? nullptr : next->second);
                     k != nullptr && !k->superseded_by.empty();) {
                    if (!chain.insert(k->id).second) {
                        log.error("research.superseded", where + ": the chain of replacements loops");
                        break;
                    }
                    const auto it = claims.find(k->superseded_by);
                    k = it == claims.end() ? nullptr : it->second;
                }
            }
        }
        // Census records (phase 5.2): one stable order, so the files never reshuffle.
        for (std::size_t i = 0; i < f.census.size(); ++i) {
            const CensusRecord& r = f.census[i];
            if (i > 0 && !(f.census[i - 1].province < r.province)) {
                log.error("census.order", f.path + ": census records are sorted by province id ('" + f.census[i - 1].province +
                                              "' before '" + r.province + "')");
            }
            validate_census_record(r, f.path + " census '" + r.province + "'", claims, entity_kinds, known_provinces, options, log);
        }
    }
    validate_temporal(files, log);
}

void compare_research_versions(const ResearchFile& before, const ResearchFile& after, geo::IssueLog& log) {
    std::map<std::string, const ResearchClaim*> now;
    for (const ResearchClaim& c : after.claims) now.emplace(c.id, &c);
    for (const ResearchClaim& old : before.claims) {
        const std::string where = after.path + " claim '" + old.id + "'";
        const auto it = now.find(old.id);
        if (it == now.end()) {
            log.error("research.claim_deleted", where + ": was removed; a claim is marked 'rejected' or 'superseded', never deleted");
            continue;
        }
        const ResearchClaim& next = *it->second;
        bool prefix = next.history.size() >= old.history.size();
        for (std::size_t i = 0; prefix && i < old.history.size(); ++i) prefix = same_event(old.history[i], next.history[i]);
        if (!prefix) log.error("research.history_rewritten", where + ": the earlier history was changed or shortened");
        if (fingerprint(old) != fingerprint(next) && next.revision <= old.revision) {
            log.error("research.silent_change", where + ": changed without a new revision and a reason in the history");
        }
    }
    std::set<std::string> entities;
    for (const HistoricalEntity& e : after.entities) entities.insert(e.id);
    for (const HistoricalEntity& e : before.entities) {
        if (!entities.contains(e.id)) log.error("research.entity_deleted", after.path + ": entity '" + e.id + "' was removed");
    }
    std::map<std::string, const CensusRecord*> records;
    for (const CensusRecord& r : after.census) records.emplace(r.province, &r);
    for (const CensusRecord& old : before.census) {
        const std::string where = after.path + " census '" + old.province + "'";
        const auto it = records.find(old.province);
        if (it == records.end()) {
            log.error("research.census_deleted", where + ": a census record is revised, never removed");
            continue;
        }
        const CensusRecord& next = *it->second;
        bool prefix = next.history.size() >= old.history.size();
        for (std::size_t i = 0; prefix && i < old.history.size(); ++i) prefix = same_event(old.history[i], next.history[i]);
        if (!prefix) log.error("research.history_rewritten", where + ": the earlier history was changed or shortened");
        if (fingerprint(old) != fingerprint(next) && next.revision <= old.revision) {
            log.error("research.silent_change", where + ": changed without a new revision and a reason in the history");
        }
    }
}

void compare_research_sets(const std::vector<ResearchFile>& before, const std::vector<ResearchFile>& after, geo::IssueLog& log) {
    const auto merge = [](const std::vector<ResearchFile>& files) {
        ResearchFile all;
        all.path = "data/history/research";
        for (const ResearchFile& f : files) {
            all.entities.insert(all.entities.end(), f.entities.begin(), f.entities.end());
            all.claims.insert(all.claims.end(), f.claims.begin(), f.claims.end());
            all.census.insert(all.census.end(), f.census.begin(), f.census.end());
        }
        return all;
    };
    compare_research_versions(merge(before), merge(after), log);
}

void validate_census_coverage(const std::vector<ResearchFile>& files, const std::set<std::string>& targets,
                              const std::set<std::string>& known_provinces, geo::IssueLog& log) {
    std::map<std::string, std::string> seen;  // province -> file
    for (const ResearchFile& f : files) {
        for (const CensusRecord& r : f.census) {
            const auto [it, fresh] = seen.emplace(r.province, f.path);
            if (!fresh) {
                log.error("census.duplicate", f.path + ": province '" + r.province + "' is already recorded in " + it->second);
            }
            if (!targets.contains(r.province) && (known_provinces.empty() || known_provinces.contains(r.province))) {
                log.error("census.not_target", f.path + ": province '" + r.province +
                                                   "' has an owner in the 1444 scenario and is outside this census");
            }
        }
    }
    for (const std::string& p : targets) {
        if (!seen.contains(p)) log.error("census.missing", "census: province '" + p + "' has no owner and no census record");
    }
}

bool is_census_transition_allowed(ResearchStatus from, ResearchStatus to) {
    if (from == to) return from == S::Draft || from == S::Researching || from == S::NeedsRevision || from == S::Disputed;
    switch (from) {
        case S::Draft: return to == S::Researching;
        case S::Researching:
            return to == S::ApprovedForIntegration || to == S::Disputed || to == S::NeedsRevision || to == S::Draft;
        case S::Disputed: return to == S::Researching || to == S::NeedsRevision || to == S::ApprovedForIntegration;
        case S::NeedsRevision: return to == S::Researching || to == S::Draft;
        case S::ApprovedForIntegration: return to == S::NeedsRevision || to == S::Disputed;
        default: return false;
    }
}

void validate_research_links(const ProvenanceFile& file, const std::vector<ResearchFile>& research, geo::IssueLog& log) {
    std::map<std::string, const ResearchClaim*> claims;
    for (const ResearchFile& f : research) {
        for (const ResearchClaim& c : f.claims) claims.emplace(c.id, &c);
    }
    for (const Claim& game : file.claims) {
        const std::string where = file.path + " claim '" + game.id + "'";
        for (const std::string& id : game.research) {
            const auto it = claims.find(id);
            if (it == claims.end()) {
                log.error("research.link_unknown", where + ": research claim '" + id + "' does not exist");
                continue;
            }
            const ResearchClaim& r = *it->second;
            const C cat = r.category;
            bool fits = false;
            switch (game.kind) {
                case ClaimKind::Attested: fits = cat == C::Documented; break;
                case ClaimKind::Interpretation:
                    fits = cat == C::Documented || cat == C::Reconstruction || cat == C::TerritorialInference || cat == C::Hypothesis;
                    break;
                case ClaimKind::Estimate: fits = cat == C::Estimate; break;
                case ClaimKind::DesignChoice: fits = cat == C::Approximation || cat == C::Original; break;
                case ClaimKind::Unknown: fits = cat == C::Unknown; break;
            }
            if (!fits) {
                log.error("research.link_kind", where + ": a '" + std::string(to_string(game.kind)) +
                                                    "' value cannot rest on a '" + std::string(to_string(cat)) + "' claim ('" + id + "')");
            }
            if (cat == C::Hypothesis && game.confidence != Confidence::Low && game.confidence != Confidence::Insufficient) {
                log.error("research.link_kind", where + ": a value resting on a hypothesis ('" + id + "') has low confidence");
            }
            if (r.status == S::Rejected || r.status == S::Superseded) {
                log.error("research.link_retired", where + ": research claim '" + id + "' is " + std::string(to_string(r.status)));
            } else if (r.status != S::ApprovedForIntegration) {
                if (file.distribution == Distribution::Official) {
                    log.error("research.link_not_approved", where + ": official content rests on '" + id +
                                                                "', not approved for integration");
                } else {
                    log.warn("research.link_not_approved", where + ": rests on '" + id + "', not approved for integration yet");
                }
            }
            if (!game.valid_from.empty() && is_valid_date(game.valid_from) && r.period) {
                const ResearchPeriod& p = *r.period;
                const std::string& lo = !p.earliest.empty() ? p.earliest : p.from;
                const std::string& hi = !p.latest.empty() ? p.latest : p.to;
                if ((!lo.empty() && is_valid_date(lo) && compare_common(game.valid_from, lo) < 0) ||
                    (!hi.empty() && is_valid_date(hi) && compare_common(game.valid_from, hi) > 0)) {
                    log.error("research.link_period", where + ": valid from " + game.valid_from + ", outside the period of '" + id + "'");
                }
            }
        }
    }
}

}  // namespace aeternum::sources

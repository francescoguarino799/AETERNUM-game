#include <algorithm>
#include <map>
#include <set>

#include "history/history.hpp"
#include "world/ids.hpp"

namespace aeternum::history {

namespace {

// Relation and rule ids are dotted paths of keys ("war.francia.inghilterra").
bool valid_dotted_key(std::string_view id) {
    for (std::size_t pos = 0;;) {
        const std::size_t dot = id.find('.', pos);
        if (!world::is_valid_key(id.substr(pos, dot == std::string_view::npos ? std::string_view::npos : dot - pos))) return false;
        if (dot == std::string_view::npos) return true;
        pos = dot + 1;
    }
}

template <typename T>
void unique_ids(const std::vector<T>& items, const char* what, geo::IssueLog& log, bool dotted = false) {
    std::set<std::string> seen;
    for (const T& item : items) {
        if (!(dotted ? valid_dotted_key(item.id) : world::is_valid_key(item.id))) {
            log.error("history.bad_id", std::string(what) + " '" + item.id + "': id must be lowercase snake_case");
        }
        if (!seen.insert(item.id).second) log.error("history.duplicate_id", std::string(what) + " '" + item.id + "': duplicate id");
    }
}

void check_date(const std::string& value, const std::string& where, const char* what, geo::IssueLog& log) {
    if (!value.empty() && !parse_partial_date(value)) {
        log.error("history.bad_date", where + ": " + what + " '" + value + "' is not YYYY[-MM[-DD]]");
    }
}

void check_order(const std::string& from, const std::string& to, const std::string& where, geo::IssueLog& log) {
    const auto a = parse_partial_date(from), b = parse_partial_date(to);
    if (a && b && a->year > b->year) log.error("history.bad_period", where + ": ends (" + to + ") before it starts (" + from + ")");
}

void check_sources(const std::vector<Citation>& list, const std::string& where, const Dataset& ds,
                   const ValidationOptions& options, geo::IssueLog& log) {
    for (const Citation& c : list) {
        if (options.registry != nullptr && options.registry->find(c.source) == nullptr) {
            log.error("history.unknown_source", where + ": cites '" + c.source + "', which is not in the source registry");
        }
        if (c.citation.empty()) log.error("history.empty_citation", where + ": citation of '" + c.source + "' is empty");
        if (options.require_checked_citations && c.source == "wikipedia_en" && !ds.checked.contains(c.citation)) {
            log.error("history.unchecked_citation", where + ": article '" + c.citation +
                                                        "' is not in citations.json (run scripts/check_history_sources.ps1)");
        }
    }
}

// Records may only be "verified" by a person, through the review workflow of
// the provenance files; the dataset itself never carries that state.
void check_status(Status s, const std::string& where, geo::IssueLog& log) {
    if (s == Status::Verified) {
        log.error("history.verified_without_review",
                  where + ": 'verified' needs a human review recorded in the provenance file; set it there, not in the dataset");
    }
}

}  // namespace

std::string census_of(const Dataset& ds, const ProvinceInfo& p) {
    std::string by_set, by_region;
    for (const MacroRegion& m : ds.regions) {
        for (const SubRegion& s : m.subregions) {
            const std::string key = m.id + "/" + s.id;
            if (std::find(s.provinces.begin(), s.provinces.end(), p.id) != s.provinces.end()) return key;
            if (by_set.empty() && std::find(s.province_sets.begin(), s.province_sets.end(), p.set) != s.province_sets.end()) by_set = key;
            if (by_region.empty() && std::find(s.countries.begin(), s.countries.end(), p.region) != s.countries.end()) by_region = key;
        }
    }
    return by_set.empty() ? by_region : by_set;
}

std::vector<ProvinceInfo> dataset_provinces(const Dataset& ds, std::vector<ProvinceInfo> provinces) {
    if (ds.coverage == "regional") std::erase_if(provinces, [&](const ProvinceInfo& p) { return census_of(ds, p).empty(); });
    return provinces;
}

void validate_dataset(const Dataset& ds, const std::vector<ProvinceInfo>& provinces, const ValidationOptions& options,
                      geo::IssueLog& log) {
    const std::string& day = ds.start_date;
    if (!parse_partial_date(day) || day.size() != 10) log.error("history.start_date", "start_date '" + day + "' must be YYYY-MM-DD");

    unique_ids(ds.entities, "entity", log);
    unique_ids(ds.rulers, "ruler", log);
    unique_ids(ds.relations, "relation", log, true);
    unique_ids(ds.peoples, "people", log);
    unique_ids(ds.gaps, "gap", log);
    unique_ids(ds.cultures, "culture", log);
    unique_ids(ds.religions, "religion", log);
    unique_ids(ds.languages, "language", log);
    {
        std::set<std::string> seen;
        for (const TerritoryRule& r : ds.rules) {
            if (!seen.insert(r.id).second) log.error("history.duplicate_id", "rule '" + r.id + "': duplicate id");
        }
    }

    std::map<std::string, const ProvinceInfo*> by_id;
    std::set<std::string> regions;
    for (const ProvinceInfo& p : provinces) {
        by_id.emplace(p.id, &p);
        regions.insert(p.region);
    }
    auto has = [](const auto& list, const std::string& id) {
        return std::any_of(list.begin(), list.end(), [&](const auto& x) { return x.id == id; });
    };
    auto subregion_exists = [&](const std::string& macro, const std::string& sub) {
        for (const MacroRegion& m : ds.regions) {
            if (m.id != macro) continue;
            return std::any_of(m.subregions.begin(), m.subregions.end(), [&](const SubRegion& s) { return s.id == sub; });
        }
        return false;
    };

    // --- entities
    std::set<std::string> tags;
    for (const Entity& e : ds.entities) {
        const std::string where = "entity '" + e.id + "'";
        if (!world::is_valid_tag(e.tag)) log.error("history.bad_tag", where + ": tag '" + e.tag + "' must be three uppercase letters");
        else if (!tags.insert(e.tag).second) log.error("history.duplicate_tag", where + ": tag '" + e.tag + "' already used");
        check_date(e.start_date, where, "start_date", log);
        check_date(e.end_date, where, "end_date", log);
        check_order(e.start_date, e.end_date, where, log);
        for (const auto& c : e.culture_ids) if (!has(ds.cultures, c)) log.error("history.unknown_culture", where + ": culture '" + c + "'");
        for (const auto& r : e.religion_ids) if (!has(ds.religions, r)) log.error("history.unknown_religion", where + ": religion '" + r + "'");
        for (const auto& l : e.language_ids) if (!has(ds.languages, l)) log.error("history.unknown_language", where + ": language '" + l + "'");
        if (!subregion_exists(e.macroregion, e.subregion)) {
            log.error("history.unknown_region", where + ": region '" + e.macroregion + "/" + e.subregion + "'");
        }
        if (!e.overlord_id.empty()) {
            if (e.overlord_id == e.id) log.error("history.self_overlord", where + ": cannot be its own overlord");
            else if (ds.entity(e.overlord_id) == nullptr) log.error("history.unknown_entity", where + ": overlord '" + e.overlord_id + "'");
        }
        if (!e.ruler_id.empty()) {
            const Ruler* r = ds.ruler(e.ruler_id);
            if (r == nullptr) log.error("history.unknown_ruler", where + ": ruler '" + e.ruler_id + "'");
            else if (!active_on(r->reign_start, r->reign_end, day)) {
                log.warn("history.ruler_not_reigning", where + ": ruler '" + r->id + "' does not reign on " + day);
            }
        }
        if (e.capital && !by_id.contains(e.capital->province_id)) {
            log.error("history.unknown_province", where + ": capital province '" + e.capital->province_id + "'");
        }
        if (e.sources.empty()) log.error("history.no_source", where + ": no source");
        check_sources(e.sources, where, ds, options, log);
        check_status(e.status, where, log);
        // Who governs (docs/rulers.md): a ruler or a governance entry, not both.
        static const std::set<std::string> kGovernance{"collective", "vacant", "disputed", "unidentified"};
        if (!e.governance_kind.empty() && !kGovernance.contains(e.governance_kind))
            log.error("history.bad_governance", where + ": governance '" + e.governance_kind + "'");
        if (!e.governance_kind.empty() && !e.ruler_id.empty()) log.error("history.ruler_and_governance", where + ": has both a ruler and a governance entry");
    }
    // --- rulers
    for (const Ruler& r : ds.rulers) {
        const std::string where = "ruler '" + r.id + "'";
        if (ds.entity(r.entity_id) == nullptr) log.error("history.unknown_entity", where + ": entity '" + r.entity_id + "'");
        check_date(r.reign_start, where, "reign_start", log);
        check_date(r.reign_end, where, "reign_end", log);
        check_order(r.reign_start, r.reign_end, where, log);
        if (r.sources.empty()) log.error("history.no_source", where + ": no source");
        check_sources(r.sources, where, ds, options, log);
        check_status(r.status, where, log);
        // Identity (docs/rulers.md): well-formed, and no one born after the start date
        // or dead before it while reigning on it.
        if (!r.wikidata.empty() && (r.wikidata.size() < 2 || r.wikidata[0] != 'Q' ||
                                    !std::all_of(r.wikidata.begin() + 1, r.wikidata.end(), [](char c) { return c >= '0' && c <= '9'; })))
            log.error("history.bad_wikidata", where + ": '" + r.wikidata + "' is not a Wikidata Q-id");
        check_date(r.birth, where, "birth", log);
        check_date(r.death, where, "death", log);
        check_order(r.birth, r.death, where, log);
        for (const std::string* cal : {&r.birth_calendar, &r.death_calendar})
            if (!cal->empty() && *cal != "julian" && *cal != "gregorian") log.error("history.bad_calendar", where + ": calendar '" + *cal + "'");
        static const std::set<std::string> kAssociations{"", "confirmed", "compatible", "conflict", "not_in_wikidata", "no_item"};
        if (!kAssociations.contains(r.association)) log.error("history.bad_association", where + ": association '" + r.association + "'");
        if (active_on(r.reign_start, r.reign_end, day)) {
            const auto key = [](const PartialDate& p, bool last) { return p.year * 10000 + (p.month ? p.month : (last ? 12 : 1)) * 100 + (p.day ? p.day : (last ? 31 : 1)); };
            const auto start = parse_partial_date(day), born = parse_partial_date(r.birth), died = parse_partial_date(r.death);
            if (start && born && key(*born, false) > key(*start, false)) log.error("history.born_after_start", where + ": born " + r.birth + ", after " + day);
            if (start && died && key(*died, true) < key(*start, false)) log.error("history.dead_before_start", where + ": died " + r.death + ", before " + day);
        }
        if (r.association == "conflict") log.warn("history.association_conflict", where + ": " + r.association_detail);
        for (const std::string& c : r.checks) log.warn("history.wikidata_disagreement", where + ": " + c);
        if (r.heir) {
            if (r.heir->sources.empty()) log.error("history.no_source", where + ": heir '" + r.heir->name + "' has no source");
            check_sources(r.heir->sources, where + " heir", ds, options, log);
        }
    }
    // --- relations
    for (const Relation& r : ds.relations) {
        const std::string where = "relation '" + r.id + "'";
        for (const std::string* side : {&r.a, &r.b}) {
            if (ds.entity(*side) == nullptr) log.error("history.unknown_entity", where + ": entity '" + *side + "'");
        }
        if (r.a == r.b && r.type != RelationType::CivilWar) log.error("history.self_relation", where + ": relates an entity to itself");
        check_date(r.since, where, "since", log);
        check_date(r.until, where, "until", log);
        check_order(r.since, r.until, where, log);
        if (r.sources.empty()) log.error("history.no_source", where + ": no source");
        check_sources(r.sources, where, ds, options, log);
        check_status(r.status, where, log);
    }
    // --- peoples, catalogs, gaps
    for (const People& p : ds.peoples) {
        const std::string where = "people '" + p.id + "'";
        if (!subregion_exists(p.macroregion, p.subregion)) log.error("history.unknown_region", where + ": region '" + p.macroregion + "/" + p.subregion + "'");
        check_sources(p.sources, where, ds, options, log);
        check_status(p.status, where, log);
    }
    for (const auto* catalog : {&ds.cultures, &ds.religions, &ds.languages}) {
        for (const CatalogEntry& c : *catalog) check_sources(c.sources, "catalog '" + c.id + "'", ds, options, log);
    }
    for (const Gap& g : ds.gaps) {
        if (g.description.empty()) log.error("history.empty_gap", "gap '" + g.id + "': no description");
    }

    // --- territorial rules
    for (const TerritoryRule& r : ds.rules) {
        const std::string where = "rule '" + r.id + "'";
        const bool may_own = r.owner_status == OwnerStatus::Attributed || r.owner_status == OwnerStatus::Uncertain;
        if (r.owner_status == OwnerStatus::Attributed && r.owner.empty()) log.error("history.rule_without_owner", where + ": attributed without an owner");
        if (!may_own && !r.owner.empty()) log.error("history.rule_owner_status", where + ": status '" + std::string(to_string(r.owner_status)) + "' cannot have an owner");
        std::vector<std::string> named{r.owner, r.controller, r.local_authority};
        named.insert(named.end(), r.claims.begin(), r.claims.end());
        for (const std::string& id : named) {
            if (id.empty()) continue;
            const Entity* e = ds.entity(id);
            if (e == nullptr) log.error("history.unknown_entity", where + ": entity '" + id + "'");
            else if (!active_on(e->start_date, e->end_date, day)) {
                log.error("history.inactive_entity", where + ": entity '" + id + "' does not exist on " + day +
                                                         " (" + (e->start_date.empty() ? "?" : e->start_date) + "–" +
                                                         (e->end_date.empty() ? "" : e->end_date) + ")");
            }
        }
        for (const std::string& p : r.peoples) if (ds.people(p) == nullptr) log.error("history.unknown_people", where + ": people '" + p + "'");
        if (!r.gap.empty() && !has(ds.gaps, r.gap)) log.error("history.unknown_gap", where + ": gap '" + r.gap + "'");
        if (!r.region.empty() && !regions.contains(r.region)) log.error("history.unknown_region", where + ": region code '" + r.region + "'");
        std::set<std::string> listed;
        for (const std::string& p : r.provinces) {
            if (!by_id.contains(p)) log.error("history.unknown_province", where + ": province '" + p + "'");
            if (!listed.insert(p).second) log.warn("history.repeated_province", where + ": province '" + p + "' listed twice");
        }
        if (r.sources.empty()) log.error("history.no_source", where + ": no source");
        check_sources(r.sources, where, ds, options, log);
        check_status(r.status, where, log);
    }
    for (const ProvinceOverride& o : ds.province_overrides) {
        const std::string where = "override of '" + o.province_id + "'";
        if (!by_id.contains(o.province_id)) log.error("history.unknown_province", where + ": no such province");
        for (const std::optional<std::string>* v : {&o.owner, &o.controller, &o.local_authority}) {
            if (*v && !(*v)->empty() && ds.entity(**v) == nullptr) log.error("history.unknown_entity", where + ": entity '" + **v + "'");
        }
        if (o.by.empty()) log.error("history.override_without_author", where + ": 'by' is required");
        check_sources(o.sources, where, ds, options, log);
    }
    for (const EntityOverride& o : ds.entity_overrides) {
        if (ds.entity(o.entity_id) == nullptr) log.error("history.unknown_entity", "override of entity '" + o.entity_id + "': no such entity");
    }

    // --- coverage: every province resolved and in exactly one census subregion
    const auto resolved = resolve(ds, provinces);
    std::size_t unresolved = 0, outside = 0;
    for (std::size_t i = 0; i < provinces.size(); ++i) {
        if (resolved[i].owner_status == OwnerStatus::Unresolved) {
            if (++unresolved <= 20) log.error("history.unresolved_province", "province '" + provinces[i].id + "': no territorial rule");
        }
        if (census_of(ds, provinces[i]).empty()) {
            if (++outside <= 20) log.error("history.outside_census", "province '" + provinces[i].id + "': not in any census subregion");
        }
    }
    if (unresolved > 20) log.error("history.unresolved_province", std::to_string(unresolved) + " provinces without a rule in total");
    if (outside > 20) log.error("history.outside_census", std::to_string(outside) + " provinces outside the census in total");
    // capitals held by someone else are suspicious, not impossible (exiled courts)
    std::map<std::string, const Attribution*> attribution_of;
    for (const Attribution& a : resolved) attribution_of.emplace(a.province_id, &a);
    for (const Entity& e : ds.entities) {
        if (!e.capital || !active_on(e.start_date, e.end_date, day)) continue;
        const auto it = attribution_of.find(e.capital->province_id);
        if (it == attribution_of.end()) continue;
        const Attribution& a = *it->second;
        if (a.owner != e.id && a.controller != e.id && a.local_authority != e.id) {
            log.warn("history.capital_elsewhere", "entity '" + e.id + "': capital province '" + a.province_id + "' is attributed to '" +
                                                      (a.owner.empty() ? std::string(to_string(a.owner_status)) : a.owner) + "'");
        }
    }
}

std::vector<Attribution> resolve(const Dataset& ds, const std::vector<ProvinceInfo>& provinces) {
    // Last region rule and last province rule for each province.
    std::map<std::string, const TerritoryRule*> by_region, by_province;
    for (const TerritoryRule& r : ds.rules) {
        if (!r.region.empty()) by_region[r.region] = &r;
        for (const std::string& p : r.provinces) by_province[p] = &r;
    }
    std::map<std::string, const ProvinceOverride*> overrides;
    for (const ProvinceOverride& o : ds.province_overrides) overrides[o.province_id] = &o;

    std::vector<Attribution> out;
    out.reserve(provinces.size());
    for (const ProvinceInfo& p : provinces) {
        Attribution a;
        a.province_id = p.id;
        const TerritoryRule* rule = nullptr;
        if (const auto it = by_province.find(p.id); it != by_province.end()) rule = it->second;
        else if (const auto jt = by_region.find(p.region); jt != by_region.end()) rule = jt->second;
        if (rule != nullptr) {
            a.owner = rule->owner;
            a.controller = rule->controller;
            a.local_authority = rule->local_authority;
            a.owner_status = rule->owner_status;
            a.claims = rule->claims;
            a.peoples = rule->peoples;
            a.gap = rule->gap;
            a.confidence = rule->confidence;
            a.rule_id = rule->id;
            a.sources = rule->sources;
            a.basis = rule->basis;
            a.notes = rule->notes;
        }
        if (const auto it = overrides.find(p.id); it != overrides.end()) {
            const ProvinceOverride& o = *it->second;
            a.overridden = true;
            if (o.owner) a.owner = *o.owner;
            if (o.controller) a.controller = *o.controller;
            if (o.local_authority) a.local_authority = *o.local_authority;
            if (o.owner_status) a.owner_status = *o.owner_status;
            else if (o.owner) a.owner_status = o.owner->empty() ? OwnerStatus::Uncertain : OwnerStatus::Attributed;
            if (o.claims) a.claims = *o.claims;
            if (o.confidence) a.confidence = *o.confidence;
            if (!o.sources.empty()) a.sources = o.sources;
            a.notes = "Correzione manuale (" + o.by + ", " + o.at + "): " + o.reason + (a.notes.empty() ? "" : " — " + a.notes);
        }
        // A claim on one's own province is noise.
        a.claims.erase(std::remove(a.claims.begin(), a.claims.end(), a.owner), a.claims.end());
        out.push_back(std::move(a));
    }
    return out;
}

}  // namespace aeternum::history

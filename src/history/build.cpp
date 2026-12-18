#include <algorithm>
#include <map>
#include <nlohmann/json.hpp>
#include <set>
#include <sstream>

#include "history/history.hpp"

namespace aeternum::history {

namespace {

using ojson = nlohmann::ordered_json;

std::string hex(const std::array<std::uint8_t, 3>& c) {
    static constexpr char kDigits[] = "0123456789abcdef";
    std::string s = "#";
    for (const std::uint8_t v : c) {
        s += kDigits[v >> 4];
        s += kDigits[v & 15];
    }
    return s;
}

std::array<std::uint8_t, 3> parse_hex(const std::string& s, std::array<std::uint8_t, 3> fallback) {
    if (s.size() != 7 || s[0] != '#') return fallback;
    std::array<std::uint8_t, 3> c{};
    for (std::size_t i = 0; i < 3; ++i) c[i] = static_cast<std::uint8_t>(std::stoi(s.substr(1 + 2 * i, 2), nullptr, 16));
    return c;
}

std::string conf(Confidence c) { return std::string(sources::to_string(c)); }

std::string source_line(const Dataset& ds, const Citation& c) {
    if (c.source != "wikipedia_en") return c.source + ": " + c.citation;
    std::string line = "Wikipedia (en): " + c.citation;
    if (const auto it = ds.checked.find(c.citation); it != ds.checked.end() && it->second.lastrevid != 0) {
        line += " (rev. " + std::to_string(it->second.lastrevid) + ")";
    }
    return line;
}

ojson citation_json(const Dataset& ds, const Citation& c) {
    ojson j;
    j["source"] = c.source;
    j["citation"] = c.citation;
    if (const auto it = ds.checked.find(c.citation); c.source == "wikipedia_en" && it != ds.checked.end()) {
        j["locator"] = "pageid=" + std::to_string(it->second.pageid) + "; revid=" + std::to_string(it->second.lastrevid);
        if (ds.checked_at.size() >= 10) j["accessed_at"] = ds.checked_at.substr(0, 10);
    } else if (!c.locator.empty()) {
        j["locator"] = c.locator;
    }
    return j;
}

ojson draft_review() { return ojson{{"status", "draft"}, {"history", ojson::array()}}; }

struct Tally {
    std::map<std::string, std::size_t> by_status;
    std::size_t provinces = 0, low_confidence = 0, overridden = 0;
    std::set<std::string> owners;
};

ojson tally_json(const Tally& t) {
    ojson j;
    j["provinces"] = t.provinces;
    for (const char* s : {"attributed", "uncertain", "no_polity_identified", "tributary_peoples", "contested_frontier",
                          "fragmented", "uninhabited", "unresolved"}) {
        const auto it = t.by_status.find(s);
        j[s] = it == t.by_status.end() ? 0u : it->second;
    }
    j["low_confidence"] = t.low_confidence;
    j["manual_overrides"] = t.overridden;
    j["owning_entities"] = t.owners.size();
    return j;
}

std::string pct(std::size_t part, std::size_t whole) {
    if (whole == 0) return "–";
    std::ostringstream s;
    s.setf(std::ios::fixed);
    s.precision(1);
    s << 100.0 * static_cast<double>(part) / static_cast<double>(whole) << "%";
    return s.str();
}

}  // namespace

BuildResult build_world_campaign(const Dataset& ds, const std::vector<ProvinceInfo>& provinces, const BuildOptions& options) {
    BuildResult result;
    const std::string& day = ds.start_date;
    const auto attributions = resolve(ds, provinces);

    std::map<std::string, std::string> color_override;
    for (const EntityOverride& o : ds.entity_overrides) {
        if (o.color) color_override[o.entity_id] = *o.color;
    }
    std::set<std::string> active;
    for (const Entity& e : ds.entities) {
        if (active_on(e.start_date, e.end_date, day)) active.insert(e.id);
    }
    auto tag_of = [&](const std::string& id) -> std::string {
        if (id.empty() || !active.contains(id)) return {};
        const Entity* e = ds.entity(id);
        return e == nullptr ? std::string() : e->tag;
    };
    std::set<std::string> province_ids;
    for (const ProvinceInfo& p : provinces) province_ids.insert(p.id);

    // ---------------------------------------------------------------- campaign
    world::Campaign& c = result.campaign;
    c.id = options.campaign_id;
    c.name = options.campaign_name;
    c.status = "draft";
    c.start_date = day;
    c.description = "Generata da aeternum_history build a partire da " + options.history_dir +
                    ". Ogni attribuzione è una bozza (draft) con un livello di confidenza: nessun dato è verificato. " +
                    (ds.coverage == "regional"
                         ? "Scenario regionale: contiene solo le " + std::to_string(provinces.size()) +
                               " province della sua area, le altre sono fuori dallo scenario. Ogni unità va al titolare prevalente il " + day + "."
                         : "Le province moderne di primo livello approssimano i domini del " + day.substr(0, 4) +
                               ": ogni unità va al titolare prevalente.");
    ojson campaign;
    campaign["$comment"] = "File generato: non modificarlo a mano. Correzioni in " + options.history_dir + "/overrides.json.";
    campaign["id"] = c.id;
    campaign["name"] = c.name;
    campaign["status"] = c.status;
    campaign["start_date"] = c.start_date;
    campaign["description"] = c.description;
    campaign["source_dataset"] = options.history_dir;
    campaign["nations"] = ojson::array();
    for (const Entity& e : ds.entities) {
        if (!active.contains(e.id)) continue;
        world::Nation n;
        n.tag = e.tag;
        n.name = e.name;
        const auto co = color_override.find(e.id);
        n.color = co != color_override.end() ? parse_hex(co->second, entity_color(e.tag)) : entity_color(e.tag);
        n.government = e.government_form;
        n.entity_id = e.id;
        n.entity_type = e.entity_type;
        n.region = e.macroregion + "/" + e.subregion;
        if (e.capital && province_ids.contains(e.capital->province_id)) {
            n.capital = e.capital->province_id;
            n.capital_name = e.capital->name;
        }
        n.overlord = tag_of(e.overlord_id);
        if (const Ruler* r = ds.ruler(e.ruler_id); r != nullptr && active_on(r->reign_start, r->reign_end, day)) {
            n.ruler = r->name + (r->title.empty() ? "" : ", " + r->title);
            world::RulerInfo& h = n.head;
            h.name = r->name;
            h.title = r->title;
            h.reign_start = r->reign_start;
            h.reign_end = r->reign_end;
            h.status = std::string(to_string(r->status));
            h.confidence = conf(r->confidence);
            h.notes = r->notes;
            for (const Citation& s : r->sources)
                h.sources.push_back(s.source == "wikidata" && s.citation == r->wikidata && r->wikidata_rev != 0
                                        ? "Wikidata: " + s.citation + " (rev. " + std::to_string(r->wikidata_rev) + ")"
                                        : source_line(ds, s));
            h.wikidata = r->wikidata;
            h.short_name = r->short_name;
            h.full_name = r->full_name;
            h.sex = r->sex;
            h.birth = r->birth;
            h.birth_calendar = r->birth_calendar;
            h.death = r->death;
            h.death_calendar = r->death_calendar;
            h.religion = r->religion;
            h.religion_source = r->religion_source;
            h.culture = r->culture;
            h.culture_source = r->culture_source;
            h.de_facto = r->de_facto;
            h.association = r->association;
            h.association_detail = r->association_detail;
            if (r->heir) {
                h.heir_name = r->heir->name;
                h.heir_title = r->heir->title;
                h.heir_relation = r->heir->relation;
                for (const Citation& s : r->heir->sources) h.heir_sources.push_back(source_line(ds, s));
            }
        }
        if (n.head.empty()) {
            // No one reigning on the start date: say what governs, never invent a ruler.
            n.government_kind = e.governance_kind.empty() ? "unidentified" : e.governance_kind;
            n.government_office = e.governance_office;
            n.government_note = !e.governance_note.empty()   ? e.governance_note
                                : !e.ruler_id.empty()         ? "Il governante registrato non regna il " + std::string(day) + "."
                                                              : "Nessuna persona identificata nei dati.";
        }
        n.name_variants = e.name_variants;
        n.start_date = e.start_date;
        n.end_date = e.end_date;
        if (e.capital) n.capital_note = e.capital->note;
        n.status = std::string(to_string(e.status));
        n.confidence = conf(e.confidence);
        n.notes = e.notes;
        if (!e.existence_note.empty()) n.notes += (n.notes.empty() ? "" : " ") + e.existence_note;
        for (const Citation& s : e.sources) n.sources.push_back(source_line(ds, s));
        auto names = [](const std::vector<CatalogEntry>& catalog, const std::vector<std::string>& ids) {
            std::vector<std::string> out;
            for (const std::string& id : ids) {
                for (const CatalogEntry& c : catalog) {
                    if (c.id == id) out.push_back(c.name);
                }
            }
            return out;
        };
        n.cultures = names(ds.cultures, e.culture_ids);
        n.religions = names(ds.religions, e.religion_ids);
        n.languages = names(ds.languages, e.language_ids);

        ojson j;
        j["tag"] = n.tag;
        j["name"] = n.name;
        j["color"] = hex(n.color);
        j["government"] = n.government;
        j["entity"] = n.entity_id;
        j["type"] = n.entity_type;
        j["region"] = n.region;
        if (!n.capital.empty()) {
            j["capital"] = n.capital;
            j["capital_name"] = n.capital_name;
        }
        if (!n.overlord.empty()) j["overlord"] = n.overlord;
        if (!n.ruler.empty()) j["ruler"] = n.ruler;
        j["status"] = n.status;
        j["confidence"] = n.confidence;
        if (!n.notes.empty()) j["notes"] = n.notes;
        if (!n.cultures.empty()) j["cultures"] = n.cultures;
        if (!n.religions.empty()) j["religions"] = n.religions;
        if (!n.languages.empty()) j["languages"] = n.languages;
        if (!n.name_variants.empty()) j["name_variants"] = n.name_variants;
        if (!n.capital_note.empty()) j["capital_note"] = n.capital_note;
        if (!n.start_date.empty()) j["start_date"] = n.start_date;
        if (!n.end_date.empty()) j["end_date"] = n.end_date;
        if (!n.head.empty()) {
            const world::RulerInfo& h = n.head;
            ojson head;
            head["name"] = h.name;
            if (!h.title.empty()) head["title"] = h.title;
            if (!h.reign_start.empty()) head["reign_start"] = h.reign_start;
            if (!h.reign_end.empty()) head["reign_end"] = h.reign_end;
            head["status"] = h.status;
            head["confidence"] = h.confidence;
            if (!h.notes.empty()) head["notes"] = h.notes;
            head["sources"] = h.sources;
            const auto put = [&](const char* key, const std::string& v) {
                if (!v.empty()) head[key] = v;
            };
            put("wikidata", h.wikidata);
            put("short_name", h.short_name);
            put("full_name", h.full_name);
            if (h.sex == 'f') head["sex"] = "f";
            put("birth", h.birth);
            put("birth_calendar", h.birth_calendar);
            put("death", h.death);
            put("death_calendar", h.death_calendar);
            put("religion", h.religion);
            put("religion_source", h.religion_source);
            put("culture", h.culture);
            put("culture_source", h.culture_source);
            if (h.de_facto) head["de_facto"] = true;
            put("association", h.association);
            put("association_detail", h.association_detail);
            if (!h.heir_name.empty()) {
                ojson heir{{"name", h.heir_name}};
                if (!h.heir_title.empty()) heir["title"] = h.heir_title;
                if (!h.heir_relation.empty()) heir["relation"] = h.heir_relation;
                heir["sources"] = h.heir_sources;
                head["heir"] = std::move(heir);
            }
            j["head"] = std::move(head);
        } else {
            ojson g{{"kind", n.government_kind}};
            if (!n.government_office.empty()) g["office"] = n.government_office;
            if (!n.government_note.empty()) g["note"] = n.government_note;
            j["governance"] = std::move(g);
        }
        j["sources"] = n.sources;
        campaign["nations"].push_back(std::move(j));
        c.nations.push_back(std::move(n));
    }
    // Relations in force on the start date between entities that exist then.
    campaign["relations"] = ojson::array();
    for (const Relation& r : ds.relations) {
        const std::string a = tag_of(r.a), b = tag_of(r.b);
        if (a.empty() || b.empty() || !active_on(r.since, r.until, day)) continue;
        world::Relation rel{std::string(to_string(r.type)), a, b, r.since, std::string(to_string(r.status)), conf(r.confidence), r.notes};
        ojson j;
        j["id"] = r.id;
        j["type"] = rel.type;
        j["a"] = a;
        j["b"] = b;
        if (!r.since.empty()) j["since"] = r.since;
        if (!r.until.empty()) j["until"] = r.until;
        j["status"] = rel.status;
        j["confidence"] = rel.confidence;
        if (!r.notes.empty()) j["notes"] = r.notes;
        std::vector<std::string> lines;
        for (const Citation& s : r.sources) lines.push_back(source_line(ds, s));
        j["sources"] = lines;
        campaign["relations"].push_back(std::move(j));
        c.relations.push_back(std::move(rel));
    }
    campaign["provinces"] = ojson::object();
    for (const Attribution& a : attributions) {
        world::ProvinceState s;
        s.owner = tag_of(a.owner);
        s.controller = tag_of(a.controller);
        s.local_authority = tag_of(a.local_authority);
        for (const std::string& claim : a.claims) {
            if (const std::string t = tag_of(claim); !t.empty()) s.claims.push_back(t);
        }
        s.attribution = std::string(to_string(a.owner_status));
        s.confidence = conf(a.confidence);
        for (const std::string& p : a.peoples) {
            if (const People* people = ds.people(p); people != nullptr) s.peoples.push_back(people->name);
        }
        s.rule = a.rule_id;
        s.gap = a.gap;
        s.notes = a.notes;
        for (const Citation& src : a.sources) s.sources.push_back(source_line(ds, src));

        ojson j;
        if (!s.owner.empty()) j["owner"] = s.owner;
        if (!s.controller.empty()) j["controller"] = s.controller;
        if (!s.local_authority.empty()) j["local_authority"] = s.local_authority;
        if (!s.claims.empty()) j["claims"] = s.claims;
        j["attribution"] = s.attribution;
        j["confidence"] = s.confidence;
        if (!s.peoples.empty()) j["peoples"] = s.peoples;
        j["rule"] = s.rule;
        if (!s.gap.empty()) j["gap"] = s.gap;
        if (!s.notes.empty()) j["notes"] = s.notes;
        j["sources"] = s.sources;
        campaign["provinces"][a.province_id] = std::move(j);
        c.provinces.emplace(a.province_id, std::move(s));
    }
    result.campaign_json = campaign.dump(1, '\t') + "\n";

    // ---------------------------------------------------------------- provenance
    ojson prov;
    prov["$comment"] = "Provenance of data/campaigns/" + c.id + "/campaign.json, generated by aeternum_history build from " +
                       options.history_dir + ". Every claim is a draft: reviewing it is a human task.";
    prov["schema"] = "aeternum-provenance/1";
    prov["dataset"] = "campaign:" + c.id;
    prov["target"] = "data/campaigns/" + c.id + "/campaign.json";
    prov["distribution"] = "development";
    prov["defaults"] = {{"kind", "design_choice"},
                        {"rationale", "Tags, colours, rule ids and notes are presentation choices of the project; the "
                                      "historical facts have one claim each below."},
                        {"review", draft_review()}};
    ojson claims = ojson::array();
    auto add_claim = [&](const std::string& id, const std::string& subject, const std::string& field, const ojson& value,
                         const char* kind, const std::vector<Citation>& srcs, Confidence confidence, const std::string& rationale,
                         const std::string& notes, ojson alternatives = ojson::array()) {
        ojson j;
        j["id"] = id;
        j["subject"] = subject;
        j["field"] = field;
        if (!value.is_null()) j["value"] = value;
        j["kind"] = kind;
        j["sources"] = ojson::array();
        for (const Citation& s : srcs) j["sources"].push_back(citation_json(ds, s));
        if (!rationale.empty()) j["rationale"] = rationale;
        j["valid_from"] = day;
        j["confidence"] = conf(confidence);
        if (!alternatives.empty()) j["alternatives"] = std::move(alternatives);
        if (!notes.empty()) j["notes"] = notes;
        j["review"] = draft_review();
        claims.push_back(std::move(j));
    };
    for (const world::Nation& n : c.nations) {
        const Entity* e = ds.entity(n.entity_id);
        const std::string base = c.id + ".nation." + n.tag;
        add_claim(base + ".name", "nation:" + n.tag, "name", n.name, "attested", e->sources, e->confidence,
                  "Nome italiano dell'entità documentata nella fonte.", e->existence_note);
        if (!n.capital.empty()) {
            add_claim(base + ".capital", "nation:" + n.tag, "capital", n.capital, "interpretation", e->sources, e->confidence,
                      "Provincia moderna che contiene la sede del potere.", e->capital->note);
        }
        if (!n.overlord.empty()) {
            add_claim(base + ".overlord", "nation:" + n.tag, "overlord", n.overlord, "interpretation", e->sources, Confidence::Medium,
                      "Signore feudale o sovrano superiore alla data iniziale.", "");
        }
        if (!n.ruler.empty()) {
            const Ruler* r = ds.ruler(e->ruler_id);
            add_claim(base + ".ruler", "nation:" + n.tag, "ruler", n.ruler, "attested", r->sources, r->confidence,
                      "Sovrano regnante alla data iniziale.", r->notes);
        }
    }
    for (std::size_t i = 0; i < attributions.size(); ++i) {
        const Attribution& a = attributions[i];
        const world::ProvinceState& s = c.provinces.at(a.province_id);
        const std::string base = c.id + "." + a.province_id;
        const std::string subject = "province:" + a.province_id;
        const std::string rationale = a.basis.empty() ? "Regola territoriale " + a.rule_id + "." : a.basis + " (regola " + a.rule_id + ").";
        add_claim(base + ".attribution", subject, "attribution", s.attribution, "interpretation", a.sources, a.confidence,
                  rationale, a.notes);
        if (!s.owner.empty()) {
            ojson alternatives = ojson::array();
            for (const std::string& claimant : s.claims) {
                ojson alt_sources = ojson::array();
                for (const Citation& src : a.sources) alt_sources.push_back(citation_json(ds, src));
                alternatives.push_back({{"value", claimant},
                                        {"sources", std::move(alt_sources)},
                                        {"note", "Pretendente alla data iniziale (rivendicazione, non dominio)."}});
            }
            ojson value = s.owner;
            add_claim(base + ".owner", subject, "owner", value, "interpretation", a.sources, a.confidence, rationale, "",
                      std::move(alternatives));
        }
        if (!s.controller.empty()) {
            add_claim(base + ".controller", subject, "controller", s.controller, "interpretation", a.sources, a.confidence,
                      "Controllo effettivo distinto dalla sovranità.", "");
        }
        if (!s.local_authority.empty()) {
            add_claim(base + ".local_authority", subject, "local_authority", s.local_authority, "interpretation", a.sources,
                      a.confidence, "Potere locale sotto la sovranità del titolare.", "");
        }
    }
    prov["claims"] = std::move(claims);
    result.provenance_json = prov.dump(1, '\t') + "\n";

    // ---------------------------------------------------------------- coverage
    std::map<std::string, std::string> census;
    for (const ProvinceInfo& p : provinces) census[p.id] = census_of(ds, p);
    Tally global;
    std::map<std::string, Tally> per_macro, per_sub;
    for (const Attribution& a : attributions) {
        const std::string key = census[a.province_id];
        const std::string macro = key.substr(0, key.find('/'));
        for (Tally* t : {&global, &per_macro[macro], &per_sub[key]}) {
            ++t->provinces;
            ++t->by_status[std::string(to_string(a.owner_status))];
            if (a.confidence == Confidence::Low) ++t->low_confidence;
            if (a.overridden) ++t->overridden;
            if (!a.owner.empty()) t->owners.insert(a.owner);
        }
    }
    std::set<std::string> owning;
    for (const Attribution& a : attributions) {
        if (!a.owner.empty()) owning.insert(a.owner);
        if (!a.controller.empty()) owning.insert(a.controller);
        if (!a.local_authority.empty()) owning.insert(a.local_authority);
    }
    auto entity_counts = [&](const std::string& macro) {
        ojson j;
        std::map<std::string, std::size_t> by_type, by_status, by_conf;
        std::size_t total = 0, in_campaign = 0, later = 0, earlier = 0, no_territory = 0;
        for (const Entity& e : ds.entities) {
            if (!macro.empty() && e.macroregion != macro) continue;
            ++total;
            if (active.contains(e.id)) {
                ++in_campaign;
                ++by_type[e.entity_type];
                ++by_status[std::string(to_string(e.status))];
                ++by_conf[conf(e.confidence)];
                if (!owning.contains(e.id)) ++no_territory;
            } else if (const auto s = parse_partial_date(e.start_date); s && !e.start_date.empty() &&
                                                                       !active_on(e.start_date, "", day)) {
                ++later;
            } else {
                ++earlier;
            }
        }
        j["recorded"] = total;
        j["in_campaign"] = in_campaign;
        j["founded_after_start"] = later;
        j["ended_before_start"] = earlier;
        j["in_campaign_without_territory"] = no_territory;
        j["by_status"] = by_status;
        j["by_confidence"] = by_conf;
        j["by_type"] = by_type;
        return j;
    };

    ojson cov;
    cov["schema"] = "aeternum-history-coverage/1";
    cov["start_date"] = day;
    cov["generated_by"] = "aeternum_history build";
    cov["note"] = "Conteggi calcolati dal dataset: descrivono la copertura del modello, non la completezza storica.";
    cov["provinces"] = tally_json(global);
    cov["entities"] = entity_counts("");
    {
        std::map<std::string, std::size_t> by_type;
        for (const Relation& r : ds.relations) ++by_type[std::string(to_string(r.type))];
        cov["relations"] = {{"total", ds.relations.size()}, {"by_type", by_type}};
        std::size_t reigning = 0;
        for (const Ruler& r : ds.rulers) reigning += active_on(r.reign_start, r.reign_end, day) ? 1u : 0u;
        cov["rulers"] = {{"recorded", ds.rulers.size()}, {"reigning_on_start_date", reigning}};
        cov["peoples"] = ds.peoples.size();
        cov["catalogs"] = {{"cultures", ds.cultures.size()}, {"religions", ds.religions.size()}, {"languages", ds.languages.size()}};
        std::set<std::string> titles;
        auto collect = [&](const std::vector<Citation>& list) {
            for (const Citation& s : list) if (s.source == "wikipedia_en") titles.insert(s.citation);
        };
        for (const Entity& e : ds.entities) collect(e.sources);
        for (const Ruler& r : ds.rulers) collect(r.sources);
        for (const Relation& r : ds.relations) collect(r.sources);
        for (const TerritoryRule& r : ds.rules) collect(r.sources);
        for (const People& p : ds.peoples) collect(p.sources);
        for (const auto* cat : {&ds.cultures, &ds.religions, &ds.languages}) for (const CatalogEntry& e : *cat) collect(e.sources);
        std::size_t checked = 0;
        for (const std::string& t : titles) checked += ds.checked.contains(t) ? 1u : 0u;
        cov["citations"] = {{"wikipedia_articles", titles.size()}, {"checked_against_api", checked}, {"checked_at", ds.checked_at}};
    }
    // Articles cited per macroregion (entities, peoples and the rules of its provinces).
    std::map<std::string, std::set<std::string>> cited;
    std::set<std::string> cited_sources;
    auto cite = [&](const std::string& macro, const std::vector<Citation>& list) {
        for (const Citation& s : list) {
            cited_sources.insert(s.source);
            if (s.source == "wikipedia_en") cited[macro].insert(s.citation);
        }
    };
    for (const Entity& e : ds.entities) cite(e.macroregion, e.sources);
    for (const People& p : ds.peoples) cite(p.macroregion, p.sources);
    for (const Attribution& a : attributions) cite(census[a.province_id].substr(0, census[a.province_id].find('/')), a.sources);
    cov["license_issues"] = ojson::array();
    if (options.registry != nullptr) {
        for (const std::string& id : cited_sources) {
            const sources::Source* src = options.registry->find(id);
            if (src == nullptr) cov["license_issues"].push_back(id + ": non presente nel registro");
            else if (src->license.status != sources::LicenseStatus::VerifiedCompatible) {
                cov["license_issues"].push_back(id + ": licenza " + std::string(sources::to_string(src->license.status)));
            }
        }
    }
    cov["macroregions"] = ojson::array();
    for (const MacroRegion& m : ds.regions) {
        ojson mj;
        mj["id"] = m.id;
        mj["name"] = m.name;
        mj["provinces"] = tally_json(per_macro[m.id]);
        mj["entities"] = entity_counts(m.id);
        std::size_t peoples = 0;
        for (const People& p : ds.peoples) peoples += p.macroregion == m.id ? 1u : 0u;
        mj["peoples"] = peoples;
        mj["subregions"] = ojson::array();
        for (const SubRegion& s : m.subregions) {
            ojson sj;
            sj["id"] = s.id;
            sj["name"] = s.name;
            sj["inventory"] = s.inventory;
            sj["provinces"] = tally_json(per_sub[m.id + "/" + s.id]);
            std::size_t entities = 0;
            std::map<std::string, std::size_t> by_status;
            for (const Entity& e : ds.entities) {
                if (e.macroregion != m.id || e.subregion != s.id || !active.contains(e.id)) continue;
                ++entities;
                ++by_status[std::string(to_string(e.status))];
            }
            sj["entities_in_campaign"] = entities;
            sj["entities_by_status"] = by_status;
            if (!s.notes.empty()) sj["notes"] = s.notes;
            sj["review_sources"] = s.review_sources;
            mj["subregions"].push_back(std::move(sj));
        }
        mj["gaps"] = ojson::array();
        for (const Gap& g : ds.gaps) if (g.macroregion == m.id) mj["gaps"].push_back(g.id);
        mj["cited_articles"] = cited[m.id].size();
        std::size_t disputed = 0, low = 0;
        for (const Entity& e : ds.entities) {
            if (e.macroregion != m.id || !active.contains(e.id)) continue;
            disputed += e.status == Status::Disputed ? 1u : 0u;
            low += e.confidence == Confidence::Low ? 1u : 0u;
        }
        const auto& pt = mj["provinces"];
        mj["uncertain_claims"] = {{"provinces_not_attributed_with_certainty",
                                   pt["provinces"].get<std::size_t>() - pt["attributed"].get<std::size_t>()},
                                  {"provinces_low_confidence", pt["low_confidence"].get<std::size_t>()},
                                  {"entities_disputed", disputed},
                                  {"entities_low_confidence", low}};
        std::vector<std::string> unexamined;
        for (const SubRegion& s : m.subregions) {
            if (s.inventory != "examined") unexamined.push_back(s.name + (s.notes.empty() ? "" : ": " + s.notes));
        }
        mj["partially_examined"] = unexamined;
        cov["macroregions"].push_back(std::move(mj));
    }
    cov["gaps"] = ojson::array();
    for (const Gap& g : ds.gaps) {
        cov["gaps"].push_back({{"id", g.id}, {"region", g.macroregion + "/" + g.subregion}, {"status", g.status},
                               {"description", g.description}});
    }
    result.coverage_json = cov.dump(1, '\t') + "\n";

    // ---------------------------------------------------------------- markdown summary
    std::ostringstream md;
    const auto& gp = cov["provinces"];
    md << "# Copertura storica al " << day << "\n\n"
       << "Generato da `aeternum_history build` dal dataset `" << options.history_dir << "`. "
       << "Tutti i dati sono in bozza: i conteggi misurano la copertura del modello, non la sua correttezza.\n\n"
       << "## Totali\n\n"
       << "| Voce | Valore |\n|---|---:|\n"
       << "| Province terrestri | " << gp["provinces"].get<std::size_t>() << " |\n";
    for (const char* s : {"attributed", "uncertain", "no_polity_identified", "tributary_peoples", "contested_frontier",
                          "fragmented", "uninhabited", "unresolved"}) {
        const std::size_t v = gp[s].get<std::size_t>();
        md << "| — " << label_it(*parse_owner_status(s)) << " | " << v << " (" << pct(v, gp["provinces"].get<std::size_t>()) << ") |\n";
    }
    md << "| Province con confidenza bassa | " << gp["low_confidence"].get<std::size_t>() << " |\n"
       << "| Entità registrate | " << cov["entities"]["recorded"].get<std::size_t>() << " |\n"
       << "| — presenti nella campagna | " << cov["entities"]["in_campaign"].get<std::size_t>() << " |\n"
       << "| — fondate dopo la data iniziale (escluse) | " << cov["entities"]["founded_after_start"].get<std::size_t>() << " |\n"
       << "| — terminate prima (escluse) | " << cov["entities"]["ended_before_start"].get<std::size_t>() << " |\n"
       << "| — nella campagna senza provincia propria | " << cov["entities"]["in_campaign_without_territory"].get<std::size_t>() << " |\n"
       << "| Sovrani registrati / regnanti alla data | " << cov["rulers"]["recorded"].get<std::size_t>() << " / "
       << cov["rulers"]["reigning_on_start_date"].get<std::size_t>() << " |\n"
       << "| Relazioni | " << cov["relations"]["total"].get<std::size_t>() << " |\n"
       << "| Popoli senza Stato nel modello | " << cov["peoples"].get<std::size_t>() << " |\n"
       << "| Lacune di ricerca aperte | " << ds.gaps.size() << " |\n"
       << "| Articoli citati / verificati con l'API | " << cov["citations"]["wikipedia_articles"].get<std::size_t>() << " / "
       << cov["citations"]["checked_against_api"].get<std::size_t>() << " |\n\n"
       << "## Per macroregione\n\n"
       << "| Macroregione | Province | Attribuite | Incerte | Senza titolare | Confidenza bassa | Entità | Popoli | Lacune |\n"
       << "|---|---:|---:|---:|---:|---:|---:|---:|---:|\n";
    for (const auto& mj : cov["macroregions"]) {
        const auto& p = mj["provinces"];
        const std::size_t n = p["provinces"].get<std::size_t>();
        const std::size_t att = p["attributed"].get<std::size_t>(), unc = p["uncertain"].get<std::size_t>();
        md << "| " << mj["name"].get<std::string>() << " | " << n << " | " << att << " | " << unc << " | " << n - att - unc
           << " | " << p["low_confidence"].get<std::size_t>() << " | " << mj["entities"]["in_campaign"].get<std::size_t>() << " | "
           << mj["peoples"].get<std::size_t>() << " | " << mj["gaps"].size() << " |\n";
    }
    md << "\n## Sottoregioni\n\n| Sottoregione | Inventario | Province | Attribuite | Incerte | Senza titolare | Entità |\n"
       << "|---|---|---:|---:|---:|---:|---:|\n";
    for (const auto& mj : cov["macroregions"]) {
        for (const auto& sj : mj["subregions"]) {
            const auto& p = sj["provinces"];
            const std::size_t n = p["provinces"].get<std::size_t>();
            const std::size_t att = p["attributed"].get<std::size_t>(), unc = p["uncertain"].get<std::size_t>();
            md << "| " << mj["name"].get<std::string>() << " — " << sj["name"].get<std::string>() << " | "
               << (sj["inventory"] == "examined" ? "esaminata" : "parziale") << " | " << n << " | " << att << " | " << unc << " | "
               << n - att - unc << " | " << sj["entities_in_campaign"].get<std::size_t>() << " |\n";
        }
    }
    md << "\n## Lacune di ricerca\n\n";
    for (const Gap& g : ds.gaps) md << "- `" << g.id << "` (" << g.macroregion << "/" << g.subregion << "): " << g.description << "\n";
    md << "\n## Licenze\n\n";
    if (cov["license_issues"].empty()) {
        md << "Nessuna fonte citata ha una licenza non verificata o incompatibile nel registro (`data/sources/registry.json`).\n";
    } else {
        for (const auto& issue : cov["license_issues"]) md << "- " << issue.get<std::string>() << "\n";
    }
    md << "\nRapporti per macroregione: `reports/<macroregione>.md`.\n";
    result.coverage_md = md.str();

    // ---------------------------------------------------------------- one report per macroregion
    std::map<std::string, std::size_t> held_count, uncertain_count;
    std::map<std::string, std::vector<std::string>> without_owner;  // "macro/sub" -> province names
    std::map<std::string, std::string> name_of;
    for (const ProvinceInfo& p : provinces) name_of[p.id] = p.name;
    for (const Attribution& a : attributions) {
        if (!a.owner.empty()) {
            ++held_count[a.owner];
            if (a.owner_status == OwnerStatus::Uncertain) ++uncertain_count[a.owner];
        } else {
            without_owner[census[a.province_id]].push_back(name_of[a.province_id] + " (" + std::string(label_it(a.owner_status)) + ")");
        }
    }
    for (const MacroRegion& m : ds.regions) {
        const auto& mj = *std::find_if(cov["macroregions"].begin(), cov["macroregions"].end(),
                                       [&](const ojson& x) { return x["id"] == m.id; });
        const auto& p = mj["provinces"];
        std::ostringstream r;
        r << "# " << m.name << " al " << day << "\n\n"
          << "Rapporto di copertura generato da `aeternum_history build`. Tutto è in bozza; "
          << "\"attribuita\" significa che una regola documentata assegna la provincia, non che il dato sia verificato.\n\n"
          << "| Voce | Valore |\n|---|---:|\n"
          << "| Province | " << p["provinces"].get<std::size_t>() << " |\n"
          << "| Attribuite | " << p["attributed"].get<std::size_t>() << " |\n"
          << "| Attribuzione incerta | " << p["uncertain"].get<std::size_t>() << " |\n"
          << "| Senza titolare (popoli, frontiere, disabitate) | "
          << p["provinces"].get<std::size_t>() - p["attributed"].get<std::size_t>() - p["uncertain"].get<std::size_t>() << " |\n"
          << "| Confidenza bassa | " << p["low_confidence"].get<std::size_t>() << " |\n"
          << "| Correzioni manuali | " << p["manual_overrides"].get<std::size_t>() << " |\n"
          << "| Entità nella campagna | " << mj["entities"]["in_campaign"].get<std::size_t>() << " |\n"
          << "| — verificate | " << (mj["entities"]["by_status"].contains("verified") ? mj["entities"]["by_status"]["verified"].get<std::size_t>() : 0u) << " |\n"
          << "| — in revisione | " << (mj["entities"]["by_status"].contains("in_review") ? mj["entities"]["by_status"]["in_review"].get<std::size_t>() : 0u) << " |\n"
          << "| — contese | " << (mj["entities"]["by_status"].contains("disputed") ? mj["entities"]["by_status"]["disputed"].get<std::size_t>() : 0u) << " |\n"
          << "| — in bozza | " << (mj["entities"]["by_status"].contains("draft") ? mj["entities"]["by_status"]["draft"].get<std::size_t>() : 0u) << " |\n"
          << "| Entità escluse (fondate dopo / terminate prima) | " << mj["entities"]["founded_after_start"].get<std::size_t>() << " / "
          << mj["entities"]["ended_before_start"].get<std::size_t>() << " |\n"
          << "| Popoli senza Stato nel modello | " << mj["peoples"].get<std::size_t>() << " |\n"
          << "| Articoli citati | " << mj["cited_articles"].get<std::size_t>() << " |\n\n";
        r << "## Sottoregioni\n\n| Sottoregione | Inventario | Province | Attribuite | Incerte | Senza titolare | Entità | Note |\n"
          << "|---|---|---:|---:|---:|---:|---:|---|\n";
        for (const auto& sj : mj["subregions"]) {
            const auto& sp = sj["provinces"];
            const std::size_t n = sp["provinces"].get<std::size_t>();
            const std::size_t att = sp["attributed"].get<std::size_t>(), unc = sp["uncertain"].get<std::size_t>();
            r << "| " << sj["name"].get<std::string>() << " | " << (sj["inventory"] == "examined" ? "esaminata" : "parziale") << " | "
              << n << " | " << att << " | " << unc << " | " << n - att - unc << " | " << sj["entities_in_campaign"].get<std::size_t>()
              << " | " << (sj.contains("notes") ? sj["notes"].get<std::string>() : std::string()) << " |\n";
        }
        r << "\n## Entità\n\n| Entità | Tag | Tipo | Stato | Confidenza | Province (incerte) | Capitale | Sovrano |\n"
          << "|---|---|---|---|---|---:|---|---|\n";
        for (const Entity& e : ds.entities) {
            if (e.macroregion != m.id) continue;
            const bool in = active.contains(e.id);
            std::string ruler = "-";
            if (const Ruler* rr = ds.ruler(e.ruler_id); rr != nullptr && active_on(rr->reign_start, rr->reign_end, day)) ruler = rr->name;
            r << "| " << e.name << (in ? "" : " *(esclusa: " + (e.start_date.empty() ? std::string("?") : e.start_date) + "–" + e.end_date + ")*")
              << " | " << e.tag << " | " << e.entity_type << " | " << to_string(e.status) << " | " << conf(e.confidence) << " | "
              << held_count[e.id] << (uncertain_count[e.id] ? " (" + std::to_string(uncertain_count[e.id]) + ")" : "") << " | "
              << (e.capital ? e.capital->name : std::string("-")) << " | " << ruler << " |\n";
        }
        r << "\n## Province senza titolare\n\n";
        for (const SubRegion& s : m.subregions) {
            const auto& list = without_owner[m.id + "/" + s.id];
            if (list.empty()) continue;
            r << "- **" << s.name << "** (" << list.size() << "): ";
            for (std::size_t i = 0; i < list.size(); ++i) r << (i > 0 ? "; " : "") << list[i];
            r << "\n";
        }
        r << "\n## Lacune di ricerca\n\n";
        bool any = false;
        for (const Gap& g : ds.gaps) {
            if (g.macroregion != m.id) continue;
            any = true;
            r << "- `" << g.id << "`: " << g.description << "\n";
        }
        if (!any) r << "Nessuna lacuna registrata: questo non significa che la regione sia completa.\n";
        std::set<std::string> review;
        for (const SubRegion& s : m.subregions) review.insert(s.review_sources.begin(), s.review_sources.end());
        r << "\n## Opere suggerite per la revisione\n\n";
        if (review.empty()) r << "Nessuna opera di riferimento indicata.\n";
        for (const std::string& w : review) r << "- " << w << " (non consultata in questa fase)\n";
        result.macro_reports.emplace_back(m.id, r.str());
    }
    return result;
}

std::string campaign_changes(const world::Campaign& before, const world::Campaign& after) {
    std::ostringstream md;
    md << "# Modifiche della campagna " << after.id << "\n\n"
       << "Confronto tra la campagna già presente su disco e quella appena generata.\n\n";
    std::set<std::string> old_tags, new_tags;
    for (const world::Nation& n : before.nations) old_tags.insert(n.tag);
    for (const world::Nation& n : after.nations) new_tags.insert(n.tag);
    std::vector<std::string> added, removed, changed;
    for (const std::string& t : new_tags) if (!old_tags.contains(t)) added.push_back(t);
    for (const std::string& t : old_tags) if (!new_tags.contains(t)) removed.push_back(t);
    auto field = [](const world::ProvinceState* s, int which) -> std::string {
        if (s == nullptr) return "-";
        const std::string& v = which == 0 ? s->owner : which == 1 ? s->controller : which == 2 ? s->local_authority : s->attribution;
        return v.empty() ? "-" : v;
    };
    std::set<std::string> ids;
    for (const auto& [id, s] : before.provinces) ids.insert(id);
    for (const auto& [id, s] : after.provinces) ids.insert(id);
    for (const std::string& id : ids) {
        const world::ProvinceState* a = before.state(id);
        const world::ProvinceState* b = after.state(id);
        std::string line;
        static constexpr const char* kNames[] = {"titolare", "controllo", "autorità locale", "attribuzione"};
        for (int k = 0; k < 4; ++k) {
            if (field(a, k) != field(b, k)) line += std::string(line.empty() ? "" : "; ") + kNames[k] + " " + field(a, k) + " → " + field(b, k);
        }
        if (!line.empty()) changed.push_back("`" + id + "`: " + line);
    }
    if (added.empty() && removed.empty() && changed.empty()) {
        md << "Nessuna differenza politica.\n";
        return md.str();
    }
    auto list = [&](const char* title, const std::vector<std::string>& items) {
        md << "## " << title << " (" << items.size() << ")\n\n";
        for (const std::string& i : items) md << "- " << i << "\n";
        md << "\n";
    };
    list("Entità aggiunte", added);
    list("Entità rimosse", removed);
    list("Province modificate", changed);
    return md.str();
}

}  // namespace aeternum::history

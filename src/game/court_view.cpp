#include "game/court_view.hpp"

namespace aeternum::game {

namespace {

// "Religione: cattolicesimo" -> "cattolicesimo".
std::string value_of(const std::string& line) {
    const auto at = line.find(": ");
    return at == std::string::npos ? line : line.substr(at + 2);
}

PersonView person(const sim::GameState& s, const sim::DynastyRules& r, const sim::Character& c, const sim::Court& court, bool is_ruler) {
    PersonView p;
    p.id = c.id;
    p.name = c.name;
    p.sex = c.sex;
    p.historical = c.historical;
    p.title = is_ruler ? court.title : "";
    if (is_ruler) {
        p.identity = ruler_identity(s, c.nation);
        // A documented ruler's age is the one the birth date tells, never the game's estimate.
        p.age = value_of(p.identity.age);
    } else {
        p.age = std::to_string(sim::age_of(s, c)) + " anni";
    }
    const auto d = s.dynasties.find(c.dynasty);
    p.house = d == s.dynasties.end() || d->second.name.empty() ? "casata non registrata nei dati" : "casata " + d->second.name + (d->second.generated ? " (generata)" : "");
    if (is_ruler) {
        if (court.reign_start != 0) p.reign = "regna dal " + std::to_string(sim::from_serial(court.reign_start).year) + " (nella partita)";
        else if (const world::Nation* n = s.campaign.nation(c.nation); n && c.historical && !n->head.reign_start.empty())
            p.reign = "regna dal " + n->head.reign_start.substr(0, 4) + " (dati del " + s.campaign.start_date.substr(0, 4) + ")";
        else p.reign = "inizio del regno non registrato";
    }
    for (const std::string& id : c.traits)
        if (const sim::Trait* t = r.trait(id)) p.traits.emplace_back(t->name, t->summary);
    p.relation = is_ruler ? "" : sim::relation_to_ruler(s, c);
    p.origin = c.historical ? "documentato nello scenario del " + s.campaign.start_date.substr(0, 4) : "personaggio generato, non storico";
    return p;
}

}  // namespace

CourtView court_view(const sim::GameState& s, const sim::DynastyRules& r, const std::string& tag) {
    CourtView v;
    const auto it = s.courts.find(tag);
    if (it == s.courts.end()) return v;
    const sim::Court& court = it->second;
    v.present = true;
    v.law = court.law == "elective"        ? "carica elettiva: alla morte del capo di Stato se ne sceglie un altro"
            : court.law == "agnatic"       ? "monarchia ereditaria, solo per linea maschile"
                                           : "monarchia ereditaria, con preferenza maschile";
    const sim::Character* ruler = sim::ruler_of(s, tag);
    if (ruler && ruler->alive()) {
        v.ruler = person(s, r, *ruler, court, true);
    } else {
        v.government = ruler_identity(s, tag);
        v.law = "nessun sovrano: " + v.government->full_name;
    }
    if (const sim::Character* heir = sim::heir_of(s, tag)) v.heir = person(s, r, *heir, court, false);
    int k = 1;
    for (const std::uint64_t id : sim::succession_line(s, r, tag)) {
        const auto c = s.characters.find(id);
        if (c == s.characters.end() || !c->second.alive()) continue;
        v.line.push_back(std::to_string(k++) + ". " + c->second.name + ", " + sim::relation_to_ruler(s, c->second) + " — " + std::to_string(sim::age_of(s, c->second)) + " anni");
    }
    if (!v.heir)
        v.no_heir = v.government              ? "nessuna successione: lo Stato non ha un sovrano"
                    : court.law == "elective" ? "nessun erede: la carica è elettiva"
                                              : "nessun erede in vita: alla morte del sovrano si aprirebbe una crisi di successione";
    return v;
}

void add_court_tab(StateCard& card, const CourtView& v) {
    if (!has_court_tab(card, v)) return;
    CardTab tab{"Corte", {}, {}};
    CardSection law{"Successione", {}};
    law.rows.push_back({"Legge", v.law, "", false});
    if (v.line.empty()) law.rows.push_back({"Linea", v.no_heir.empty() ? "nessuno" : v.no_heir, "", false});
    for (const std::string& l : v.line) law.rows.push_back({"Linea", l, "", false});
    tab.sections.push_back(std::move(law));
    if (v.government) {
        CardSection gov{"Governo", {}};
        gov.rows.push_back({"Governo", v.government->full_name, v.government->origin, false});
        if (!v.government->title.empty()) gov.rows.push_back({"Organo", v.government->title, "", false});
        tab.sections.push_back(std::move(gov));
    }
    for (const auto* p : {v.ruler ? &*v.ruler : nullptr, v.heir ? &*v.heir : nullptr}) {
        if (!p) continue;
        const bool is_ruler = p == (v.ruler ? &*v.ruler : nullptr);
        CardSection who{is_ruler ? "Sovrano" : "Erede", {}};
        who.rows.push_back({"Nome", is_ruler ? p->identity.full_name : p->name, p->origin, false});
        who.rows.push_back({"Età", p->age, "", false});
        if (is_ruler) {
            who.rows.push_back({"Religione", value_of(p->identity.religion), "", false});
            who.rows.push_back({"Cultura", value_of(p->identity.culture), "", false});
        }
        who.rows.push_back({"Casata", p->house, "", false});
        if (!p->reign.empty()) who.rows.push_back({"Regno", p->reign, "", false});
        if (!p->relation.empty()) who.rows.push_back({"Parentela", p->relation, "", false});
        for (const auto& [name, what] : p->traits) who.rows.push_back({"Tratto", name, what, false});
        if (is_ruler) who.rows.push_back({"Fonte", p->identity.origin, "", false});
        tab.sections.push_back(std::move(who));
    }
    card.tabs.push_back(std::move(tab));
}

}  // namespace aeternum::game

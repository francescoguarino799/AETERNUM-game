#include "game/emblems.hpp"

#include <algorithm>
#include <cstdio>
#include <set>
#include <sstream>

#include "game/state_labels.hpp"
#include "sim/date.hpp"
#include "sim/heraldry_evolution.hpp"

namespace aeternum::game {

namespace {

std::string certainty_it(heraldry::Certainty c) {
    switch (c) {
        case heraldry::Certainty::High: return "alta";
        case heraldry::Certainty::Medium: return "media";
        case heraldry::Certainty::Low: return "bassa";
    }
    return "?";
}

std::string capitalised(std::string_view s) {
    std::string out(s);
    if (!out.empty()) out[0] = static_cast<char>(out[0] - ('a' <= out[0] && out[0] <= 'z' ? 32 : 0));
    return out;
}

std::string caption_of(const heraldry::Symbol& s) {
    // Priority 2: an original emblem of the project says so first, whatever its form (a banner says it in its insignia).
    if (s.design == heraldry::DesignType::AiOriginal && s.kind != heraldry::Kind::Flag) return "Emblema originale AETERNUM";
    // Phase 2.12.1: a flag is named for what it is (a royal banner, a battle standard, a flag of the nautical charts...),
    // never "bandiera dello Stato" unless it is one.
    if (s.kind == heraldry::Kind::Flag && s.insignia != heraldry::Insignia::None) return capitalised(heraldry::label_it(s.insignia));
    // "Arme" only for European arms: a mon or a tamga of the house is an insegna.
    if (s.role == heraldry::Role::Dynastic && s.kind == heraldry::Kind::CoatOfArms) return "Arme della casa regnante";
    return capitalised(heraldry::label_it(s.kind)) + " " + std::string(heraldry::label_it(s.role));
}

std::string status_of(const heraldry::Symbol& s) {
    if (s.design == heraldry::DesignType::AiOriginal)  // Priority 2: never a historical status, and a person's approval is as the game's emblem
        return s.status == heraldry::Status::Verified ? "non storico · approvato come emblema del gioco da " + s.reviewed_by
               : s.usage.approved                     ? std::string("non storico · accettato per l'uso nel gioco")
                                                      : "non storico · in attesa di revisione";
    if (s.design == heraldry::DesignType::AiReconstruction)  // ED-3.9: generated with AI from a documented blazon, said first
        return std::string("immagine generata con AI da una blasonatura documentata · non verificata") +
               (s.usage.approved ? " · accettato per il gioco — verifica storica da fare" : " · in attesa di revisione");
    const std::string historical(heraldry::label_it(s.historical));
    if (s.status == heraldry::Status::Verified) return historical + ", verificato da " + s.reviewed_by + ", certezza " + certainty_it(s.certainty);
    // P2-R: accepted for use in the game, which is not a verification of its history: that stays to be done.
    if (s.usage.approved) return historical + " · accettato per il gioco, certezza " + certainty_it(s.certainty) + " — verifica storica da fare";
    return historical + " · candidato, certezza " + certainty_it(s.certainty) + " — da verificare";
}

// "uso 1385–1485", "attestato 1370–1395" or "" (EDTF as stored: "14XX" is the 15th century).
std::string years_of(const heraldry::Symbol& s) {
    if (!s.used_from.empty() || !s.used_to.empty()) return "in uso " + s.used_from + "–" + s.used_to;
    if (!s.attested_from.empty() || !s.attested_to.empty()) return "attestato " + s.attested_from + "–" + s.attested_to;
    return "";
}

// Another state symbol of a different kind (arms and banner): said, not hidden.
const heraldry::Symbol* other_kind(const heraldry::Record& r, const heraldry::Symbol& primary) {
    for (const heraldry::Symbol& s : r.symbols)
        if (&s != &primary && s.role == heraldry::Role::State && s.kind != primary.kind) return &s;
    return nullptr;
}

}  // namespace

CardSymbol card_symbol(const heraldry::Registry* registry, const std::string& entity) {
    CardSymbol out;
    out.caption = "Simbolo non documentato";
    out.status = "segnaposto provvisorio";
    const heraldry::Record* record = registry ? registry->find(entity) : nullptr;
    const heraldry::Symbol* s = record ? heraldry::primary_symbol(*record) : nullptr;
    if (!s) return out;
    out.present = true;
    out.file = s->file;
    out.width = s->width;
    out.height = s->height;
    out.framed = s->kind == heraldry::Kind::Flag;
    out.plate = s->kind == heraldry::Kind::Emblem || s->kind == heraldry::Kind::Seal;  // phase 2.12.2
    out.caption = caption_of(*s);
    if (const heraldry::Symbol* o = other_kind(*record, *s)) out.caption += " (anche " + std::string(heraldry::label_it(o->kind)) + ")";
    out.status = status_of(*s);
    out.historical = s->historical;
    return out;
}

namespace {

// The rows of the registry's symbol of `entity` (the scenario's state, or the one a restored version shows).
CardSection registry_section(const heraldry::Registry* registry, const std::string& entity) {
    CardSection section{"Simbolo", {}};
    const heraldry::Record* record = registry ? registry->find(entity) : nullptr;
    const heraldry::Symbol* primary = record ? heraldry::primary_symbol(*record) : nullptr;
    if (!primary) {
        std::string note = "nessuna immagine d'epoca con fonte e licenza verificabili è stata trovata";
        if (record && !record->missing_reason.empty()) note = record->missing_reason;
        section.rows.push_back(CardRow{"Simbolo", kNotDocumented, note, true});
        section.rows.push_back(CardRow{"Stato storico", std::string(heraldry::label_it(heraldry::HistoricalStatus::Missing)),
                                       "segnaposto provvisorio, non è un simbolo storico", false});
    } else if (primary->design == heraldry::DesignType::AiOriginal) {
        // Priority 2: an original emblem of the project. No historical status, period or source: it has none, and the tab
        // says why there is no historical symbol, what the emblem is made of, and its review.
        const heraldry::Provenance& p = primary->source;
        section.rows.push_back(CardRow{"Simbolo", caption_of(*primary), "non è un simbolo storico: disegnato per il gioco", false});
        section.rows.push_back(CardRow{"Simbolo storico", kNotDocumented,
                                       record->missing_reason.empty() ? "nessuna immagine d'epoca con fonte e licenza verificabili" : record->missing_reason, true});
        section.rows.push_back(CardRow{"Concetto", std::string(heraldry::label_it(primary->design)), p.design_rationale, false});
        section.rows.push_back(CardRow{"Revisione", status_of(*primary),
                                       primary->status == heraldry::Status::Verified ? "il " + primary->reviewed_on : "proposto da " + primary->reviewed_by + " il " + primary->reviewed_on,
                                       false});
        if (primary->usage.approved)  // P2-R: accepted for use in the game by the project owner; not a historical verification
            section.rows.push_back(CardRow{"Uso nel gioco", "accettato dal proprietario del progetto", primary->usage.date + " · non è una verifica storica", false});
        section.rows.push_back(CardRow{"Fonte", "AETERNUM, " + p.design_file, p.repository, false});
        section.rows.push_back(CardRow{"Autore", p.author, p.generation_tool, false});
        section.rows.push_back(CardRow{"Licenza", p.license, p.license_status, false});
    } else {
        const heraldry::Provenance& p = primary->source;
        section.rows.push_back(CardRow{"Simbolo", caption_of(*primary), primary->period, false});
        if (primary->kind == heraldry::Kind::Flag && !primary->insignia_note.empty())  // phase 2.12.1
            section.rows.push_back(CardRow{"Tipo d'insegna", std::string(heraldry::label_it(primary->insignia)), primary->insignia_note, false});
        section.rows.push_back(CardRow{"Stato storico", std::string(heraldry::label_it(primary->historical)), years_of(*primary), false});
        const std::string review = primary->status == heraldry::Status::Verified
                                       ? "verificato da " + primary->reviewed_by + ", certezza " + certainty_it(primary->certainty)
                                       : "candidato, certezza " + certainty_it(primary->certainty) + " — da verificare";
        section.rows.push_back(CardRow{"Verifica", review,
                                       "rivisto da " + primary->reviewed_by + (primary->reviewed_on.empty() ? "" : " il " + primary->reviewed_on), false});
        if (primary->usage.approved)  // P2-R: accepted for use in the game by the project owner; not a historical verification
            section.rows.push_back(CardRow{"Uso nel gioco", "accettato dal proprietario del progetto", primary->usage.date + " · non è una verifica storica", false});
        for (const heraldry::HistoricalSource& h : primary->historical_sources)
            if (h.type == "primary")
                section.rows.push_back(CardRow{"Fonte d'epoca", h.citation,
                                               p.from_archive() ? "immagine tratta dalla riproduzione dell'originale" : "non confrontata con l'originale", false});
        // Phase 2.12.2: where the image comes from, as a design (a document of the time, a modern drawing, the project's).
        if (primary->design != heraldry::DesignType::Unstated)
            section.rows.push_back(CardRow{"Origine dell'immagine", std::string(heraldry::label_it(primary->design)),
                                           p.from_figma() ? "generato con l'AI di Figma e scelto fra più direzioni: " + p.design_rationale : p.from_project() ? "disegno del progetto: " + p.design_rationale : std::string(), false});
        // Phase 2.12: an archive image says the institution, shelfmark and place in the document.
        std::string where = p.from_archive() ? p.institution + ", " + p.shelfmark + " — " + p.locator : p.from_figma() ? "Figma, «AETERNUM — HERALDRY STUDIO», " + p.figma_frame + " (" + p.design_file + ")" : p.from_project() ? "AETERNUM, " + p.design_file : p.commons_title;
        if (!p.article.empty()) where += " (infobox di \"" + p.article + "\")";
        if (p.found_via == "flags_repository") where += " (trovato tramite il Flags Repository: " + p.flags_repository_id + ")";
        section.rows.push_back(CardRow{"Fonte", where, p.repository.empty() ? "Wikimedia Commons" : p.repository, false});
        const bool no_author = p.author.empty() && p.credit.empty();
        section.rows.push_back(CardRow{"Autore", no_author ? kNotDocumented : (p.author.empty() ? p.credit : p.author), "", no_author});
        std::string terms = "attribuzioni: assets/heraldry/ATTRIBUTION.md";
        if (p.share_alike) terms = "condividi allo stesso modo; " + terms;
        if (!p.restrictions.empty()) terms = "restrizioni: " + p.restrictions + "; " + terms;
        section.rows.push_back(CardRow{"Licenza", p.license, terms, false});
        for (const heraldry::Symbol& s : record->symbols) {
            if (&s == primary) continue;
            section.rows.push_back(CardRow{"Altro simbolo", caption_of(s), std::string(heraldry::label_it(s.historical)) + " · " + s.period, false});
        }
    }
    if (record && !record->external.wikidata.empty())
        section.rows.push_back(CardRow{"Identificativi", "Wikidata " + record->external.wikidata,
                                       record->external.flags_repository.empty() ? "nessuna voce nel Flags Repository"
                                                                                 : std::to_string(record->external.flags_repository.size()) +
                                                                                       " voci nel Flags Repository",
                                       false});
    return section;
}

// --- ED-3.4 -------------------------------------------------------------------------------------------------------------
std::string date_of(int day, bool initial) { return initial && day == 0 ? std::string("in uso all'inizio della partita") : sim::format_it(sim::from_serial(day)); }

std::string tradition_label(const std::string& t) {
    if (t == "shield") return "scudo araldico (Europa latina e Mediterraneo cristiano)";
    if (t == "banner") return "vessillo";
    if (t == "seal") return "sigillo d'ufficio, un solo inchiostro";
    return "insegna rotonda (forma neutra)";
}
std::string ornament_label(const std::string& o) {
    if (o == "crown") return "corona (monarchia)";
    if (o == "wreath") return "corona civica (repubblica)";
    if (o == "swords") return "spade incrociate (governo militare)";
    return "nessuno";
}
std::string hex(std::array<std::uint8_t, 3> c) {
    char buf[8];
    std::snprintf(buf, sizeof buf, "#%02X%02X%02X", c[0], c[1], c[2]);
    return buf;
}
std::string house_name(const sim::GameState& s, const std::string& d) {
    const auto it = s.dynasties.find(d);
    // ED-3.9: never the technical id ("dyn_AUT") in what the player reads; the dates of the tenure tell houses apart.
    if (it == s.dynasties.end()) return "casa non registrata";
    return it->second.name.empty() ? "casa senza nome nei dati" : it->second.name;
}
// The registry's image of a symbol of `role` of the entity (the primary for the state).
const heraldry::Symbol* registry_symbol(const heraldry::Registry* registry, const std::string& entity, heraldry::Role role, heraldry::Kind kind, bool any_kind) {
    const heraldry::Record* r = registry ? registry->find(entity) : nullptr;
    if (!r) return nullptr;
    if (role == heraldry::Role::State && any_kind) return heraldry::primary_symbol(*r);
    for (const heraldry::Symbol& sym : r->symbols)
        if (sym.role == role && (any_kind || sym.kind == kind)) return &sym;
    return nullptr;
}
float aspect_of_symbol(const heraldry::Symbol& sym) { return sym.height > 0 ? static_cast<float>(sym.width) / static_cast<float>(sym.height) : 1.0f; }

// The principal image of a version: its key and proportions ("" for a provisional version).
CardImage version_image(const heraldry::Registry* registry, const heraldry::Catalog* catalog, const sim::HeraldicVersion& v) {
    CardImage im;
    if (!v.composition.empty()) {
        im.key = composition_key(v.composition, heraldry::Variant::Principal);
        if (catalog)
            if (const auto c = heraldry::Composition::from_key(v.composition)) im.aspect = heraldry::aspect_of(*catalog, *c);
    } else if (!v.asset.empty()) {
        if (const heraldry::Symbol* sym = registry_symbol(registry, v.asset, heraldry::Role::State, heraldry::Kind::CoatOfArms, true)) {
            im.key = sym->file;
            im.aspect = aspect_of_symbol(*sym);
        }
    }
    return im;
}

std::vector<CardSection> heraldic_sections(const heraldry::Registry* registry, const sim::GameState& s, const heraldry::Catalog* catalog, const std::string& tag,
                                           const sim::HeraldicVersion& v, const sim::StatehoodRules* statehood) {
    std::vector<CardSection> out;
    const sim::HeraldicIdentity* hid = sim::heraldic_identity(s, tag);
    const world::Nation* nation = s.campaign.nation(tag);
    const auto comp = sim::composition_of(v);
    // 1. The identity and the current version, with the arms and the flag.
    CardSection id{"Identità araldica", {}};
    CardImage arms = version_image(registry, catalog, v);
    if (!arms.key.empty()) {
        arms.caption = v.composition.empty() ? "Stemma" : "Emblema";
        arms.note = sim::version_code(v.id);
        id.images.push_back(arms);
    }
    std::string flag_text;
    bool flag_missing = false;
    if (v.flag == "composition" && comp) {
        id.images.push_back(CardImage{flag_key(v.composition), "Bandiera", "derivata, distinta dallo stemma", 1.5f});
        flag_text = catalog ? heraldry::describe_flag(*catalog, *comp) : "derivata dallo stemma";
    } else if (v.flag == "registry") {
        if (const heraldry::Symbol* f = registry_symbol(registry, v.asset, heraldry::Role::State, heraldry::Kind::Flag, false)) {
            id.images.push_back(CardImage{f->file, "Bandiera", std::string(heraldry::label_it(f->insignia)), aspect_of_symbol(*f)});
            flag_text = std::string(heraldry::label_it(f->insignia)) + " documentata nel registro";
        }
    } else {
        flag_missing = true;
        flag_text = v.provenance == "provisional" ? "nessuna: l'insegna è provvisoria" : "nessuna bandiera documentata per questo Stato (non viene inventata)";
    }
    if (hid) {
        std::string carried;
        for (const std::string& t : hid->states) carried += (carried.empty() ? "" : ", ") + t;
        id.rows.push_back({"Identificativo", "identità araldica n. " + std::to_string(hid->id), "separato dalla sigla tecnica dello Stato; portato da: " + carried, false});
        id.rows.push_back({"Tradizione", tradition_label(hid->tradition), "", false});
    }
    id.rows.push_back({"Versione attuale", sim::version_code(v.id) + " · " + sim::change_label(v.change), v.cause, false});
    id.rows.push_back({"Provenienza", sim::provenance_label(v.provenance), v.derived_from.empty() ? std::string() : "deriva da " + v.derived_from, false});
    id.rows.push_back({"Adottata", date_of(v.adopted, v.initial), v.closed ? "cessata il " + sim::format_it(sim::from_serial(v.ended)) + ": " + v.end_cause : std::string(), false});
    const sim::RegimeInfo* regime = statehood && !v.regime.empty() ? statehood->regime(v.regime) : nullptr;
    id.rows.push_back({"Regime", v.regime.empty() ? std::string(kNotDocumented) : (regime ? regime->label : v.regime), "ornamento cerimoniale: " + ornament_label(v.ornament), v.regime.empty()});
    id.rows.push_back({"Casata", v.dynasty.empty() ? std::string("nessuna casa regnante") : house_name(s, v.dynasty), "", false});
    id.rows.push_back({"Bandiera", flag_text, "la bandiera e lo stemma sono rappresentazioni diverse", flag_missing});
    if (nation) {
        std::string colours = "colore politico " + hex(nation->color);
        if (const auto si = s.identities.find(tag); si != s.identities.end() && si->second.colors != std::array<std::uint8_t, 3>{0, 0, 0}) colours += ", secondo colore " + hex(si->second.colors);
        std::string tinctures;
        if (comp && catalog)
            for (const std::string& t : {comp->field[0], comp->partition == "plain" ? std::string() : comp->field[1], comp->charge_tincture})
                if (const heraldry::Tincture* x = t.empty() ? nullptr : catalog->tincture(t))
                    if (tinctures.find(x->name) == std::string::npos) tinctures += (tinctures.empty() ? "" : ", ") + x->name;
        id.rows.push_back({"Colori", colours, tinctures.empty() ? std::string() : "smalti dell'emblema: " + tinctures, false});
    }
    out.push_back(std::move(id));

    // 2. What the symbol is: the registry's record, an original composition, or a provisional mark.
    if (!v.asset.empty()) {
        CardSection reg = registry_section(registry, v.asset);
        reg.title = v.provenance == "restored" ? "Simbolo ripristinato" : "Simbolo";
        out.push_back(std::move(reg));
    } else if (comp) {
        CardSection c{"Composizione", {}};
        c.rows.push_back({"Simbolo", "Emblema originale AETERNUM", "non è un simbolo storico: composto dal catalogo del gioco", false});
        c.rows.push_back({"Blasone", catalog ? heraldry::describe(*catalog, *comp) : comp->key(), "", false});
        c.rows.push_back({"Metodo", "composizione deterministica", "stessi dati e stesso seme della campagna danno la stessa identità; controllo di somiglianza con le identità attive", false});
        c.rows.push_back({"Catalogo", "data/heraldry/catalog.json", "elementi geometrici scritti per AETERNUM; nessuna immagine altrui, nessun modello generativo", false});
        c.rows.push_back({"Licenza", catalog && !catalog->license.empty() ? catalog->license : std::string(kNotDocumented), "", false});
        out.push_back(std::move(c));
    } else {
        CardSection p{"Insegna provvisoria", {}};
        p.rows.push_back({"Simbolo", "insegna provvisoria", "il colore dello Stato in un riquadro tratteggiato: non è un simbolo storico né un emblema definitivo", true});
        out.push_back(std::move(p));
    }

    // 3. Variants (derived by the code, never stored as files).
    CardSection var{"Varianti", {}};
    if (comp) {
        for (const heraldry::Variant x : {heraldry::Variant::Principal, heraldry::Variant::Reduced, heraldry::Variant::Monochrome, heraldry::Variant::Ceremonial,
                                          heraldry::Variant::Military, heraldry::Variant::Diplomatic}) {
            const std::string orn = (x == heraldry::Variant::Ceremonial || x == heraldry::Variant::Military) ? v.ornament : std::string();
            float a = catalog ? heraldry::aspect_of(*catalog, *comp) : 1.0f;
            if (x == heraldry::Variant::Military || x == heraldry::Variant::Diplomatic) a = 1.0f;
            if (x == heraldry::Variant::Ceremonial && !orn.empty()) a *= 0.78f;
            var.images.push_back(CardImage{composition_key(v.composition, x, orn), capitalised(heraldry::label_it(x)), "", a});
        }
        var.rows.push_back({"Varianti", "sei, derivate dalla composizione", "non sono file separati: il gioco le disegna quando servono", false});
    } else if (!arms.key.empty()) {
        var.images.push_back(CardImage{arms.key, "Principale", "", arms.aspect});
        var.images.push_back(CardImage{asset_variant_key(arms.key, heraldry::Variant::Monochrome), "Monocromatica", "", arms.aspect});
        if (!v.ornament.empty()) var.images.push_back(CardImage{asset_variant_key(arms.key, heraldry::Variant::Ceremonial, v.ornament), "Cerimoniale", "", arms.aspect * 0.78f});
        var.rows.push_back({"Varianti", "principale, monocromatica" + std::string(v.ornament.empty() ? "" : ", cerimoniale"),
                            "da un'immagine storica non si derivano in modo sicuro le varianti ridotta, militare e diplomatica: l'immagine non viene modificata", false});
    } else {
        var.rows.push_back({"Varianti", "nessuna", "un'insegna provvisoria non ha varianti", true});
    }
    out.push_back(std::move(var));

    // 4. The chronology of versions, oldest first.
    CardSection chron{"Cronologia araldica", {}};
    for (const sim::HeraldicVersion* x : sim::heraldic_history(s, tag)) {
        CardImage im = version_image(registry, catalog, *x);
        if (!im.key.empty()) {
            im.caption = sim::version_code(x->id);
            im.note = x->initial && x->adopted == 0 ? s.campaign.start_date.substr(0, 4) : std::to_string(sim::from_serial(x->adopted).year);
            chron.images.push_back(im);
        }
        std::string note = x->cause;
        if (x->state != tag) note = "portata da " + x->state + ": " + note;
        if (x->closed) note += " · cessata il " + sim::format_it(sim::from_serial(x->ended)) + (x->end_cause.empty() ? "" : " (" + x->end_cause + ")");
        if (x->restored_from != 0) note += " · ripresa da " + sim::version_code(x->restored_from);
        chron.rows.push_back({sim::version_code(x->id) + " · " + date_of(x->adopted, x->initial), sim::change_label(x->change) + " — " + sim::provenance_label(x->provenance), note, false});
    }
    out.push_back(std::move(chron));

    // 5. The houses that reigned, with their arms.
    const auto tenures = sim::dynastic_history(s, tag);
    if (!tenures.empty()) {
        CardSection houses{"Casate e loro armi", {}};
        std::set<std::string> shown;
        for (const sim::DynasticTenure* t : tenures) {
            const auto a = s.heraldry.houses.find(t->dynasty);
            std::string arms_text = "armi non documentate", note;
            if (a != s.heraldry.houses.end()) {
                if (!a->second.composition.empty()) {
                    arms_text = "armi originali AETERNUM";
                    if (shown.insert(t->dynasty).second)
                        houses.images.push_back(CardImage{composition_key(a->second.composition, heraldry::Variant::Principal), house_name(s, t->dynasty), "originale", 5.0f / 6.0f});
                } else if (!a->second.asset.empty()) {
                    arms_text = "armi del registro (" + sim::provenance_label(a->second.provenance) + ")";
                    if (const heraldry::Symbol* sym = registry_symbol(registry, a->second.asset, heraldry::Role::Dynastic, heraldry::Kind::CoatOfArms, true); sym && shown.insert(t->dynasty).second)
                        houses.images.push_back(CardImage{sym->file, house_name(s, t->dynasty), "registro", aspect_of_symbol(*sym)});
                }
                if (a->second.extinct != 0) note = "estinta il " + sim::format_it(sim::from_serial(a->second.extinct)) + "; le armi restano nell'archivio";
                if (a->second.restored) note += (note.empty() ? "" : " · ") + std::string("tornata al trono");
            }
            const std::string when = t->initial ? "sul trono nel " + s.campaign.start_date.substr(0, 4) : "dal " + sim::format_it(sim::from_serial(t->from));
            const std::string until = t->closed ? " al " + sim::format_it(sim::from_serial(t->to)) : "";
            houses.rows.push_back({house_name(s, t->dynasty), when + until + (t->contested ? " · contestata" : ""), arms_text + (note.empty() ? "" : " · " + note), false});
        }
        out.push_back(std::move(houses));
    }
    // 6. Symbols of the movements that rose in the state.
    CardSection mov{"Simboli dei movimenti", {}};
    for (const auto& [mid, m] : s.heraldry.movements) {
        const auto rm = s.movements.find(mid);
        if (rm == s.movements.end() || rm->second.state != tag) continue;
        mov.images.push_back(CardImage{composition_key(m.composition, heraldry::Variant::Principal), rm->second.name.empty() ? "movimento " + std::to_string(mid) : rm->second.name, m.orientation,
                                       catalog ? [&] { const auto c = heraldry::Composition::from_key(m.composition); return c ? heraldry::aspect_of(*catalog, *c) : 1.0f; }() : 1.0f});
        mov.rows.push_back({rm->second.name.empty() ? "movimento " + std::to_string(mid) : rm->second.name, "simbolo adottato il " + sim::format_it(sim::from_serial(m.adopted)),
                            "orientamento " + m.orientation + "; non è un simbolo nazionale", false});
    }
    if (!mov.rows.empty()) out.push_back(std::move(mov));
    return out;
}

}  // namespace

void add_symbol_section(StateCard& card, const heraldry::Registry* registry, const sim::GameState* state, const heraldry::Catalog* catalog,
                        const sim::StatehoodRules* statehood) {
    if (!card.is_state) return;
    // A tab of its own: provenance and licence stay readable on a small window,
    // however long the history of the state is.
    const sim::HeraldicVersion* v = state ? sim::current_heraldry(*state, card.tag) : nullptr;
    if (!v) {
        card.tabs.push_back(CardTab{"Simbolo", {registry_section(registry, card.entity)}, {}});
        return;
    }
    card.tabs.push_back(CardTab{"Simbolo", heraldic_sections(registry, *state, catalog, card.tag, *v, statehood), {}});
}

ProvisionalMark provisional_mark(std::array<std::uint8_t, 3> colour, int width, int height) {
    ProvisionalMark m;
    m.width = std::max(8, width);
    m.height = std::max(8, height);
    m.rgba.resize(static_cast<std::size_t>(m.width) * static_cast<std::size_t>(m.height) * 4);
    const int border = std::max(2, m.height / 10), dash = std::max(3, m.height / 8);
    for (int y = 0; y < m.height; ++y)
        for (int x = 0; x < m.width; ++x) {
            std::array<std::uint8_t, 3> c = colour;
            const bool edge = x < border || y < border || x >= m.width - border || y >= m.height - border;
            if (edge) {
                // The distance along the edge (top and bottom by x, the sides by y): dashes of the two inks.
                const int along = (y < border || y >= m.height - border) ? x : y;
                c = (along / dash) % 2 == 0 ? kProvisionalLight : kProvisionalDark;
            }
            const std::size_t i = (static_cast<std::size_t>(y) * static_cast<std::size_t>(m.width) + static_cast<std::size_t>(x)) * 4;
            m.rgba[i] = c[0];
            m.rgba[i + 1] = c[1];
            m.rgba[i + 2] = c[2];
            m.rgba[i + 3] = 255;
        }
    return m;
}


std::string composition_key(const std::string& composition, heraldry::Variant variant, const std::string& ornament) {
    return "heraldry:comp:" + std::string(heraldry::to_string(variant)) + ":" + ornament + ":" + composition;
}
std::string flag_key(const std::string& composition) { return "heraldry:flag:" + composition; }
std::string asset_variant_key(const std::string& file, heraldry::Variant variant, const std::string& ornament) {
    return "heraldry:asset:" + std::string(heraldry::to_string(variant)) + ":" + ornament + ":" + file;
}
bool is_heraldic_key(const std::string& key) { return key.rfind("heraldry:", 0) == 0; }

std::optional<heraldry::Raster> render_heraldic_key(const heraldry::Catalog& catalog, const std::filesystem::path& root, const std::string& key, std::string& error) {
    // heraldry:<kind>:... with ':' only as a separator of the first fields (composition keys and paths have none).
    std::vector<std::string> parts;
    std::size_t from = 0;
    const int fields = key.rfind("heraldry:flag:", 0) == 0 ? 2 : 4;
    for (int i = 0; i < fields; ++i) {
        const std::size_t at = key.find(':', from);
        if (at == std::string::npos) break;
        parts.push_back(key.substr(from, at - from));
        from = at + 1;
    }
    parts.push_back(key.substr(from));
    if (parts.size() < 3 || parts[0] != "heraldry") {
        error = "chiave araldica non valida: " + key;
        return std::nullopt;
    }
    if (parts[1] == "flag") {
        const auto c = heraldry::Composition::from_key(parts[2]);
        if (!c) {
            error = "composizione illeggibile: " + parts[2];
            return std::nullopt;
        }
        return heraldry::render_flag(catalog, *c, kCompositionHeight * 2 / 3);
    }
    if (parts.size() != 5) {
        error = "chiave araldica non valida: " + key;
        return std::nullopt;
    }
    const auto variant = heraldry::variant_from(parts[2]);
    if (!variant) {
        error = "variante sconosciuta: " + parts[2];
        return std::nullopt;
    }
    if (parts[1] == "comp") {
        const auto c = heraldry::Composition::from_key(parts[4]);
        if (!c || !heraldry::validate(catalog, *c, {c->partition, c->ordinary, c->charge}).ok) {
            error = "composizione non valida per il catalogo: " + parts[4];
            return std::nullopt;
        }
        return heraldry::render(catalog, *c, *variant, kCompositionHeight, parts[3]);
    }
    if (parts[1] == "asset") {
        std::string decode_error;
        const auto image = heraldry::decode_image(root / parts[4], decode_error);
        if (!image) {
            error = decode_error.empty() ? "immagine mancante: " + parts[4] : decode_error;
            return std::nullopt;
        }
        heraldry::Raster r{image->width, image->height, image->rgba};
        if (*variant == heraldry::Variant::Monochrome) return heraldry::monochrome(r);
        if (*variant == heraldry::Variant::Ceremonial) return heraldry::with_ornament(r, parts[3]);
        return r;
    }
    error = "chiave araldica non valida: " + key;
    return std::nullopt;
}

CardSymbol state_symbol(const heraldry::Registry* registry, const sim::GameState* state, const std::string& tag, const std::string& entity) {
    const sim::HeraldicVersion* v = state ? sim::current_heraldry(*state, tag) : nullptr;
    if (!v) return card_symbol(registry, entity);
    if (!v->asset.empty()) {
        CardSymbol out = card_symbol(registry, v->asset);
        if (v->provenance == "restored") out.caption += " (ripristinato)";
        if (v->closed) out.status += " · Stato cessato";
        return out;
    }
    CardSymbol out;
    if (v->composition.empty()) {
        out.caption = "Insegna provvisoria";
        out.status = "provvisoria — non è un simbolo storico né l'emblema definitivo";
        return out;
    }
    out.present = true;
    out.file = composition_key(v->composition, heraldry::Variant::Principal);
    out.height = kCompositionHeight;
    out.width = kCompositionHeight * 5 / 6;
    if (const auto c = heraldry::Composition::from_key(v->composition); c && c->tradition != "shield") out.width = c->tradition == "banner" ? kCompositionHeight * 2 / 3 : kCompositionHeight;
    out.caption = v->provenance == "derived" ? "Emblema derivato (originale AETERNUM)" : "Emblema originale AETERNUM";
    out.status = "non storico · composto dal catalogo del gioco · " + sim::version_code(v->id);
    out.historical = heraldry::HistoricalStatus::Unverified;
    return out;
}

float map_emblem_height(float label_size, bool selected) {
    const float from = selected ? kStateLabelMin : kEmblemMinLabel;
    if (label_size < from) return 0.0f;
    return std::clamp(label_size * 1.45f, kEmblemMinHeight, kEmblemMaxHeight);
}

}  // namespace aeternum::game

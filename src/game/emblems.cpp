#include "game/emblems.hpp"

#include <algorithm>

#include "game/state_labels.hpp"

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
                                                      : "non storico · in attesa di revisione";
    const std::string historical(heraldry::label_it(s.historical));
    if (s.status == heraldry::Status::Verified) return historical + ", verificato da " + s.reviewed_by + ", certezza " + certainty_it(s.certainty);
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

void add_symbol_section(StateCard& card, const heraldry::Registry* registry) {
    if (!card.is_state) return;
    // A tab of its own: provenance and licence stay readable on a small window,
    // however long the history of the state is.
    CardSection section{"Simbolo", {}};
    const heraldry::Record* record = registry ? registry->find(card.entity) : nullptr;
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
    card.tabs.push_back(CardTab{"Simbolo", {std::move(section)}, {}});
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

float map_emblem_height(float label_size, bool selected) {
    const float from = selected ? kStateLabelMin : kEmblemMinLabel;
    if (label_size < from) return 0.0f;
    return std::clamp(label_size * 1.45f, kEmblemMinHeight, kEmblemMaxHeight);
}

}  // namespace aeternum::game

#include "game/state_card.hpp"

#include <algorithm>

#include "game/politics.hpp"
#include "game/ruler_identity.hpp"
#include "sim/date.hpp"
#include "sim/territory.hpp"

namespace aeternum::game {

namespace {

std::string join(const std::vector<std::string>& items, const char* separator = ", ") {
    std::string out;
    for (std::size_t i = 0; i < items.size(); ++i) out += (i > 0 ? separator : "") + items[i];
    return out;
}

std::string period(const std::string& from, const std::string& to) {
    if (from.empty() && to.empty()) return {};
    return (from.empty() ? std::string("?") : from) + " – " + (to.empty() ? std::string("?") : to);
}

std::string certainty(const std::string& status, const std::string& confidence) {
    std::string out = "confidenza " + std::string(confidence_label(confidence));
    if (!status.empty()) out += ", " + std::string(status_label(status));
    return out;
}

std::string nation_name(const world::Campaign& c, const std::string& tag) {
    const world::Nation* n = c.nation(tag);
    return n == nullptr ? tag : n->name;
}

CardRow row(std::string label, std::string value, std::string note = {}) {
    CardRow r{std::move(label), std::move(value), std::move(note), false};
    if (r.value.empty()) {
        r.value = kNotDocumented;
        r.missing = true;
    }
    return r;
}

}  // namespace

const CardRow* find_row(const StateCard& card, std::string_view label) {
    for (const CardRow& r : card.head.rows) if (r.label == label) return &r;
    for (const CardRow& r : card.facts) if (r.label == label) return &r;
    for (const CardRow& r : card.fact_notes) if (r.label == label) return &r;
    for (const CardTab& t : card.tabs)
        for (const CardSection& s : t.sections)
            for (const CardRow& r : s.rows)
                if (r.label == label) return &r;
    return nullptr;
}

bool is_hereditary_kind(std::string_view t) {
    static constexpr std::string_view kHereditary[] = {
        "kingdom", "empire", "duchy", "grand_duchy", "grand_principality", "principality", "county", "marquisate",
        "march", "landgraviate", "electorate", "lordship", "military_lordship", "despotate", "sultanate", "emirate",
        "khanate", "beylik", "shogunate",
    };
    return std::find(std::begin(kHereditary), std::end(kHereditary), t) != std::end(kHereditary);
}

StateSelection select_state(const world::Campaign* campaign, const world::WorldMap& map, const PickResult& pick) {
    StateSelection s;
    if (pick.kind != PickKind::Province || !pick.province || *pick.province >= map.provinces.size()) return s;
    s.province = pick.province;
    s.open = true;
    if (campaign != nullptr) refresh_selection(s, *campaign, map);
    return s;
}

bool refresh_selection(StateSelection& s, const world::Campaign& campaign, const world::WorldMap& map) {
    if (!s.province || *s.province >= map.provinces.size()) return false;
    std::string owner;
    if (const world::ProvinceState* st = campaign.state(map.provinces[*s.province].id);
        st != nullptr && campaign.nation(st->owner) != nullptr) {
        owner = st->owner;
    }
    if (owner == s.owner) return false;
    s.owner = owner;
    s.tab = 0;  // another state: start from its overview
    return true;
}

StateCard build_state_card(const world::Campaign& c, const world::WorldMap& map, const PoliticalMap* political,
                           const StateSelection& selection) {
    StateCard card;
    if (!selection.province || *selection.province >= map.provinces.size()) return card;
    const world::ProvinceRecord& province = map.provinces[*selection.province];
    const world::Nation* n = c.nation(selection.owner);

    if (n == nullptr) {
        // A province without a state: what is known about the province itself.
        const world::ProvinceState* st = c.state(province.id);
        card.title = province.name;
        card.subtitle = "Nessuno Stato titolare alla data della campagna";
        CardTab tab{"Provincia", {}, {}};
        CardSection who{"Attribuzione", {}};
        who.rows.push_back(row("Stato", std::string(attribution_label(st != nullptr ? st->attribution : ""))));
        if (st != nullptr) {
            who.rows.push_back(row("Confidenza", std::string(confidence_label(st->confidence))));
            if (!st->peoples.empty()) who.rows.push_back(row("Popoli", join(st->peoples)));
            if (!st->claims.empty()) {
                std::vector<std::string> names;
                for (const std::string& t : st->claims) names.push_back(nation_name(c, t));
                who.rows.push_back(row("Pretese", join(names)));
            }
            if (!st->controller.empty()) who.rows.push_back(row("Controllo effettivo", nation_name(c, st->controller)));
        }
        tab.sections.push_back(std::move(who));
        if (st != nullptr && (!st->notes.empty() || !st->sources.empty())) {
            CardSection about{"Note e fonti", {}};
            if (!st->notes.empty()) about.rows.push_back(row("Nota", st->notes));
            for (const std::string& s : st->sources) about.rows.push_back(row("Fonte", s));
            tab.sections.push_back(std::move(about));
        }
        card.tabs.push_back(std::move(tab));
        return card;
    }

    card.is_state = true;
    card.tag = n->tag;
    card.entity = n->entity_id;
    card.title = n->name;
    card.subtitle = n->entity_type.empty() ? std::string() : entity_type_label(n->entity_type);
    card.government = n->government;
    card.color = n->color;
    const bool hereditary = is_hereditary_kind(n->entity_type);
    const world::RulerInfo& h = n->head;

    // --- head of state: a sovereign only for monarchy-like polities
    card.head.title = hereditary ? "Sovrano" : "Capo politico";
    if (h.empty()) {
        // What governs a state without a ruler (docs/rulers.md); a reign closed by the
        // simulation says so; otherwise the start data has no ruler.
        if (!n->government_kind.empty()) {
            const std::string kind = n->government_kind == "collective" ? "governo collegiale"
                                     : n->government_kind == "vacant"   ? "carica vacante"
                                     : n->government_kind == "disputed" ? "capo conteso"
                                                                        : "governante non identificato";
            card.head.title = "Governo";
            card.head.rows.push_back(row("Nome", n->government_kind == "unidentified" ? "" : kind, n->government_note));
            if (!n->government_office.empty()) card.head.rows.push_back(row("Titolo", n->government_office));
        } else {
            const std::string why = !h.notes.empty() ? h.notes
                                    : hereditary     ? "il sovrano del " + c.start_date.substr(0, 4) + " non è identificato con certezza nei dati"
                                                     : "carica o struttura di governo: vedi la forma di governo";
            card.head.rows.push_back(row("Nome", "", why));
        }
    } else {
        const bool doubtful = h.confidence == "low" || h.status == "disputed";
        card.head.rows.push_back(row("Nome", h.full_name.empty() ? h.name : h.full_name, doubtful ? kUncertainData : ""));
        if (!h.title.empty()) card.head.rows.push_back(row("Titolo", h.title));
        if (const std::string p = period(h.reign_start, h.reign_end); !p.empty()) card.head.rows.push_back(row("In carica", p));
        // Age on the scenario's date, religion and culture: only what is documented.
        const auto start = sim::parse_date(c.start_date);
        if (const auto age = start ? documented_age(h.birth, h.birth_calendar, *start) : std::nullopt) card.head.rows.push_back(row("Età", std::to_string(*age) + " anni"));
        else card.head.rows.push_back(row("Età", "", h.birth.empty() ? "data di nascita non documentata" : "nascita documentata solo come " + h.birth));
        card.head.rows.push_back(row("Religione", h.religion, h.religion.empty() ? "non documentata" : ""));
        card.head.rows.push_back(row("Cultura", h.culture, h.culture.empty() ? "non documentata" : ""));
        card.head.rows.push_back(row("Certezza", certainty(h.status, h.confidence), h.notes));
    }
    if (hereditary) {
        if (h.heir_name.empty()) {
            card.head.rows.push_back(row("Erede", ""));
        } else {
            std::string note = h.heir_title;
            if (!h.heir_relation.empty()) note += (note.empty() ? "" : ", ") + h.heir_relation;
            card.head.rows.push_back(row("Erede", h.heir_name, note));
        }
    }

    // --- key facts: capital, provinces, territory
    if (n->capital.empty()) {
        card.facts.push_back(row("Capitale", ""));
    } else {
        const world::ProvinceRecord* p = map.province(n->capital);
        // ED-3.5: a capital moved in play (capital_note set) has no documented name of its own: the map's.
        const bool moved = p != nullptr && ((!n->capital_note.empty() && n->capital_note.rfind("capitale trasferita", 0) == 0) || n->status == "game");
        card.facts.push_back(row("Capitale", moved ? p->name : n->capital_name.empty() ? n->capital : n->capital_name,
                                 p != nullptr ? "nella provincia " + p->name : ""));
    }
    std::size_t provinces = 0, uncertain = 0;
    for (const auto& [id, st] : c.provinces) {
        if (st.owner != n->tag) continue;
        ++provinces;
        uncertain += st.attribution == "uncertain" ? 1u : 0u;
    }
    card.facts.push_back(row("Province", std::to_string(provinces), uncertain > 0 ? std::to_string(uncertain) + " incerte" : ""));
    if (political != nullptr && provinces > 0) {
        const auto parts = political->parts_of(n->tag);
        if (parts.size() > 1) {
            card.facts.push_back(row("Territorio discontinuo", std::to_string(parts.size()) + " parti non contigue",
                                     "la maggiore: " + std::to_string(parts.front().size()) + " province"));
        } else {
            card.facts.push_back(row("Territorio", "contiguo"));
        }
    }
    if (!n->capital_note.empty()) card.fact_notes.push_back(row("Sede del potere", n->capital_note));
    if (!n->region.empty()) card.fact_notes.push_back(row("Regione del censimento", n->region));

    // --- secondary tabs, each only when it has something to show
    CardTab government{"Governo", {}, {}};
    CardSection rule{"Governo", {}};
    rule.rows.push_back(row("Forma di governo", n->government));
    if (!n->overlord.empty()) rule.rows.push_back(row("Stato superiore", nation_name(c, n->overlord)));
    government.sections.push_back(std::move(rule));
    card.tabs.push_back(std::move(government));
    CardSection people{"Società", {}};
    if (!n->religions.empty()) people.rows.push_back(row("Religione", join(n->religions), "della corte o del gruppo dirigente"));
    if (!n->cultures.empty()) people.rows.push_back(row("Cultura", join(n->cultures)));
    if (!n->languages.empty()) people.rows.push_back(row("Lingue", join(n->languages), "dell'amministrazione o della corte"));
    if (!people.rows.empty()) card.tabs.push_back(CardTab{"Società", {std::move(people)}, {}});
    CardSection ties{"Rapporti politici", {}};
    for (const world::Relation& r : c.relations) {
        if (r.a != n->tag && r.b != n->tag) continue;
        const bool subject = r.a == n->tag;
        std::string note = r.since.empty() ? std::string() : "dal " + r.since;
        if (r.confidence == "low" || r.status == "disputed") note += std::string(note.empty() ? "" : ", ") + kUncertainData;
        // Phase 2.14: a row label begins with a capital, as every other label of the panel ("In guerra con").
        std::string label(relation_label(r.type, subject));
        if (!label.empty() && label[0] >= 'a' && label[0] <= 'z') label[0] = static_cast<char>(label[0] - 'a' + 'A');
        ties.rows.push_back(row(std::move(label), nation_name(c, subject ? r.b : r.a), note));
    }
    if (!ties.rows.empty()) card.tabs.push_back(CardTab{"Diplomazia", {std::move(ties)}, {}});
    CardTab story{"Storia", {}, {}};
    CardSection about{"Storia", {}};
    if (!n->notes.empty()) about.rows.push_back(row("Descrizione", n->notes));
    if (const std::string p = period(n->start_date, n->end_date); !p.empty()) about.rows.push_back(row("Esistenza", p));
    if (!n->name_variants.empty()) about.rows.push_back(row("Altri nomi", join(n->name_variants)));
    about.rows.push_back(row("Verifica", certainty(n->status, n->confidence), "nessun dato è stato rivisto da una persona"));
    story.sections.push_back(std::move(about));
    CardSection refs{"Fonti", {}};
    for (const std::string& s : n->sources) refs.rows.push_back(row("Entità", s));
    for (const std::string& s : h.sources) refs.rows.push_back(row("Sovrano", s));
    for (const std::string& s : h.heir_sources) refs.rows.push_back(row("Fonte dell'erede", s));
    if (refs.rows.empty()) refs.rows.push_back(row("Fonte", ""));
    story.sections.push_back(std::move(refs));
    card.tabs.push_back(std::move(story));
    return card;
}

void add_territory_tab(StateCard& card, const sim::GameState& s, const world::WorldMap& map) {
    if (!card.is_state || card.tag.empty()) return;
    const world::Campaign& c = s.campaign;
    const world::Nation* n = c.nation(card.tag);
    if (n == nullptr) return;
    CardTab tab{"Territorio", {}, {}};
    const sim::TerritorySummary sum = sim::territory_summary(s, card.tag);
    CardSection rule{"Sovranità e controllo", {}};
    rule.rows.push_back(row("Province possedute", std::to_string(sum.owned)));
    CardRow held = row("Occupate da altri", std::to_string(sum.held_by_others), sum.held_by_others > 0 ? "restano sue: l'occupazione non cambia la sovranità" : "");
    rule.rows.push_back(held);
    rule.rows.push_back(row("Occupazioni sue", std::to_string(sum.holding_of_others), sum.holding_of_others > 0 ? "province di altri Stati che tiene" : ""));
    rule.rows.push_back(row("Rivendicazioni", std::to_string(sum.claimed), "province di altri che rivendica"));
    rule.rows.push_back(row("Contese da altri", std::to_string(sum.claimed_on_it), "sue province rivendicate da altri Stati"));
    if (const world::ProvinceState* cap = n->capital.empty() ? nullptr : c.state(n->capital)) {
        const bool occupied = !cap->controller.empty() && cap->controller != card.tag;
        const world::ProvinceRecord* rec = map.province(n->capital);
        const bool moved = rec != nullptr && ((!n->capital_note.empty() && n->capital_note.rfind("capitale trasferita", 0) == 0) || n->status == "game");  // as the facts
        rule.rows.push_back(row("Capitale", moved ? rec->name : n->capital_name.empty() ? n->capital : n->capital_name,
                                occupied ? "occupata da " + nation_name(c, cap->controller) + ": resta la capitale" : n->status == "game" ? "scelta alla nascita dello Stato" : moved ? "trasferita durante la partita" : ""));
    } else {
        rule.rows.push_back(row("Capitale", "nessuna", sum.owned == 0 ? "lo Stato non ha territorio" : ""));
    }
    tab.sections.push_back(std::move(rule));

    CardSection shape{"Continuità territoriale", {}};
    const sim::TerritoryShape sh = sim::territory_shape(s, map, card.tag);
    if (sh.parts.empty()) {
        shape.rows.push_back(row("Territorio", "nessuno", "uno Stato senza province (esilio o in attesa)"));
    } else {
        shape.rows.push_back(row("Territorio", sh.contiguous() ? "contiguo" : std::to_string(sh.parts.size()) + " parti separate",
                                 "sui confini terrestri reali; la contiguità non è una condizione per esistere"));
        if (sh.exclaves > 0) shape.rows.push_back(row("Exclavi", std::to_string(sh.exclaves), "parti staccate da quella della capitale"));
        if (sh.enclaves > 0) shape.rows.push_back(row("Enclavi", std::to_string(sh.enclaves), "parti senza costa circondate da un solo Stato"));
        std::size_t shown = 0;
        for (const sim::TerritoryPart& p : sh.parts) {
            if (shown++ >= 6) break;
            std::string what = std::to_string(p.provinces.size()) + (p.provinces.size() == 1 ? " provincia" : " province");
            std::string note = p.capital ? "con la capitale" : (p.enclave ? "enclave in " + nation_name(c, p.surrounded_by) : (p.coastal ? "costiera" : "interna"));
            shape.rows.push_back(row(shown == 1 ? "Parte principale" : "Parte " + std::to_string(shown), what + ": " + p.provinces.front() + (p.provinces.size() > 1 ? ", …" : ""), note));
        }
    }
    tab.sections.push_back(std::move(shape));

    CardSection recent{"Mutamenti territoriali recenti", {}};
    for (const sim::TerritorialEvent* e : sim::territorial_events_of_state(s, card.tag, 8)) {
        int gained = 0, lost = 0, taken = 0, freed = 0;
        for (const sim::TerritorialChange& ch : e->changes) {
            if (ch.owner_before != ch.owner_after) {
                gained += ch.owner_after == card.tag ? 1 : 0;
                lost += ch.owner_before == card.tag ? 1 : 0;
            } else if (ch.controller_before != ch.controller_after) {
                taken += ch.controller_after == card.tag || (ch.owner_after == card.tag && !ch.controller_after.empty()) ? 1 : 0;
                freed += ch.controller_after.empty() ? 1 : 0;
            }
        }
        std::string what;
        if (gained > 0) what = "+" + std::to_string(gained) + (gained == 1 ? " provincia" : " province");
        if (lost > 0) what += (what.empty() ? "" : ", ") + std::string("-") + std::to_string(lost) + (lost == 1 ? " provincia" : " province");
        if (what.empty() && taken > 0) what = std::to_string(taken) + (taken == 1 ? " provincia occupata" : " province occupate");
        if (what.empty() && freed > 0) what = std::to_string(freed) + (freed == 1 ? " provincia liberata" : " province liberate");
        if (what.empty() && !e->capital_after.empty()) what = "capitale a " + e->capital_after;
        if (what.empty()) what = std::to_string(e->changes.size()) + " province";
        const std::string other = e->state == card.tag ? e->recipient : e->state;
        CardRow r = row(sim::format_iso(sim::from_serial(e->day)), sim::territorial_kind_name(e->kind) + ": " + what,
                        sim::territorial_category_name(e->category) + (other.empty() ? std::string() : " · " + nation_name(c, other)));
        r.tip = e->treaty.empty() ? e->cause : e->treaty + (e->cause.empty() || e->cause == e->treaty ? std::string() : ": " + e->cause);
        recent.rows.push_back(std::move(r));
    }
    if (recent.rows.empty()) recent.rows.push_back(row("Mutamenti", "nessuno in questa partita"));
    tab.sections.push_back(std::move(recent));
    card.tabs.push_back(std::move(tab));
}

}  // namespace aeternum::game

namespace aeternum::game {

// --- phase 2.11: the model in parts ------------------------------------------------------

const char* card_part_name(CardPart part) {
    switch (part) {
        case CardPart::Base: return "base";
        case CardPart::Economy: return "economy";
        case CardPart::War: return "war";
        case CardPart::Trade: return "trade";
        case CardPart::Court: return "court";
        case CardPart::Politics: return "politics";
    }
    return "?";
}

bool same_card_identity(const CardModelKey& a, const CardModelKey& b) {
    return a.session == b.session && a.province == b.province && a.owner == b.owner && a.player == b.player && a.focus == b.focus && a.range == b.range;
}

std::vector<CardPart> card_parts_due(const CardParts& parts, int visible, std::uint64_t now, std::uint64_t max_age, std::uint64_t hidden_max_age, bool identity) {
    std::vector<CardPart> out;
    const auto older = [&](std::size_t i, std::uint64_t limit) { return !parts.built[i] || now < parts.built_at[i] || now - parts.built_at[i] >= limit; };
    const auto old = [&](std::size_t i) { return older(i, max_age); };
    if (identity) {
        for (std::size_t i = 0; i < kCardParts; ++i) out.push_back(static_cast<CardPart>(i));
        return out;
    }
    // The base and the part shown: as soon as the game changed, or when old.
    for (std::size_t i = 0; i < kCardParts; ++i) {
        const bool shown = i == 0 || static_cast<int>(i) == visible;
        if (shown && (parts.stale[i] || old(i))) out.push_back(static_cast<CardPart>(i));
    }
    if (out.size() > 1 || (out.size() == 1 && out.front() != CardPart::Base)) return out;  // a frame with a part built already
    // One hidden part, the one built longest ago among those whose age passed: spread over the frames.
    int pick = -1;
    for (std::size_t i = 1; i < kCardParts; ++i) {
        if (static_cast<int>(i) == visible || !older(i, hidden_max_age)) continue;
        if (pick < 0 || !parts.built[i] || (parts.built[static_cast<std::size_t>(pick)] && parts.built_at[i] < parts.built_at[static_cast<std::size_t>(pick)])) pick = static_cast<int>(i);
    }
    if (pick >= 0) out.push_back(static_cast<CardPart>(pick));
    return out;
}

int card_part_of(const CardParts& parts, const std::string& title) {
    if (title == "Panoramica") return 0;
    for (const CardTab& t : parts.base.tabs)
        if (t.title == title) return 0;
    for (std::size_t i = 1; i < kCardParts; ++i)
        for (const CardTab& t : parts.tabs[i])
            if (t.title == title) return static_cast<int>(i);
    return -1;
}

}  // namespace aeternum::game

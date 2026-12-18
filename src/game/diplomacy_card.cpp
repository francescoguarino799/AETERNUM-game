#include "game/diplomacy_card.hpp"

#include <algorithm>
#include <map>

#include "sim/state_formation.hpp"
#include "sim/treaties.hpp"

namespace aeternum::game {

namespace {

std::string signed_points(int v) { return (v > 0 ? "+" : "") + std::to_string(v); }

std::string name_of(const sim::GameState& s, const std::string& tag) {
    const world::Nation* n = s.campaign.nation(tag);
    return n ? n->name : tag;
}

// "+30: stessa religione +15, confine comune -10..."
CardRow opinion_row(const std::string& label, const sim::Opinion& o) {
    std::string why;
    for (const sim::OpinionPart& p : o.parts) why += (why.empty() ? "" : ", ") + p.label + " " + signed_points(p.value);
    return {label, signed_points(o.total), why.empty() ? "nessun motivo registrato" : why, false};
}

std::string day_it(int serial) { return serial == 0 ? std::string("—") : sim::format_it(sim::from_serial(serial)); }

std::string join_names(const sim::GameState& s, const std::vector<std::string>& tags, std::size_t max = 6) {
    std::string out;
    for (std::size_t i = 0; i < tags.size() && i < max; ++i) out += (out.empty() ? "" : ", ") + name_of(s, tags[i]);
    if (tags.size() > max) out += " e altri " + std::to_string(tags.size() - max);
    return out;
}

// "Difesa reciproca; Nessuna guerra" — the clauses of a treaty, in one line.
std::string clauses_line(const sim::GameState& s, const sim::Treaty& t) {
    std::string out;
    for (const sim::TreatyClause& c : t.clauses) {
        std::string one = sim::clause_name(c.kind);
        if (!c.provinces.empty()) one += " " + c.provinces.front() + (c.provinces.size() > 1 ? " e altre" : "");
        if (!c.party.empty() && c.kind != "passage" && c.kind != "guarantee" && c.kind != "embargo") one += " (" + name_of(s, c.party) + ")";
        out += (out.empty() ? "" : "; ") + one;
    }
    return out.empty() ? std::string("nessuna clausola registrata") : out;
}

std::string provenance(const sim::Treaty& t) {
    if (t.source == "scenario") return "documentato dallo scenario";
    if (t.source == "migration") return "da un salvataggio precedente";
    return "stipulato nella partita";
}

// One treaty, for the tab "Trattati": the partner as seen from `tag`, dates, clauses, cause, provenance.
CardRow treaty_row(const sim::GameState& s, const sim::Treaty& t, const std::string& tag, bool in_force) {
    const std::string partner = t.a == tag ? t.b : t.a;
    std::string label = sim::treaty_type_name(t.type);
    if (t.type == "military_access") label += t.a == tag ? " concesso a" : " ottenuto da";
    else if (t.type == "guarantee") label += t.a == tag ? " data a" : " ricevuta da";
    else if (t.type == "embargo") label += t.a == tag ? " contro" : " subito da";
    std::string note = "dal " + day_it(t.since) + (t.until != 0 ? " al " + day_it(t.until) : std::string(", senza termine"));
    if (!in_force) note = sim::treaty_status_name(t.status) + " il " + day_it(t.ended) + (t.end_reason.empty() ? "" : ": " + t.end_reason) + "; " + note;
    note += ". Clausole: " + clauses_line(s, t);
    if (!t.cause.empty()) note += ". Causa: " + t.cause;
    if (t.source != "scenario") note += " (" + provenance(t) + ")";  // a scenario alliance says so in its cause
    return {label, name_of(s, partner), note, false};
}

std::string recognition_word(const std::string& kind) {
    if (kind == "recognized") return "riconosce";
    if (kind == "refused") return "non riconosce";
    if (kind == "revoked") return "revoca il riconoscimento di";
    if (kind == "requested") return "riceve la richiesta di riconoscere";
    return kind;
}

// The tab "Trattati" (ED-3.6): treaties in force, the archive, violations, the chronology of recognition.
void add_treaties_tab(StateCard& card, const sim::GameState& s) {
    CardTab tab{"Trattati", {}, {}};
    CardSection now{"In vigore", {}};
    for (const sim::Treaty* t : sim::treaties_of_state(s, card.tag, false)) now.rows.push_back(treaty_row(s, *t, card.tag, true));
    if (now.rows.empty()) now.rows.push_back({"Nessuno", "nessun trattato in vigore", "", false});
    tab.sections.push_back(std::move(now));
    CardSection past{"Archivio", {}};
    std::size_t n = 0;
    for (auto it = s.diplomacy.archive.rbegin(); it != s.diplomacy.archive.rend() && n < 12; ++it)
        if (it->a == card.tag || it->b == card.tag) {
            past.rows.push_back(treaty_row(s, *it, card.tag, false));
            ++n;
        }
    if (past.rows.empty()) past.rows.push_back({"Nessuno", "nessun trattato concluso nella partita", "", false});
    tab.sections.push_back(std::move(past));
    CardSection broken{"Violazioni", {}};
    for (const sim::TreatyViolation* v : sim::violations_of(s, card.tag, 8)) {
        std::string note = sim::treaty_type_name(v->treaty_type) + ", clausola " + sim::clause_name(v->clause) + ": " + v->event;
        for (const std::string& c : v->consequences) note += "; " + c;
        broken.rows.push_back({day_it(v->day), (v->by == card.tag ? "violato verso " + name_of(s, v->against) : "subita da " + name_of(s, v->by)), note, false});
    }
    if (broken.rows.empty()) broken.rows.push_back({"Nessuna", "nessun trattato violato", "", false});
    tab.sections.push_back(std::move(broken));
    CardSection chron{"Cronologia del riconoscimento", {}};
    for (const sim::RecognitionRecord* r : sim::recognition_records(s, card.tag, 10))
        chron.rows.push_back({day_it(r->day), name_of(s, r->by) + " " + recognition_word(r->kind) + " " + name_of(s, r->of), r->cause, false});
    if (chron.rows.empty()) chron.rows.push_back({"Nessun fatto", "riconoscimento mai messo in discussione", "", false});
    tab.sections.push_back(std::move(chron));
    card.tabs.push_back(std::move(tab));
}

}  // namespace

void add_diplomacy_tab(StateCard& card, const sim::GameState& s, const sim::DiplomacyRules& r, const sim::MovementGraph* graph, const std::string& player) {
    if (!card.is_state) return;
    auto it = std::find_if(card.tabs.begin(), card.tabs.end(), [](const CardTab& t) { return t.title == "Diplomazia"; });
    if (it == card.tabs.end()) {
        card.tabs.push_back(CardTab{"Diplomazia", {}, {}});
        it = std::prev(card.tabs.end());
    }
    CardTab& tab = *it;
    std::vector<CardSection> mine;
    const bool other = !player.empty() && player != card.tag && s.campaign.nation(player) != nullptr;
    if (other) {
        CardSection views{"Opinioni", {}};
        views.rows.push_back(opinion_row("Di noi", sim::opinion(s, r, graph, card.tag, player)));
        views.rows.push_back(opinion_row("Nostra", sim::opinion(s, r, graph, player, card.tag)));
        // ED-3.6: trust, directional, from the treaties kept and broken.
        views.rows.push_back({"Fiducia in noi", signed_points(sim::trust(s, card.tag, player)), "da trattati rispettati, rotti o violati; svanisce col tempo", false});
        views.rows.push_back({"Nostra fiducia", signed_points(sim::trust(s, player, card.tag)), "quanto crediamo alla sua parola", false});
        if (sim::rivals(s, r, graph, player, card.tag)) views.rows.push_back({"Rivale", "sì", "rivalità dello scenario o opinione molto ostile", false});
        mine.push_back(std::move(views));
    }
    // ED-3.6: recognition, directional.
    {
        CardSection rec{"Riconoscimento", {}};
        const sim::RecognitionView v = sim::recognition_view(s, card.tag);
        if (v.universal) rec.rows.push_back({"Riconosciuto", "da tutti gli Stati", "Stato dello scenario: nessuno ne contesta l'esistenza", false});
        else {
            rec.rows.push_back({"Riconosciuto da", v.by.empty() ? std::string("nessuno") : join_names(s, v.by), std::to_string(v.by.size()) + " Stati", false});
            if (!v.refused.empty()) rec.rows.push_back({"Non riconosciuto da", join_names(s, v.refused), std::to_string(v.refused.size()) + " Stati", false});
            if (!v.not_yet.empty()) rec.rows.push_back({"Non ancora deciso", std::to_string(v.not_yet.size()) + " Stati", "", false});
        }
        if (other) {
            rec.rows.push_back({"Ci riconosce", sim::recognizes(s, card.tag, player) ? "sì" : "no", "", false});
            rec.rows.push_back({"Lo riconosciamo", sim::recognizes(s, player, card.tag) ? "sì" : "no", "", false});
        }
        mine.push_back(std::move(rec));
    }
    CardSection ties{"Alleanze e tregue", {}};
    const auto allies = sim::allies_of(s, card.tag);
    std::string list;
    for (const std::string& a : allies) list += (list.empty() ? "" : ", ") + name_of(s, a);
    ties.rows.push_back({"Alleati", allies.empty() ? std::string(kNotDocumented) : list,
                         std::to_string(allies.size()) + " su " + std::to_string(r.alliance_max) + " possibili", allies.empty()});
    for (const sim::Truce& t : s.truces) {
        if (t.until <= s.today || (t.a != card.tag && t.b != card.tag)) continue;
        ties.rows.push_back({"Tregua", name_of(s, t.a == card.tag ? t.b : t.a), "fino al " + sim::format_it(sim::from_serial(t.until)) + ": nessuna guerra tra i due",
                             false});
    }
    if (allies.empty()) ties.rows.front().value = "nessuno";
    ties.rows.front().missing = false;
    for (const sim::Treaty& t : s.treaties) {
        if ((t.a != card.tag && t.b != card.tag) || (t.until != 0 && t.until <= s.today)) continue;
        const std::string partner = t.a == card.tag ? t.b : t.a;
        if (t.type == "non_aggression")
            ties.rows.push_back({"Patto di non aggressione", name_of(s, partner), "dal " + sim::format_it(sim::from_serial(t.since)) + " al " + sim::format_it(sim::from_serial(t.until)), false});
        else if (t.type == "royal_marriage")
            ties.rows.push_back({"Matrimonio dinastico", name_of(s, partner), "dal " + sim::format_it(sim::from_serial(t.since)) + ", finché non c'è guerra tra i due", false});
        else if (t.type == "military_access")  // ED-3.6
            ties.rows.push_back({t.a == card.tag ? "Accesso concesso a" : "Accesso ottenuto da", name_of(s, partner), "fino al " + day_it(t.until) + ": gli eserciti passano, la terra non cambia padrone", false});
        else if (t.type == "guarantee")
            ties.rows.push_back({t.a == card.tag ? "Garantisce" : "Garantito da", name_of(s, partner), "fino al " + day_it(t.until) + ": chi attacca il garantito ha in guerra anche il garante", false});
    }
    mine.push_back(std::move(ties));
    // Trade embargoes (docs/trade.md): those it promulgated and those against it, kept apart.
    CardSection embargoes{"Embarghi commerciali", {}};
    for (const std::string& t : sim::embargoes_by(s, card.tag)) {
        const sim::Treaty* e = sim::embargo_by(s, card.tag, t);
        embargoes.rows.push_back({card.tag == player ? "Nostro embargo contro" : "Imposto contro", name_of(s, t),
                                  "dal " + sim::format_it(sim::from_serial(e->since)) + ": nessuno scambio di merci tra i due, neppure attraverso altri mercati", false});
    }
    for (const std::string& t : sim::embargoes_against(s, card.tag)) {
        const sim::Treaty* e = sim::embargo_by(s, t, card.tag);
        embargoes.rows.push_back({card.tag == player ? "Embargo contro di noi" : "Subito da", name_of(s, t), "imposto dal " + sim::format_it(sim::from_serial(e->since)), false});
    }
    if (!embargoes.rows.empty()) mine.push_back(std::move(embargoes));
    // Proposals of this state waiting for the player's answer.
    CardSection waiting{"Proposte in attesa", {}};
    for (const sim::Proposal& p : s.proposals) {
        if (p.from != card.tag || p.to != player) continue;
        static const std::map<std::string, std::string> words = {{"alliance", "alleanza"}, {"peace", "pace bianca"}, {"non_aggression", "patto di non aggressione"}, {"royal_marriage", "matrimonio dinastico"},
                                                                    {"recognition", "riconoscimento come Stato"}, {"military_access", "accesso militare"}, {"guarantee", "garanzia d'indipendenza"}};
        const std::string what = words.count(p.kind) ? words.at(p.kind) : p.kind;
        waiting.rows.push_back({"Propone", what, "risposta entro il " + sim::format_it(sim::from_serial(p.expires)), false});
        tab.actions.push_back({"accept:" + std::to_string(p.id), "Accetta: " + what, true, ""});
        tab.actions.push_back({"decline:" + std::to_string(p.id), "Rifiuta: " + what + " (opinione " + signed_points(r.decline_opinion) + ")", true, ""});
    }
    if (!waiting.rows.empty()) mine.insert(mine.begin(), std::move(waiting));
    // The history of the pair (with the player) or of the state.
    CardSection story{other ? "Cronologia con il nostro Stato" : "Cronologia diplomatica", {}};
    if (other) {
        for (const sim::DiploRecord& d : sim::pair_history(s, player, card.tag, 10))
            story.rows.push_back({sim::format_it(sim::from_serial(d.day)), d.text, "", false});
    } else {
        std::size_t n = 0;
        for (auto rec = s.diplomatic_history.rbegin(); rec != s.diplomatic_history.rend() && n < 10; ++rec)
            if (rec->a == card.tag || rec->b == card.tag) {
                story.rows.push_back({sim::format_it(sim::from_serial(rec->day)), rec->text, name_of(s, rec->a == card.tag ? rec->b : rec->a), false});
                ++n;
            }
    }
    if (story.rows.empty()) story.rows.push_back({"Nessun fatto", "nessun accordo né contrasto registrato nella partita", "", true});
    tab.sections.insert(tab.sections.begin(), mine.begin(), mine.end());
    tab.sections.push_back(std::move(story));
    if (other) {
        if (sim::allied(s, player, card.tag)) {
            const auto b = sim::can_break_alliance(s, player, card.tag);
            tab.actions.push_back({"unally:" + card.tag, "Rompi l'alleanza (opinione " + signed_points(r.alliance_break_opinion) + ")", b.ok, b.reason});
        } else {
            const auto a = sim::can_propose_alliance(s, r, graph, player, card.tag);
            tab.actions.push_back({"ally:" + card.tag, "Proponi un'alleanza", a.ok, a.reason});
        }
        const auto g = sim::can_send_gift(s, r, player, card.tag);
        tab.actions.push_back({"gift:" + card.tag, "Invia un dono (" + sim::format_money(r.gift_cost) + " ducati, opinione " + signed_points(r.gift_opinion) + ")", g.ok,
                               g.reason});
        if (sim::treaty_between(s, "non_aggression", player, card.tag)) {
            const auto b = sim::can_break_pact(s, player, card.tag);
            tab.actions.push_back({"unpact:" + card.tag, "Rompi il patto (stabilità " + std::to_string(r.pact_break_stability_permille / 1000) + ")", b.ok, b.reason});
        } else {
            for (const int months : r.pact_months) {
                const auto p = sim::can_propose_pact(s, r, graph, player, card.tag, months);
                tab.actions.push_back({"pact:" + card.tag + ":" + std::to_string(months), "Patto di non aggressione, " + std::to_string(months / 12) + " anni", p.ok, p.reason});
            }
        }
        const auto m = sim::can_propose_marriage(s, r, graph, player, card.tag);
        tab.actions.push_back({"marry:" + card.tag, "Proponi un matrimonio dinastico", m.ok, m.reason});
        if (sim::embargo_by(s, player, card.tag)) {
            const auto e = sim::can_lift_embargo(s, player, card.tag);
            tab.actions.push_back({"unembargo:" + card.tag, "Revoca l'embargo commerciale", e.ok, e.reason});
        } else {
            const auto e = sim::can_declare_embargo(s, player, card.tag);
            tab.actions.push_back({"embargo:" + card.tag, "Proclama un embargo commerciale", e.ok, e.reason});
        }
        const auto d = sim::can_denounce(s, player, card.tag);
        tab.actions.push_back({"denounce:" + card.tag, "Denuncia (opinione " + signed_points(r.denounce_opinion) + " per entrambi)", d.ok, d.reason});
        // ED-3.6: access, guarantees, recognition, the war that breaks a pact.
        const int access_months = r.treaties.access_months.empty() ? 60 : r.treaties.access_months.front();
        const auto ask = sim::can_request_access(s, r, graph, player, card.tag, access_months);
        tab.actions.push_back({"access_ask:" + card.tag, "Chiedi accesso militare (" + std::to_string(access_months / 12) + " anni)", ask.ok, ask.reason});
        if (sim::directed_treaty(s, "military_access", player, card.tag)) {
            const auto rv = sim::can_revoke_access(s, player, card.tag);
            tab.actions.push_back({"access_revoke:" + card.tag, "Revoca l'accesso militare (violazione)", rv.ok, rv.reason});
        } else {
            const auto give = sim::can_grant_access(s, r, player, card.tag, access_months);
            tab.actions.push_back({"access_give:" + card.tag, "Concedi accesso militare", give.ok, give.reason});
        }
        if (sim::directed_treaty(s, "guarantee", player, card.tag)) {
            const auto wd = sim::can_withdraw_guarantee(s, player, card.tag);
            tab.actions.push_back({"unguarantee:" + card.tag, "Ritira la garanzia", wd.ok, wd.reason});
        } else {
            const auto gu = sim::can_offer_guarantee(s, r, graph, player, card.tag);
            tab.actions.push_back({"guarantee:" + card.tag, "Garantisci la sua indipendenza (" + std::to_string(r.treaties.guarantee_months / 12) + " anni)", gu.ok, gu.reason});
        }
        const auto rq = sim::can_request_guarantee(s, r, graph, player, card.tag);
        tab.actions.push_back({"guarantee_ask:" + card.tag, "Chiedi la sua garanzia", rq.ok, rq.reason});
        if (sim::recognizes(s, player, card.tag)) {
            const auto un = sim::can_withdraw_recognition(s, player, card.tag);
            tab.actions.push_back({"unrecognize:" + card.tag, "Revoca il riconoscimento", un.ok, un.reason});
        } else {
            const auto re = sim::can_grant_recognition(s, player, card.tag);
            tab.actions.push_back({"recognize:" + card.tag, "Riconosci lo Stato", re.ok, re.reason});
        }
        if (!sim::recognizes(s, card.tag, player)) {
            const auto ra = sim::can_request_recognition(s, r, graph, player, card.tag);
            tab.actions.push_back({"recognize_ask:" + card.tag, "Chiedi di essere riconosciuti", ra.ok, ra.reason});
        }
        if (sim::treaty_in_force(s, "non_aggression", player, card.tag))
            tab.actions.push_back({"breakwar:" + card.tag, "Dichiara guerra rompendo il patto (violazione)", true, ""});
    }
    add_treaties_tab(card, s);
}

}  // namespace aeternum::game

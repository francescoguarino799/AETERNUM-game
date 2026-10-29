#include "game/diplomacy_card.hpp"

#include <algorithm>
#include <map>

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
        mine.push_back(std::move(views));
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
        static const std::map<std::string, std::string> words = {{"alliance", "alleanza"}, {"peace", "pace bianca"}, {"non_aggression", "patto di non aggressione"}, {"royal_marriage", "matrimonio dinastico"}};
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
    }
}

}  // namespace aeternum::game

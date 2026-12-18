#include "game/rebellion_card.hpp"

#include <algorithm>
#include <vector>

namespace aeternum::game {

namespace {

std::string pct(int permille) { return std::to_string((permille + 5) / 10) + "%"; }
std::string date_of(int serial) { return serial == 0 ? std::string("—") : sim::format_it(sim::from_serial(serial)); }

std::string join(const std::vector<std::string>& v, std::size_t max = 6) {
    std::string out;
    for (std::size_t i = 0; i < v.size() && i < max; ++i) out += (out.empty() ? "" : ", ") + v[i];
    if (v.size() > max) out += " e altre " + std::to_string(v.size() - max);
    return out;
}

std::string relation_text(const std::string& r) { return r == "truce" ? "tregua" : r == "negotiating" ? "in trattativa" : "ostile"; }

std::string months_text(int from, int to) {
    const int m = std::max(0, (to - from) / 30);
    return m == 1 ? "1 mese" : std::to_string(m) + " mesi";
}

}  // namespace

void add_rebellion_tab(StateCard& card, const sim::GameState& s, const sim::RebellionContext& c, const std::string& player) {
    if (!card.is_state || !c.rules || s.campaign.nation(card.tag) == nullptr) return;
    const sim::RebellionRules& r = *c.rules;
    const std::string& tag = card.tag;
    const bool played = tag == player;
    CardTab tab{"Rivolte", {}, {}};

    // Discontent: how many provinces, the worst first with their causes.
    CardSection mood{"Malcontento delle province", {}};
    std::vector<std::pair<int, std::string>> worst;
    int owned = 0;
    for (const auto& [id, p] : s.campaign.provinces) {
        if (p.owner != tag) continue;
        ++owned;
        if (const int v = sim::discontent_of(s, id); v > 0) worst.push_back({-v, id});
    }
    std::sort(worst.begin(), worst.end());
    const int opposition = r.get(r.thresholds, "opposition_from");
    const auto above = static_cast<int>(std::count_if(worst.begin(), worst.end(), [&](const auto& x) { return -x.first >= opposition; }));
    mood.rows.push_back({"Province scontente", std::to_string(worst.size()) + " su " + std::to_string(owned),
                         std::to_string(above) + " oltre la soglia di un'opposizione organizzata (" + pct(opposition) + ")", false});
    for (std::size_t i = 0; i < worst.size() && i < 6; ++i) {
        const std::string& id = worst[i].second;
        const sim::Discontent& d = s.discontent.at(id);
        std::vector<std::string> causes;
        for (const auto& [cid, v] : d.causes)
            if (v > 0 && causes.size() < 3) causes.push_back(sim::cause_name(r, cid));
        std::string note = causes.empty() ? std::string() : "cause: " + join(causes);
        if (d.autonomy != 0) note += (note.empty() ? "" : " · ") + std::string("autonoma dal ") + date_of(d.autonomy);
        mood.rows.push_back({id, pct(d.value), note + (d.target > d.value ? " · in aumento" : d.target < d.value ? " · in calo" : ""), false});
    }
    if (worst.empty()) mood.rows.push_back({"Nessun malcontento", "le condizioni dello Stato non scontentano le sue province", "", true});
    tab.sections.push_back(std::move(mood));

    // Movements.
    const std::vector<const sim::RebelMovement*> active = sim::movements_of(s, tag, true);
    for (const sim::RebelMovement* m : active) {
        CardSection sec{m->name, {}};
        sec.rows.push_back({"Tipo", sim::kind_name(r, m->kind), "fondato il " + date_of(m->founded) + " in " + m->origin, false});
        sec.rows.push_back({"Fase", sim::stage_name(m->stage), "dal " + date_of(m->stage_since) + " · relazione col governo: " + relation_text(m->relation), false});
        sec.rows.push_back({"Province", std::to_string(m->provinces.size()), join(m->provinces), false});
        sec.rows.push_back({"Sostegno", pct(m->support), "malcontento medio delle sue province", false});
        sec.rows.push_back({"Organizzazione", pct(m->organization),
                            m->armed() ? "in armi" : "in armi da " + pct(r.get(r.thresholds, "insurrection_organization")) + " con sostegno " + pct(r.get(r.thresholds, "insurrection_support")), false});
        if (m->armed()) {
            sec.rows.push_back({"Forza militare", std::to_string(sim::rebel_regiments(s, *m)) + " reggimenti, " + std::to_string(sim::rebel_men(s, *m)) + " uomini",
                                "può mantenerne " + std::to_string(sim::rebel_capacity(s, c, *m)) + " · lo Stato ne ha " + std::to_string(sim::state_men(s, tag)) + ", " + std::to_string(sim::home_men(s, tag)) + " sul proprio territorio", false});
            const std::vector<std::string> held = sim::provinces_held_by(s, *m);
            sec.rows.push_back({"Province tenute", std::to_string(held.size()), held.empty() ? "nessuna: il proprietario resta lo Stato" : join(held) + " · proprietario invariato", false});
        }
        std::vector<std::string> goals, causes;
        for (const std::string& g : m->goals) goals.push_back(r.goals.count(g) ? r.goals.at(g) : g);
        for (const std::string& x : m->causes) causes.push_back(sim::cause_name(r, x));
        sec.rows.push_back({"Obiettivi", join(goals), "", goals.empty()});
        sec.rows.push_back({"Cause", causes.empty() ? std::string("non registrate") : join(causes), "", causes.empty()});
        if (m->leader != 0 && s.characters.count(m->leader)) {
            CardRow row{"Capo", s.characters.at(m->leader).name, m->kind == "dynastic" ? "pretendente al trono" : "", false};
            row.select = "person:" + std::to_string(m->leader);
            sec.rows.push_back(std::move(row));
        } else {
            sec.rows.push_back({"Capo", "nessun capo noto", "", true});
        }
        if (const sim::StatehoodRules* st = c.statehood; st && !m->ideology.empty())
            if (const sim::Ideology* i = st->ideology(m->ideology)) sec.rows.push_back({"Orientamento", i->name, i->reference, false});
        if (!m->linked.empty()) {
            std::vector<std::string> names;
            for (const std::uint64_t id : m->linked)
                if (s.movements.count(id)) names.push_back(s.movements.at(id).name);
            sec.rows.push_back({"Collegamenti", join(names), "movimenti uniti a questo o nati da esso", false});
        }
        // The government's actions: for the state played, each with what it costs, needs and does.
        if (played)
            for (const sim::RebelAction& a : sim::rebel_actions(s, c, tag, m->id)) {
                tab.actions.push_back({"reb:" + a.id + ":" + std::to_string(m->id), a.label + " · " + m->name, a.enabled, a.reason});
                sec.rows.push_back({a.label, a.cost, "requisiti: " + a.requirements + " · effetto: " + a.consequence + (a.enabled ? "" : " · non possibile: " + a.reason), false});
            }
        tab.sections.push_back(std::move(sec));
    }
    if (active.empty()) tab.sections.push_back({"Movimenti di opposizione", {{"Nessun movimento", "nessuna opposizione organizzata in questo Stato", "", true}}});

    // The civil war.
    if (const sim::CivilWar* w = sim::civil_war_of(s, tag)) {
        CardSection sec{"Guerra civile", {}};
        sec.rows.push_back({"Stato del conflitto", w->status == "stalemate" ? "stallo" : "in corso", "iniziata il " + date_of(w->started) + " · durata " + months_text(w->started, s.today), false});
        sec.rows.push_back({"Causa", w->cause, "", w->cause.empty()});
        sec.rows.push_back({"Governo ufficiale", card.title, "governo n. " + std::to_string(w->government), false});
        sec.rows.push_back({"Governo rivale", w->rival_government.empty() ? std::string("nessuno proclamato") : w->rival_government,
                            w->rival_leader && s.characters.count(w->rival_leader) ? "guidato da " + s.characters.at(w->rival_leader).name : "", w->rival_government.empty()});
        std::vector<std::string> factions, held;
        int men = 0;
        for (const std::uint64_t id : w->movements)
            if (const auto it = s.movements.find(id); it != s.movements.end() && it->second.armed()) {
                factions.push_back(it->second.name);
                men += sim::rebel_men(s, it->second);
                for (const std::string& p : sim::provinces_held_by(s, it->second)) held.push_back(p);
            }
        sec.rows.push_back({"Fazioni ribelli", join(factions), "", factions.empty()});
        sec.rows.push_back({"Forze", "Stato " + std::to_string(sim::state_men(s, tag)) + " (" + std::to_string(sim::home_men(s, tag)) + " sul proprio territorio) · ribelli " + std::to_string(men), "uomini in armi; la guerra civile si decide con le forze sul territorio", false});
        sec.rows.push_back({"Territori dei ribelli", std::to_string(held.size()) + " province", held.empty() ? "" : join(held), false});
        std::vector<std::string> goals;
        for (const std::string& g : w->goals) goals.push_back(r.goals.count(g) ? r.goals.at(g) : g);
        sec.rows.push_back({"Obiettivi dei ribelli", join(goals), "", goals.empty()});
        sec.rows.push_back({"Perdite", "Stato " + std::to_string(w->government_losses) + " · ribelli " + std::to_string(w->rebel_losses), "uomini caduti in battaglia", false});
        sec.rows.push_back({"Fine", "vittoria dei ribelli: capitale, metà delle province, o forze doppie per " + std::to_string(r.get(r.outcomes, "win_months")) + " mesi",
                            "vittoria del governo: nessun esercito e nessuna provincia ai ribelli · compromesso: trattativa", false});
        tab.sections.push_back(std::move(sec));
    }

    // The movements that ended, the last ones first.
    CardSection past{"Movimenti conclusi", {}};
    const std::vector<const sim::RebelMovement*> all = sim::movements_of(s, tag, false);
    for (auto it = all.rbegin(); it != all.rend() && past.rows.size() < 4; ++it)
        if (!(*it)->active()) past.rows.push_back({(*it)->name, (*it)->outcome, sim::kind_name(r, (*it)->kind) + " · " + date_of((*it)->founded) + " – " + date_of((*it)->ended), false});
    if (!past.rows.empty()) tab.sections.push_back(std::move(past));
    card.tabs.push_back(std::move(tab));
}

std::map<std::string, int> revolt_areas(const sim::GameState& s) {
    std::map<std::string, int> out;
    for (const auto& [id, m] : s.movements) {
        if (!m.active()) continue;
        const int strength = m.armed() ? 130 : 60;
        for (const std::string& p : m.provinces) out[p] = std::max(out[p], strength);
    }
    return out;
}

}  // namespace aeternum::game

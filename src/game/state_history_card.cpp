#include "game/state_history_card.hpp"

#include <algorithm>
#include <map>
#include <vector>

#include "sim/chronicle.hpp"
#include "sim/date.hpp"
#include "sim/rebellion.hpp"
#include "sim/statehood.hpp"

namespace aeternum::game {

namespace {

std::string date_of(int serial) { return serial == 0 ? std::string("—") : sim::format_it(sim::from_serial(serial)); }

std::string name_of(const sim::GameState& s, const std::string& tag) {
    const world::Nation* n = s.campaign.nation(tag);
    return n ? n->name : tag;
}

std::string names(const sim::GameState& s, const std::vector<std::string>& tags, std::size_t max = 6) {
    std::string out;
    for (std::size_t i = 0; i < tags.size() && i < max; ++i) out += (out.empty() ? "" : ", ") + name_of(s, tags[i]);
    if (tags.size() > max) out += " e altri " + std::to_string(tags.size() - max);
    return out;
}

std::string name_kind_text(const std::string& k) {
    if (k == "historical") return "denominazione storica (dai dati dello scenario)";
    if (k == "reconstruction") return "ricostruzione";
    if (k == "generated") return "denominazione originale generata dalla simulazione, non attestata";
    return "denominazione dello scenario";
}

std::string emblem_kind_text(const std::string& k) {
    if (k == "historical") return "emblema storico";
    if (k == "reconstruction") return "ricostruzione";
    if (k == "original") return "emblema originale AETERNUM";
    if (k == "restored") return "emblema dello Stato restaurato";
    if (k == "provisional") return "identità provvisoria";
    return "simbolo dello scenario";
}

}  // namespace

std::string transformation_label(const std::string& kind) {
    static const std::map<std::string, std::string> labels{
        {"state_founded", "Fondazione"},           {"independence", "Indipendenza di un territorio"}, {"secession", "Secessione"},
        {"successor", "Nascita di uno Stato successore"}, {"territory_lost", "Perdita del territorio"}, {"territory_regained", "Territorio riconquistato"},
        {"exile", "Governo in esilio"},            {"state_dissolved", "Dissoluzione"},           {"absorbed", "Assorbimento"},
        {"unification", "Unificazione"},           {"annexation", "Annessione"},                  {"restoration", "Restaurazione"},
        {"capital_moved", "Trasferimento della capitale"}, {"recognition", "Riconoscimento"}, {"recognition_refused", "Mancato riconoscimento"},
        {"independence_war", "Guerra d'indipendenza"}, {"movement_founded", "Nascita del movimento"}, {"insurrection", "Insurrezione"},
        {"civil_war", "Guerra civile"},            {"rebel_victory", "Vittoria dei ribelli"},     {"autonomy", "Autonomia"}};
    const auto it = labels.find(kind);
    return it == labels.end() ? kind : it->second;
}

void add_state_history_tab(StateCard& card, const sim::GameState& s, const sim::StateContext* c, const std::string& player) {
    if (!card.is_state || s.campaign.nation(card.tag) == nullptr) return;
    const std::string& tag = card.tag;
    const auto idit = s.identities.find(tag);
    const sim::StateIdentity* id = idit == s.identities.end() ? nullptr : &idit->second;
    CardTab tab{"Stato", {}, {}};

    // What the state is and where it comes from.
    CardSection being{"Esistenza e continuità", {}};
    const std::string status = sim::existence(s, tag);
    being.rows.push_back({"Condizione", sim::status_name(status), status == "exile" ? "il governo esiste senza territorio" : "", false});
    if (id && id->dynamic) {
        being.rows.push_back({"Fondazione", date_of(id->founded), sim::origin_name(id->origin), false});
        if (!id->origin_note.empty()) being.rows.push_back({"Origine", id->origin_note, "", false});
        if (id->origin_movement != 0 && s.movements.count(id->origin_movement))
            being.rows.push_back({"Movimento d'origine", s.movements.at(id->origin_movement).name, "conservato nella memoria storica", false});
    } else {
        being.rows.push_back({"Fondazione", "anteriore alla partita", "Stato dello scenario", false});
    }
    if (id) {
        being.rows.push_back({"Continuità", sim::continuity_name(id->continuity), id->continuity_of.empty() ? "" : "di " + name_of(s, id->continuity_of), false});
        if (!id->predecessors.empty()) being.rows.push_back({"Predecessori", names(s, id->predecessors), "", false});
        if (!id->successors.empty()) being.rows.push_back({"Successori", names(s, id->successors), "", false});
        being.rows.push_back({"Nome", s.campaign.nation(tag)->name, name_kind_text(id->name_kind), false});
        if (id->dynamic) being.rows.push_back({"Emblema", emblem_kind_text(id->emblem_kind), id->emblem_note, id->emblem_kind == "provisional"});
        if (id->landless_since != 0) being.rows.push_back({"Senza territorio dal", date_of(id->landless_since), "non dissolto: può riavere province", false});
    }
    being.rows.push_back({"Identificativo", tag, "permanente: non cambia con il nome, non viene mai riutilizzato", false});
    tab.sections.push_back(std::move(being));

    // Recognition (states founded in play only: those of the scenario are recognised by all).
    if (id && id->dynamic) {
        CardSection rec{"Riconoscimento internazionale", {}};
        rec.rows.push_back({"Riconosciuto da", id->recognized_by.empty() ? std::string("nessuno") : names(s, id->recognized_by),
                            std::to_string(id->recognized_by.size()) + " Stati", id->recognized_by.empty()});
        rec.rows.push_back({"Non riconosciuto da", id->refused_by.empty() ? std::string("nessuno") : names(s, id->refused_by),
                            "uno Stato non riconosciuto esiste comunque: controlla territorio ed eserciti", false});
        tab.sections.push_back(std::move(rec));
        if (!player.empty() && player != tag && s.campaign.nation(player) && !sim::is_dissolved(s, player)) {
            const bool yes = sim::recognizes(s, player, tag);
            tab.actions.push_back({"stf:" + std::string(yes ? "refuse:" : "recognize:") + tag, yes ? "Ritira il riconoscimento" : "Riconosci lo Stato", true, ""});
        }
    }

    // The player's autonomous regions that ask for independence: let them go (otherwise they may declare it).
    if (c && tag == player)
        for (const sim::RebelMovement* m : sim::autonomous_regions(s)) {
            if (m->state != tag) continue;
            const sim::ActionResult ready = sim::can_declare_independence(s, *c, m->id);
            CardSection sec{"Regione autonoma: " + m->name, {}};
            sec.rows.push_back({"Province", std::to_string(m->provinces.size()), "autonome dalla vittoria del movimento", false});
            sec.rows.push_back({"Dichiarazione d'indipendenza", ready.ok ? "possibile ora" : "non ancora", ready.ok ? "il governo può accettarla o combatterla" : ready.reason, false});
            tab.sections.push_back(std::move(sec));
            tab.actions.push_back({"stf:grant:" + std::to_string(m->id), "Concedi l'indipendenza · " + m->name, true, ""});
        }

    // ED-3.7: its history in the world chronicle, the most recent first; the whole of it in the chronicle panel.
    if (s.chronicle.built) {
        sim::ChronicleQuery q;
        q.state = tag;
        q.newest_first = true;
        const sim::ChroniclePage page = sim::query_chronicle(s, q, 0, 10);
        CardSection mem{"Cronologia dello Stato", {}};
        for (const sim::ChronicleEvent* e : page.events)
            mem.rows.push_back({date_of(e->day), sim::chronicle_title(s, *e), sim::chronicle_category_name(e->category) + " · " + sim::chronicle_importance_name(e->importance), false});
        if (mem.rows.empty()) mem.rows.push_back({"Nessun evento", "la cronologia non registra ancora fatti di questo Stato", "", true});
        else if (page.total > page.events.size())
            mem.rows.push_back({"Altri eventi", std::to_string(page.total - page.events.size()) + " più antichi", "nella cronologia del mondo", false});
        tab.sections.push_back(std::move(mem));
        tab.actions.push_back({"chr:state:" + tag, "Apri la cronologia dello Stato", true, ""});
    }

    // The chronology of its transformations (and of the movement it came from).
    CardSection chron{"Cronologia delle trasformazioni", {}};
    const auto events = sim::state_chronicle(s, tag);
    std::size_t shown = 0;
    for (auto it = events.rbegin(); it != events.rend() && shown < 12; ++it) {
        const sim::PoliticalEvent& e = **it;
        const std::string label = transformation_label(e.kind);
        if (label == e.kind) continue;  // events of other phases (government, regime) are in "Politica"
        std::string note = e.cause;
        if (!e.outcome.empty()) note += (note.empty() ? "" : " · ") + e.outcome;
        chron.rows.push_back({date_of(e.day), label + (e.state != tag ? " (" + name_of(s, e.state) + ")" : ""), note, false});
        ++shown;
    }
    if (chron.rows.empty()) chron.rows.push_back({"Nessuna trasformazione", "lo Stato non ha cambiato forma in questa partita", "", true});
    tab.sections.push_back(std::move(chron));

    // The archive: states dissolved in this game, consulted, never selected.
    const auto gone = sim::dissolved_states(s);
    if (!gone.empty()) {
        CardSection arch{"Archivio degli Stati dissolti", {}};
        for (const std::string& t : gone) {
            const sim::StateIdentity& x = s.identities.at(t);
            std::string note = "dissolto il " + date_of(x.dissolved) + (x.dissolution_cause.empty() ? "" : ": " + x.dissolution_cause);
            if (!x.successors.empty()) note += " · successori: " + names(s, x.successors);
            arch.rows.push_back({name_of(s, t), x.dynamic ? "fondato il " + date_of(x.founded) : "Stato dello scenario", note, false});
        }
        tab.sections.push_back(std::move(arch));
    }
    card.tabs.push_back(std::move(tab));
}

sim::ActionResult run_state_action(sim::GameState& s, const sim::StateContext& c, const std::string& player, const std::string& id) {
    if (id.rfind("stf:", 0) != 0) return {false, "azione sconosciuta"};
    const std::string rest = id.substr(4);
    const std::size_t colon = rest.find(':');
    if (colon == std::string::npos) return {false, "azione incompleta"};
    const std::string what = rest.substr(0, colon), arg = rest.substr(colon + 1);
    if (what == "grant") {
        const sim::ChangeResult r = sim::grant_independence(s, c, player, std::strtoull(arg.c_str(), nullptr, 10));
        return {r.ok, r.ok ? "nasce " + name_of(s, r.tag) : r.reason};
    }
    if (what == "recognize" || what == "refuse") {
        const auto it = s.identities.find(arg);
        if (it == s.identities.end() || !it->second.dynamic || it->second.dissolved != 0) return {false, "si decide solo su uno Stato nato in partita ed esistente"};
        sim::set_recognition(s, player, arg, what == "recognize", "decisione del governo");
        return {true, {}};
    }
    return {false, "azione sconosciuta: " + what};
}

}  // namespace aeternum::game

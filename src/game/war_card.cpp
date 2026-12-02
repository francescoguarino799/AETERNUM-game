#include "game/war_card.hpp"

#include <algorithm>
#include <chrono>
#include <utility>
#include <vector>

#include "sim/date.hpp"
#include "sim/succession.hpp"
#include "sim/war_city.hpp"
#include "sim/war_crown.hpp"
#include "sim/war_goals.hpp"
#include "sim/war_peace.hpp"

namespace aeternum::game {

namespace {

std::string name_of(const sim::GameState& s, const std::string& tag) {
    const world::Nation* n = s.campaign.nation(tag);
    return n ? n->name : tag;
}
std::string percent(int permille) { return std::to_string(permille / 10) + " %"; }

std::string clause_words(const sim::GameState& s, const sim::PeaceClause& c) {
    if (c.kind == "cede_province" || c.kind == "return_province") return c.province + " a " + name_of(s, c.tag);
    if (c.kind == "liberate_state") return c.province + " torna a " + name_of(s, c.tag);
    if (c.kind == "reparations") return name_of(s, c.tag) + " paga " + sim::format_money(c.money) + " ducati al mese per " + std::to_string(c.months) + " mesi";
    if (c.kind == "vassalize") return name_of(s, c.tag) + " diventa vassallo";
    if (c.kind == "personal_union") return name_of(s, c.tag) + " passa in unione personale: stesso sovrano, due Stati";
    if (c.kind == "common_ruler") return name_of(s, c.tag) + " riconosce lo stesso sovrano e resta uno Stato a sé";
    if (c.kind == "abdication") return "il sovrano di " + name_of(s, c.tag) + " abdica e resta in vita";
    if (c.kind == "annex") return name_of(s, c.tag) + " cessa di esistere come Stato";
    if (c.kind == "independence") return name_of(s, c.tag) + " è indipendente";
    if (c.kind == "ransom") return "riscatto di " + sim::format_money(c.money) + " ducati per il sovrano";
    if (c.kind == "release_prisoner") return "liberazione del sovrano";
    return "ritorno allo stato di prima";
}

// A clause written into an action's id, and back.
std::string encode_clause(const sim::PeaceClause& c) { return c.kind + ":" + c.province + ":" + c.tag + ":" + std::to_string(c.money) + ":" + std::to_string(c.months) + ":" + std::to_string(c.character); }
bool decode_clause(const std::string& text, sim::PeaceClause& c) {
    std::vector<std::string> parts(1);
    for (const char ch : text) {
        if (ch == ':') parts.emplace_back();
        else parts.back() += ch;
    }
    if (parts.size() != 6) return false;
    c = {parts[0], parts[1], parts[2], std::stoll(parts[3]), std::stoi(parts[4]), std::stoull(parts[5])};
    return true;
}
bool same_clause(const sim::PeaceClause& x, const sim::PeaceClause& y) { return x.kind == y.kind && x.province == y.province && x.tag == y.tag && x.money == y.money && x.months == y.months && x.character == y.character; }

// E4.5.1: what the war is declared for, before there is one; the treaty the player writes, clause by clause, once there is.
void add_goals_and_draft(CardTab& tab, const std::string& tag, const sim::GameState& s, const sim::MilitaryRules& m, const sim::DiplomacyRules* d, const std::string& player) {
    if (!m.war.active() || player.empty() || player == tag) return;
    if (!sim::at_war(s, player, tag)) {
        for (const sim::WarGoalOption& o : sim::war_goal_options(s, m, player, tag)) tab.actions.push_back({"war451:declare:" + tag + ":" + o.goal + ":" + o.for_state, "Dichiara guerra: " + o.label, o.available, o.why_not});
        return;
    }
    const std::vector<sim::ClauseOption> options = sim::clause_options(s, m, player, tag);
    std::vector<sim::PeaceClause> draft;
    if (const auto it = s.peace_drafts.find(tag); it != s.peace_drafts.end()) draft = it->second;
    CardSection section{"Trattato in preparazione", {}};
    for (const sim::PeaceClause& c : draft) {
        section.rows.push_back({clause_words(s, c), std::to_string(sim::terms_cost(s, m, tag, {c})) + " punti", "ciò che costa a " + name_of(s, tag), false});
        tab.actions.push_back({"war451:remove:" + tag + ":" + encode_clause(c), "Togli: " + clause_words(s, c), true, ""});
    }
    if (d && !draft.empty()) {
        const sim::TreatyPreview v = sim::preview_treaty(s, m, *d, player, tag, draft);
        std::string reasons;
        for (const std::string& line : v.reasons) reasons += (reasons.empty() ? "" : "; ") + line;
        section.rows.push_back({"Risposta attesa", !v.valid ? "trattato non valido" : v.would_accept ? "accetterebbe" : "rifiuterebbe", reasons, false});
        if (v.valid && !v.would_accept && !v.counter.empty()) {
            std::string words;
            for (const sim::PeaceClause& c : v.counter) words += (words.empty() ? "" : "; ") + clause_words(s, c);
            section.rows.push_back({"Controproposta probabile", words, v.counter_note, false});
        }
        tab.actions.push_back({"war451:send:" + tag, "Invia il trattato a " + name_of(s, tag), v.valid, v.valid ? "" : v.reasons.front()});
        tab.actions.push_back({"war451:clear:" + tag, "Riscrivi il trattato da capo", true, ""});
    }
    if (!section.rows.empty()) tab.sections.push_back(std::move(section));
    for (const sim::ClauseOption& o : options) {
        const bool already = std::any_of(draft.begin(), draft.end(), [&](const sim::PeaceClause& c) { return same_clause(c, o.clause); });
        if (already) continue;
        tab.actions.push_back({"war451:add:" + tag + ":" + encode_clause(o.clause), "Chiedi: " + o.label + " (" + std::to_string(o.cost) + " punti" + (o.on_goal ? ", obiettivo della guerra)" : ")"), o.valid, o.why_not});
    }
}

std::string scorch_tip(const sim::MilitaryRules& m, int level) {
    const sim::WarRules& r = m.war;
    const int i = level - 1;
    std::string out = "richiede " + std::to_string(r.scorch_days[i]) + " giorni; ";
    if (level == 1) out += "porta altrove parte delle scorte; ";
    else out += "brucia il " + percent(r.scorch_stock[i]) + " delle scorte; ";
    out += "perde il " + percent(r.scorch_integrity[i]) + " delle strutture e il " + percent(r.scorch_development[i]) + " dello sviluppo, per anni. Il nemico troverà meno, tu anche.";
    return out;
}

}  // namespace

namespace {

// Phase 2.10: the laps of the war tab (war_tab_laps). Each call ends the part in course and starts the next.
struct Laps {
    std::chrono::steady_clock::time_point t = std::chrono::steady_clock::now();
    int part = 1;  // 0 is add_war_tab's own, measured there
    void next() {
        const auto now = std::chrono::steady_clock::now();
        if (part < WarTabLaps::kParts) war_tab_laps_mut().ms[part] = std::chrono::duration<double, std::milli>(now - t).count();
        t = now;
        ++part;
    }
    ~Laps() {
        while (part < WarTabLaps::kParts) next();  // the parts not reached (an early return) take the rest, then 0
    }
};

}  // namespace

WarTabLaps& war_tab_laps_mut() {
    static WarTabLaps laps;
    return laps;
}
const WarTabLaps& war_tab_laps() { return war_tab_laps_mut(); }

void add_war_sections(CardTab& tab, const std::string& tag, const sim::GameState& s, const sim::MilitaryRules& m, const std::string& player, const sim::MovementGraph* g, const std::string& province, const sim::DiplomacyRules* d) {
    for (int k = 1; k < WarTabLaps::kParts; ++k) war_tab_laps_mut().ms[k] = 0;
    if (!m.war.enabled) return;
    Laps laps;
    const sim::WarRules& r = m.war;
    const bool mine = !player.empty() && player == tag;
    // Phase 2.12: asked once (the state is const here) and before throne_pressure, which only matters where it applies.
    const bool reigns = sim::crown_applies(s, tag);
    add_goals_and_draft(tab, tag, s, m, d, player);
    laps.next();  // goals and drafts
    if (m.war.active()) {
        // The throne: unions, contests, what weighs on it.
        CardSection throne{"Trono", {}};
        if (const sim::CrownUnion* u = sim::union_of(s, tag)) throne.rows.push_back({"Unione", name_of(s, u->senior), sim::crown_tie(s, tag, u->senior), false});
        for (const sim::CrownUnion& u : s.crown_unions) {
            if (u.senior != tag) continue;
            throne.rows.push_back({"Corona unita", name_of(s, u.junior), sim::crown_tie(s, tag, u.junior), false});
            if (mine) {
                const auto can = sim::can_incorporate(s, m, tag, u.junior);
                tab.actions.push_back({"war451:incorporate:" + u.junior, "Incorpora " + name_of(s, u.junior) + ": un atto di legge dopo una lunga unione, non si torna indietro", can.ok, can.reason});
            }
        }
        if (const auto c = s.contests.find(tag); c != s.contests.end()) {
            const auto who = s.characters.find(c->second.claimant);
            throne.rows.push_back({c->second.civil_war ? "Guerra civile" : "Trono conteso", who == s.characters.end() ? "?" : who->second.name, c->second.cause + "; seguito " + percent(c->second.support) + (c->second.backer.empty() ? "" : ", sostenuto da " + name_of(s, c->second.backer)), false});
        }
        if (const auto cr = s.crowns.find(tag); cr != s.crowns.end() && cr->second.regency && !sim::ruler_in_captivity(s, tag)) {
            const auto regent = s.characters.find(cr->second.regent);
            throne.rows.push_back({"Reggenza", regent != s.characters.end() ? regent->second.name : "consiglio di reggenza", "il sovrano è minorenne", false});
        }
        if (const sim::ThronePressure pressure = reigns ? sim::throne_pressure(s, tag) : sim::ThronePressure{}; pressure.total > 0)
            throne.rows.push_back({"Pressione sul trono", percent(pressure.total), "eredi " + std::to_string(pressure.no_heir) + ", minore età " + std::to_string(pressure.minor) + ", legittimità " + std::to_string(pressure.legitimacy) + ", stabilità " + std::to_string(pressure.stability) + ", occupazione " + std::to_string(pressure.occupation) + ", guerra " + std::to_string(pressure.war) + ", fazioni " + std::to_string(pressure.families) + ", esercito " + std::to_string(pressure.army), false});
        if (!throne.rows.empty()) tab.sections.push_back(std::move(throne));
    }

    laps.next();  // throne
    // Why each war, and how it stands: every term of the score, so the player can see what weighs.
    CardSection wars{"Obiettivi e negoziato", {}};
    for (const std::string& enemy : sim::enemies_of(s, tag)) {
        const sim::WarRecord* w = sim::war_record(s, tag, enemy);
        const sim::NegotiatingScore n = sim::negotiating_score(s, m, tag, enemy);
        const std::string tip = "occupazioni " + std::to_string(n.occupation) + ", capitali " + std::to_string(n.capital) + ", obiettivi " + std::to_string(n.goal) + ", battaglie " + std::to_string(n.battles) + ", perdite " + std::to_string(n.losses) +
                                ", forze " + std::to_string(n.strength) + ", alleati " + std::to_string(n.allies) + ", finanze " + std::to_string(n.economy) + ", sovrani prigionieri " + std::to_string(n.captive) +
                                (m.war.active() ? "; logoramento nostro " + percent(sim::war_weariness(s, tag, enemy)) + ", loro " + percent(sim::war_weariness(s, enemy, tag)) + "; mezzi per continuare: nostri " + percent(sim::war_resolve(s, m, tag, enemy).total) + ", loro " + percent(sim::war_resolve(s, m, enemy, tag).total) : std::string{});
        wars.rows.push_back({name_of(s, enemy), std::string(w ? sim::war_goal_name(w->goal) : "motivo non documentato") + ", punteggio " + (n.total > 0 ? "+" : "") + std::to_string(n.total), tip, false});
    }
    if (!wars.rows.empty()) tab.sections.push_back(std::move(wars));

    laps.next();  // negotiation
    // Offers waiting for an answer.
    if (mine) {
        CardSection offers{"Proposte di pace", {}};
        for (const sim::PeaceOffer& o : s.peace_offers) {
            if (o.to != tag) continue;
            std::string words;
            for (const sim::PeaceClause& c : o.clauses) words += (words.empty() ? "" : "; ") + clause_words(s, c);
            offers.rows.push_back({"Da " + name_of(s, o.from), words, (o.note.empty() ? std::string{} : o.note + "; ") + "scade il " + sim::format_it(sim::from_serial(o.expires)), false});
            if (m.war.active()) tab.actions.push_back({"war451:rewrite:" + std::to_string(o.id), "Riparti da queste condizioni e modificale", true, ""});
            tab.actions.push_back({"war45:accept:" + std::to_string(o.id), "Accetta le condizioni di " + name_of(s, o.from), true, ""});
            tab.actions.push_back({"war45:refuse:" + std::to_string(o.id), "Rifiuta le condizioni di " + name_of(s, o.from), true, ""});
        }
        if (!offers.rows.empty()) tab.sections.push_back(std::move(offers));
    }
    // Asking for peace, with terms the score allows.
    if (!player.empty() && player != tag && sim::at_war(s, player, tag) && !m.war.active()) {
        const int score = sim::negotiating_score(s, m, player, tag).total;
        tab.actions.push_back({"war45:demand:" + tag, "Proponi un trattato secondo il punteggio (" + std::to_string(score) + ")", score > 0, score > 0 ? "" : "non sei in vantaggio: resta la pace bianca"});
    }

    laps.next();  // offers
    // The capital and the crown.
    const world::Nation* nation = s.campaign.nation(tag);
    CardSection crown{"Capitale e corona", {}};
    if (nation && !nation->capital.empty()) {
        if (const auto view = sim::siege_view(s, m, nation->capital)) {
            crown.rows.push_back({"Assedio di " + nation->capital, percent(view->progress) + " (" + sim::siege_phase_name(view->phase) + ")",
                                  "ritmo " + percent(view->pace) + " per terreno, stagione, stanchezza e sovrano; guarnigione " + std::to_string(view->garrison) + " su " + std::to_string(view->garrison_full) + (view->famine ? ", senza grano" : "") + (view->wear > 1000 ? ", senza legna per il freddo" : ""), false});
            if (g && g->time_model() && g->index(nation->capital) >= 0) {
                const sim::ThermalDay t = g->time_model()->thermal_day(g->index(nation->capital), -1, s.today);
                crown.rows.push_back({"Condizioni", "minima " + std::to_string(t.low / 10) + " °C, massima " + std::to_string(t.high / 10) + " °C", "le perdite climatiche degli assedianti restano quelle dell'esposizione", false});
            }
        }
    }
    if (reigns) {
        const auto state = s.crowns.find(tag);
        std::string where = "nella capitale";
        std::string note;
        if (state != s.crowns.end()) {
            if (state->second.decision == "stay") where = "resta nella capitale assediata";
            if (state->second.decision == "fled") {
                where = "corte a " + state->second.seat;
                if (state->second.seat_arrival != 0) note = "in viaggio fino al " + sim::format_it(sim::from_serial(state->second.seat_arrival));
            }
            if (state->second.regency) {
                const auto regent = s.characters.find(state->second.regent);
                note = regent != s.characters.end() ? "reggenza di " + regent->second.name : "consiglio di reggenza";
            }
        }
        crown.rows.push_back({"Sovrano", sim::ruler_in_captivity(s, tag) ? "prigioniero" : where, note, false});
        if (mine && g) {
            const auto stay = sim::can_stay_in_capital(s, m, tag);
            tab.actions.push_back({"war45:stay", "Il sovrano resta: la guarnigione resiste meglio per " + std::to_string(r.crown_stay_days) + " giorni, ma se la città cade può essere preso o ucciso", stay.ok, stay.reason});
            const auto flee = sim::can_flee_capital(s, m, *g, tag);
            tab.actions.push_back({"war45:flee", "La corte parte: salva il sovrano, costa legittimità e stabilità, l'assedio accelera", flee.ok, flee.reason});
        }
    } else if (nation && !s.courts.empty()) {
        crown.rows.push_back({"Sovrano", "nessuna figura individuale", "questo Stato non ha un sovrano rappresentato: nessun rischio personale", true});
    }
    if (!crown.rows.empty()) tab.sections.push_back(std::move(crown));

    laps.next();  // crown
    // Prisoners, either way.
    CardSection prisoners{"Sovrani prigionieri", {}};
    for (const auto& [id, p] : s.prisoners) {
        if (p.nation != tag && p.holder != tag) continue;
        const auto ch = s.characters.find(id);
        const std::string who = ch == s.characters.end() ? std::to_string(id) : ch->second.name;
        prisoners.rows.push_back({who, p.holder == tag ? "nostro prigioniero, di " + name_of(s, p.nation) : "prigioniero di " + name_of(s, p.holder), "riscatto " + sim::format_money(p.ransom) + " ducati; dal " + sim::format_it(sim::from_serial(p.since)), false});
        if (mine && p.nation == tag) {
            const auto can = sim::can_ransom(s, tag, id);
            tab.actions.push_back({"war45:ransom:" + std::to_string(id), "Riscatta " + who, can.ok, can.reason});
        }
    }
    if (!prisoners.rows.empty()) tab.sections.push_back(std::move(prisoners));

    // The army of peace.
    if (const auto e = s.establishments.find(tag); e != s.establishments.end() && e->second.target >= 0 && tag != player) {
        CardSection army{"Esercito di pace", {}};
        army.rows.push_back({"Organico voluto", std::to_string(e->second.target) + " reggimenti, ne ha " + std::to_string(sim::regiments_of(s, tag)), "secondo minacce, reddito e debiti; si riduce un poco al mese", false});
        tab.sections.push_back(std::move(army));
    }

    laps.next();  // prisoners and army of peace
    // The selected province.
    const world::ProvinceState* p = province.empty() ? nullptr : s.campaign.state(province);
    if (!p || p->owner != tag) return;
    CardSection city{"Provincia " + province, {}};
    const sim::UrbanClass kind = sim::urban_class(s, r, province);
    const int integrity = sim::city_integrity(s, province);
    city.rows.push_back({"Insediamento", kind == sim::UrbanClass::Capital ? "capitale" : kind == sim::UrbanClass::Town ? "città" : "nessuna città nota", "ricavato da capitale documentata e sviluppo: i dati non hanno gli insediamenti", false});
    city.rows.push_back({"Stato", std::string(sim::city_tier_name(sim::city_tier(r, integrity))) + " (" + percent(integrity) + ")", "capacità di ricovero: " + std::to_string(sim::city_capacity(s, r, province)) + " uomini", false});
    if (const auto pg = s.province_goods.find(province); pg != s.province_goods.end()) {
        std::string stores;
        for (const char* good : {"grain", "wood"})
            if (const auto f = pg->second.goods.find(good); f != pg->second.goods.end()) stores += (stores.empty() ? "" : ", ") + std::string(good == std::string("grain") ? "grano " : "legna ") + std::to_string(f->second.stock / 1000) + " t";
        if (!stores.empty()) city.rows.push_back({"Scorte", stores, "ciò che un esercito vi troverebbe", false});
    }
    const auto state = s.cities.find(province);
    if (state != s.cities.end() && state->second.order_level != 0)
        city.rows.push_back({"Ordine in corso", "terra bruciata di livello " + std::to_string(state->second.order_level), "eseguito dal " + sim::format_it(sim::from_serial(state->second.order_ready)) + ", se la provincia è ancora tua e in guerra", false});
    if (integrity < 1000) {
        const sim::RebuildView v = sim::rebuild_view(s, r, province);
        city.rows.push_back({"Ricostruzione", v.can_rebuild ? std::to_string(v.months_left) + " mesi a questo ritmo" : "ferma: non è in tuo controllo", "con l'investimento costa " + sim::format_money(v.monthly_cost) + " ducati al mese, e legna", false});
        if (mine) tab.actions.push_back({"war45:rebuild:" + province + ":" + (v.invest ? "0" : "1"), v.invest ? "Sospendi l'investimento" : "Investi nella ricostruzione", true, ""});
    }
    tab.sections.push_back(std::move(city));
    if (!mine) return;
    if (state != s.cities.end() && state->second.order_level != 0) {
        tab.actions.push_back({"war45:cancel_scorch:" + province, "Revoca l'ordine di terra bruciata", true, ""});
        return;
    }
    static const char* const kNames[4] = {"Evacua le scorte", "Sabotaggio", "Terra bruciata", "Devastazione totale"};
    for (int level = 1; level <= 4; ++level) {
        const auto can = sim::can_order_scorch(s, m, tag, province, level);
        if (level == 4 && s.scorch_confirming == province) {
            tab.actions.push_back({"war45:scorch:" + province + ":4", "CONFERMA: distruzione irreversibile di " + province + " (" + sim::format_money(sim::scorch_cost(s, r, province, 4)) + " ducati)", can.ok, can.reason});
            continue;
        }
        const std::string id = level == 4 ? "war45:confirm_scorch:" + province : "war45:scorch:" + province + ":" + std::to_string(level);
        tab.actions.push_back({id, std::string(kNames[level - 1]) + ": " + scorch_tip(m, level), can.ok, can.reason});
    }
}

bool is_war_action(const std::string& id) { return id.rfind("war45:", 0) == 0 || id.rfind("war451:", 0) == 0; }

namespace {

sim::ActionResult run_draft_action(sim::GameState& s, const sim::MilitaryRules& m, const sim::DiplomacyRules* d, const std::string& player, const std::string& rest) {
    const auto starts = [&](const char* prefix) { return rest.rfind(prefix, 0) == 0; };
    const auto after = [&](const char* prefix) { return rest.substr(std::string(prefix).size()); };
    // enemy:clause
    const auto split = [](const std::string& text) {
        const std::size_t colon = text.find(':');
        return std::pair<std::string, std::string>{text.substr(0, colon), colon == std::string::npos ? std::string{} : text.substr(colon + 1)};
    };
    if (starts("declare:")) {
        if (!d) return {false, "regole diplomatiche non caricate"};
        const auto [to, more] = split(after("declare:"));
        const auto [goal, for_state] = split(more);
        return sim::declare_war_for(s, *d, m, player, to, goal, for_state);
    }
    if (starts("add:") || starts("remove:")) {
        const bool add = starts("add:");
        const auto [enemy, text] = split(after(add ? "add:" : "remove:"));
        sim::PeaceClause clause;
        if (!decode_clause(text, clause)) return {false, "clausola illeggibile"};
        std::vector<sim::PeaceClause>& draft = s.peace_drafts[enemy];
        if (add) {
            std::vector<sim::PeaceClause> tried = draft;
            tried.push_back(clause);
            if (auto check = sim::validate_terms(s, m, player, enemy, tried); !check.ok) return check;
            draft = std::move(tried);
        } else {
            draft.erase(std::remove_if(draft.begin(), draft.end(), [&](const sim::PeaceClause& c) { return same_clause(c, clause); }), draft.end());
        }
        return {true, {}};
    }
    if (starts("clear:")) {
        s.peace_drafts.erase(after("clear:"));
        return {true, {}};
    }
    if (starts("send:")) {
        if (!d) return {false, "regole diplomatiche non caricate"};
        const std::string enemy = after("send:");
        const auto it = s.peace_drafts.find(enemy);
        if (it == s.peace_drafts.end() || it->second.empty()) return {false, "il trattato è vuoto"};
        const std::vector<sim::PeaceClause> terms = it->second;
        sim::ActionResult out = sim::offer_peace(s, m, *d, player, enemy, terms);
        s.peace_drafts.erase(enemy);
        return out;
    }
    if (starts("rewrite:")) {
        const sim::PeaceOffer* o = sim::find_peace_offer(s, std::stoull(after("rewrite:")));
        if (!o) return {false, "proposta scaduta"};
        s.peace_drafts[o->from == player ? o->to : o->from] = o->clauses;
        return {true, {}};
    }
    if (starts("incorporate:")) return sim::incorporate(s, m, player, after("incorporate:"));
    return {false, "azione sconosciuta: " + rest};
}

}  // namespace

sim::ActionResult run_war_action(sim::GameState& s, const sim::MilitaryRules& m, const sim::DiplomacyRules* d, const sim::MovementGraph* g, const std::string& player, const std::string& id) {
    if (id.rfind("war451:", 0) == 0) return run_draft_action(s, m, d, player, id.substr(7));
    const std::string rest = id.substr(6);
    const auto after = [&](const char* prefix) { return rest.substr(std::string(prefix).size()); };
    const auto starts = [&](const char* prefix) { return rest.rfind(prefix, 0) == 0; };
    if (!starts("confirm_scorch:")) s.scorch_confirming.clear();
    if (starts("accept:")) return sim::answer_peace_offer(s, m, std::stoull(after("accept:")), true);
    if (starts("refuse:")) return sim::answer_peace_offer(s, m, std::stoull(after("refuse:")), false);
    if (starts("demand:")) {
        if (!d) return {false, "regole diplomatiche non caricate"};
        const std::string other = after("demand:");
        const int score = sim::negotiating_score(s, m, player, other).total;
        return sim::offer_peace(s, m, *d, player, other, sim::build_demands(s, m, player, other, score));
    }
    if (rest == "stay") return sim::stay_in_capital(s, m, player);
    if (rest == "flee") {
        if (!g) return {false, "mappa non caricata"};
        return sim::flee_capital(s, m, *g, player);
    }
    if (starts("ransom:")) return sim::ransom_prisoner(s, player, std::stoull(after("ransom:")));
    if (starts("confirm_scorch:")) {
        const std::string province = after("confirm_scorch:");
        if (auto check = sim::can_order_scorch(s, m, player, province, 4); !check.ok) return check;
        s.scorch_confirming = province;
        return {true, "Devastazione totale di " + province + ": è irreversibile e costa anni di produzione. Conferma con il pulsante che è apparso."};
    }
    if (starts("scorch:")) {
        const std::string what = after("scorch:");
        const std::size_t colon = what.rfind(':');
        if (colon == std::string::npos) return {false, "azione incompleta: " + id};
        return sim::order_scorch(s, m, player, what.substr(0, colon), std::stoi(what.substr(colon + 1)));
    }
    if (starts("cancel_scorch:")) return sim::cancel_scorch(s, player, after("cancel_scorch:"));
    if (starts("rebuild:")) {
        const std::string what = after("rebuild:");
        const std::size_t colon = what.rfind(':');
        if (colon == std::string::npos) return {false, "azione incompleta: " + id};
        return sim::set_rebuild_investment(s, player, what.substr(0, colon), what.substr(colon + 1) == "1");
    }
    return {false, "azione sconosciuta: " + id};
}

}  // namespace aeternum::game

#include "game/politics_card.hpp"

#include <algorithm>
#include <map>

#include "game/ruler_identity.hpp"
#include "sim/dynasty.hpp"

namespace aeternum::game {

namespace {

std::string pct(int permille) { return std::to_string((permille + 5) / 10) + "%"; }

// Support in words first, the number after: the reader should not have to decode it.
std::string stance(int permille) {
    return permille >= 650 ? "sostegno saldo" : permille >= 500 ? "sostegno" : permille >= 450 ? "sostegno incerto" : permille >= 300 ? "ostilità" : "ostilità aperta";
}

std::string goal_text(const std::string& goal) {
    return goal == "keep"                ? "mantenere il governo"
           : goal == "change_government" ? "cambiare il governo"
           : goal == "reform_regime"     ? "riformare il regime"
                                         : "rovesciare il regime";
}

std::string interests_text(const sim::PoliticsRules& r, const std::vector<std::string>& ids) {
    std::string out;
    for (const std::string& i : ids) {
        const auto it = r.interests.find(i);
        out += (out.empty() ? "" : ", ") + (it == r.interests.end() ? i : it->second);
    }
    return out;
}

const char* rank_name(const std::string& rank) {
    if (rank == "noble") return "nobile";
    if (rank == "patrician") return "patrizia";
    if (rank == "ministerial") return "di servizio a corte";
    if (rank == "military") return "di tradizione militare";
    if (rank == "tribal") return "di capi tribali";
    if (rank == "burgher") return "borghese";
    if (rank == "clerical") return "di chierici";
    return "";
}

std::string name_of(const sim::GameState& s, std::uint64_t id) {
    const auto c = s.characters.find(id);
    return c == s.characters.end() ? std::string("vacante") : c->second.name;
}

std::string faction_name(const sim::Polity& p, const std::string& id) {
    const sim::Faction* f = sim::faction_of(p, id);
    return f ? f->name : id;
}

std::string date_of(int serial) { return serial == 0 ? std::string("dall'inizio della partita") : sim::format_it(sim::from_serial(serial)); }

const char* succession_text(const std::string& method) {
    if (method == "primogeniture") return "primogenitura (preferenza maschile)";
    if (method == "agnatic") return "agnatizia (solo per linea maschile)";
    if (method == "elective") return "elettiva";
    if (method == "designated") return "designata dal sovrano";
    if (method == "contested") return "contestata: una successione è in disputa";
    if (method == "term") return "a mandato";
    if (method == "clerical") return "elezione ecclesiastica";
    if (method == "collective") return "collegiale";
    if (method == "appointed") return "per nomina";
    return "non specificata";
}

const char* family_text(const std::string& family) {
    return family == "monarchy" ? "monarchia" : family == "republic" ? "repubblica" : "altra forma di governo";
}

const char* event_kind_text(const std::string& kind) {
    if (kind == "government") return "Governo";
    if (kind == "regime") return "Regime";
    if (kind == "succession") return "Successione";
    if (kind == "dynasty_extinct") return "Dinastia estinta";
    if (kind == "rename") return "Nome";
    if (kind == "ideology") return "Ideologia";
    if (kind == "institution") return "Istituzioni";
    return "Evento";
}

// Phase 3.1: the state apart from its government, the chronology of its political events, the changes of regime the
// rules allow (for the state played: actions "stc:<transition>").
void add_statehood(CardTab& tab, const sim::GameState& s, const sim::StatehoodRules& st, const std::string& tag, bool played) {
    const sim::StateIdentity* id = sim::identity_of(s, tag);
    const world::Nation* nation = nullptr;
    for (const world::Nation& n : s.campaign.nations)
        if (n.tag == tag) nation = &n;
    if (!id || !nation) return;
    CardSection sec{"Stato e governo", {}};
    sec.rows.push_back({"Nome ufficiale", nation->name, "identificativo permanente: " + tag, false});
    sec.rows.push_back({"Nome breve", id->short_name.empty() ? std::string("non specificato") : id->short_name,
                        id->short_name.empty() ? "" : id->short_derived ? "ricavato dal nome ufficiale" : "", id->short_name.empty()});
    if (!id->title.empty()) sec.rows.push_back({"Titolo", id->title, "", false});
    const std::string exists = sim::existence(s, tag);
    sec.rows.push_back({"Esistenza", exists == "exists" ? "esiste" : exists == "without_territory" ? "senza territorio" : "dissolto", "", false});
    const sim::RegimeInfo* info = sim::regime_info_of(s, st, tag);
    if (info) {
        sec.rows.push_back({"Forma di governo", info->label, family_text(info->family), false});
        sec.rows.push_back({"Legittimazione", info->legitimation, "", false});
    }
    sec.rows.push_back({"Governo in carica", "n. " + std::to_string(id->government), date_of(id->government_since) + (id->government_cause.empty() ? "" : " · " + id->government_cause),
                        false});
    sec.rows.push_back({"Successione", succession_text(sim::succession_method(s, st, tag)), "", false});
    const sim::Ideology* ideo = st.ideology(id->ideology);
    sec.rows.push_back({"Ideologia", ideo ? ideo->name : std::string("non specificata"), ideo ? ideo->reference : "", ideo == nullptr});
    if (const auto court = s.courts.find(tag); court != s.courts.end()) {
        const auto ruler = s.characters.find(court->second.ruler);
        if (ruler != s.characters.end())
            if (const auto d = s.dynasties.find(ruler->second.dynasty); d != s.dynasties.end()) {
                std::string note = d->second.generated ? "dinastia generata dal gioco" : "dinastia del dataset";
                if (d->second.founded) note += " · fondata il " + sim::format_it(sim::from_serial(d->second.founded));
                if (d->second.extinct) note += " · estinta il " + sim::format_it(sim::from_serial(d->second.extinct));
                sec.rows.push_back({"Dinastia", d->second.name.empty() ? std::string("non specificata") : d->second.name, note, d->second.name.empty()});
            }
        if (const int claim = sim::dynastic_legitimacy_of(s, st, tag); claim >= 0)
            sec.rows.push_back({"Legittimità dinastica", pct(claim), court->second.claim.empty() ? "" : "pretesa: " + court->second.claim, false});
    }
    if (id->names.size() > 1)
        for (std::size_t k = 0; k + 1 < id->names.size(); ++k)
            sec.rows.push_back({"Nome precedente", id->names[k].official, "fino al " + sim::format_it(sim::from_serial(id->names[k + 1].from)), false});
    tab.sections.push_back(std::move(sec));

    CardSection chrono{"Cronologia politica", {}};
    int shown = 0;
    for (auto it = s.political_events.rbegin(); it != s.political_events.rend() && shown < 8; ++it) {
        if (it->state != tag) continue;
        std::string what = it->cause;
        for (const std::string& c : it->consequences) what += (what.empty() ? "" : "; ") + c;
        chrono.rows.push_back({sim::format_it(sim::from_serial(it->day)), event_kind_text(it->kind), what, false});
        ++shown;
    }
    if (shown == 0) chrono.rows.push_back({"Nessun evento", "nessun cambiamento politico registrato in questa partita", "", true});
    tab.sections.push_back(std::move(chrono));

    if (!played) return;
    CardSection change{"Cambi di regime", {}};
    for (const sim::TransitionOption& o : sim::transitions_for(s, st, tag)) {
        if (!o.rule->action) continue;  // coups and revolutions happen, they are not decided
        const sim::RegimeInfo* to = st.regime(o.rule->to);
        const std::string label = o.rule->label.empty() ? (to ? to->label : o.rule->to) : o.rule->label;
        tab.actions.push_back({"stc:" + o.rule->id, label, o.allowed, o.reason});
        change.rows.push_back({label, to ? "verso: " + to->label : o.rule->to, o.allowed ? "possibile" : "non possibile: " + o.reason, false});
    }
    if (!change.rows.empty()) tab.sections.push_back(std::move(change));
}

}  // namespace

std::string person_tip(const sim::GameState& s, const sim::PoliticsRules& r, std::uint64_t id) {
    const auto c = s.characters.find(id);
    if (c == s.characters.end()) return {};
    const sim::Character& ch = c->second;
    std::string out;
    // A documented ruler: his documented identity, said so.
    if (ch.historical) {
        const auto court = s.courts.find(ch.nation);
        if (court != s.courts.end() && court->second.ruler == id) {
            const RulerIdentity who = ruler_identity(s, ch.nation);
            for (const std::string& l : who.tooltip()) out += (out.empty() ? "" : ". ") + l;
            return out;
        }
    }
    const int age = sim::age_of(s, ch);
    out = ch.alive() ? "Età: " + std::to_string(age) + " anni (personaggio generato)" : "Morto";
    if (const auto d = s.dynasties.find(ch.dynasty); d != s.dynasties.end() && !d->second.name.empty()) out += ". Famiglia: " + d->second.name;
    if (const auto f = s.families.find(ch.dynasty); f != s.families.end()) {
        out += " (" + std::string(rank_name(f->second.rank)) + ")";
        if (const auto t = r.names.find(f->second.tradition); t != r.names.end()) out += ". Tradizione: " + t->first;
    }
    if (const auto pp = s.political.find(id); pp != s.political.end()) {
        const sim::PoliticalProfile& p = pp->second;
        const sim::Polity* pol = sim::polity_of(s, p.polity);
        if (!p.office.empty() && pol)
            for (const sim::PoliticalBody& b : pol->bodies)
                for (const sim::Seat& st : b.seats)
                    if (st.holder == id) out += ". Incarico: " + st.title + " (" + b.name + ")";
        if (pol) out += ". Fazione: " + faction_name(*pol, p.faction);
        out += ". Interessi: " + interests_text(r, p.interests);
        out += ". Ambizione " + std::to_string(p.ambition) + ", lealtà al regime " + std::to_string(p.loyalty) + " su 100";
        out += "; amministrazione " + std::to_string(p.administration) + ", diplomazia " + std::to_string(p.diplomacy) + ", arte militare " + std::to_string(p.military);
        if (p.exiled) out += ". In esilio";
        if (!p.career.empty()) out += ". Carriera: " + p.career.back();
    }
    std::string traits;
    for (const std::string& t : ch.traits) traits += (traits.empty() ? "" : ", ") + t;
    if (!traits.empty()) out += ". Carattere: " + traits;
    return out + ". Personaggio inventato dal gioco, non storico.";
}

bool has_politics_tab(const StateCard& card, const sim::GameState& s) { return card.is_state && sim::polity_of(s, card.tag) != nullptr; }

void add_politics_tab(StateCard& card, const sim::GameState& s, const sim::PoliticsRules& r, const std::string& player, const std::string& focus,
                      const sim::StatehoodRules* statehood) {
    if (!has_politics_tab(card, s)) return;
    const sim::Polity* p = sim::polity_of(s, card.tag);
    const sim::RegimeRule* reg = r.regime(p->regime);
    CardTab tab{"Politica", {}, {}};
    // The selected person or family first.
    if (focus.rfind("person:", 0) == 0) {
        const std::uint64_t id = std::strtoull(focus.c_str() + 7, nullptr, 10);
        if (s.characters.count(id) && s.characters.at(id).nation == card.tag) {
            CardSection sec{"Persona selezionata", {}};
            sec.rows.push_back({"Nome", name_of(s, id), "", false});
            std::string tip = person_tip(s, r, id);
            std::size_t at = 0;
            while (at < tip.size()) {
                const std::size_t dot = tip.find(". ", at);
                const std::string part = tip.substr(at, dot == std::string::npos ? std::string::npos : dot - at);
                const auto colon = part.find(": ");
                if (colon != std::string::npos) sec.rows.push_back({part.substr(0, colon), part.substr(colon + 2), "", false});
                else if (!part.empty()) sec.rows.push_back({"Nota", part, "", false});
                if (dot == std::string::npos) break;
                at = dot + 2;
            }
            if (const auto pp = s.political.find(id); pp != s.political.end())
                for (const std::string& step : pp->second.career) sec.rows.push_back({"Carriera", step, "", false});
            tab.sections.push_back(std::move(sec));
        }
    } else if (focus.rfind("family:", 0) == 0) {
        const std::string id = focus.substr(7);
        const auto f = s.families.find(id);
        if (f != s.families.end() && f->second.polity == card.tag && s.dynasties.count(id)) {
            const sim::PoliticalFamily& fam = f->second;
            CardSection sec{"Famiglia " + s.dynasties.at(id).name, {}};
            sec.rows.push_back({"Condizione", std::string(rank_name(fam.rank)) + (fam.extinct ? ", estinta" : "") + (fam.exiled ? ", in esilio" : ""),
                                fam.founded ? "emersa nella partita" : "presente all'inizio (famiglia generata, non storica)", false});
            sec.rows.push_back({"Fazione", faction_name(*p, fam.faction), "", false});
            sec.rows.push_back({"Peso", "influenza " + pct(fam.influence) + ", ricchezza " + pct(fam.wealth) + ", prestigio " + pct(fam.prestige),
                                "lealtà al regime " + pct(fam.loyalty), false});
            std::string allies, rivals;
            for (const std::string& a : fam.allies) allies += (allies.empty() ? "" : ", ") + (s.dynasties.count(a) ? s.dynasties.at(a).name : a);
            for (const std::string& a : fam.rivals) rivals += (rivals.empty() ? "" : ", ") + (s.dynasties.count(a) ? s.dynasties.at(a).name : a);
            if (!allies.empty()) sec.rows.push_back({"Alleanze", allies, "", false});
            if (!rivals.empty()) sec.rows.push_back({"Rivalità", rivals, "", false});
            for (const auto& [cid, c] : s.characters)
                if (c.dynasty == id && c.alive()) {
                    CardRow row{"Membro", c.name, std::to_string(sim::age_of(s, c)) + " anni", false};
                    row.tip = person_tip(s, r, cid);
                    row.select = "person:" + std::to_string(cid);
                    sec.rows.push_back(std::move(row));
                }
            for (auto it = fam.offices.rbegin(); it != fam.offices.rend(); ++it) sec.rows.push_back({"Incarichi", *it, "", false});
            tab.sections.push_back(std::move(sec));
        }
    }
    if (statehood) add_statehood(tab, s, *statehood, card.tag, card.tag == player);
    // Regime and institutions.
    CardSection regime{"Regime e istituzioni", {}};
    regime.rows.push_back({"Regime", reg ? reg->name : p->regime, r.era(sim::from_serial(s.today).year).name, false});
    regime.rows.push_back({"Legittimità", pct(p->legitimacy), p->legitimacy >= 600 ? "il regime è accettato" : p->legitimacy >= 400 ? "il regime è discusso" : "il regime è contestato", false});
    regime.rows.push_back({"Accentramento", std::to_string(p->centralization / 10) + " su 100",
                           "gettito per effetto della politica: " + pct(p->tax_permille) + (p->reforms_blocked ? "; riforme bloccate dalla crisi" : ""), false});
    regime.rows.push_back({"Esercito", "fedeltà al regime " + pct(p->army_loyalty), p->army_loyalty >= r.army_loyal ? "difenderebbe il regime" : "potrebbe non difenderlo", false});
    for (const sim::PoliticalBody& b : p->bodies) {
        int filled = 0;
        for (const sim::Seat& st : b.seats) filled += st.holder != 0 ? 1 : 0;
        regime.rows.push_back({b.name, std::to_string(filled) + (filled == 1 ? " seggio occupato" : " seggi occupati") + " su " + std::to_string(b.seats.size()),
                               b.selection == "appointed"       ? "nominati dal sovrano"
                               : b.selection == "apportioned"   ? "ripartiti tra i ceti e le famiglie secondo il loro peso (D'Hondt o Sainte-Laguë)"
                               : b.selection == "elected"       ? "eletti"
                               : b.selection == "elected_by"    ? "eletti dal consiglio"
                               : b.selection == "member_states" ? "i sovrani degli Stati membri"
                                                                : "formato dalla coalizione di governo",
                               false});
    }
    tab.sections.push_back(std::move(regime));
    // The society: groups, their share, which way they move and why.
    if (!p->society.empty()) {
        CardSection soc{"Società", {}};
        for (std::size_t i = 0; i < p->society.size() && i < r.society.size(); ++i) {
            const sim::SocialGroup& g = p->society[i];
            const char* way = g.trend > 5 ? "in crescita" : g.trend < -5 ? "in calo" : "stabile";
            soc.rows.push_back({r.society[i].name, pct(g.share) + " della società, " + way, g.cause.empty() ? "" : "pesa soprattutto: " + g.cause, false});
        }
        tab.sections.push_back(std::move(soc));
    }
    // The government.
    CardSection gov{"Governo", {}};
    {
        CardRow lead{"Guida", p->government.leader ? name_of(s, p->government.leader) : std::string("nessuno"), "", false};
        if (p->government.leader) {
            lead.tip = person_tip(s, r, p->government.leader);
            lead.select = "person:" + std::to_string(p->government.leader);
        }
        gov.rows.push_back(std::move(lead));
        std::string coalition;
        for (const std::string& f : p->government.coalition) coalition += (coalition.empty() ? "" : ", ") + faction_name(*p, f);
        gov.rows.push_back({reg && reg->coalitions ? "Coalizione" : "Al governo", coalition.empty() ? "nessuna fazione" : coalition, "", false});
        gov.rows.push_back({"Maggioranza", pct(p->government.support) + " del potere sostiene il governo",
                            p->government.support >= r.majority ? "il governo ha la maggioranza" : "il governo non ha la maggioranza", false});
        if (reg && reg->coalitions)
            gov.rows.push_back({"Coesione", "stabilità prevista " + pct(p->government.stability), "tensione politica tra i membri " + std::to_string(p->government.strain) + " (ElectoralSim)", false});
    }
    tab.sections.push_back(std::move(gov));
    // Each body with its people. A large assembly is shown by faction (its seats and
    // first members, all of them on hover): the offices one by one only in councils.
    for (const sim::PoliticalBody& b : p->bodies) {
        CardSection sec{b.name, {}};
        if ((b.kind == "assembly" || b.kind == "college") && b.selection != "member_states" && b.seats.size() > 8) {
            std::vector<std::string> order;
            std::map<std::string, std::vector<std::uint64_t>> by;
            for (const sim::Seat& st : b.seats) {
                if (!by.count(st.faction)) order.push_back(st.faction);
                if (st.holder) by[st.faction].push_back(st.holder);
            }
            for (const std::string& f : order) {
                const std::vector<std::uint64_t>& who = by[f];
                std::string first, all;
                for (std::size_t k = 0; k < who.size(); ++k) {
                    if (k < 3) first += (first.empty() ? "" : ", ") + name_of(s, who[k]);
                    all += (all.empty() ? "" : ", ") + name_of(s, who[k]);
                }
                CardRow row{faction_name(*p, f), std::to_string(who.size()) + (who.size() == 1 ? " seggio" : " seggi") + " su " + std::to_string(b.seats.size()),
                            first + (who.size() > 3 ? "…" : ""), false};
                row.tip = "Membri: " + all + ".";
                if (const sim::Faction* fa = sim::faction_of(*p, f); fa && fa->leader) row.select = "person:" + std::to_string(fa->leader);
                sec.rows.push_back(std::move(row));
            }
            tab.sections.push_back(std::move(sec));
            continue;
        }
        for (const sim::Seat& st : b.seats) {
            CardRow row{st.title, st.holder ? name_of(s, st.holder) : std::string("vacante"), "", st.holder == 0};
            if (st.holder) {
                const auto c = s.characters.find(st.holder);
                std::string family;
                if (c != s.characters.end())
                    if (const auto d = s.dynasties.find(c->second.dynasty); d != s.dynasties.end() && s.families.count(d->first)) family = d->second.name;
                row.note = (family.empty() ? std::string() : "famiglia " + family + " · ") + faction_name(*p, st.faction);
                if (c != s.characters.end() && c->second.historical) row.note += " · personaggio storico";
                row.tip = person_tip(s, r, st.holder);
                row.select = "person:" + std::to_string(st.holder);
            } else if (!st.member_of.empty()) {
                row.note = "nessun sovrano identificato o carica vacante a " + st.member_of;
            }
            sec.rows.push_back(std::move(row));
        }
        tab.sections.push_back(std::move(sec));
    }
    // Factions, the strongest first.
    CardSection fac{"Fazioni", {}};
    std::vector<const sim::Faction*> order;
    for (const sim::Faction& f : p->factions) order.push_back(&f);
    std::stable_sort(order.begin(), order.end(), [](const sim::Faction* a, const sim::Faction* b) { return a->power > b->power; });
    for (const sim::Faction* f : order) {
        CardRow row{f->name, pct(f->power) + " del potere · " + stance(f->support_government) + " al governo (" + pct(f->support_government) + ")",
                    "vuole " + goal_text(f->goal) + "; regime: " + pct(f->support_regime) + "; interessi: " + interests_text(r, f->interests) +
                        (f->excluded ? "; esclusa dalle istituzioni" : ""),
                    false};
        row.tip = "Capo: " + (f->leader ? name_of(s, f->leader) : std::string("nessuno")) + ". Organizzazione " + pct(f->organization) + ", mobilitazione " + pct(f->mobilization) +
                  ", peso nell'esercito " + pct(f->army_influence) + ". Ricorda: concessioni " + std::to_string(f->concessions) + ", repressioni " + std::to_string(f->repression) +
                  ", rancori " + std::to_string(f->grievance) + ".";
        if (f->leader) row.select = "person:" + std::to_string(f->leader);
        fac.rows.push_back(std::move(row));
    }
    tab.sections.push_back(std::move(fac));
    // Families, the most influential first.
    CardSection fams{"Famiglie", {}};
    std::vector<std::pair<int, std::string>> ranked;
    for (const auto& [id, f] : s.families)
        if (f.polity == card.tag && !f.extinct) ranked.push_back({f.influence, id});
    std::stable_sort(ranked.begin(), ranked.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    for (std::size_t k = 0; k < ranked.size() && k < 8; ++k) {
        const sim::PoliticalFamily& f = s.families.at(ranked[k].second);
        CardRow row{s.dynasties.at(f.id).name, "influenza " + pct(f.influence) + " · ricchezza " + pct(f.wealth),
                    std::string(rank_name(f.rank)) + " · " + faction_name(*p, f.faction) + (f.exiled ? " · in esilio" : ""), false};
        row.tip = "Prestigio " + pct(f.prestige) + ", lealtà al regime " + pct(f.loyalty) + ". " + std::to_string(f.allies.size()) + " alleanze, " +
                  std::to_string(f.rivals.size()) + " rivalità. Famiglia generata dal gioco, non storica. Un clic per i suoi membri.";
        row.select = "family:" + f.id;
        fams.rows.push_back(std::move(row));
    }
    tab.sections.push_back(std::move(fams));
    // The crisis and the risk of revolt.
    CardSection crisis{"Crisi e rischi", {}};
    const sim::OppositionAnalysis a = sim::analyse_opposition(s, r, card.tag);
    crisis.rows.push_back({"Crisi", p->crisis.level == 0 ? std::string("nessuna") : p->crisis.kind, p->crisis.text, p->crisis.level == 0});
    crisis.rows.push_back({"Opposizione", pct(a.opposition) + " del potere",
                           "vuole cambiare il governo " + pct(a.change_government) + ", riformare il regime " + pct(a.reform_regime) + ", rovesciarlo " + pct(a.overthrow_regime), false});
    crisis.rows.push_back({"Rivoluzione", a.revolutionary ? "possibile" : "improbabile", a.verdict, false});
    // Why the two most hostile factions are hostile: their heaviest causes.
    std::vector<const sim::Faction*> hostile;
    for (const sim::Faction& f : p->factions)
        if (f.kind != "crown" && f.support_government < r.support_ok) hostile.push_back(&f);
    std::stable_sort(hostile.begin(), hostile.end(), [](const sim::Faction* x, const sim::Faction* y) { return x->support_government < y->support_government; });
    for (std::size_t k = 0; k < hostile.size() && k < 2; ++k) {
        std::string causes, weights;
        int n = 0;
        for (const auto& [v, why] : sim::support_reasons(s, r, card.tag, hostile[k]->id)) {
            if (v >= 0 || n >= 3) continue;
            causes += (causes.empty() ? "" : ", ") + why;
            weights += (weights.empty() ? "" : ", ") + std::to_string(v / 10) + " punti";
            ++n;
        }
        if (!causes.empty()) crisis.rows.push_back({"Perché " + hostile[k]->name + " si oppone", causes, weights + " di sostegno", false});
    }
    if (p->revolution.active)
        crisis.rows.push_back({p->revolution.civil_war ? "Guerra civile" : "Rivolta", std::to_string(p->revolution.rebels) + " ribelli contro " + std::to_string(p->revolution.loyal) + " fedeli",
                               "da " + std::to_string(p->revolution.months) + " mesi", false});
    else if (!p->revolution.outcome.empty())
        crisis.rows.push_back({"Ultima rivolta", p->revolution.outcome, "conclusa il " + sim::format_it(sim::from_serial(p->revolution.ended)), false});
    tab.sections.push_back(std::move(crisis));
    // What happened lately.
    if (!p->history.empty()) {
        CardSection hist{"Avvenimenti recenti", {}};
        for (std::size_t k = 0; k < p->history.size() && k < 6; ++k) {
            const std::string& h = p->history[p->history.size() - 1 - k];
            hist.rows.push_back({h.substr(0, 10), h.size() > 11 ? h.substr(11) : h, "", false});
        }
        tab.sections.push_back(std::move(hist));
    }
    // Decisions of the state played, with what they will cost.
    if (card.tag == player) {
        CardSection dec{"Decisioni", {}};
        for (const sim::PoliticalDecision& d : sim::political_decisions(s, r, card.tag)) {
            tab.actions.push_back({"pol:" + d.id, d.label, d.enabled, d.reason});
            dec.rows.push_back({d.label, d.consequence, d.enabled ? "" : "non possibile: " + d.reason, false});
        }
        tab.sections.push_back(std::move(dec));
    }
    const auto rank = [](const CardSection& sec) {
        if (sec.title == "Persona selezionata" || sec.title.rfind("Famiglia ", 0) == 0) return 0;
        if (sec.title == "Crisi e rischi") return 1;
        if (sec.title == "Decisioni") return 2;
        if (sec.title == "Cambi di regime") return 2;
        if (sec.title == "Stato e governo") return 3;
        if (sec.title == "Governo") return 3;
        if (sec.title == "Società") return 4;
        if (sec.title == "Regime e istituzioni") return 5;
        if (sec.title == "Fazioni") return 7;
        if (sec.title == "Famiglie") return 8;
        if (sec.title == "Avvenimenti recenti") return 9;
        if (sec.title == "Cronologia politica") return 9;
        return 6;  // the institutions with their people
    };
    std::stable_sort(tab.sections.begin(), tab.sections.end(), [&](const CardSection& x, const CardSection& y) { return rank(x) < rank(y); });
    card.tabs.push_back(std::move(tab));
}

}  // namespace aeternum::game

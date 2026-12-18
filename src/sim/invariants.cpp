#include "sim/invariants.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

#include "sim/military.hpp"
#include "sim/rebels.hpp"
#include "sim/territory.hpp"
#include "sim/treaties.hpp"

namespace aeternum::sim {
namespace {

constexpr Money kMoneyMax = std::numeric_limits<Money>::max(), kMoneyMin = std::numeric_limits<Money>::min();

struct Report {
    std::vector<std::string> lines;
    std::size_t limit;
    void add(std::string line) {
        if (lines.size() < limit) lines.push_back(std::move(line));
    }
};

bool saturated(Money v) { return v == kMoneyMax || v == kMoneyMin; }

}  // namespace

std::vector<std::string> check_invariants(const GameState& s, std::size_t limit) {
    Report out{{}, limit};
    const auto money = [&](const std::string& what, Money v, bool may_be_negative) {
        if (saturated(v)) out.add(what + ": al limite di int64 (calcolo saturato)");
        else if (!may_be_negative && v < 0) out.add(what + " negativo: " + std::to_string(v));
    };
    // Currencies: rates and levels are divisors and factors of every conversion.
    for (const auto& [id, c] : s.currencies) {
        if (c.rate_micro <= 0) out.add("valuta " + id + ": cambio non positivo " + std::to_string(c.rate_micro));
        if (c.intrinsic_micro <= 0) out.add("valuta " + id + ": valore intrinseco non positivo");
        if (c.price_level <= 0) out.add("valuta " + id + ": livello dei prezzi non positivo");
        if (c.credibility < 0 || c.credibility > 1000) out.add("valuta " + id + ": credibilità fuori da 0-1000: " + std::to_string(c.credibility));
    }
    // States: the treasury may be negative (a deficit stays as arrears, docs/economy.md); the
    // private economy never; taxes are pending only during the day they are due.
    for (const auto& [tag, c] : s.countries) {
        if (!c.currency.empty() && !s.currencies.count(c.currency)) out.add(tag + ": valuta inesistente " + c.currency);
        money(tag + " tesoro", c.treasury, true);
        money(tag + " economia privata", c.private_money, !s.private_economy);
        money(tag + " capitale privato iniziale", c.private_start, false);
        if (c.tax_pending != 0) out.add(tag + ": tasse in sospeso tra un giorno e l'altro: " + std::to_string(c.tax_pending));
        for (const Money l : c.loans)
            if (l <= 0 || saturated(l)) out.add(tag + ": prestito non valido " + std::to_string(l));
        money(tag + " tasse non riscosse", c.last_month.uncollected, false);
        // In d.c. after two conversions (due and its uncollected part): one thousandth of rounding.
        if (c.last_month.uncollected > c.last_month.tax + 1) out.add(tag + ": tasse non riscosse oltre le dovute");
    }
    // Provinces and their goods: no negative quantity, nothing consumed or lacking beyond demand.
    for (const auto& [id, p] : s.provinces) {
        if (p.development < 0) out.add(id + ": sviluppo negativo");
        if (p.supply_permille < 0 || p.supply_permille > 1000) out.add(id + ": approvvigionamento fuori da 0-1000: " + std::to_string(p.supply_permille));
    }
    for (const auto& [id, pg] : s.province_goods)
        for (const auto& [g, f] : pg.goods) {
            const std::string w = id + " " + g;
            for (const auto& [name, q] : {std::pair<const char*, Quantity>{"scorta", f.stock}, {"prodotto", f.produced}, {"domanda", f.demand}, {"consumato", f.consumed},
                                          {"requisito", f.requisitioned}, {"comprato", f.bought}, {"venduto", f.sold}, {"mancante", f.unmet},
                                          {"deperito", f.spoiled}, {"importato", f.imported}, {"esportato", f.exported}})
                if (q < 0) out.add(w + ": " + name + " negativo " + std::to_string(q));
            if (f.consumed > f.demand) out.add(w + ": consumato oltre la domanda");
            if (f.unmet != f.demand - f.consumed) out.add(w + ": mancante diverso da domanda meno consumo");
            if (!pg.market.empty() && !s.markets.count(pg.market)) out.add(w + ": mercato inesistente " + pg.market);
        }
    for (const auto& [id, m] : s.markets) {
        if (!m.currency.empty() && !s.currencies.count(m.currency)) out.add("mercato " + id + ": valuta inesistente " + m.currency);
        for (const auto& [g, mg] : m.goods) {
            if (mg.price_micro <= 0) out.add("mercato " + id + " " + g + ": prezzo non positivo");
            if (mg.supply < 0 || mg.demand < 0 || mg.traded < 0 || mg.imported < 0 || mg.exported < 0) out.add("mercato " + id + " " + g + ": quantità negativa");
        }
    }
    for (const auto& [id, l] : s.trade_links)
        if (l.capacity < 0 || l.used < 0 || l.cost_micro < 0 || l.km < 0) out.add("collegamento " + id + ": valore negativo");
    // Merchants, loans between parties, contracts.
    for (const auto& [id, m] : s.merchants) {
        if (!m.currency.empty() && !s.currencies.count(m.currency)) out.add("mercante " + std::to_string(id) + ": valuta inesistente " + m.currency);
        money("mercante " + std::to_string(id) + " capitale", m.capital, false);
    }
    for (const auto& [id, l] : s.finance_loans) {
        const std::string w = "prestito " + std::to_string(id);
        money(w + " residuo", l.outstanding, false);
        money(w + " capitale", l.principal, false);
        money(w + " arretrati", l.arrears_interest, false);
        money(w + " arretrati di capitale", l.arrears_principal, false);
        if (!l.currency.empty() && !s.currencies.count(l.currency)) out.add(w + ": valuta inesistente " + l.currency);
    }
    for (const auto& [id, k] : s.contracts) {
        const std::string w = "contratto " + std::to_string(id);
        if (k.total < 0 || k.per_month < 0 || k.delivered < 0 || k.delivered > k.total) out.add(w + ": quantità non valide");
        if (k.price_micro <= 0) out.add(w + ": prezzo non positivo");
        if (!s.countries.count(k.buyer)) out.add(w + ": compratore inesistente " + k.buyer);
    }
    // Armies: men within the regiment, marching speeds finite and positive (the only doubles).
    // P1.1: a valid owner and place, supply 0-1000, no regiment in two armies, references that exist.
    // ED-3.2: discontent within its scale; movements of states that exist, with known provinces; civil wars of movements.
    for (const auto& [province, d] : s.discontent)
        if (d.value < 0 || d.value > 1000 || !s.campaign.provinces.count(province)) out.add("malcontento non valido in " + province);
    for (const auto& [id, m] : s.movements) {
        const std::string w = "movimento " + std::to_string(id);
        if (!s.campaign.nation(m.state)) out.add(w + ": Stato inesistente " + m.state);
        if (m.organization < 0 || m.organization > 1000 || m.support < 0 || m.support > 1000) out.add(w + ": organizzazione o sostegno fuori da 0-1000");
        for (const std::string& p : m.provinces)
            if (!s.campaign.provinces.count(p)) out.add(w + ": provincia inesistente " + p);
        if (m.civil_war != 0 && !s.civil_wars.count(m.civil_war)) out.add(w + ": guerra civile inesistente");
    }
    for (const auto& [id, c] : s.civil_wars)
        for (const std::uint64_t m : c.movements)
            if (!s.movements.count(m)) out.add("guerra civile " + std::to_string(id) + ": movimento inesistente");
    // ED-3.3: the registry of states. One entry per tag; owners and controllers are states that exist (or a side in arms);
    // a dissolved state holds nothing, fights no one and has no army; predecessors and successors point at each other;
    // a state founded in play has its identity, its institutions, a capital of its own and a recorded history of each province.
    {
        std::set<std::string> tags;
        for (const world::Nation& n : s.campaign.nations)
            if (!tags.insert(n.tag).second) out.add("Stato " + n.tag + " registrato due volte");
        auto dead = [&](const std::string& t) { return is_dissolved(s, t); };
        for (const auto& [id, p] : s.campaign.provinces) {
            if (!p.owner.empty() && (!s.campaign.nation(p.owner) || dead(p.owner))) out.add("provincia " + id + ": proprietario inesistente o dissolto " + p.owner);
            if (!p.controller.empty() && !movement_of_side(s, p.controller) && (!s.campaign.nation(p.controller) || dead(p.controller)))
                out.add("provincia " + id + ": controllore inesistente o dissolto " + p.controller);
        }
        for (const world::Relation& r : s.campaign.relations)
            if ((r.type == "war" || r.type == "alliance") && (dead(r.a) || dead(r.b))) out.add("relazione " + r.type + " con uno Stato dissolto: " + r.a + "-" + r.b);
        for (const WarRecord& w : s.war_records)
            if (dead(w.a) || dead(w.b) || !s.campaign.nation(w.a) || !s.campaign.nation(w.b)) out.add("guerra registrata con uno Stato inesistente o dissolto: " + w.a + "-" + w.b);
        for (const auto& [id, a] : s.armies)
            if (dead(a.owner)) out.add("esercito " + std::to_string(id) + " di uno Stato dissolto " + a.owner);
        std::uint64_t highest = 0;
        for (const auto& [tag, x] : s.identities) {
            for (const std::string& t : x.successors) {
                const auto o = s.identities.find(t);
                if (!s.campaign.nation(t) || o == s.identities.end()) out.add("Stato " + tag + ": successore inesistente " + t);
                else if (std::find(o->second.predecessors.begin(), o->second.predecessors.end(), tag) == o->second.predecessors.end())
                    out.add("Stato " + t + " successore di " + tag + " senza il predecessore");
            }
            if (x.dissolved != 0 && !x.dynamic && x.continuity == "continuing") out.add("Stato " + tag + " dissolto e insieme continuatore");
            if (!x.dynamic) continue;
            if (!s.campaign.nation(tag)) out.add("Stato dinamico " + tag + " senza voce nel registro");
            if (tag.size() > 1 && tag[0] == 'N' && std::all_of(tag.begin() + 1, tag.end(), [](char c) { return c >= '0' && c <= '9'; }))
                highest = std::max<std::uint64_t>(highest, std::stoull(tag.substr(1)));
            if (x.founded == 0) out.add("Stato dinamico " + tag + " senza data di fondazione");
            if (x.dissolved != 0) continue;
            if (!s.courts.count(tag) || (!s.polities.empty() && !s.polities.count(tag))) out.add("Stato dinamico " + tag + " senza governo");
            const world::Nation* n = s.campaign.nation(tag);
            bool held = false;
            for (const auto& [id, p] : s.campaign.provinces) {
                if (p.owner != tag) continue;
                held = true;
                const auto h = s.province_history.find(id);
                const bool recorded = h != s.province_history.end() &&
                                      (h->second.changes.size() >= kProvinceHistoryMax ||
                                       std::any_of(h->second.changes.begin(), h->second.changes.end(), [&](const ProvinceChange& c) { return c.kind == "owner" && c.to == tag; }));
                if (!recorded) out.add("provincia " + id + " di " + tag + " senza il trasferimento nella sua storia");
            }
            if (held && n) {
                const world::ProvinceState* cap = n->capital.empty() ? nullptr : s.campaign.state(n->capital);
                if (!cap || cap->owner != tag) out.add("Stato dinamico " + tag + ": capitale non sua " + n->capital);
            }
        }
        if (highest >= s.next_state_number) out.add("contatore degli Stati nuovi indietro rispetto ai tag usati");
    }
    std::set<std::uint64_t> regiments;
    for (const auto& [id, a] : s.armies) {
        const std::string w = "esercito " + std::to_string(id);
        if (!std::isfinite(a.km_per_day) || a.km_per_day <= 0) out.add(w + ": velocità non valida");
        // ED-3.2: or the side of a movement in arms.
        if (const RebelMovement* m = movement_of_side(s, a.owner)) {
            if (!m->armed()) out.add(w + ": esercito di un movimento non in armi " + a.owner);
        } else if (a.owner.empty() || !s.campaign.nation(a.owner)) {
            out.add(w + ": proprietario inesistente " + a.owner);
        }
        if (!s.campaign.provinces.count(a.province)) out.add(w + ": provincia inesistente " + a.province);
        if (a.supply_permille < 0 || a.supply_permille > 1000) out.add(w + ": rifornimento fuori da 0-1000");
        if (a.fatigue.level < 0 || a.fatigue.level > kFatigueMax) out.add(w + ": fatica fuori dalla scala");
        if (a.exposure.cold < 0 || a.exposure.cold > kExposureMax || a.exposure.heat < 0 || a.exposure.heat > kExposureMax) out.add(w + ": esposizione fuori dalla scala");
        if (a.battle != 0 && !s.battles.count(a.battle)) out.add(w + ": battaglia inesistente");
        if (a.commander != 0 && !s.commanders.count(a.commander)) out.add(w + ": comandante inesistente");
        for (const Regiment& r : a.regiments) {
            if (r.men < 0 || r.men > r.max_men) out.add(w + ": uomini fuori da 0-organico");
            if (!std::isfinite(r.km_per_day) || r.km_per_day <= 0) out.add(w + ": velocità di un reggimento non valida");
            if (!regiments.insert(r.id).second) out.add(w + ": reggimento " + std::to_string(r.id) + " in due eserciti");
        }
    }
    for (const auto& [id, b] : s.battles)
        for (const auto* side : {&b.attackers, &b.defenders})
            for (const std::uint64_t army : *side)
                if (!s.armies.count(army)) out.add("battaglia " + std::to_string(id) + ": esercito inesistente " + std::to_string(army));
    for (const auto& [p, o] : s.occupations) {
        if (!s.campaign.provinces.count(p)) out.add("occupazione di una provincia inesistente " + p);
        const RebelMovement* side = movement_of_side(s, o.tag);  // ED-3.2: a movement in arms besieges like a state
        if (o.tag.empty() || (!s.campaign.nation(o.tag) && !(side && side->armed()))) out.add("occupazione di " + p + ": Stato inesistente " + o.tag);
        if (o.days < 0 || o.progress < 0 || o.progress > 1000) out.add("occupazione di " + p + ": avanzamento fuori intervallo");
        if (o.progress_rest < 0 || o.progress_rest > 999 || o.garrison_losses < 0 || o.blockade_days < 0 || o.blockade_days > o.days ||
            (!o.fortified && (o.progress_rest != 0 || o.garrison_losses != 0 || o.blockade_days != 0)))
            out.add("occupazione di " + p + ": logoramento dell'assedio fuori intervallo (P1.3.2)");
        // P1.2.4: an owner frees its province, it never besieges it.
        if (const world::ProvinceState* ps = s.campaign.state(p); ps && o.fortified && ps->owner == o.tag)
            out.add("assedio di " + p + " da parte del suo proprietario " + o.tag + ": una liberazione non è un assedio");
        // P1.2.1: no occupation, siege or liberation outlives the war that justified it.
        if (s.campaign.provinces.count(p) && !occupation_sustained(s, p, o.tag)) out.add("occupazione di " + p + " da parte di " + o.tag + " senza una guerra che la giustifichi");
    }
    for (const auto& [p, from] : s.taken_from) {  // P1.2.1: a control taken in play lasts only with its war
        const world::ProvinceState* ps = s.campaign.state(p);
        if (!ps) {
            out.add("controllo di una provincia inesistente " + p);
            continue;
        }
        if (ps->controller.empty() || ps->controller == ps->owner || from.empty())
            out.add("controllo di " + p + ": provenienza registrata senza un controllore diverso dal proprietario");
        else if (!at_war(s, ps->controller, ps->owner) && !at_war(s, ps->controller, from))
            out.add("controllo di " + p + " da parte di " + ps->controller + " senza guerra con il proprietario " + ps->owner + " né con " + from);
    }
    // ED-3.5: the territorial chronology and the registry of claims agree with the provinces.
    {
        std::vector<std::string> territory;
        check_territory(s, territory);
        for (std::string& line : territory) out.add(std::move(line));
    }
    // ED-3.6: the diplomatic records agree with the campaign (alliances, truces, recognitions, claims of the treaties).
    {
        std::vector<std::string> diplomacy;
        check_diplomacy(s, diplomacy);
        for (std::string& line : diplomacy) out.add(std::move(line));
    }
    return out.lines;
}

InvariantMonitor::InvariantMonitor(const GameState& s) : last_month_(s.months_run) {
    for (const auto& [id, pg] : s.province_goods)
        for (const auto& [g, f] : pg.goods) stocks_[id][g] = f.stock;
}

std::vector<std::string> InvariantMonitor::observe(const GameState& s) {
    if (s.months_run == last_month_) return {};
    last_month_ = s.months_run;
    ++months_;
    std::vector<std::string> found = check_invariants(s);
    for (const auto& [id, pg] : s.province_goods)
        for (const auto& [g, f] : pg.goods) {
            Quantity& before = stocks_[id][g];
            const Quantity expected = before + f.produced + f.bought + f.imported - f.consumed - f.sold - f.exported - f.spoiled - f.foraged;  // P1.2.7: foraged
            if (expected != f.stock && found.size() < 50)
                found.push_back(id + " " + g + ": la merce non torna (attesa " + std::to_string(expected) + ", c'è " + std::to_string(f.stock) + ")");
            before = f.stock;
        }
    violations_ += static_cast<int>(found.size());
    return found;
}

}  // namespace aeternum::sim

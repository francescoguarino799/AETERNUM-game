#include "sim/invariants.hpp"

#include <cmath>
#include <limits>
#include <set>

#include "sim/military.hpp"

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
    std::set<std::uint64_t> regiments;
    for (const auto& [id, a] : s.armies) {
        const std::string w = "esercito " + std::to_string(id);
        if (!std::isfinite(a.km_per_day) || a.km_per_day <= 0) out.add(w + ": velocità non valida");
        if (a.owner.empty() || !s.campaign.nation(a.owner)) out.add(w + ": proprietario inesistente " + a.owner);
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
        if (o.tag.empty() || !s.campaign.nation(o.tag)) out.add("occupazione di " + p + ": Stato inesistente " + o.tag);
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

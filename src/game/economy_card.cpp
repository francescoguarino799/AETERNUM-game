#include "game/economy_card.hpp"
#include "game/war_card.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>

#include "sim/currency.hpp"
#include "sim/treaties.hpp"
#include "game/trade_policy_card.hpp"

namespace aeternum::game {

namespace {

// The rules (costs, income, interest) are in ducati di conto; treasuries and debts in each state's currency.
std::string ducats(sim::Money m) { return sim::format_money(m) + " d.c."; }

std::string signed_ducats(sim::Money m) { return (m >= 0 ? "+" : "") + ducats(m); }

std::string points(std::int64_t thousandths) {
    char b[16];
    std::snprintf(b, sizeof b, "%+.2f", static_cast<double>(thousandths) / 1000.0);
    return b;
}

std::string rate_text(std::int64_t micro) {
    char b[32];
    std::snprintf(b, sizeof b, "%.4f", static_cast<double>(micro) / 1e6);
    std::string out = b;
    std::replace(out.begin(), out.end(), '.', ',');
    return out;
}

}  // namespace

bool has_economy_tab(const StateCard& card, const sim::GameState& s) { return card.is_state && s.countries.count(card.tag) > 0; }

void add_economy_tab(StateCard& card, const sim::GameState& s, const sim::EconomyRules& r, const std::string& player, const std::string& province,
                     const sim::MilitaryRules* military, const sim::GoodsRules* goods, const sim::MerchantRules* merchants, const sim::TradeRules* trade,
                     const sim::TradeRoutes* routes) {
    if (!has_economy_tab(card, s)) return;
    const sim::CountryEconomy& c = s.countries.at(card.tag);
    const sim::Ledger l = sim::forecast(s, r, card.tag);
    const int held = sim::provinces_held(s, card.tag);
    CardTab tab{"Economia", {}, {}};

    const auto national = [&](sim::Money m) { return sim::format_national(s, card.tag, m); };
    const sim::Currency* currency = sim::currency_of(s, card.tag);
    // The rate is said with both currencies: 1 unit of the state's = rate ducati di conto.
    const std::string rate = currency ? "1 " + currency->symbol + " = " + rate_text(currency->rate_micro) + " d.c." : "";
    CardSection treasury{"Tesoro", {}};
    treasury.rows.push_back({"Tesoro", national(c.treasury),
                             currency ? "pari a " + ducats(sim::to_account(s, card.tag, c.treasury)) + " (ducati di conto) al cambio " + rate : "", false});
    if (currency) {
        std::string what = currency->status == "documented"
                               ? "moneta d'oro documentata, " + std::to_string(currency->fine_mg) + " mg di oro fino"
                               : (currency->status == "named" ? "nome storico; valore non documentato, cambio convenzionale"
                                                              : "nessuna valuta storica verificata: moneta di conto del gioco");
        treasury.rows.push_back({"Valuta", currency->name + " (" + currency->symbol + ")",
                                 what + "; cambio " + rate + ", credibilità " + std::to_string(currency->credibility / 10) + "%", false});
    }
    treasury.rows.push_back({"Bilancio del mese", signed_ducats(l.balance()), "previsione in ducati di conto con province, tasse, stabilità e debito attuali", false});
    if (!c.loans.empty())
        treasury.rows.push_back({"Debito", national(c.debt()), std::to_string(c.loans.size()) + " prestiti, interessi " + ducats(l.interest) + " al mese", false});
    if (c.history.size() >= 2) {
        const sim::MonthRecord& first = c.history.front();
        const sim::MonthRecord& last = c.history.back();
        treasury.rows.push_back({"Andamento", national(first.treasury) + " – " + national(last.treasury),
                                 "negli ultimi " + std::to_string(c.history.size()) + " mesi", false});
    }
    if (s.private_economy)
        treasury.rows.push_back({"Economia privata", national(c.private_money),
                                 "il denaro di produttori e consumatori delle province: incassa le vendite, paga gli acquisti, riceve le spese dello Stato; "
                                 "avviata con " + national(c.private_start) + " del tesoro",
                                 false});
    if (goods && c.trade_balance != 0)
        treasury.rows.push_back({"Commercio del mese", (c.trade_balance > 0 ? "+" : "") + national(c.trade_balance),
                                 s.private_economy ? "merci vendute meno merci comprate dalle province (economia privata)"
                                                   : "merci vendute meno merci comprate da altri Stati nei mercati regionali",
                                 false});
    if (c.bankruptcies > 0) treasury.rows.push_back({"Bancarotte", std::to_string(c.bankruptcies), "", false});
    if (!c.credit_open(s.today))
        treasury.rows.push_back({"Credito", "sospeso fino al " + sim::format_it(sim::from_serial(c.credit_until)),
                                 "dopo la bancarotta nessun banchiere presta; un disavanzo resta nel tesoro come arretrato", false});
    tab.sections.push_back(std::move(treasury));

    CardSection income{"Entrate e uscite del mese (ducati di conto)", {}};
    income.rows.push_back({"Tasse", signed_ducats(l.tax), s.private_economy ? "dovute: le paga l'economia privata, per quanto ha" : "", false});
    if (l.uncollected > 0)
        income.rows.push_back({"Tasse non riscosse", signed_ducats(-l.uncollected), "l'economia privata non aveva il denaro per pagarle: perse, non arretrate", false});
    income.rows.push_back({"Produzione", signed_ducats(l.production), "", false});
    income.rows.push_back({"Corte", signed_ducats(-l.court), "", false});
    income.rows.push_back({"Amministrazione", signed_ducats(-l.administration), std::to_string(held) + " province: ogni provincia costa di più quante più se ne governano", false});
    if (l.interest > 0) income.rows.push_back({"Interessi", signed_ducats(-l.interest), "", false});
    if (l.military > 0) income.rows.push_back({"Esercito", signed_ducats(-l.military), "mantenimento di reggimenti e comandanti", false});
    if (l.campaign > 0) income.rows.push_back({"Spese di campagna", signed_ducats(-l.campaign), "combustibile, vestiario, foraggio, acqua, trasporti, quartieri e preparazione comprati il mese scorso", false});
    if (l.war > 0) income.rows.push_back({"Guerra e ricostruzione", signed_ducats(-l.war), "terra bruciata eseguita, ricostruzione, provviste comprate dagli eserciti nelle città", false});
    if (l.reinforcement > 0)
        income.rows.push_back({"Rinforzi", signed_ducats(-l.reinforcement), "uomini sostituiti nei reggimenti, se il tesoro può pagarli", false});
    if (l.collection > 0) income.rows.push_back({"Riscossione", signed_ducats(-l.collection), "la parte delle tasse che resta agli esattori", false});
    if (l.upkeep > 0) income.rows.push_back({"Manutenzione", signed_ducats(-l.upkeep), "città, strade e porti dello sviluppo oltre la base", false});
    tab.sections.push_back(std::move(income));

    CardSection policy{"Governo dell'economia", {}};
    const sim::TaxLevel& tl = r.tax_levels[static_cast<std::size_t>(std::clamp(c.tax_level, 0, static_cast<int>(r.tax_levels.size()) - 1))];
    policy.rows.push_back({"Tasse", tl.name, "entrate ×" + points(tl.income_permille).substr(1) + ", stabilità " + points(tl.stability_monthly) + " al mese", false});
    policy.rows.push_back({"Stabilità", points(c.stability), "ogni punto cambia le entrate del " + std::to_string(r.income_per_stability_point_permille / 10) + "%", false});
    policy.rows.push_back({"Sviluppo", std::to_string(sim::total_development(s, card.tag)), "in " + std::to_string(held) + " province", false});
    const world::ProvinceState* sel = province.empty() ? nullptr : s.campaign.state(province);
    if (sel && sel->owner == card.tag) {
        const auto pe = s.provinces.find(province);
        if (pe != s.provinces.end()) {
            // Cost and return from the same rules the action applies (sim::investment_cost, sim::development_gain).
            const sim::Money cost = sim::investment_cost(s, r, province), gain = sim::development_gain(s, r, province);
            std::string note = "investire costa " + ducats(cost) + " e rende " + signed_ducats(gain) + " al mese";
            if (gain > 0) note += ": si ripaga in circa " + std::to_string((cost / gain + 11) / 12) + " anni";
            policy.rows.push_back({"Provincia scelta", province + ": sviluppo " + std::to_string(pe->second.development) + (pe->second.coastal ? ", costiera" : ""),
                                   note, false});
        }
    }
    tab.sections.push_back(std::move(policy));

    // Goods of the selected province (docs/goods.md): quantities in their units,
    // prices of its market in the market's currency and in ducati di conto.
    if (goods && sel && sel->owner == card.tag) {
        const auto pg = s.province_goods.find(province);
        const auto market = pg == s.province_goods.end() ? s.markets.end() : s.markets.find(pg->second.market);
        if (market != s.markets.end()) {
            const sim::Market& m = market->second;
            const std::string symbol = sim::format_amount(s, {0, m.currency}).substr(sim::format_money(0).size() + 1);
            CardSection section{"Merci di " + province, {}};
            section.rows.push_back({"Mercato", m.name, std::to_string(m.provinces.size()) + " province; prezzi in " + symbol, false});
            // Its links (docs/trade.md): how many, how many closed and why.
            int land = 0, sea = 0, war = 0, blockade = 0;
            for (const auto& [lid, link] : s.trade_links)
                if (link.a == m.id || link.b == m.id) {
                    (link.mode == "sea" ? sea : land) += 1;
                    war += link.closed == "war" ? 1 : 0;
                    blockade += link.closed == "blockade" ? 1 : 0;
                }
            if (land + sea > 0) {
                std::string closed = war + blockade == 0 ? "tutti aperti" : std::to_string(war + blockade) + " chiusi";
                if (war > 0) closed += ", " + std::to_string(war) + " per guerra";
                if (blockade > 0) closed += ", " + std::to_string(blockade) + " per blocco navale";
                section.rows.push_back({"Collegamenti", std::to_string(land) + " via terra, " + std::to_string(sea) + " via mare", closed, false});
            }
            for (const sim::GoodsRules::Good& g : goods->catalog) {
                const auto f = pg->second.goods.find(g.id);
                if (f == pg->second.goods.end()) continue;
                const sim::GoodFlow& x = f->second;
                if (x.produced == 0 && x.demand == 0 && x.stock == 0) continue;
                const auto q = [&](sim::Quantity v) { return sim::format_quantity(v); };
                const sim::Amount price = sim::nominal_price(s, m, g.id);
                const std::int64_t real = m.goods.count(g.id) ? m.goods.at(g.id).price_micro : 0;
                std::string tip = "domanda " + q(x.demand) + ", consumo " + q(x.consumed) + ", scorte " + q(x.stock) + " " + g.unit_plural;
                if (x.bought > 0) tip += "; comprate " + q(x.bought);
                if (x.sold > 0) tip += "; vendute " + q(x.sold);
                if (x.imported > 0) tip += "; importate da altri mercati " + q(x.imported);
                if (x.exported > 0) tip += "; esportate in altri mercati " + q(x.exported);
                if (x.unmet > 0) tip += "; mancano " + q(x.unmet);
                if (x.requisitioned > 0) tip += "; requisite dagli eserciti " + q(x.requisitioned);
                tip += ". Prezzo " + rate_text(price.value) + " " + symbol + " per " + g.unit + " (" + rate_text(real) + " d.c. reali)";
                const std::string balance = x.unmet > 0 ? ", carenza" : (x.stock > x.demand ? ", eccedenza" : "");
                section.rows.push_back({g.name, "prodotte " + q(x.produced) + " " + g.unit_plural + balance, tip, false});
                // A supply contract for what the people lack (docs/merchants.md), the player's only.
                if (merchants && trade && !player.empty() && player == card.tag && x.unmet > 0) {
                    const auto check = sim::can_sign_contract(s, *goods, *trade, *merchants, player, m.id, g.id, 12, routes);
                    tab.actions.push_back({"contract:" + m.id + ":" + g.id, "Contratto di fornitura: " + g.name + " per 12 mesi", check.ok, check.reason});
                }
            }
            const auto pe = s.provinces.find(province);
            if (pe != s.provinces.end() && pe->second.supply_permille < 1000)
                section.rows.push_back({"Approvvigionamento", std::to_string(pe->second.supply_permille / 10) + "% delle entrate",
                                        "beni essenziali mancati il mese scorso: tasse e produzione ridotte", false});
            tab.sections.push_back(std::move(section));
        }
    }

    // Land forces (docs/military.md): numbers from the simulation, costs from the rules.
    if (military) {
        CardSection forces{"Forze di terra", {}};
        const int ready = sim::regiments_of(s, card.tag), training = sim::regiments_in_training(s, card.tag), limit = sim::regiment_limit(s, r, card.tag);
        int men = 0, armies = 0;
        for (const auto& [id, a] : s.armies)
            if (a.owner == card.tag) {
                men += a.men();
                ++armies;
            }
        forces.rows.push_back({"Reggimenti", std::to_string(ready) + " in " + std::to_string(armies) + (armies == 1 ? " esercito" : " eserciti") + ", " +
                                                 std::to_string(training) + " in addestramento, limite " + std::to_string(limit),
                               std::to_string(men) + " uomini; un reggimento ogni 10 punti di sviluppo (popolazione non ancora simulata)", false});
        forces.rows.push_back({"Mantenimento", ducats(sim::military_upkeep(s, r, card.tag)) + " al mese", "reggimenti per tipo e comandanti", false});
        for (const auto& [id, t] : s.recruitments)
            if (t.owner == card.tag) {
                const sim::UnitType* u = military->unit(t.type);
                forces.rows.push_back({"In addestramento", (u ? u->name : t.type) + " a " + t.province,
                                       "pronta tra " + std::to_string(t.days_left) + (t.days_left == 1 ? " giorno" : " giorni") + "; pagati " + national(t.paid), false});
            }
        int commanders = 0, free = 0;
        for (const auto& [id, k] : s.commanders)
            if (k.owner == card.tag) {
                ++commanders;
                free += k.army == 0 ? 1 : 0;
            }
        forces.rows.push_back({"Comandanti", std::to_string(commanders) + ", di cui " + std::to_string(free) + " senza esercito",
                               "generati dalle regole: il dataset del " + s.campaign.start_date.substr(0, 4) + " non ne documenta", false});
        for (const sim::UnitType& u : military->units)
            if (const auto* cost = r.unit(u.id))
                forces.rows.push_back({u.name, u.available ? ducats(cost->recruit) + ", " + std::to_string(u.training_days) + " giorni" : "non disponibile",
                                       u.available ? "mantenimento " + ducats(cost->upkeep_monthly) + " al mese; " + std::to_string(u.men) + " uomini"
                                                   : u.unavailable_reason,
                                       !u.available});
        tab.sections.push_back(std::move(forces));
    }

    // Crises of this state, its merchants and its currency (docs/economy_integration.md):
    // the cause in words, how long, the measure now, when it ends and what helps.
    if (!s.crises.empty()) {
        CardSection crises{"Crisi economiche", {}};
        const std::string me = "state:" + card.tag;
        static const std::map<std::string, std::string> titles = {
            {"supply", "Approvvigionamento"}, {"financial", "Finanziaria"}, {"commercial", "Commerciale"}, {"monetary", "Monetaria"}};
        static const std::map<std::string, std::string> helps = {
            {"supply", "finisce dopo 3 mesi sotto il 10% di carenza; aiutano i contratti di fornitura, togliere i dazi sui beni essenziali, gli accordi commerciali"},
            {"financial", "finisce dopo 3 mesi senza arretrati; aiutano i rimborsi e nuovo capitale (un prestito dello Stato)"},
            {"commercial", "finisce quando il commercio torna all'80% della media di prima; aiutano la pace, revocare embarghi e dazi, gli accordi commerciali"},
            {"monetary", "finisce con credibilità almeno al 50% e prezzi sotto il 130%; aiutano meno debito e più stabilità"}};
        int recovered = 0;
        for (const auto& [id, k] : s.crises) {
            bool ours = k.subject == me;
            if (!ours && k.subject.rfind("merchant:", 0) == 0)
                if (const auto m = s.merchants.find(std::stoull(k.subject.substr(9))); m != s.merchants.end()) ours = m->second.state == card.tag;
            if (!ours && c.currency == k.subject) ours = true;
            if (!ours) continue;
            if (k.status != "active") {
                ++recovered;
                continue;
            }
            const std::string stage = k.kind == "financial" ? (k.stage == "insolvent" ? ", insolvenza" : ", rate in ritardo") : "";
            crises.rows.push_back({titles.count(k.kind) ? titles.at(k.kind) : k.kind,
                                   "da " + std::to_string(k.months + 1) + (k.months == 0 ? " mese" : " mesi") + stage,
                                   k.cause + ". " + (helps.count(k.kind) ? helps.at(k.kind) : ""), false});
        }
        if (crises.rows.empty() && recovered == 0) crises.rows.push_back({"Crisi", "nessuna", "", true});
        if (recovered > 0) crises.rows.push_back({"Superate", std::to_string(recovered), "crisi finite in questa partita", false});
        tab.sections.push_back(std::move(crises));
    }

    // Merchants, companies, loans and contracts of this state (docs/merchants.md).
    if (merchants && !s.merchants.empty()) {
        static const std::map<std::string, std::string> kinds = {{"house", "Casa mercantile"}, {"guild", "Gilda"}, {"company", "Compagnia"}};
        const auto dc = [](sim::Money m) { return sim::format_money(m) + " d.c."; };
        CardSection finance{"Mercanti e finanza", {}};
        int shown = 0, more = 0;
        const sim::Merchant* largest = nullptr;
        for (const auto& [id, m] : s.merchants) {
            if (m.state != card.tag || m.status != "active") continue;
            const sim::Money cash = sim::cash_of(s, sim::party_merchant(id));
            if (m.kind == "house" && (!largest || cash > sim::cash_of(s, sim::party_merchant(largest->id)))) largest = &m;
            if (shown >= 8) {
                ++more;
                continue;
            }
            ++shown;
            std::string tip = (m.kind == "house" ? "mercanti del mercato, un aggregato" : m.kind == "guild" ? std::to_string(m.members.size()) + " case associate"
                                                                                                             : "fondata dallo Stato, capitale proprio") +
                              std::string("; ultimo mese: comprato ") + dc(m.month.bought) + ", venduto " + dc(m.month.sold) + ", trasporto " + dc(m.month.transport) +
                              ", utile " + dc(m.month.profit()) + " in " + std::to_string(m.month.operations) + " operazioni; anno " + dc(m.year.profit()) +
                              ", totale " + dc(m.total.profit());
            if (const sim::Money debt = sim::debt_of(s, sim::party_merchant(id)); debt > 0) tip += "; debito " + dc(debt);
            if (m.month.unfunded > 0) tip += "; con più capitale avrebbe comprato altri " + dc(m.month.unfunded);
            if (m.credit_until != 0 && m.credit_until > s.today) tip += "; INSOLVENTE: nessun prestito fino al " + sim::format_it(sim::from_serial(m.credit_until));
            finance.rows.push_back({kinds.count(m.kind) ? kinds.at(m.kind) : m.kind, m.name + ": " + sim::format_amount(s, {m.capital, m.currency}), tip, false});
        }
        if (more > 0) finance.rows.push_back({"Altri", std::to_string(more) + " attori", "", false});
        if (shown == 0) finance.rows.push_back({"Mercanti", "nessun mercante di questo Stato", "le case nascono nei mercati dove lo Stato tiene più sviluppo", true});
        const auto ours = [&](const std::string& party) {
            if (party == sim::party_state(card.tag)) return true;
            if (party.rfind("merchant:", 0) != 0) return false;
            const auto it = s.merchants.find(std::stoull(party.substr(9)));
            return it != s.merchants.end() && it->second.state == card.tag;
        };
        for (const auto& [id, loan] : s.finance_loans) {
            if (loan.status != "active" && loan.status != "defaulted") continue;
            if (!ours(loan.lender) && !ours(loan.borrower)) continue;
            std::string tip = sim::format_amount(s, {loan.principal, loan.currency}) + " al " + std::to_string(loan.rate_permille / 10) + "% annuo, scadenza " +
                              sim::format_it(sim::from_serial(loan.maturity)) + "; pagati " + sim::format_amount(s, {loan.paid_principal, loan.currency}) + " di capitale e " +
                              sim::format_amount(s, {loan.paid_interest, loan.currency}) + " di interessi";
            if (loan.arrears_interest + loan.arrears_principal > 0) tip += "; ARRETRATI " + sim::format_amount(s, {loan.arrears_interest + loan.arrears_principal, loan.currency});
            finance.rows.push_back({"Prestito n. " + std::to_string(id), sim::party_name(s, loan.lender) + " → " + sim::party_name(s, loan.borrower) + ": residuo " +
                                                                              sim::format_amount(s, {loan.outstanding, loan.currency}) + (loan.status == "defaulted" ? ", INSOLVENTE" : ""),
                                    tip, loan.status == "defaulted"});
        }
        for (const auto& [id, k] : s.contracts) {
            if (k.buyer != card.tag || (k.status != "active" && k.status != "defaulted")) continue;
            const sim::GoodsRules::Good* g = goods ? goods->good(k.good) : nullptr;
            const std::string unit = g ? g->unit_plural : "unità";
            std::string tip = "fornitore " + (s.merchants.count(k.seller) ? s.merchants.at(k.seller).name : std::string("?")) + "; da " +
                              (s.markets.count(k.from) ? s.markets.at(k.from).name : k.from) + "; prezzo " + rate_text(k.price_micro) + " " +
                              sim::format_amount(s, {0, k.currency}).substr(sim::format_money(0).size() + 1) + " per unità; ultimo mese " +
                              sim::format_quantity(k.last_month) + " su " + sim::format_quantity(k.last_due) + "; fino al " + sim::format_it(sim::from_serial(k.end));
            if (k.shortfalls > 0) tip += "; IN RITARDO da " + std::to_string(k.shortfalls) + (k.shortfalls == 1 ? " mese" : " mesi");
            finance.rows.push_back({"Contratto n. " + std::to_string(id), (g ? g->name : k.good) + ": consegnate " + sim::format_quantity(k.delivered) + " su " +
                                                                                sim::format_quantity(k.total) + " " + unit + (k.status == "defaulted" ? ", INADEMPIUTO" : ""),
                                    tip, k.status == "defaulted"});
            if (!player.empty() && player == card.tag && k.status == "active")
                tab.actions.push_back({"cancel_contract:" + std::to_string(id), "Annulla il contratto n. " + std::to_string(id), true, ""});
        }
        tab.sections.push_back(std::move(finance));
        if (!player.empty() && player == card.tag) {
            const sim::Money capital = std::max(c.treasury / 10, sim::convert(s, {merchants->company_capital_min, ""}, c.currency)->value);
            const auto found = sim::can_found_company(s, *merchants, card.tag, capital);
            tab.actions.push_back({"company", "Fonda una compagnia di Stato (" + sim::format_national(s, card.tag, capital) + ")", found.ok, found.reason});
            if (largest) {
                const sim::Money amount = std::max<sim::Money>(1, c.treasury / 20);
                const auto loan = sim::can_lend(s, *merchants, sim::party_state(card.tag), sim::party_merchant(largest->id), amount);
                tab.actions.push_back({"lend:" + std::to_string(largest->id) + ":" + std::to_string(amount),
                                       "Presta " + sim::format_national(s, card.tag, amount) + " ai " + largest->name, loan.ok, loan.reason});
            }
        }
    }

    if (!player.empty() && player == card.tag) {
        for (int i = 0; i < static_cast<int>(r.tax_levels.size()); ++i) {
            const auto check = sim::can_set_tax_level(s, r, card.tag, i);
            tab.actions.push_back({"tax:" + std::to_string(i), "Tasse " + r.tax_levels[static_cast<std::size_t>(i)].name, check.ok, check.reason});
        }
        const auto loan = sim::can_take_loan(s, r, card.tag);
        const sim::Money size = sim::loan_size(s, r, card.tag);
        tab.actions.push_back({"loan", "Prestito di " + national(size) + " (interessi " + ducats(sim::monthly_interest(r, sim::to_account(s, card.tag, size))) + " al mese)",
                               loan.ok, loan.reason});
        const auto repay = sim::can_repay_loan(s, card.tag);
        tab.actions.push_back({"repay", "Rimborsa un prestito", repay.ok, repay.reason});
        if (sel && sel->owner == card.tag) {
            const auto invest = sim::can_invest(s, r, card.tag, province);
            tab.actions.push_back({"invest:" + province, "Investi nella provincia", invest.ok, invest.reason});
        } else {
            tab.actions.push_back({"invest:", "Investi nella provincia", false, "seleziona sulla mappa una provincia di questo Stato"});
        }
        if (military) {
            for (const sim::UnitType& u : military->units) {
                const auto* cost = r.unit(u.id);
                if (!cost) continue;
                const std::string label = "Recluta " + u.name + " (" + ducats(cost->recruit) + ")";
                if (sel && sel->owner == card.tag) {
                    const auto check = sim::can_recruit(s, r, *military, card.tag, province, u.id);
                    tab.actions.push_back({"recruit:" + province + ":" + u.id, label, check.ok, check.reason});
                } else {
                    tab.actions.push_back({"recruit::" + u.id, label, false, "seleziona sulla mappa una provincia di questo Stato"});
                }
            }
            int shown = 0;
            for (const auto& [id, t] : s.recruitments)
                if (t.owner == card.tag && shown++ < 3)
                    tab.actions.push_back({"cancel_recruit:" + std::to_string(id), "Annulla l'addestramento a " + t.province + " (rimborso " +
                                                                                       national(t.paid * r.recruitment_refund_permille / 1000) + ")",
                                           true, ""});
            const auto hire = sim::can_hire_commander(s, r, card.tag);
            tab.actions.push_back({"hire_commander", "Assumi un comandante (" + ducats(r.commander_hire_cost) + ")", hire.ok, hire.reason});
        }
    }
    card.tabs.push_back(std::move(tab));  // game::order_tabs puts it in its place
}

sim::ActionResult run_card_action(sim::GameState& s, const sim::EconomyRules& r, const std::string& player, const std::string& id,
                                  const sim::MilitaryRules* military, const sim::DiplomacyRules* diplomacy, const sim::MovementGraph* graph,
                                  const MarketRules* markets) {
    if (player.empty()) return {false, "nessuno Stato governato: scegline uno in «Nuova partita»"};
    if (is_war_action(id)) {  // E4.5
        if (!military) return {false, "regole militari non caricate (data/rules/military.json)"};
        return run_war_action(s, *military, diplomacy, graph, player, id);
    }
    if (id.rfind("tax:", 0) == 0) return sim::set_tax_level(s, r, player, std::stoi(id.substr(4)));
    if (id == "loan") return sim::take_loan(s, r, player);
    if (id == "repay") return sim::repay_loan(s, player);
    if (id.rfind("invest:", 0) == 0) return sim::invest_in_province(s, r, player, id.substr(7));
    const bool needs_military = id.rfind("recruit:", 0) == 0 || id.rfind("cancel_recruit:", 0) == 0 || id == "hire_commander" || id.rfind("war:", 0) == 0 ||
                                id.rfind("peace:", 0) == 0;
    if (needs_military && !military) return {false, "regole militari non caricate (data/rules/military.json)"};
    if (id.rfind("recruit:", 0) == 0) {  // recruit:<province>:<type>
        const std::string rest = id.substr(8);
        const std::size_t colon = rest.rfind(':');
        if (colon == std::string::npos) return {false, "azione incompleta: " + id};
        return sim::recruit(s, r, *military, player, rest.substr(0, colon), rest.substr(colon + 1));
    }
    if (id.rfind("cancel_recruit:", 0) == 0) {
        const std::uint64_t which = std::stoull(id.substr(15));
        const auto it = s.recruitments.find(which);
        if (it == s.recruitments.end() || it->second.owner != player) return {false, "addestramento inesistente"};
        return sim::cancel_recruitment(s, r, which);
    }
    if (id == "hire_commander") return sim::hire_commander(s, r, *military, player);
    if (id.rfind("war:", 0) == 0)
        return diplomacy ? sim::declare_war_on(s, *diplomacy, *military, player, id.substr(4)) : sim::declare_war(s, *military, player, id.substr(4));
    if (id.rfind("peace:", 0) == 0) return diplomacy ? sim::propose_peace(s, *diplomacy, player, id.substr(6)) : sim::make_peace(s, player, id.substr(6));
    if (id.rfind("embargo:", 0) == 0) return sim::declare_embargo(s, player, id.substr(8));
    if (markets && markets->policy) {
        bool handled = false;
        auto result = run_trade_policy_action(s, *markets->policy, player, id, handled);
        if (handled) return result;
    }
    // Merchants and finance (docs/merchants.md).
    if (markets && markets->merchants) {
        const sim::MerchantRules& mr = *markets->merchants;
        if (id == "company") {
            const sim::CountryEconomy& c = s.countries.at(player);
            const sim::Money capital = std::max(c.treasury / 10, sim::convert(s, {mr.company_capital_min, ""}, c.currency)->value);
            return sim::found_company(s, mr, player, capital);
        }
        if (id.rfind("lend:", 0) == 0) {  // lend:<merchant>:<amount>
            const auto colon = id.find(':', 5);
            if (colon == std::string::npos) return {false, "azione non valida"};
            return sim::lend(s, mr, sim::party_state(player), sim::party_merchant(std::stoull(id.substr(5, colon - 5))), std::stoll(id.substr(colon + 1)));
        }
        if (id.rfind("cancel_contract:", 0) == 0) return sim::cancel_contract(s, player, std::stoull(id.substr(16)));
        if (id.rfind("contract:", 0) == 0 && markets->goods && markets->trade) {  // contract:<market>:<good>
            const auto colon = id.rfind(':');
            return sim::sign_contract(s, *markets->goods, *markets->trade, mr, player, id.substr(9, colon - 9), id.substr(colon + 1), 12);
        }
    }
    if (id.rfind("unembargo:", 0) == 0) return sim::lift_embargo(s, player, id.substr(10));
    if (diplomacy) {
        if (id.rfind("ally:", 0) == 0) return sim::propose_alliance(s, *diplomacy, graph, player, id.substr(5));
        if (id.rfind("unally:", 0) == 0) return sim::break_alliance(s, *diplomacy, player, id.substr(7));
        if (id.rfind("gift:", 0) == 0) return sim::send_gift(s, *diplomacy, player, id.substr(5));
        if (id.rfind("pact:", 0) == 0) {  // pact:<tag>:<months>
            const std::string rest = id.substr(5);
            const auto colon = rest.find(':');
            if (colon == std::string::npos) return {false, "azione incompleta: " + id};
            return sim::propose_pact(s, *diplomacy, graph, player, rest.substr(0, colon), std::stoi(rest.substr(colon + 1)));
        }
        if (id.rfind("unpact:", 0) == 0) return sim::break_pact(s, *diplomacy, player, id.substr(7));
        if (id.rfind("marry:", 0) == 0) return sim::propose_marriage(s, *diplomacy, graph, player, id.substr(6));
        if (id.rfind("denounce:", 0) == 0) return sim::denounce(s, *diplomacy, player, id.substr(9));
        // ED-3.6: access, guarantees, recognition and a war that breaks a pact.
        const int access_months = diplomacy->treaties.access_months.empty() ? 60 : diplomacy->treaties.access_months.front();
        if (id.rfind("access_ask:", 0) == 0) return sim::request_access(s, *diplomacy, graph, player, id.substr(11), access_months);
        if (id.rfind("access_give:", 0) == 0) return sim::grant_access(s, *diplomacy, player, id.substr(12), access_months);
        if (id.rfind("access_revoke:", 0) == 0) return sim::revoke_access(s, *diplomacy, player, id.substr(14));
        if (id.rfind("guarantee:", 0) == 0) return sim::offer_guarantee(s, *diplomacy, graph, player, id.substr(10));
        if (id.rfind("guarantee_ask:", 0) == 0) return sim::request_guarantee(s, *diplomacy, graph, player, id.substr(14));
        if (id.rfind("unguarantee:", 0) == 0) return sim::withdraw_guarantee(s, *diplomacy, player, id.substr(12));
        if (id.rfind("recognize:", 0) == 0) return sim::grant_recognition(s, player, id.substr(10));
        if (id.rfind("unrecognize:", 0) == 0) return sim::withdraw_recognition(s, *diplomacy, player, id.substr(12));
        if (id.rfind("recognize_ask:", 0) == 0) return sim::request_recognition(s, *diplomacy, graph, player, id.substr(14));
        if (id.rfind("breakwar:", 0) == 0) {
            if (!military) return {false, "regole militari assenti"};
            return sim::declare_war_breaking(s, *diplomacy, *military, player, id.substr(9));
        }
        if (id.rfind("accept:", 0) == 0 || id.rfind("decline:", 0) == 0) {
            const bool accept = id[0] == 'a';
            const std::uint64_t which = std::stoull(id.substr(accept ? 7 : 8));
            const sim::Proposal* p = sim::find_proposal(s, which);
            if (!p || p->to != player) return {false, "proposta scaduta o non rivolta al nostro Stato"};
            return sim::answer_proposal(s, *diplomacy, graph, which, accept);
        }
    }
    return {false, "azione sconosciuta: " + id};
}

void add_war_tab(StateCard& card, const sim::GameState& s, const sim::MilitaryRules& military, const std::string& player, const sim::DiplomacyRules* diplomacy, const sim::MovementGraph* graph, const std::string& province) {
    if (!has_war_tab(card)) return;
    const auto t_start = std::chrono::steady_clock::now();  // phase 2.10: war_tab_laps
    CardTab tab{"Guerra", {}, {}};
    CardSection wars{"Guerre in corso", {}};
    for (const world::Relation& rel : s.campaign.relations) {
        if (rel.type != "war" || (rel.a != card.tag && rel.b != card.tag) || rel.a == rel.b) continue;
        const std::string other = rel.a == card.tag ? rel.b : rel.a;
        const world::Nation* n = s.campaign.nation(other);
        std::string note = (rel.since.empty() ? std::string("data d'inizio non nota") : "dal " + rel.since) +
                           (rel.status == "game" ? ", dichiarata nella partita" : ", dal dataset del " + s.campaign.start_date.substr(0, 4) + " (" + rel.status + ")");
        if (diplomacy) {
            const int score = sim::war_score(s, card.tag, other);
            note += "; punteggio " + std::string(score > 0 ? "+" : "") + std::to_string(score) + ", " + std::to_string(sim::war_months(s, card.tag, other)) + " mesi";
        }
        if (!rel.notes.empty() && rel.status == "game") note += "; " + rel.notes;
        wars.rows.push_back({"Contro", n ? n->name : other, note, false});
    }
    if (wars.rows.empty()) wars.rows.push_back({"Nessuna", "", "", true});
    tab.sections.push_back(std::move(wars));
    CardSection occupied{"Occupazioni", {}};
    for (const auto& [id, p] : s.campaign.provinces) {
        if (p.controller.empty() || p.controller == p.owner) continue;
        if (p.owner == card.tag) {
            const world::Nation* n = s.campaign.nation(p.controller);
            occupied.rows.push_back({id, "occupata da " + (n ? n->name : p.controller), "il proprietario resta lo stesso", false});
        } else if (p.controller == card.tag) {
            const world::Nation* n = s.campaign.nation(p.owner);
            occupied.rows.push_back({id, "occupata, di " + (n ? n->name : p.owner), "", false});
        }
    }
    if (!occupied.rows.empty()) tab.sections.push_back(std::move(occupied));
    if (!player.empty() && player != card.tag) {
        if (sim::at_war(s, player, card.tag)) {
            const auto peace = diplomacy ? sim::can_propose_peace(s, *diplomacy, player, card.tag) : sim::can_make_peace(s, player, card.tag);
            tab.actions.push_back({"peace:" + card.tag, diplomacy ? "Proponi pace bianca" : "Pace bianca", peace.ok, peace.reason});
        } else {
            const auto war = sim::can_declare_war(s, military, player, card.tag);
            std::string label = "Dichiara guerra";
            if (diplomacy) {
                const auto allies = sim::allies_of(s, card.tag);
                label += " (stabilità " + std::to_string(diplomacy->declaration_stability / 1000) + (allies.empty() ? "" : ", entrano " + std::to_string(allies.size()) + " alleati") + ")";
            }
            tab.actions.push_back({"war:" + card.tag, label, war.ok, war.reason});
        }
    }
    war_tab_laps_mut().ms[0] = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t_start).count();
    add_war_sections(tab, card.tag, s, military, player, graph, province, diplomacy);  // E4.5
    card.tabs.push_back(std::move(tab));
}

}  // namespace aeternum::game

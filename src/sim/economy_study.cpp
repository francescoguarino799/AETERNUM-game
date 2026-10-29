#include "sim/economy_study.hpp"

#include <algorithm>
#include <cstdio>
#include <set>
#include <sstream>

#include <nlohmann/json.hpp>

#include "sim/ai.hpp"

namespace aeternum::sim {

namespace {

// What a probe remembers of a state between two points of the month.
struct Snapshot {
    Money treasury = 0, debt = 0;
    std::size_t loans = 0;
    int bankruptcies = 0, development = 0;
};

struct Tracker {
    StateStudy study;
    Snapshot last;  // after the AI of the previous month (or the first day)
    Snapshot after_accounts;
};

Snapshot snapshot(const GameState& s, const std::string& tag) {
    Snapshot out;
    const CountryEconomy& c = s.countries.at(tag);
    out.treasury = c.treasury;
    out.debt = c.debt();
    out.loans = c.loans.size();
    out.bankruptcies = c.bankruptcies;
    out.development = total_development(s, tag);
    return out;
}

double money(Money m) { return static_cast<double>(m) / static_cast<double>(kDucat); }

std::string fmt(Money m) { return format_money(m); }

std::string months_text(double m) {
    if (m < 0) return "mai";
    char b[32];
    if (m >= 120) std::snprintf(b, sizeof b, "%.0f (%.0f anni)", m, m / 12.0);
    else std::snprintf(b, sizeof b, "%.0f", m);
    return b;
}

double median(std::vector<double> v) {
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
}

// Data that make a state a weak reference for balancing (no invented values:
// only what the campaign itself says).
std::vector<std::string> data_flags(const GameState& s, const world::Nation& n) {
    std::vector<std::string> flags;
    if (n.capital.empty()) flags.push_back("capitale non documentata (nessun bonus di capitale)");
    else if (const world::ProvinceState* p = s.campaign.state(n.capital); !p || p->owner != n.tag)
        flags.push_back("capitale in una provincia di un altro titolare");
    int held = 0, uncertain = 0;
    for (const auto& [id, p] : s.campaign.provinces) {
        if (p.owner != n.tag) continue;
        ++held;
        uncertain += p.uncertain() ? 1 : 0;
    }
    if (held > 0 && uncertain * 2 > held) flags.push_back(std::to_string(uncertain) + "/" + std::to_string(held) + " province con attribuzione incerta");
    if (n.confidence == "low") flags.push_back("confidenza bassa sull'entità");
    return flags;
}

}  // namespace

EconomyStudy run_economy_study(world::Campaign campaign, const std::string& scenario, const EconomyRules& rules, const world::WorldMap* map,
                               const StudyOptions& options) {
    Setup setup;
    setup.scenario = scenario;
    Simulation sim(std::move(campaign), setup);
    install_core_rules(sim);
    schedule_documented_events(sim);
    install_economy(sim, rules, map);

    // Every state with land is tracked; the sample is reported in detail.
    std::map<std::string, Tracker> trackers;
    const GameState& start = sim.state();
    const auto ledgers = forecast_all(start, rules);
    for (const auto& [tag, lh] : ledgers) {
        const world::Nation* n = start.campaign.nation(tag);
        if (!n) continue;
        Tracker t;
        t.study.tag = tag;
        t.study.name = n->name;
        t.study.provinces = lh.second;
        t.study.first_month = lh.first;
        t.study.treasury_start = start.countries.at(tag).treasury;
        t.study.development_start = total_development(start, tag);
        t.study.data_flags = data_flags(start, *n);
        // Cheapest investment of the state and what it brings back.
        Money best_cost = -1, best_gain = 0;
        for (const auto& [id, p] : start.campaign.provinces) {
            if (p.owner != tag) continue;
            const Money cost = investment_cost(start, rules, id);
            if (best_cost < 0 || cost < best_cost) {
                best_cost = cost;
                best_gain = development_gain(start, rules, id);
            }
        }
        t.study.cheapest_investment = std::max<Money>(best_cost, 0);
        t.study.gain_per_point = best_gain;
        t.study.payback_months = best_gain > 0 ? money(best_cost) / money(best_gain) : -1;
        const Money missing = best_cost - t.study.treasury_start;
        const Money balance = lh.first.balance();
        t.study.months_to_afford = missing <= 0 ? 0 : (balance > 0 ? money(missing) / money(balance) : -1);
        t.last = snapshot(start, tag);
        trackers.emplace(tag, std::move(t));
    }

    int month = 0;
    // Probe 1: right after the accounts close (monthly systems run in the order added).
    sim.add_system("study_after_accounts", Phase::Monthly, [&](GameState& s, Rng&) {
        ++month;
        for (auto& [tag, t] : trackers) {
            const Snapshot now = snapshot(s, tag);
            const Ledger& l = s.countries.at(tag).last_month;
            StateStudy& st = t.study;
            st.interest_paid += l.interest;
            st.deficit_months += l.balance() < 0 ? 1 : 0;
            if (now.bankruptcies > t.last.bankruptcies) {
                st.bankruptcies += now.bankruptcies - t.last.bankruptcies;
            } else {
                const Money forced = now.debt - t.last.debt;
                if (forced < 0) st.anomalies.push_back("mese " + std::to_string(month) + ": debito diminuito durante la chiusura dei conti");
                if (now.loans > t.last.loans) {
                    st.forced_loans += static_cast<int>(now.loans - t.last.loans);
                    st.forced_borrowed += forced;
                }
                const Money expected = t.last.treasury + l.balance() + std::max<Money>(forced, 0);
                if (expected != now.treasury)
                    st.anomalies.push_back("mese " + std::to_string(month) + ": tesoro " + fmt(now.treasury) + " invece di " + fmt(expected));
            }
            if (now.development != t.last.development)
                st.anomalies.push_back("mese " + std::to_string(month) + ": sviluppo cambiato durante la chiusura dei conti");
            t.after_accounts = now;
            if (options.checkpoints.end() != std::find(options.checkpoints.begin(), options.checkpoints.end(), month)) st.ledger_at[month] = l;
        }
    });
    install_economic_ai(sim, rules);
    // Probe 2: after the AI (repayments and investments; the AI never borrows).
    sim.add_system("study_after_ai", Phase::Monthly, [&](GameState& s, Rng&) {
        for (auto& [tag, t] : trackers) {
            const Snapshot now = snapshot(s, tag);
            StateStudy& st = t.study;
            const Money repaid = t.after_accounts.debt - now.debt;
            const Money spent = t.after_accounts.treasury - repaid - now.treasury;
            const int points = now.development - t.after_accounts.development;
            if (repaid < 0) st.anomalies.push_back("mese " + std::to_string(month) + ": l'IA ha aumentato il debito");
            if (spent < 0) st.anomalies.push_back("mese " + std::to_string(month) + ": denaro comparso durante le decisioni dell'IA");
            if (points > 0 && spent <= 0) st.anomalies.push_back("mese " + std::to_string(month) + ": sviluppo senza spesa");
            st.repaid += repaid;
            st.invest_spent += spent;
            st.investments += points;
            if (now.treasury < 0) st.anomalies.push_back("mese " + std::to_string(month) + ": tesoro negativo dopo la chiusura");
            st.debt_max = std::max(st.debt_max, now.debt);
            if (std::find(options.checkpoints.begin(), options.checkpoints.end(), month) != options.checkpoints.end()) st.treasury_at[month] = now.treasury;
            t.last = now;
        }
    });

    const Date d0 = sim.state().date();
    const int target = to_serial(Date{d0.year + (d0.month - 1 + options.months) / 12, (d0.month - 1 + options.months) % 12 + 1, 1});
    sim.advance(target - sim.state().today);

    EconomyStudy out;
    out.months = month;
    out.end_date = format_iso(sim.state().date());
    out.checksum = sim.checksum();
    std::vector<double> paybacks, afford;
    for (auto& [tag, t] : trackers) {
        StateStudy& st = t.study;
        const CountryEconomy& c = sim.state().countries.at(tag);
        st.loans_end = static_cast<int>(c.loans.size());
        st.debt_end = c.debt();
        st.development_end = total_development(sim.state(), tag);
        ++out.states;
        out.states_in_debt += st.debt_end > 0 ? 1 : 0;
        out.states_bankrupt += st.bankruptcies > 0 ? 1 : 0;
        out.states_with_deficit += st.deficit_months > 0 ? 1 : 0;
        out.states_investing += st.investments > 0 ? 1 : 0;
        out.states_unaffordable_start += st.treasury_start < st.cheapest_investment ? 1 : 0;
        out.anomalies += static_cast<int>(st.anomalies.size());
        out.investments += st.investments;
        out.development_start += st.development_start;
        out.development_end += st.development_end;
        out.treasury_start += st.treasury_start;
        out.treasury_end += c.treasury;
        out.debt_end += st.debt_end;
        paybacks.push_back(st.payback_months < 0 ? 1e9 : st.payback_months);
        afford.push_back(st.months_to_afford < 0 ? 1e9 : st.months_to_afford);
    }
    out.median_payback_months = median(paybacks);
    out.median_months_to_afford = median(afford);

    // The sample: chosen from the first day, deterministic (ties by tag).
    std::vector<const StateStudy*> all;
    for (const auto& [tag, t] : trackers) all.push_back(&t.study);
    auto by = [&](auto key) {
        std::vector<const StateStudy*> v = all;
        std::stable_sort(v.begin(), v.end(), [&](const StateStudy* a, const StateStudy* b) { return key(a) < key(b); });
        return v;
    };
    std::map<std::string, std::vector<std::string>> roles;
    std::vector<std::string> order;
    auto take = [&](const StateStudy* st, const std::string& role) {
        if (!roles.count(st->tag)) order.push_back(st->tag);
        roles[st->tag].push_back(role);
    };
    const auto income = by([](const StateStudy* s) { return -s->first_month.income(); });
    for (std::size_t i = 0; i < 3 && i < income.size(); ++i) take(income[i], "entrate più alte");
    for (std::size_t i = 0; i < 3 && income.size() > 6; ++i) take(income[income.size() / 2 - 1 + i], "dimensione intermedia");
    for (std::size_t i = 0; i < 3 && i < income.size(); ++i) take(income[income.size() - 1 - i], "piccolo Stato");
    auto first_new = [&](const std::vector<const StateStudy*>& v, const std::string& role) {
        for (const StateStudy* s : v)
            if (!roles.count(s->tag)) return take(s, role);
        if (!v.empty()) take(v.front(), role);
    };
    first_new(by([](const StateStudy* s) { return s->treasury_start; }), "tesoro iniziale minimo");
    first_new(by([](const StateStudy* s) { return -money(s->first_month.expenses()) / std::max(0.001, money(s->first_month.income())); }),
              "costi alti rispetto alle entrate");
    first_new(by([](const StateStudy* s) { return money(s->first_month.balance()) / std::max(0.001, money(s->first_month.income())); }),
              "margine più basso (rischio di deficit)");
    // Only when some state really went into deficit: otherwise the role would be a label on an arbitrary state.
    const auto deficit = by([](const StateStudy* s) { return -static_cast<double>(s->deficit_months + 100 * s->bankruptcies + s->forced_loans); });
    if (!deficit.empty() && deficit.front()->deficit_months + deficit.front()->bankruptcies + deficit.front()->forced_loans > 0)
        first_new(deficit, "più mesi in deficit nella simulazione");
    for (const std::string& tag : options.extra_tags)
        if (trackers.count(tag)) take(&trackers.at(tag).study, "riferimento della fase precedente");
    if (!options.tags.empty()) {
        order.clear();
        for (const std::string& tag : options.tags) {
            if (!trackers.count(tag)) continue;
            order.push_back(tag);
            roles[tag].push_back("campione fissato");
        }
    }
    for (const std::string& tag : order) {
        StateStudy st = trackers.at(tag).study;
        st.roles = roles[tag];
        out.sample.push_back(std::move(st));
    }
    return out;
}

std::vector<PlayerPolicy> standard_policies(const EconomyRules& rules) {
    std::vector<PlayerPolicy> out;
    for (int level = 0; level < static_cast<int>(rules.tax_levels.size()); ++level)
        out.push_back({"tasse " + rules.tax_levels[static_cast<std::size_t>(level)].name, level, false, false, false});
    out.push_back({"tasse Normali, investe i risparmi", 1, false, true, false});
    out.push_back({"prestiti al massimo, poi rimborsa", 1, true, false, true});
    out.push_back({"prestiti al massimo per investire, poi rimborsa", 1, true, true, true});
    return out;
}

namespace {

// The player's cheapest investment, ties by province id.
std::string cheapest_province(const GameState& s, const EconomyRules& r, const std::string& tag) {
    std::string best;
    Money cost = 0;
    for (const auto& [id, p] : s.campaign.provinces) {
        if (p.owner != tag || !can_invest(s, r, tag, id).ok) continue;
        const Money c = investment_cost(s, r, id);
        if (best.empty() || c < cost) {
            best = id;
            cost = c;
        }
    }
    return best;
}

void act(GameState& s, const EconomyRules& r, const std::string& tag, const PlayerPolicy& p, int& investments) {
    if (p.repay)
        while (can_repay_loan(s, tag).ok) repay_loan(s, tag, false);
    if (p.invest)
        for (std::string id = cheapest_province(s, r, tag); !id.empty(); id = cheapest_province(s, r, tag)) {
            if (!invest_in_province(s, r, tag, id, false).ok) break;
            ++investments;
        }
}

}  // namespace

PolicyResult run_player_policy(world::Campaign campaign, const std::string& scenario, const EconomyRules& rules, const world::WorldMap* map,
                               const std::string& tag, const PlayerPolicy& policy, int months, const std::vector<int>& checkpoints) {
    Setup setup;
    setup.scenario = scenario;
    setup.player = tag;
    Simulation sim(std::move(campaign), setup);
    install_core_rules(sim);
    schedule_documented_events(sim);
    install_economy(sim, rules, map);
    PolicyResult out;
    out.tag = tag;
    out.policy = policy.name;
    GameState& s0 = sim.state();
    if (!s0.countries.count(tag)) return out;
    if (policy.tax_level != s0.countries.at(tag).tax_level) set_tax_level(s0, rules, tag, policy.tax_level, false);
    if (policy.borrow_at_start)
        while (can_take_loan(s0, rules, tag).ok) take_loan(s0, rules, tag, false);
    if (policy.invest) {
        PlayerPolicy first = policy;
        first.repay = false;  // the loans are taken to invest
        act(s0, rules, tag, first, out.investments);
    }
    auto record = [&](const GameState& s, int month) {
        const CountryEconomy& c = s.countries.at(tag);
        out.treasury_at[month] = c.treasury;
        out.debt_at[month] = c.debt();
        out.development_at[month] = total_development(s, tag);
        out.stability_at[month] = c.stability;
    };
    record(s0, 0);
    int month = 0;
    std::size_t loans = s0.countries.at(tag).loans.size();
    int bankruptcies = 0;
    sim.add_system("policy", Phase::Monthly, [&](GameState& s, Rng&) {
        ++month;
        CountryEconomy& c = s.countries.at(tag);
        out.interest_paid += c.last_month.interest;
        out.income_total += c.last_month.income();
        out.deficit_months += c.last_month.balance() < 0 ? 1 : 0;
        if (c.bankruptcies > bankruptcies) out.bankruptcies += c.bankruptcies - bankruptcies;
        else if (c.loans.size() > loans) out.forced_loans += static_cast<int>(c.loans.size() - loans);
        bankruptcies = c.bankruptcies;
        act(s, rules, tag, policy, out.investments);
        loans = s.countries.at(tag).loans.size();
        if (std::find(checkpoints.begin(), checkpoints.end(), month) != checkpoints.end()) record(s, month);
    });
    install_economic_ai(sim, rules);
    const Date d0 = sim.state().date();
    sim.advance(to_serial(Date{d0.year + (d0.month - 1 + months) / 12, (d0.month - 1 + months) % 12 + 1, 1}) - sim.state().today);
    return out;
}

std::string study_markdown(const EconomyStudy& st, const std::vector<PolicyResult>& policies, const std::string& title) {
    std::ostringstream o;
    o << "# " << title << "\n\n";
    o << "Generato da `aeternum_sim economy` (`src/sim/economy_study.*`): " << st.months << " mesi, fino al " << st.end_date
      << ", IA economica attiva per tutti gli Stati (nessun giocatore), checksum `" << std::hex << st.checksum << std::dec << "`.\n\n";
    o << "## Tutti gli Stati con territorio (" << st.states << ")\n\n| Misura | Valore |\n|---|---:|\n";
    o << "| Tesoro complessivo all'inizio | " << fmt(st.treasury_start) << " |\n";
    o << "| Tesoro complessivo alla fine | " << fmt(st.treasury_end) << " |\n";
    o << "| Debito complessivo alla fine | " << fmt(st.debt_end) << " |\n";
    o << "| Sviluppo complessivo inizio → fine | " << st.development_start << " → " << st.development_end << " |\n";
    o << "| Punti di sviluppo comprati | " << st.investments << " |\n";
    o << "| Stati che hanno investito | " << st.states_investing << " |\n";
    o << "| Stati che non possono permettersi il primo investimento al primo giorno | " << st.states_unaffordable_start << " |\n";
    o << "| Rientro mediano dell'investimento più economico (mesi) | " << months_text(st.median_payback_months) << " |\n";
    o << "| Attesa mediana per permetterselo (mesi) | " << months_text(st.median_months_to_afford) << " |\n";
    o << "| Stati con almeno un mese in deficit | " << st.states_with_deficit << " |\n";
    o << "| Stati indebitati alla fine | " << st.states_in_debt << " |\n";
    o << "| Stati andati in bancarotta | " << st.states_bankrupt << " |\n";
    o << "| Anomalie contabili | " << st.anomalies << " |\n\n";
    o << "## Campione\n\n";
    o << "| Stato | Ruolo | Prov. | Tesoro iniziale | Entrate/mese (tasse + produzione) | Uscite/mese (corte + amm. + interessi) | Saldo/mese |";
    for (const auto& [m, t] : st.sample.empty() ? std::map<int, Money>{} : st.sample.front().treasury_at) o << " Tesoro " << m << " m |";
    o << "\n|---|---|---:|---:|---:|---:|---:|";
    for (std::size_t i = 0; i < (st.sample.empty() ? 0 : st.sample.front().treasury_at.size()); ++i) o << "---:|";
    o << "\n";
    for (const StateStudy& s : st.sample) {
        const Ledger& l = s.first_month;
        o << "| " << s.name << " (" << s.tag << ") | ";
        for (std::size_t i = 0; i < s.roles.size(); ++i) o << (i ? "; " : "") << s.roles[i];
        o << " | " << s.provinces << " | " << fmt(s.treasury_start) << " | " << fmt(l.income()) << " (" << fmt(l.tax) << " + " << fmt(l.production) << ") | "
          << fmt(l.expenses()) << " (" << fmt(l.court) << " + " << fmt(l.administration) << " + " << fmt(l.interest) << ") | " << fmt(l.balance()) << " |";
        for (const auto& [m, t] : s.treasury_at) o << " " << fmt(t) << " |";
        o << "\n";
    }
    o << "\n| Stato | Sviluppo inizio → fine | Investimento più economico | Rende al mese | Rientro (mesi) | Attesa per permetterselo (mesi) | Investimenti | Spesi | "
         "Prestiti forzati | Interessi pagati | Rimborsati | Debito finale (max) | Mesi in deficit | Bancarotte | Anomalie |\n"
         "|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|\n";
    for (const StateStudy& s : st.sample) {
        o << "| " << s.tag << " | " << s.development_start << " → " << s.development_end << " | " << fmt(s.cheapest_investment) << " | " << fmt(s.gain_per_point)
          << " | " << months_text(s.payback_months) << " | " << months_text(s.months_to_afford) << " | " << s.investments << " | " << fmt(s.invest_spent) << " | "
          << s.forced_loans << " (" << fmt(s.forced_borrowed) << ") | " << fmt(s.interest_paid) << " | " << fmt(s.repaid) << " | " << fmt(s.debt_end) << " ("
          << fmt(s.debt_max) << ") | " << s.deficit_months << " | " << s.bankruptcies << " | " << s.anomalies.size() << " |\n";
    }
    bool flagged = false;
    for (const StateStudy& s : st.sample) {
        if (s.data_flags.empty() && s.anomalies.empty()) continue;
        if (!flagged) o << "\n## Dati deboli e anomalie del campione\n\n";
        flagged = true;
        o << "- **" << s.tag << "**: ";
        for (std::size_t i = 0; i < s.data_flags.size(); ++i) o << (i ? "; " : "") << s.data_flags[i];
        for (std::size_t i = 0; i < s.anomalies.size() && i < 5; ++i) o << (i || !s.data_flags.empty() ? "; " : "") << s.anomalies[i];
        o << "\n";
    }
    if (!policies.empty()) {
        o << "\n## Decisioni del giocatore: politiche fisse\n\nLo Stato è governato dal giocatore (l'IA non lo tocca) e segue sempre la stessa "
             "politica. Patrimonio = tesoro − debito.\n\n| Stato | Politica |";
        const auto& months = policies.front().treasury_at;
        for (const auto& [m, t] : months)
            if (m > 0) o << " Patrimonio " << m << " m |";
        o << " Sviluppo finale | Stabilità finale | Entrate totali | Interessi pagati | Mesi in deficit | Prestiti forzati | Bancarotte |\n|---|---|";
        for (const auto& [m, t] : months)
            if (m > 0) o << "---:|";
        o << "---:|---:|---:|---:|---:|---:|---:|\n";
        for (const PolicyResult& p : policies) {
            o << "| " << p.tag << " | " << p.policy << " |";
            for (const auto& [m, t] : p.treasury_at)
                if (m > 0) o << " " << fmt(p.net_worth(m)) << " |";
            char stab[16];
            std::snprintf(stab, sizeof stab, "%+.2f", static_cast<double>(p.stability_at.rbegin()->second) / 1000.0);
            o << " " << p.development_at.rbegin()->second << " | " << stab << " | " << fmt(p.income_total) << " | " << fmt(p.interest_paid) << " | "
              << p.deficit_months << " | " << p.forced_loans << " | " << p.bankruptcies << " |\n";
        }
    }
    o << "\nImporti in ducati. «Rientro»: costo dell'investimento più economico diviso per ciò che il punto di sviluppo aggiunge al saldo "
         "mensile (`development_gain`); «mai» se non rende nulla. Gli Stati con dati deboli restano nel campione ma non sono un riferimento definitivo.\n";
    return o.str();
}

std::string study_json(const EconomyStudy& st, const std::vector<PolicyResult>& policies) {
    using nlohmann::json;
    json j;
    j["months"] = st.months;
    j["end_date"] = st.end_date;
    j["checksum"] = st.checksum;
    j["all_states"] = {{"states", st.states},
                       {"in_debt", st.states_in_debt},
                       {"bankrupt", st.states_bankrupt},
                       {"with_deficit", st.states_with_deficit},
                       {"investing", st.states_investing},
                       {"unaffordable_at_start", st.states_unaffordable_start},
                       {"anomalies", st.anomalies},
                       {"development_points_bought", st.investments},
                       {"development_start", st.development_start},
                       {"development_end", st.development_end},
                       {"treasury_start", money(st.treasury_start)},
                       {"treasury_end", money(st.treasury_end)},
                       {"debt_end", money(st.debt_end)},
                       {"median_payback_months", st.median_payback_months},
                       {"median_months_to_afford", st.median_months_to_afford}};
    json sample = json::array();
    for (const StateStudy& s : st.sample) {
        json treasury = json::object();
        for (const auto& [m, t] : s.treasury_at) treasury[std::to_string(m)] = money(t);
        sample.push_back({{"tag", s.tag},
                          {"name", s.name},
                          {"roles", s.roles},
                          {"data_flags", s.data_flags},
                          {"provinces", s.provinces},
                          {"development", {s.development_start, s.development_end}},
                          {"treasury_start", money(s.treasury_start)},
                          {"first_month", {{"tax", money(s.first_month.tax)},
                                           {"production", money(s.first_month.production)},
                                           {"court", money(s.first_month.court)},
                                           {"administration", money(s.first_month.administration)},
                                           {"interest", money(s.first_month.interest)},
                                           {"balance", money(s.first_month.balance())}}},
                          {"treasury_at_month", treasury},
                          {"cheapest_investment", money(s.cheapest_investment)},
                          {"gain_per_point_monthly", money(s.gain_per_point)},
                          {"payback_months", s.payback_months},
                          {"months_to_afford", s.months_to_afford},
                          {"investments", s.investments},
                          {"invest_spent", money(s.invest_spent)},
                          {"forced_loans", s.forced_loans},
                          {"forced_borrowed", money(s.forced_borrowed)},
                          {"interest_paid", money(s.interest_paid)},
                          {"repaid", money(s.repaid)},
                          {"loans_end", s.loans_end},
                          {"debt_end", money(s.debt_end)},
                          {"debt_max", money(s.debt_max)},
                          {"deficit_months", s.deficit_months},
                          {"bankruptcies", s.bankruptcies},
                          {"anomalies", s.anomalies}});
    }
    j["sample"] = sample;
    json pol = json::array();
    for (const PolicyResult& p : policies) {
        json worth = json::object(), dev = json::object();
        for (const auto& [m, t] : p.treasury_at) worth[std::to_string(m)] = money(p.net_worth(m));
        for (const auto& [m, d] : p.development_at) dev[std::to_string(m)] = d;
        pol.push_back({{"tag", p.tag},
                       {"policy", p.policy},
                       {"net_worth_at_month", worth},
                       {"development_at_month", dev},
                       {"final_stability", static_cast<double>(p.stability_at.rbegin()->second) / 1000.0},
                       {"income_total", money(p.income_total)},
                       {"interest_paid", money(p.interest_paid)},
                       {"deficit_months", p.deficit_months},
                       {"forced_loans", p.forced_loans},
                       {"bankruptcies", p.bankruptcies},
                       {"investments", p.investments}});
    }
    j["player_policies"] = pol;
    return j.dump(2) + "\n";
}

}  // namespace aeternum::sim

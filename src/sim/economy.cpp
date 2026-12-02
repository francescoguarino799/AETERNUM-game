#include "sim/economy.hpp"
#include "sim/war_city.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>

#include <nlohmann/json.hpp>

#include "sim/numbers.hpp"
#include "sim/currency.hpp"

namespace aeternum::sim {

namespace {

using nlohmann::json;

std::int64_t milli(double v) { return scaled_rule_value(v, 1000.0); }

// a * b / 1000 with rounding to the nearest thousandth. The product is taken in 128 bits and
// the result saturates at the limits of int64, like muldiv (P0.3.5: before, a product beyond
// int64 was undefined behaviour); within the limits the result is the same as before.
std::int64_t mul(std::int64_t a, std::int64_t permille) {
    __extension__ typedef __int128 Wide;
    const Wide p = static_cast<Wide>(a) * permille;
    const Wide q = (p >= 0 ? p + 500 : p - 500) / 1000;
    constexpr Wide hi = std::numeric_limits<std::int64_t>::max(), lo = std::numeric_limits<std::int64_t>::min();
    return static_cast<std::int64_t>(q > hi ? hi : q < lo ? lo : q);
}

bool alive(const GameState& s, const std::string& tag) { return provinces_held(s, tag) > 0; }

const TaxLevel& tax_level_of(const EconomyRules& r, const CountryEconomy& c);
void apply_reinforcements(GameState& s, const EconomyRules& r, const std::string& tag);

void close_month(GameState& s, const EconomyRules& r) {
    const auto all = forecast_all(s, r);  // one pass over the provinces for every state
    for (auto& [tag, c] : s.countries) {
        const auto it = all.find(tag);
        if (it == all.end()) continue;  // no province: no accounts this month
        Ledger l = it->second.first;  // in ducati di conto, the unit of the rules
        // Reinforcements only when the treasury can pay for them; otherwise none this month.
        if (l.reinforcement > 0 && c.treasury + to_national(s, tag, l.balance()) < 0) l.reinforcement = 0;
        if (l.reinforcement > 0) apply_reinforcements(s, r, tag);
        c.last_month = l;
        // E4.4: what the armies bought is paid now, once; what is on the bill stays to be read.
        if (const auto due = s.campaign_due.find(tag); due != s.campaign_due.end()) {
            s.campaign_paid[tag] = due->second;
            s.campaign_due.erase(due);
        } else {
            s.campaign_paid.erase(tag);
        }
        s.war_due.erase(tag);  // E4.5: on these accounts now
        if (!s.private_economy) {
            // Without a private economy every expense leaves the model.
            c.treasury += to_national(s, tag, l.balance());
            trace_treasury(s, c, "accounts", to_national(s, tag, l.balance()));
        } else {
            // P0.3.2: what the state pays its people (court, officials, collectors, upkeep works,
            // soldiers' pay and replacements) becomes the income of its private economy; the
            // interest goes to the bankers, outside the model. Each amount converted once and the
            // same on both sides, so the transfer is exact.
            // P0.3.3: the taxes are paid by the people out of their money, after they have been paid
            // this month and after the markets of the same day (collect_taxes): they buy what they
            // need first, so a shortage never comes only from the order of the systems. Until then
            // the taxes due are pending. The production income (the state's own revenue from what
            // its provinces make; no one in the model pays it) still enters the treasury from
            // outside, as before.
            const Money production = to_national(s, tag, l.production);
            const Money interest = to_national(s, tag, l.interest);
            const Money people = to_national(s, tag, l.court + l.administration + l.collection + l.upkeep + l.military + l.reinforcement + l.campaign + l.war);
            c.treasury += production - interest;
            trace_treasury(s, c, "production", production);
            trace_treasury(s, c, "interest", -interest);
            spend_on_people(s, c, "state_spending", people);
            c.tax_pending = to_national(s, tag, l.tax);
        }
        if (s.trace_money) {
            Ledger& a = c.trace.accounts;
            a.tax += l.tax;
            a.production += l.production;
            a.court += l.court;
            a.administration += l.administration;
            a.interest += l.interest;
            a.military += l.military;
            a.campaign += l.campaign;
            a.war += l.war;
            a.reinforcement += l.reinforcement;
            a.collection += l.collection;
            a.upkeep += l.upkeep;
        }
        // Stability: drift towards zero, plus the effect of the taxes.
        const std::int64_t drift = c.stability > 0 ? -std::min(r.stability_drift, c.stability) : std::min(r.stability_drift, -c.stability);
        const TaxLevel& tl = tax_level_of(r, c);
        c.stability = std::clamp(c.stability + drift + tl.stability_monthly, r.stability_min, r.stability_max);
        // The player is told every month how the accounts closed (docs/economy.md).
        if (tag == s.player)
            s.log.push_back({s.today, l.balance() < 0 ? "deficit" : "accounts", tag,
                             "conti del mese in ducati di conto: entrate " + format_money(l.income()) + ", uscite " + format_money(l.expenses()) +
                                 ", saldo " + format_money(l.balance()) + "; tesoro " + format_national(s, tag, c.treasury)});
        // A negative treasury is covered by a loan; when no more can be raised, bankruptcy:
        // the debts and that month's arrears are written off once, and no banker lends
        // for credit_ban_months. Meanwhile a deficit stays in the treasury as arrears
        // (nothing writes it off again) and stability stays at the minimum. The taxes still to be
        // paid today (P0.3.3) count as income: a shortfall shows the next month.
        if (c.treasury + c.tax_pending < 0) {
            const bool credit = c.credit_open(s.today);
            if (credit && static_cast<int>(c.loans.size()) < r.max_loans) {
                const Money amount = loan_size(s, r, tag);
                c.loans.push_back(amount);
                c.treasury += amount;
                trace_treasury(s, c, "forced_loan", amount);
                s.log.push_back({s.today, "forced_loan", tag, "prestito forzato di " + format_national(s, tag, amount) + " per coprire il disavanzo"});
            } else if (credit) {
                c.loans.clear();
                trace_treasury(s, c, "bankruptcy_write_off", -c.treasury);
                c.treasury = 0;
                c.stability = r.bankruptcy_stability;
                ++c.bankruptcies;
                const Date d = s.date();
                const int months = d.month - 1 + r.credit_ban_months;
                c.credit_until = to_serial(Date{d.year + months / 12, months % 12 + 1, d.day});
                const world::Nation* n = s.campaign.nation(tag);
                s.log.push_back({s.today, "bankruptcy", tag,
                                 (n ? n->name : tag) + " fa bancarotta: debiti annullati, stabilità al minimo, nessun prestito fino al " +
                                     format_it(from_serial(c.credit_until))});
            } else {
                c.stability = r.bankruptcy_stability;
            }
        }
        c.history.push_back({s.today, c.treasury, to_national(s, tag, l.income()), to_national(s, tag, l.expenses())});
        if (c.history.size() > 24) c.history.erase(c.history.begin());
    }
}

}  // namespace

std::optional<EconomyRules> load_economy_rules(const std::filesystem::path& path, geo::IssueLog& log) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        log.error("economy.missing", path.generic_string() + ": not found");
        return std::nullopt;
    }
    const json j = json::parse(in, nullptr, false);
    if (j.is_discarded() || !j.is_object()) {
        log.error("economy.json", path.generic_string() + ": not a JSON object");
        return std::nullopt;
    }
    EconomyRules r;
    try {
        const json& d = j.at("development");
        r.development_base = d.at("base").get<int>();
        r.coastal_bonus = d.at("coastal_bonus").get<int>();
        r.capital_bonus = d.at("capital_bonus").get<int>();
        r.development_max = d.at("max").get<int>();
        const json& i = j.at("income");
        r.tax_per_development_yearly = milli(i.at("tax_per_development_yearly").get<double>());
        r.production_per_development_yearly = milli(i.at("production_per_development_yearly").get<double>());
        r.coastal_production_permille = milli(i.at("coastal_production_bonus").get<double>());
        for (const json& t : j.at("tax_levels"))
            r.tax_levels.push_back({t.at("id").get<std::string>(), t.at("name").get<std::string>(), milli(t.at("income_factor").get<double>()),
                                    milli(t.at("stability_monthly").get<double>())});
        const json& e = j.at("expenses");
        r.court_per_development_monthly = milli(e.at("court_per_development_monthly").get<double>());
        r.administration_per_province_monthly = milli(e.at("administration_per_province_monthly").get<double>());
        r.administration_growth_permille = milli(e.at("administration_growth_per_province").get<double>());
        r.tax_collection_permille = milli(e.value("tax_collection_share", 0.0));
        r.upkeep_per_development_above_base_monthly = milli(e.value("upkeep_per_development_above_base_monthly", 0.0));
        const json& st = j.at("stability");
        r.stability_min = milli(st.at("min").get<double>());
        r.stability_max = milli(st.at("max").get<double>());
        r.income_per_stability_point_permille = milli(st.at("income_per_point").get<double>());
        r.stability_drift = milli(st.at("drift_to_zero_monthly").get<double>());
        const json& inv = j.at("investment");
        r.investment_payback_months = milli(inv.at("payback_months_at_base").get<double>());
        r.investment_payback_growth_permille = milli(inv.at("payback_growth_per_point").get<double>());
        const json& l = j.at("loans");
        r.loan_months = milli(l.at("size_in_months_of_income").get<double>());
        r.loan_minimum = milli(l.at("minimum").get<double>());
        r.interest_yearly_permille = milli(l.at("interest_yearly").get<double>());
        r.max_loans = l.at("max_loans").get<int>();
        r.bankruptcy_stability = milli(l.at("bankruptcy_stability").get<double>());
        r.credit_ban_months = l.at("credit_ban_months").get<int>();
        r.start_treasury_months = milli(j.at("start").at("treasury_in_months_of_income").get<double>());
        const json& m = j.at("military");
        r.regiments_per_development_permille = milli(m.at("regiments_per_development").get<double>());
        for (const auto& [type, u] : m.at("units").items())
            r.units[type] = {milli(u.at("recruit_cost").get<double>()), milli(u.at("upkeep_monthly").get<double>())};
        r.reinforcement_monthly_permille = milli(m.at("reinforcement").at("monthly_share").get<double>());
        r.reinforcement_cost_permille = milli(m.at("reinforcement").at("cost_factor").get<double>());
        r.recruitment_refund_permille = milli(m.at("recruitment_refund").get<double>());
        r.commander_hire_cost = milli(m.at("commander_hire_cost").get<double>());
        r.commander_upkeep_monthly = milli(m.at("commander_upkeep_monthly").get<double>());
    } catch (const std::exception& ex) {
        log.error("economy.field", path.generic_string() + ": " + ex.what());
        return std::nullopt;
    }
    if (r.tax_levels.empty()) {
        log.error("economy.tax_levels", path.generic_string() + ": no tax levels");
        return std::nullopt;
    }
    return r;
}

int provinces_held(const GameState& s, const std::string& tag) {
    int n = 0;
    for (const auto& [id, p] : s.campaign.provinces) n += p.owner == tag ? 1 : 0;
    return n;
}

int total_development(const GameState& s, const std::string& tag) {
    int d = 0;
    for (const auto& [id, p] : s.campaign.provinces) {
        if (p.owner != tag) continue;
        const auto it = s.provinces.find(id);
        if (it != s.provinces.end()) d += it->second.development;
    }
    return d;
}

namespace {

// What the state's politics let it collect (docs/politics/README.md): without politics, everything.
Money political_tax(const GameState& s, const std::string& tag, Money tax) {
    const auto p = s.polities.find(tag);
    return p == s.polities.end() ? tax : tax * p->second.tax_permille / 1000;
}

const TaxLevel& tax_level_of(const EconomyRules& r, const CountryEconomy& c) {
    return r.tax_levels[static_cast<std::size_t>(std::clamp(c.tax_level, 0, static_cast<int>(r.tax_levels.size()) - 1))];
}

// Income of one province for its owner (thousandths of a ducat).
void add_province(Ledger& l, const EconomyRules& r, const CountryEconomy& c, const ProvinceEconomy& pe) {
    // Stability changes every income by income_per_point per point.
    const std::int64_t stability_permille = 1000 + c.stability * r.income_per_stability_point_permille / 1000;
    Money tax = pe.development * r.tax_per_development_yearly / 12;
    Money prod = pe.development * r.production_per_development_yearly / 12;
    if (pe.coastal) prod += mul(prod, r.coastal_production_permille);
    // A shortage of essential goods last month (docs/goods.md): 1000 without markets.
    if (pe.supply_permille != 1000) {
        tax = mul(tax, pe.supply_permille);
        prod = mul(prod, pe.supply_permille);
    }
    l.tax += mul(mul(tax, tax_level_of(r, c).income_permille), stability_permille);
    l.production += mul(prod, stability_permille);
}

// `l.tax` is already what the state raises. `above` = development points above the base,
// summed over its provinces.
void add_costs(Ledger& l, const EconomyRules& r, Money debt, int held, int development, int above, Money military, Money reinforcement) {
    if (held == 0) return;
    l.court = r.court_per_development_monthly * development;  // a court grows with what it governs
    // Every province costs more to govern the more provinces a state holds.
    l.administration = mul(r.administration_per_province_monthly * held, 1000 + r.administration_growth_permille * held);
    l.interest = monthly_interest(r, debt);  // debt in ducati di conto
    l.military = military;
    l.reinforcement = reinforcement;
    l.collection = mul(l.tax, r.tax_collection_permille);  // the collectors' share of what they raise
    l.upkeep = r.upkeep_per_development_above_base_monthly * above;
}

// What one more development point costs every month once it is there: its court, the
// collection of its taxes and, above the base, its upkeep (the same items as the accounts).
Money point_costs(const EconomyRules& r, const Ledger& now, const Ledger& more, int raised_development) {
    Money c = r.court_per_development_monthly + mul(more.tax - now.tax, r.tax_collection_permille);
    if (raised_development > r.development_base) c += r.upkeep_per_development_above_base_monthly;
    return c;
}

// May this army be reinforced this month? In a province its state owns and
// controls, not fighting, not retreating.
bool reinforceable(const GameState& s, const Army& a) {
    if (a.battle != 0 || a.retreating) return false;
    const world::ProvinceState* p = s.campaign.state(a.province);
    if (p && p->owner == a.owner && (p->controller.empty() || p->controller == a.owner)) return true;
    return city_can_refit(s, a);  // E4.5: a city it took, if enough of it stands
}

// Men a regiment gets back this month and what they cost.
std::pair<int, Money> reinforcement_of(const EconomyRules& r, const Regiment& reg) {
    const EconomyRules::UnitCosts* u = r.unit(reg.type);
    if (!u || reg.max_men <= 0 || reg.men >= reg.max_men) return {0, 0};
    const int men = std::min(reg.max_men - reg.men, static_cast<int>(static_cast<std::int64_t>(reg.max_men) * r.reinforcement_monthly_permille / 1000));
    const Money cost = mul(u->recruit * men / reg.max_men, r.reinforcement_cost_permille);
    return {men, cost};
}

// Upkeep and planned reinforcement of the land forces of every state.
struct MilitaryCosts {
    Money upkeep = 0, reinforcement = 0;
};
std::map<std::string, MilitaryCosts> military_costs(const GameState& s, const EconomyRules& r) {
    std::map<std::string, MilitaryCosts> out;
    for (const auto& [id, a] : s.armies) {
        MilitaryCosts& m = out[a.owner];
        const bool reinforce = reinforceable(s, a);
        for (const Regiment& reg : a.regiments) {
            if (const auto* u = r.unit(reg.type)) m.upkeep += u->upkeep_monthly;
            if (reinforce) m.reinforcement += reinforcement_of(r, reg).second;
        }
    }
    for (const auto& [id, c] : s.commanders) out[c.owner].upkeep += r.commander_upkeep_monthly;
    return out;
}

// Gives the regiments of `tag` the men planned for this month (see military_costs).
void apply_reinforcements(GameState& s, const EconomyRules& r, const std::string& tag) {
    for (auto& [id, a] : s.armies) {
        if (a.owner != tag || !reinforceable(s, a)) continue;
        for (Regiment& reg : a.regiments) reg.men += reinforcement_of(r, reg).first;
    }
}

}  // namespace

std::map<std::string, std::pair<Ledger, int>> forecast_all(const GameState& s, const EconomyRules& r) {
    std::map<std::string, std::pair<Ledger, int>> out;
    std::map<std::string, int> development, above;
    const auto military = military_costs(s, r);
    for (const auto& [id, p] : s.campaign.provinces) {
        if (p.owner.empty()) continue;
        const auto c = s.countries.find(p.owner);
        const auto pe = s.provinces.find(id);
        if (c == s.countries.end()) continue;
        auto& [ledger, held] = out[p.owner];
        ++held;
        if (pe != s.provinces.end()) {
            add_province(ledger, r, c->second, pe->second);
            development[p.owner] += pe->second.development;
            above[p.owner] += std::max(0, pe->second.development - r.development_base);
        }
    }
    for (auto& [tag, lh] : out) {
        lh.first.tax = political_tax(s, tag, lh.first.tax);
        const auto m = military.find(tag);
        const MilitaryCosts costs = m == military.end() ? MilitaryCosts{} : m->second;
        add_costs(lh.first, r, to_account(s, tag, s.countries.at(tag).debt()), lh.second, development[tag], above[tag], costs.upkeep, costs.reinforcement);
        if (const auto due = s.campaign_due.find(tag); due != s.campaign_due.end()) lh.first.campaign = due->second.total();  // E4.4
        if (const auto due = s.war_due.find(tag); due != s.war_due.end()) lh.first.war = due->second;  // E4.5
    }
    return out;
}

Ledger forecast(const GameState& s, const EconomyRules& r, const std::string& tag) {
    Ledger l;
    const auto cit = s.countries.find(tag);
    if (cit == s.countries.end()) return l;
    int held = 0, development = 0, above = 0;
    for (const auto& [id, p] : s.campaign.provinces) {
        if (p.owner != tag) continue;
        ++held;
        const auto it = s.provinces.find(id);
        if (it == s.provinces.end()) continue;
        add_province(l, r, cit->second, it->second);
        development += it->second.development;
        above += std::max(0, it->second.development - r.development_base);
    }
    l.tax = political_tax(s, tag, l.tax);
    const auto military = military_costs(s, r);
    const auto m = military.find(tag);
    const MilitaryCosts costs = m == military.end() ? MilitaryCosts{} : m->second;
    add_costs(l, r, to_account(s, tag, cit->second.debt()), held, development, above, costs.upkeep, costs.reinforcement);
    if (const auto due = s.campaign_due.find(tag); due != s.campaign_due.end()) l.campaign = due->second.total();  // E4.4
    if (const auto due = s.war_due.find(tag); due != s.war_due.end()) l.war = due->second;  // E4.5
    return l;
}

Money investment_cost(const GameState& s, const EconomyRules& r, const std::string& province) {
    const auto it = s.provinces.find(province);
    const ProvinceEconomy pe = it == s.provinces.end() ? ProvinceEconomy{r.development_base, false} : it->second;
    // Nominal gain: normal taxes, zero stability, so the price of a province does
    // not move with its owner's tax policy.
    CountryEconomy nominal;
    nominal.tax_level = std::min(1, static_cast<int>(r.tax_levels.size()) - 1);
    Ledger now, more;
    add_province(now, r, nominal, pe);
    ProvinceEconomy raised = pe;
    ++raised.development;
    add_province(more, r, nominal, raised);
    const Money gain = std::max<Money>(more.income() - now.income() - point_costs(r, now, more, raised.development), 1);
    const std::int64_t above = std::max(0, pe.development - r.development_base);
    const std::int64_t months = r.investment_payback_months * (1000 + r.investment_payback_growth_permille * above) / 1000;  // thousandths
    return std::max<Money>(kDucat, gain * months / 1000);
}

Money monthly_interest(const EconomyRules& r, Money debt) { return mul(debt, r.interest_yearly_permille) / 12; }

Ledger province_income(const GameState& s, const EconomyRules& r, const std::string& province) {
    Ledger out;
    const world::ProvinceState* p = s.campaign.state(province);
    const auto pe = s.provinces.find(province);
    if (!p || p->owner.empty() || pe == s.provinces.end()) return out;
    const auto c = s.countries.find(p->owner);
    add_province(out, r, c == s.countries.end() ? CountryEconomy{} : c->second, pe->second);
    return out;
}

Money development_gain(const GameState& s, const EconomyRules& r, const std::string& province) {
    const world::ProvinceState* p = s.campaign.state(province);
    const auto pe = s.provinces.find(province);
    if (!p || pe == s.provinces.end()) return 0;
    const auto c = s.countries.find(p->owner);
    const CountryEconomy owner = c == s.countries.end() ? CountryEconomy{} : c->second;
    Ledger now, more;
    add_province(now, r, owner, pe->second);
    ProvinceEconomy raised = pe->second;
    ++raised.development;
    add_province(more, r, owner, raised);
    return more.income() - now.income() - point_costs(r, now, more, raised.development);
}

Money loan_size(const GameState& s, const EconomyRules& r, const std::string& tag) {
    const Money income = forecast(s, r, tag).income();
    return to_national(s, tag, std::max(r.loan_minimum, mul(income, r.loan_months)));
}

void collect_taxes(GameState& s) {
    for (auto& [tag, c] : s.countries) {
        if (c.tax_pending <= 0) continue;
        const Money due = c.tax_pending;
        const Money paid = std::clamp<Money>(c.private_money, 0, due);  // never below zero, nothing borrowed
        c.tax_pending = 0;
        c.private_money -= paid;
        c.treasury += paid;
        trace_private(s, c, "taxes", -paid);
        trace_treasury(s, c, "taxes", paid);
        // What they could not pay is lost this month, not owed later: the accounts show it.
        c.last_month.uncollected = paid < due ? to_account(s, tag, due - paid) : 0;
        if (s.trace_money) {
            c.trace.accounts.uncollected += c.last_month.uncollected;
            c.trace.uncollected_national += due - paid;
        }
    }
}

void install_economy(Simulation& simulation, const EconomyRules& rules, const world::WorldMap* map) {
    GameState& s = simulation.state();
    if (s.provinces.empty()) {
        std::map<std::string, bool> coastal;
        if (map)
            for (const world::ProvinceRecord& p : map->provinces) coastal[p.id] = !p.sea_zones.empty();
        std::map<std::string, std::string> capitals;  // province -> tag
        for (const world::Nation& n : s.campaign.nations)
            if (!n.capital.empty()) capitals[n.capital] = n.tag;
        for (const auto& [id, p] : s.campaign.provinces) {
            ProvinceEconomy pe;
            pe.coastal = coastal.count(id) ? coastal[id] : false;
            pe.development = rules.development_base + (pe.coastal ? rules.coastal_bonus : 0);
            const auto cap = capitals.find(id);
            if (cap != capitals.end() && cap->second == p.owner) pe.development += rules.capital_bonus;
            s.provinces[id] = pe;
        }
    }
    if (s.countries.empty()) {
        for (const world::Nation& n : s.campaign.nations) s.countries[n.tag] = CountryEconomy{};
        for (auto& [tag, c] : s.countries) c.treasury = mul(forecast(s, rules, tag).income(), rules.start_treasury_months);
    }
    simulation.add_system("economy", Phase::Monthly, [rules](GameState& st, Rng&) { close_month(st, rules); });
}

ActionResult can_set_tax_level(const GameState& s, const EconomyRules& r, const std::string& tag, int level) {
    const auto c = s.countries.find(tag);
    if (c == s.countries.end()) return {false, "Stato sconosciuto"};
    if (level < 0 || level >= static_cast<int>(r.tax_levels.size())) return {false, "livello di tassazione inesistente"};
    if (level == c->second.tax_level) return {false, "le tasse sono già a questo livello"};
    return {true, {}};
}

ActionResult can_invest(const GameState& s, const EconomyRules& r, const std::string& tag, const std::string& province) {
    const auto c = s.countries.find(tag);
    if (c == s.countries.end()) return {false, "Stato sconosciuto"};
    const world::ProvinceState* p = s.campaign.state(province);
    if (!p || p->owner != tag) return {false, "la provincia non appartiene a questo Stato"};
    if (!p->controller.empty() && p->controller != tag) return {false, "la provincia è occupata"};
    const auto pe = s.provinces.find(province);
    if (pe != s.provinces.end() && pe->second.development >= r.development_max)
        return {false, "sviluppo già al massimo (" + std::to_string(r.development_max) + ")"};
    const Money cost = to_national(s, tag, investment_cost(s, r, province));
    if (c->second.treasury < cost) return {false, "servono " + format_national(s, tag, cost) + ", il tesoro ne ha " + format_national(s, tag, c->second.treasury)};
    return {true, {}};
}

ActionResult can_take_loan(const GameState& s, const EconomyRules& r, const std::string& tag) {
    const auto c = s.countries.find(tag);
    if (c == s.countries.end()) return {false, "Stato sconosciuto"};
    if (!alive(s, tag)) return {false, "lo Stato non ha province"};
    if (!c->second.credit_open(s.today))
        return {false, "dopo la bancarotta nessun banchiere presta fino al " + format_it(from_serial(c->second.credit_until))};
    if (static_cast<int>(c->second.loans.size()) >= r.max_loans) return {false, "nessun banchiere presta oltre " + std::to_string(r.max_loans) + " prestiti"};
    return {true, {}};
}

ActionResult can_repay_loan(const GameState& s, const std::string& tag) {
    const auto c = s.countries.find(tag);
    if (c == s.countries.end()) return {false, "Stato sconosciuto"};
    if (c->second.loans.empty()) return {false, "nessun debito da rimborsare"};
    if (c->second.treasury < c->second.loans.front())
        return {false, "servono " + format_national(s, tag, c->second.loans.front()) + " per rimborsare il prestito più vecchio, il tesoro ne ha " +
                           format_national(s, tag, c->second.treasury)};
    return {true, {}};
}

ActionResult set_tax_level(GameState& s, const EconomyRules& r, const std::string& tag, int level, bool record) {
    if (auto check = can_set_tax_level(s, r, tag, level); !check.ok) return check;
    s.countries[tag].tax_level = level;
    if (record) s.log.push_back({s.today, "tax", tag, "tasse impostate a: " + r.tax_levels[static_cast<std::size_t>(level)].name});
    return {true, {}};
}

ActionResult invest_in_province(GameState& s, const EconomyRules& r, const std::string& tag, const std::string& province, bool record) {
    if (auto check = can_invest(s, r, tag, province); !check.ok) return check;
    const Money cost = to_national(s, tag, investment_cost(s, r, province));
    spend_on_people(s, s.countries[tag], "investment", cost);  // paid to the builders
    ProvinceEconomy& pe = s.provinces[province];
    ++pe.development;
    record_province_change(s, province, {s.today, "development", pe.development - 1, pe.development, {}, {}});
    if (record) s.log.push_back({s.today, "invest", tag, "investiti " + format_national(s, tag, cost) + ": " + province + " sale a sviluppo " + std::to_string(pe.development)});
    return {true, {}};
}

ActionResult take_loan(GameState& s, const EconomyRules& r, const std::string& tag, bool record) {
    if (auto check = can_take_loan(s, r, tag); !check.ok) return check;
    const Money amount = loan_size(s, r, tag);
    CountryEconomy& c = s.countries[tag];
    c.loans.push_back(amount);
    c.treasury += amount;
    trace_treasury(s, c, "loan", amount);
    if (record) s.log.push_back({s.today, "loan", tag, "prestito di " + format_national(s, tag, amount)});
    return {true, {}};
}

ActionResult repay_loan(GameState& s, const std::string& tag, bool record) {
    if (auto check = can_repay_loan(s, tag); !check.ok) return check;
    CountryEconomy& c = s.countries[tag];
    const Money amount = c.loans.front();
    c.treasury -= amount;
    trace_treasury(s, c, "loan_repaid", -amount);
    c.loans.erase(c.loans.begin());
    if (record) s.log.push_back({s.today, "repay", tag, "rimborsato un prestito di " + format_national(s, tag, amount)});
    return {true, {}};
}

std::string format_money(Money m) {
    const bool negative = m < 0;
    const std::int64_t tenths = (std::llabs(m) + 50) / 100;
    std::string whole = std::to_string(tenths / 10);
    for (int i = static_cast<int>(whole.size()) - 3; i > 0; i -= 3) whole.insert(static_cast<std::size_t>(i), ".");
    return (negative ? "-" : "") + whole + "," + std::to_string(tenths % 10);
}

}  // namespace aeternum::sim

#include "sim/ai.hpp"
#include "sim/war_peace.hpp"

#include <algorithm>
#include <set>

#include "sim/currency.hpp"
#include "sim/diplomacy.hpp"
#include "sim/rebels.hpp"

namespace aeternum::sim {

namespace {

// Phase 1.6, telemetry only: in the December before each decennial snapshot (and in the first year), what every province of a state would cost and return, decided or not. It reads
// the same functions the decision reads, changes nothing and draws no random number.
void payback_census(const GameState& s, const EconomyRules& r, const AiEconomyPolicy& p, const std::string& tag, const std::vector<std::pair<int, std::string>>& provinces, Money reserve) {
    const Money treasury = treasury_account(s, tag);
    // The province the decision looks at first (the least developed, whatever its state), and the best the state has:
    // when the first fails the horizon and another passes it, the rule's "least developed is the best return" does not hold.
    std::int64_t first_months = -1, best_months = -1, within = 0, affordable_within = 0, investable = 0;
    std::string best;
    if (!provinces.empty()) {
        const Money c0 = investment_cost(s, r, provinces.front().second), g0 = development_gain(s, r, provinces.front().second);
        first_months = g0 > 0 ? c0 / g0 : -1;
    }
    for (const auto& [dev, id] : provinces) {
        const world::ProvinceState* ps = s.campaign.state(id);
        const std::int64_t above = std::max(0, dev - r.development_base);
        const std::int64_t price_months = r.investment_payback_months * (1000 + r.investment_payback_growth_permille * above);  // thousandths of a month of nominal gain
        if (dev >= r.development_max) {
            s.telemetry->note(s, tag, "investment_census", "province_payback", "census", "at_development_max", id, {{"development", dev}, {"development_max", r.development_max}});
            continue;
        }
        if (ps && !ps->controller.empty() && ps->controller != tag) {
            s.telemetry->note(s, tag, "investment_census", "province_payback", "census", "occupied", id, {{"development", dev}});
            continue;
        }
        const Money cost = investment_cost(s, r, id), gain = development_gain(s, r, id);
        if (gain <= 0) {
            s.telemetry->note(s, tag, "investment_census", "province_payback", "census", "no_gain", id, {{"development", dev}, {"cost", cost}, {"gain", gain}, {"price_months_x1000", price_months}});
            continue;
        }
        const std::int64_t months = cost / gain;
        // The same test as the decision (cost > gain x horizon), at other horizons: no rounding of the months.
        const auto fits = [&](std::int64_t horizon) { return cost <= gain * horizon; };
        const bool in = fits(p.max_payback_months);
        const char* band = in ? "within_horizon" : fits(300) ? "within_300" : fits(360) ? "within_360" : fits(480) ? "within_480" : fits(720) ? "within_720" : "beyond_720";
        const bool affordable = treasury - cost >= reserve;
        ++investable;
        if (in) {
            ++within;
            if (affordable) ++affordable_within;
        }
        if (best_months < 0 || months < best_months) {
            best_months = months;
            best = id;
        }
        s.telemetry->note(s, tag, "investment_census", "province_payback", "census", band, id,
                          {{"development", dev}, {"cost", cost}, {"gain", gain}, {"payback_months", months}, {"price_months_x1000", price_months}, {"affordable", affordable ? 1 : 0}});
    }
    const bool first_in = !provinces.empty() && first_months >= 0 && investment_cost(s, r, provinces.front().second) <= development_gain(s, r, provinces.front().second) * p.max_payback_months;
    const char* verdict = investable == 0 ? "no_investable_province" : first_in ? "first_within_horizon" : within > 0 ? "other_province_within_horizon" : "none_within_horizon";
    s.telemetry->note(s, tag, "investment_census", "state_summary", "census", verdict, best,
                      {{"provinces", static_cast<std::int64_t>(provinces.size())}, {"investable", investable}, {"within_horizon", within}, {"affordable_within_horizon", affordable_within},
                       {"first_payback_months", first_months}, {"best_payback_months", best_months}, {"treasury", treasury}, {"reserve", reserve}});
}

// Phase 1.8, experimental: taxes down a level while the reserve exceeds what the state has ever needed, back to normal when
// it falls. Only what the rules already have: the tax levels and their effect on stability and income (economy.json).
// `forecast` is this month's ledger at the current tax level, the one the investments read.
void fiscal_relief(GameState& s, const EconomyRules& r, const AiEconomyPolicy& p, const std::string& tag, const Ledger& forecast) {
    const CountryEconomy& c = s.countries.at(tag);
    const Money income = forecast.income();
    if (income <= 0) {
        if (s.telemetry) s.telemetry->note(s, tag, "treasury", "fiscal_relief", "unavailable", "no_income");
        return;
    }
    const Money treasury = treasury_account(s, tag);
    const std::int64_t months_x1000 = treasury * 1000 / income;
    const bool war = !enemies_of(s, tag).empty(), deficit = forecast.balance() < 0, debt = !c.loans.empty();
    const int normal = std::min(1, static_cast<int>(r.tax_levels.size()) - 1);
    // What a level down gives up this month: the taxes at this level against the level below.
    const auto income_of = [&](int level) { return r.tax_levels[static_cast<std::size_t>(std::clamp(level, 0, static_cast<int>(r.tax_levels.size()) - 1))].income_permille; };
    const Money forgone = c.tax_level > 0 ? forecast.tax - forecast.tax * income_of(c.tax_level - 1) / std::max<std::int64_t>(1, income_of(c.tax_level)) : 0;
    const DecisionTelemetry::Values v = {{"treasury_months_x1000", months_x1000}, {"relief_reserve_months", p.relief_reserve_months}, {"relief_floor_months", p.relief_floor_months},
                                         {"tax_level", c.tax_level}, {"stability", c.stability}, {"tax_forgone_month", forgone}, {"income", income}};
    if (c.tax_level >= normal && c.tax_level > 0) {
        // Lower: only with money beyond any need measured, at peace, with nothing owed and nothing lost each month.
        const char* why = war ? "at_war" : debt ? "debt_outstanding" : deficit ? "deficit" : months_x1000 < p.relief_reserve_months * 1000 ? "reserve_below_need" : nullptr;
        if (why) {
            if (s.telemetry) s.telemetry->note(s, tag, "treasury", "fiscal_relief", "rejected", why, {}, v);
            return;
        }
        const bool done = set_tax_level(s, r, tag, c.tax_level - 1, false).ok;
        if (s.telemetry) {
            if (done) s.telemetry->event(s, tag, "treasury", "fiscal_relief", "executed", "reserve_above_need", {}, v);
            else s.telemetry->note(s, tag, "treasury", "fiscal_relief", "failed", "tax_level_refused", {}, v);
        }
        return;
    }
    // Below normal: back to normal when the reserve falls under the floor, or war or deficit come, unless the state is unstable
    // (then the low taxes are the existing rule's, which this one does not undo).
    const char* back = months_x1000 < p.relief_floor_months * 1000 ? "reserve_below_floor" : war ? "at_war" : deficit ? "deficit" : nullptr;
    if (!back) {
        if (s.telemetry) s.telemetry->note(s, tag, "treasury", "fiscal_relief", "selected", "relief_kept", {}, v);
        return;
    }
    if (c.stability < 0) {
        if (s.telemetry) s.telemetry->note(s, tag, "treasury", "fiscal_relief_end", "blocked", "unstable", {}, v);
        return;
    }
    const bool done = set_tax_level(s, r, tag, normal, false).ok;
    if (s.telemetry) {
        if (done) s.telemetry->event(s, tag, "treasury", "fiscal_relief_end", "executed", back, {}, v);
        else s.telemetry->note(s, tag, "treasury", "fiscal_relief_end", "failed", "tax_level_refused", {}, v);
    }
}

void decide(GameState& s, const EconomyRules& r, const AiEconomyPolicy& p) {
    // Provinces of each state, least developed first (ties by id): one pass.
    std::map<std::string, std::vector<std::pair<int, std::string>>> by_owner;
    for (const auto& [id, prov] : s.campaign.provinces) {
        if (prov.owner.empty() || prov.owner == s.player) continue;
        const auto pe = s.provinces.find(id);
        if (pe != s.provinces.end()) by_owner[prov.owner].emplace_back(pe->second.development, id);
    }
    const auto ledgers = forecast_all(s, r);
    for (auto& [tag, provinces] : by_owner) {
        const auto c = s.countries.find(tag);
        const auto l = ledgers.find(tag);
        if (c == s.countries.end() || l == ledgers.end()) {
            if (s.telemetry) s.telemetry->note(s, tag, "investment", "invest", "unavailable", "no_economy");
            continue;
        }
        // 1. Debt costs interest: repay whenever the money is there.
        while (can_repay_loan(s, tag).ok) repay_loan(s, tag, false);
        // 2. Very low stability: lower the taxes one step.
        if (c->second.stability < p.lower_taxes_below && c->second.tax_level > 0) set_tax_level(s, r, tag, c->second.tax_level - 1, false);
        // 2b. Phase 1.8, only with the experimental policy: fiscal relief.
        if (p.fiscal_relief) fiscal_relief(s, r, p, tag, l->second.first);
        // 3. With no debt left, money above the reserve goes into the least developed
        //    province, if that point pays itself back within the policy's horizon.
        if (!c->second.loans.empty()) {
            if (s.telemetry) s.telemetry->note(s, tag, "investment", "invest", "blocked", "debt_outstanding", {}, {{"loans", static_cast<std::int64_t>(c->second.loans.size())}});
            continue;
        }
        const Money reserve = l->second.first.income() * p.reserve_months / 1000;
        std::sort(provinces.begin(), provinces.end());
        if (s.telemetry && s.date().month == 12 && (s.date().year % 10 == 3 || s.date().year == from_serial(s.start_day).year)) payback_census(s, r, p, tag, provinces, reserve);
        int done = 0;
        std::size_t looked = 0;  // phase 1.6: how far down the list the decision went
        for (const auto& [dev, id] : provinces) {
            if (done >= p.investments_per_month) break;
            ++looked;
            const Money cost = investment_cost(s, r, id);
            if (treasury_account(s, tag) - cost < reserve) {  // all in ducati di conto
                if (s.telemetry) s.telemetry->note(s, tag, "investment", "invest", "rejected", "insufficient_treasury", id, {{"development", dev}, {"cost", cost}, {"treasury", treasury_account(s, tag)}, {"reserve", reserve}});
                break;
            }
            const Money gain = development_gain(s, r, id);
            if (gain <= 0 || cost > gain * p.max_payback_months) {  // the least developed is the best return
                if (s.telemetry) {
                    if (gain <= 0) s.telemetry->note(s, tag, "investment", "invest", "rejected", "no_gain", id, {{"development", dev}, {"cost", cost}, {"gain", gain}});
                    else s.telemetry->note(s, tag, "investment", "invest", "rejected", "payback_exceeds_horizon", id,
                                           {{"development", dev}, {"cost", cost}, {"gain", gain}, {"payback_months", cost / gain}, {"horizon_months", p.max_payback_months}, {"treasury", treasury_account(s, tag)}, {"reserve", reserve}});
                }
                break;
            }
            if (invest_in_province(s, r, tag, id, false).ok) {
                ++done;
                if (s.telemetry) s.telemetry->event(s, tag, "investment", "invest", "executed", "payback_within_horizon", id, {{"development", dev}, {"cost", cost}, {"gain", gain}, {"payback_months", cost / gain}, {"horizon_months", p.max_payback_months}});
            } else if (s.telemetry) {
                const ActionResult why = can_invest(s, r, tag, id);
                s.telemetry->note(s, tag, "investment", "invest", "failed", why.reason.rfind("sviluppo", 0) == 0 ? "at_development_max" : why.reason.rfind("la provincia è occupata", 0) == 0 ? "occupied" : "action_refused", id, {{"development", dev}, {"cost", cost}});
            }
        }
        if (s.telemetry) {
            if (provinces.empty()) s.telemetry->note(s, tag, "investment", "invest", "unavailable", "no_province");
            // The list is ordered by development: past the stop the AI looks no further, by design.
            if (looked < provinces.size()) s.telemetry->note(s, tag, "investment", "invest", "not_considered", done ? "monthly_limit_reached" : "stopped_at_least_developed", {}, {{"provinces", static_cast<std::int64_t>(provinces.size() - looked)}});
        }
    }
}

}  // namespace

void install_economic_ai(Simulation& simulation, const EconomyRules& rules, AiEconomyPolicy policy) {
    simulation.add_system("ai_economy", Phase::Monthly, [rules, policy](GameState& s, Rng&) { decide(s, rules, policy); });
}

namespace {

// --- P1.2.5: attacks on enemy capitals (docs/military.md, "IA: attacchi alle capitali") ----------
bool rested(const Army& a, std::int64_t march_morale, const MilitaryRules& m) {
    if (m.fatigue.enabled && a.fatigue.level >= m.fatigue.ai_new_march_below) return false;  // E4.2
    std::int64_t morale = 0, full = 0;
    for (const Regiment& reg : a.regiments) {
        morale += reg.morale;
        full += reg.max_morale;
    }
    return full > 0 && morale * 1000 >= full * march_morale;
}

bool bound(const GameState& s, const MilitaryRules& m, const std::string& a, const std::string& b) {
    for (const world::Relation& rel : s.campaign.relations)
        if (std::find(m.access_relations.begin(), m.access_relations.end(), rel.type) != m.access_relations.end() &&
            ((rel.a == a && rel.b == b) || (rel.a == b && rel.b == a)))
            return true;
    return false;
}

enum class Verdict { Advised, Deferred, Blockade, Discouraged };
struct CapitalPlan {
    Verdict verdict = Verdict::Discouraged;
    std::int64_t men = 0;           // the army with the friendly armies at or marching on the capital
    std::int64_t power = 0;         // their power (army_power)
    int siege_days = -1;            // P1.3.4: the forecast of the siege planned (plan_siege), -1 when none
    std::int64_t gathered_men = 0;  // deferred: with the armies to gather too
    std::vector<std::uint64_t> gather;  // deferred: own armies to bring to the rally army
    std::uint64_t rally = 0;            // deferred: the army the others gather on (the strongest)
    std::string short_of;               // discouraged: "garrison", "defenders" or both (diagnostics)
};

// Whether `army` of `tag` should besiege the enemy capital: enough men for the garrison (siege_margin)
// and enough power for the defenders (battle_margin): the enemy armies in it and those within
// intervene_days. Advised: the army alone, with the friendly armies at or marching on the capital,
// is enough. Deferred: it would be with the own rested armies that can reach the capital within
// gather_days (nearest first; none already given another task this month): they gather on the
// strongest first, so that the siege starts with all of them. Discouraged: not even then.
CapitalPlan assess_capital(const GameState& s, const MilitaryRules& m, const MovementGraph& g, const AiMilitaryPolicy& p, const std::string& tag,
                           std::uint64_t army, const std::string& capital, const std::set<std::uint64_t>& committed) {
    const auto& q = m.ai_capitals;
    const world::ProvinceState* ps = s.campaign.state(capital);
    const std::string holder = ps->controller.empty() ? ps->owner : ps->controller;
    const std::int64_t garrison = garrison_of(s, m, capital);
    std::int64_t defenders = 0;
    for (const auto& [id, x] : s.armies) {
        if (x.retreating || !at_war(s, x.owner, tag)) continue;
        if (x.province == capital) {
            defenders += army_power(s, m, x, true);
            continue;
        }
        const PathResult way = g.find_path(x.province, capital, x.km_per_day, passable_for(s, m, g, x.owner), PathAlgorithm::AStar, s.today + 1);
        if (way.found && way.days <= q.intervene_days) defenders += army_power(s, m, x, false);
    }
    std::int64_t men = 0, power = 0;
    const auto take = [&](const Army& x) {
        men += x.men();
        power += army_power(s, m, x, false);
    };
    const auto enough = [&] { return men * 1000 >= garrison * q.siege_margin && power * 1000 >= defenders * q.battle_margin; };
    take(s.armies.at(army));
    for (const auto& [id, x] : s.armies)  // friends already there or on the way
        if (id != army && !x.retreating && (x.owner == tag || bound(s, m, x.owner, tag)) && at_war(s, x.owner, holder) &&
            (x.province == capital || x.order.destination == capital))
            take(x);
    CapitalPlan plan;
    plan.men = men;
    plan.power = power;
    if (enough()) {
        plan.verdict = Verdict::Advised;
        return plan;
    }
    std::vector<std::tuple<int, std::uint64_t>> near;  // own rested armies free this month, by days to the capital
    for (const auto& [id, x] : s.armies) {
        if (id == army || x.owner != tag || committed.count(id) || x.moving() || x.battle != 0 || x.retreating || x.regiments.empty() ||
            !rested(x, p.march_morale, m) || in_forced_return(s, m, x) || x.province == capital)
            continue;
        const PathResult way = g.find_path(x.province, capital, x.km_per_day, passable_for(s, m, g, tag), PathAlgorithm::AStar, s.today + 1);
        if (way.found && way.days <= q.gather_days) near.emplace_back(way.days, id);
    }
    std::sort(near.begin(), near.end());
    std::uint64_t strongest = army;
    for (const auto& [days, id] : near) {
        const Army& x = s.armies.at(id);
        take(x);
        plan.gather.push_back(id);
        const Army& best = s.armies.at(strongest);
        if (x.men() > best.men() || (x.men() == best.men() && id < strongest)) strongest = id;
        if (enough()) break;
    }
    if (!enough()) {
        plan.gather.clear();
        const bool men_short = men * 1000 < garrison * q.siege_margin, power_short = power * 1000 < defenders * q.battle_margin;
        plan.short_of = men_short && power_short ? "garrison+defenders" : men_short ? "garrison" : "defenders";
        return plan;  // discouraged
    }
    plan.verdict = Verdict::Deferred;
    plan.gathered_men = men;
    plan.rally = strongest;
    plan.gather.push_back(army);
    plan.gather.erase(std::remove(plan.gather.begin(), plan.gather.end(), strongest), plan.gather.end());
    std::sort(plan.gather.begin(), plan.gather.end());
    return plan;
}

// --- P1.2.9: battles in the field (docs/military.md, "IA: battaglie in campo aperto") ------------
enum class Odds { Favourable, Balanced, Unfavourable, Hopeless };
Odds odds_of(std::int64_t ours, std::int64_t theirs, const MilitaryRules::AiField& q) {
    if (theirs <= 0) return Odds::Favourable;
    const std::int64_t ratio = ours * 1000 / theirs;
    return ratio >= q.favourable ? Odds::Favourable : ratio >= q.balanced ? Odds::Balanced : ratio >= q.hopeless ? Odds::Unfavourable : Odds::Hopeless;
}
struct FieldPlan {
    Odds odds = Odds::Hopeless;           // the army, with the friends already there or on the way
    Odds gathered = Odds::Hopeless;       // with the own rested armies within gather_days too
    std::vector<std::uint64_t> gather;    // those (nearest first, until favourable), the rally army apart
    std::uint64_t rally = 0;              // the strongest: the others gather on it
};
// The odds of `army` of `tag` against the enemy armies in `target`, in the power of the battles
// (army_power: men, attack, morale, commander; the defender's bonus to the side holding the field):
// the enemies there and those within intervene_days of march (no bonus); its side, the army with
// the friendly armies (own or bound) already there or marching there, then the own rested armies free
// this month that reach it within gather_days, nearest first, until the odds are favourable.
FieldPlan assess_field(const GameState& s, const MilitaryRules& m, const MovementGraph& g, const AiMilitaryPolicy& p, const std::string& tag,
                       std::uint64_t army, const std::string& target, const std::set<std::uint64_t>& committed) {
    const auto& q = m.ai_field;
    std::int64_t theirs = 0, ours = 0;
    for (const auto& [id, x] : s.armies) {
        if (x.retreating || !at_war(s, x.owner, tag)) continue;
        if (x.province == target) {
            theirs += army_power(s, m, x, true);
            continue;
        }
        const PathResult way = g.find_path(x.province, target, x.km_per_day, passable_for(s, m, g, x.owner), PathAlgorithm::AStar, s.today + 1);
        if (way.found && way.days <= q.intervene_days) theirs += army_power(s, m, x, false);
    }
    ours += army_power(s, m, s.armies.at(army), false);
    for (const auto& [id, x] : s.armies)
        if (id != army && !x.retreating && (x.owner == tag || bound(s, m, x.owner, tag)) && (x.province == target || x.order.destination == target))
            ours += army_power(s, m, x, false);
    FieldPlan plan;
    plan.odds = odds_of(ours, theirs, q);
    plan.gathered = plan.odds;
    if (plan.odds == Odds::Favourable) return plan;
    std::vector<std::tuple<int, std::uint64_t>> near;
    for (const auto& [id, x] : s.armies) {
        if (id == army || x.owner != tag || committed.count(id) || x.moving() || x.battle != 0 || x.retreating || x.regiments.empty() ||
            !rested(x, p.march_morale, m) || in_forced_return(s, m, x) || x.province == target)
            continue;
        const PathResult way = g.find_path(x.province, target, x.km_per_day, passable_for(s, m, g, tag), PathAlgorithm::AStar, s.today + 1);
        if (way.found && way.days <= q.gather_days) near.emplace_back(way.days, id);
    }
    std::sort(near.begin(), near.end());
    std::uint64_t strongest = army;
    for (const auto& [days, id] : near) {
        const Army& x = s.armies.at(id);
        ours += army_power(s, m, x, false);
        plan.gather.push_back(id);
        const Army& best = s.armies.at(strongest);
        if (x.men() > best.men() || (x.men() == best.men() && id < strongest)) strongest = id;
        if (odds_of(ours, theirs, q) == Odds::Favourable) break;
    }
    plan.gathered = odds_of(ours, theirs, q);
    if (plan.gathered != Odds::Favourable) plan.gather.clear();
    plan.rally = strongest;
    if (!plan.gather.empty()) {
        plan.gather.push_back(army);
        plan.gather.erase(std::remove(plan.gather.begin(), plan.gather.end(), strongest), plan.gather.end());
        std::sort(plan.gather.begin(), plan.gather.end());
    }
    return plan;
}
enum class FieldChoice { Attack, Gather, Decline };
// What the AI does with those odds. Favourable: attack. Balanced: attack on its own soil (to defend
// or free it); else gather if that makes it favourable, else look elsewhere. Unfavourable: gather if
// that makes it favourable; on its own soil attack all the same (a defence is not given up for poor
// odds); else elsewhere. Hopeless: gather if that makes it favourable; attack only to defend its capital.
FieldChoice choose_field(const FieldPlan& f, bool own_soil, bool own_capital) {
    const bool can_gather = !f.gather.empty() && f.gathered == Odds::Favourable;
    switch (f.odds) {
        case Odds::Favourable: return FieldChoice::Attack;
        case Odds::Balanced: return own_soil ? FieldChoice::Attack : can_gather ? FieldChoice::Gather : FieldChoice::Decline;
        case Odds::Unfavourable: return can_gather ? FieldChoice::Gather : own_soil ? FieldChoice::Attack : FieldChoice::Decline;
        case Odds::Hopeless: return can_gather ? FieldChoice::Gather : own_capital ? FieldChoice::Attack : FieldChoice::Decline;
    }
    return FieldChoice::Decline;
}
const char* odds_name(Odds o) { return o == Odds::Favourable ? "favourable" : o == Odds::Balanced ? "balanced" : o == Odds::Unfavourable ? "unfavourable" : "hopeless"; }

// --- P1.3.3: the plan of a siege (docs/military.md, "IA: strategia degli assedi") ------------------
// The days the war of `tag` against `holder` may still last: war_horizon_months from its start (the
// exhaustion of the diplomacy), at least min_horizon_days.
int horizon_days(const GameState& s, const MilitaryRules& m, const std::string& tag, const std::string& holder) {
    const int left = m.war.active() && war_record(s, tag, holder) ? war_days_left(s, m, tag, holder) : (m.ai_sieges.war_horizon_months - war_months(s, tag, holder)) * 30;  // E4.5.1: what it can still afford
    return std::max(m.ai_sieges.min_horizon_days, left);
}
// The besiegers of `tag` in `province`: its armies there, not retreating; their power and supply.
struct Besiegers {
    std::int64_t men = 0, power = 0;
    int supply = 1000;
};
Besiegers besiegers_in(const GameState& s, const MilitaryRules& m, const std::string& tag, const std::string& province) {
    Besiegers b;
    std::int64_t weighted = 0;
    for (const auto& [id, x] : s.armies)
        if (x.owner == tag && x.province == province && !x.retreating) {
            b.men += x.men();
            b.power += army_power(s, m, x, false);
            weighted += static_cast<std::int64_t>(x.supply_permille) * x.men();
        }
    if (b.men > 0) b.supply = static_cast<int>(weighted / b.men);
    return b;
}
// The power of the enemies of `tag` that stand in `province` or can reach it within the days of
// ai_field.intervene_days: what could fall on a siege there (what the AI sees: armies on the map).
std::int64_t enemies_near(const GameState& s, const MilitaryRules& m, const MovementGraph& g, const std::string& tag, const std::string& province,
                          int days) {
    std::int64_t theirs = 0;
    for (const auto& [id, x] : s.armies) {
        if (x.retreating || !at_war(s, x.owner, tag)) continue;
        if (x.province == province) {
            theirs += army_power(s, m, x, true);
            continue;
        }
        const PathResult way = g.find_path(x.province, province, x.km_per_day, passable_for(s, m, g, x.owner), PathAlgorithm::AStar, s.today + 1);
        if (way.found && way.days <= days) theirs += army_power(s, m, x, false);
    }
    return theirs;
}
// E4.5.1: what a place is worth against the enemy's realm, thousandths: its development, more for a capital, more if the
// war was declared for it. What a siege may cost in men depends on this.
int siege_value(const GameState& s, const MilitaryRules& m, const std::string& tag, const std::string& province) {
    const world::ProvinceState* p = s.campaign.state(province);
    if (!p || p->owner.empty()) return 0;
    const auto pe = s.provinces.find(province);
    std::int64_t value = (pe == s.provinces.end() ? 1 : std::max(1, pe->second.development)) * 1000LL;
    const world::Nation* n = s.campaign.nation(p->owner);
    if (n && n->capital == province) value = value * m.war.siege_ai_capital_value / 1000;
    if (const WarRecord* w = war_record(s, tag, p->owner); w && w->a == tag) {
        const bool named = std::find(w->provinces.begin(), w->provinces.end(), province) != w->provinces.end();
        if (named || w->goal == "dynastic" || w->goal == "vassalize") value = value * m.war.siege_ai_goal_value / 1000;
    }
    // E4.5.2: against what the besieger is, not against what the enemy has left: any capital is all of a small enemy, and
    // that way every siege in the world was worth 80% of the men who went there (55 out of 55 measured).
    const int against = m.war.refining() ? realm_development(s, tag) : realm_development(s, p->owner);
    return static_cast<int>(value / std::max(1, against));
}
// Men it would accept to lose for it, thousandths of those it brings.
int acceptable_loss(const MilitaryRules& m, int value) {
    return std::min<int>(m.war.siege_ai_max_loss, m.war.siege_ai_base_loss + static_cast<int>(static_cast<std::int64_t>(value) * m.war.siege_ai_value_loss / 1000));
}
// Can it be done: the city falls before the besiegers collapse and at a price the place is worth.
bool siege_is_sound(const SiegeOutlook& o, std::int64_t men, int acceptable) {
    if (o.days < 0 || o.collapse_day >= 0) return false;
    return (men - o.men_left) * 1000 <= men * acceptable;
}
// E4.5.2: what the AI saw and decided, for the report.
void note_siege(GameState& s, const MilitaryRules& m, const char* kind, const std::string& why, const std::string& tag, const std::string& province, std::int64_t men, std::int64_t more, const SiegeOutlook& o, int value, int acceptable, int fatigue, std::int64_t carried) {
    LogisticsStats* ls = s.logistics_stats.get();
    if (!ls) return;
    LogisticsStats::SiegeNote n;
    n.day = s.today;
    n.tag = tag;
    n.province = province;
    if (const world::ProvinceState* p = s.campaign.state(province)) n.holder = p->controller.empty() ? p->owner : p->controller;
    n.kind = kind;
    n.why = why;
    n.men = men;
    n.men_with_reinforcements = more;
    n.garrison = garrison_of(s, m, province);
    n.fatigue = fatigue;
    if (const auto oc = s.occupations.find(province); oc != s.occupations.end()) n.progress = oc->second.progress;
    n.carried = carried;
    if (const auto pg = s.province_goods.find(province); pg != s.province_goods.end())
        if (const auto f = pg->second.goods.find("grain"); f != pg->second.goods.end()) {
            n.grain = f->second.stock;
            n.grown = f->second.produced;
        }
    n.days = o.days;
    n.men_left = o.men_left;
    n.collapse_day = o.collapse_day;
    n.famine_day = o.famine_day;
    n.hunger_day = o.hunger_day;
    n.pace = o.pace;
    n.lost_climate = o.lost_climate;
    n.lost_hunger = o.lost_hunger;
    n.value = value;
    n.acceptable = acceptable;
    n.loss_share = men > 0 ? static_cast<int>((men - o.men_left) * 1000 / men) : 0;
    ls->note_siege(std::move(n));
}
// A siege going on: keep pressing it (besiegers at least the garrison left), keep the blockade (the
// city closed, and the forecast has it fall before the war may end), or give it up (why, for the
// diagnostics): too long, too weak to close the city, or a relief that makes the odds hopeless.
enum class Keep { Besiege, Blockade, GiveUp };
Keep keep_siege(GameState& s, const MilitaryRules& m, const MovementGraph& g, const std::string& tag, const std::string& province, std::string& why) {
    const Besiegers b = besiegers_in(s, m, tag, province);
    const std::int64_t theirs = enemies_near(s, m, g, tag, province, m.ai_field.intervene_days);
    if (theirs > 0 && odds_of(b.power, theirs, m.ai_field) == Odds::Hopeless) {
        why = "relief";
        return Keep::GiveUp;
    }
    if (m.war.active() && g.time_model() && b.men > 0) {
        // The siege as it now looks: nearly done and worth it, it goes on whatever it costs; hopeless, it is called off.
        const auto o = s.occupations.find(province);
        const int done = o != s.occupations.end() ? o->second.progress : 0;
        std::int64_t carried = 0, tired = 0;
        for (const auto& [id, x] : s.armies)
            if (x.owner == tag && x.province == province && !x.retreating) {
                carried += x.campaign.provisions;
                tired += static_cast<std::int64_t>(x.fatigue.level) * x.men();
            }
        const SiegeOutlook out = siege_outlook(s, m, g, province, tag, b.men, static_cast<int>(tired / b.men), carried, 0, m.war.siege_ai_horizon_days);
        const int value = siege_value(s, m, tag, province);
        const int fatigue_now = static_cast<int>(tired / b.men);
        if (!siege_is_sound(out, b.men, acceptable_loss(m, value))) {
            if (done >= m.war.siege_ai_near_fall && value >= m.war.siege_ai_capital_value / 10 && out.collapse_day < 0) {
                ++s.ai_diagnostics["siege_ai:costly_but_worth_it"];
                note_siege(s, m, "continue", "costly_but_worth_it", tag, province, b.men, b.men, out, value, acceptable_loss(m, value), fatigue_now, carried);
            } else {
                why = out.collapse_day >= 0 ? "logistics" : "too_costly";
                ++s.ai_diagnostics["siege_ai:called_off"];
                note_siege(s, m, "abort", why, tag, province, b.men, b.men, out, value, acceptable_loss(m, value), fatigue_now, carried);
                return Keep::GiveUp;
            }
        } else {
            note_siege(s, m, "continue", "sound", tag, province, b.men, b.men, out, value, acceptable_loss(m, value), fatigue_now, carried);
        }
    }
    const int garrison = garrison_of(s, m, province);
    if (b.men >= garrison) return Keep::Besiege;
    if (fortification_level(s, m, province) > 0 && b.men * 1000 >= static_cast<std::int64_t>(garrison) * m.sieges.fortification.blockade_share) {
        const world::ProvinceState* p = s.campaign.state(province);
        const std::string holder = p ? (p->controller.empty() ? p->owner : p->controller) : std::string{};
        if (forecast_siege(s, m, province, tag, b.men, b.supply, horizon_days(s, m, tag, holder)).days >= 0) return Keep::Blockade;
        why = "too_long";
        return Keep::GiveUp;
    }
    why = "too_weak";
    return Keep::GiveUp;
}
// Before marching on an enemy capital: the plan of P1.2.5 (men and power), then time. Advised or
// deferred, it must fall before the war may end (forecast with the men it would have, planning_supply,
// after the march); too weak to press but strong enough for a blockade with blockade_margin, with the
// power for its defenders, and the blockade would take it in time: a blockade.
CapitalPlan plan_siege(GameState& s, const MilitaryRules& m, const MovementGraph& g, const std::string& tag, const std::string& capital, int march_days,
                       CapitalPlan plan) {
    const world::ProvinceState* p = s.campaign.state(capital);
    const std::string holder = p ? (p->controller.empty() ? p->owner : p->controller) : std::string{};
    const int time = horizon_days(s, m, tag, holder) - march_days;
    const auto in_time = [&](std::int64_t men) {
        if (time <= 0) return false;
        plan.siege_days = forecast_siege(s, m, capital, tag, men, static_cast<int>(m.ai_sieges.planning_supply), time).days;
        return plan.siege_days >= 0;
    };
    if (m.war.active() && g.time_model() && (plan.verdict == Verdict::Advised || plan.verdict == Verdict::Deferred)) {
        // E4.5.1: from what really awaits it. It goes if it is sound; if more men would make it so it calls them; if a later
        // season would, it waits; otherwise it looks elsewhere. No month is forbidden: only what this place and this army can bear.
        const std::int64_t men = plan.verdict == Verdict::Advised ? plan.men : plan.gathered_men;
        std::int64_t tired = 0, carried = 0, all = 0;
        for (const auto& [id, x] : s.armies)
            if (x.owner == tag && !x.retreating) {
                tired += static_cast<std::int64_t>(x.fatigue.level) * x.men();
                carried += x.campaign.provisions;
                all += x.men();
            }
        const int fatigue = all > 0 ? static_cast<int>(tired / all) : 0;
        const int value = siege_value(s, m, tag, capital);
        const int acceptable = acceptable_loss(m, value);
        const int look = std::min(m.war.siege_ai_horizon_days, std::max(1, time));
        const SiegeOutlook now = siege_outlook(s, m, g, capital, tag, men, fatigue, carried, march_days, look);
        if (siege_is_sound(now, men, acceptable)) {
            plan.siege_days = now.days;
            ++s.ai_diagnostics["siege_ai:sound"];
            note_siege(s, m, "start", "sound", tag, capital, men, plan.gathered_men, now, value, acceptable, fatigue, carried);
            return plan;
        }
        const std::int64_t more = std::min<std::int64_t>(plan.gathered_men, men * m.war.siege_ai_reinforce / 1000);
        if (plan.verdict == Verdict::Advised && more > men && !plan.gather.empty()) {
            const SiegeOutlook with_more = siege_outlook(s, m, g, capital, tag, more, fatigue, carried, march_days, look);
            if (siege_is_sound(with_more, more, acceptable)) {
                plan.verdict = Verdict::Deferred;
                plan.siege_days = with_more.days;
                ++s.ai_diagnostics["siege_ai:reinforce_first"];
                note_siege(s, m, "reinforce", "more_men_make_it_sound", tag, capital, men, more, with_more, value, acceptable, fatigue, carried);
                return plan;
            }
        }
        const SiegeOutlook later = siege_outlook(s, m, g, capital, tag, men, fatigue, carried, march_days + m.war.siege_ai_wait_days, look);
        plan.verdict = Verdict::Discouraged;
        plan.gather.clear();
        if (siege_is_sound(later, men, acceptable)) {
            plan.short_of = "season";
            ++s.ai_diagnostics["siege_ai:wait_for_the_season"];
            note_siege(s, m, "wait", "season", tag, capital, men, plan.gathered_men, now, value, acceptable, fatigue, carried);
        } else {
            plan.short_of = now.hunger_day >= 0 || now.collapse_day >= 0 ? "logistics" : "too_costly";
            ++s.ai_diagnostics["siege_ai:change_target"];
            note_siege(s, m, "change_target", plan.short_of, tag, capital, men, plan.gathered_men, now, value, acceptable, fatigue, carried);
        }
        return plan;
    }
    if (plan.verdict == Verdict::Advised || plan.verdict == Verdict::Deferred) {
        if (!in_time(plan.verdict == Verdict::Advised ? plan.men : plan.gathered_men)) {
            plan.verdict = Verdict::Discouraged;
            plan.short_of = "time";
            plan.gather.clear();
        }
        return plan;
    }
    const int garrison = garrison_of(s, m, capital);
    const bool power_ok = plan.short_of == "garrison";  // only the men were short: the defenders can be faced
    // A blockade lasts: it must also stand against every enemy that can come within relief_days, with
    // the margin of the battles of P1.2.5 (the relief is the way a blockade is broken).
    if (power_ok && fortification_level(s, m, capital) > 0 &&
        plan.men * 1'000'000 >= static_cast<std::int64_t>(garrison) * m.sieges.fortification.blockade_share * m.ai_sieges.blockade_margin &&
        plan.power * 1000 >= enemies_near(s, m, g, tag, capital, m.ai_sieges.relief_days) * m.ai_capitals.battle_margin && in_time(plan.men)) {
        plan.verdict = Verdict::Blockade;
        if (m.war.active() && g.time_model()) {
            // E4.5.1: a blockade lives on what the land gives it: above all, it must be able to eat while it waits.
            const SiegeOutlook out = siege_outlook(s, m, g, capital, tag, plan.men, 0, 0, march_days, std::min(m.war.siege_ai_horizon_days, std::max(1, time)));
            const int value = siege_value(s, m, tag, capital);
            if (!siege_is_sound(out, plan.men, acceptable_loss(m, value))) {
                plan.verdict = Verdict::Discouraged;
                plan.short_of = "logistics";
                ++s.ai_diagnostics["siege_ai:change_target"];
                note_siege(s, m, "change_target", "blockade_logistics", tag, capital, plan.men, plan.men, out, value, acceptable_loss(m, value), 0, 0);
            } else {
                note_siege(s, m, "start", "blockade_sound", tag, capital, plan.men, plan.men, out, value, acceptable_loss(m, value), 0, 0);
            }
        }
    }
    return plan;
}

// E4.5.2, for the report: what kept this army where it stands, this month, when that is outside its supply lines.
void note_stay(GameState& s, const MilitaryRules& m, const Army& a, const char* why) {
    if (!s.logistics_stats) return;
    const std::string territory = logistics_territory(s, m, a);
    if (territory == "national" || territory == "allied") return;
    s.ai_diagnostics[std::string("stay_men:") + why] += a.men();
    ++s.ai_diagnostics[std::string("stay_months:") + why];
}

// E4.5.2: an army with nothing to do where it is, and going hungry there, goes back to its lines if they are within reach:
// what it has taken stays taken, and at home it recovers. Returns whether it left.
bool withdraw_if_idle_and_hungry(GameState& s, const MilitaryRules& m, const MovementGraph& g, std::uint64_t id) {
    if (!m.war.refining()) return false;
    const Army& a = s.armies.at(id);
    if (a.supply_permille >= 1000 || fed_by_supply_lines(s, m, a) || g.index(a.province) < 0) return false;
    const std::string owner = a.owner;
    const auto within_lines = [&](int v) {
        const world::ProvinceState* ps = s.campaign.state(g.id(v));
        return ps && (ps->controller.empty() ? ps->owner : ps->controller) == owner && ps->owner == owner;
    };
    const PathResult way = g.nearest(a.province, a.km_per_day, passable_for(s, m, g, owner), within_lines, m.war.ai_withdraw_days, s.today + 1);
    if (!way.found || way.provinces.empty() || !order_move(s, m, g, id, way.provinces.back(), false).ok) return false;
    ++s.ai_diagnostics["war:withdrew_to_its_lines"];
    return true;
}

void command(GameState& s, const EconomyRules& r, const MilitaryRules& m, const MovementGraph& g, const AiMilitaryPolicy& p) {
    std::vector<std::string> tags;
    for (const auto& [tag, c] : s.countries)
        if (tag != s.player && provinces_held(s, tag) > 0) tags.push_back(tag);
    const auto ledgers = forecast_all(s, r);
    for (const std::string& tag : tags) {
        const auto lit = ledgers.find(tag);
        if (lit == ledgers.end()) continue;
        const Ledger& l = lit->second.first;
        const bool war = !enemies_of(s, tag).empty();
        const bool revolt = facing_revolt(s, tag);  // ED-3.2: a movement in arms against the state (sim/rebellion.cpp leads that fight)
        CampaignDiagnostics* diagnostics = s.campaign_diagnostics.get();
        if (diagnostics) diagnostics->note_month_of(tag, war, s.today);
        const bool season_ai = campaign_active(m, g) && m.campaign.season_ai;  // E4.4
        std::vector<std::uint64_t> mine;
        for (const auto& [id, a] : s.armies)
            if (a.owner == tag) mine.push_back(id);

        // 1. Peace and a deficit: disband the smallest army (its upkeep is the cause).
        const bool cuts = campaign_active(m, g) ? deficit_calls_for_cuts(m.campaign, l.balance(), l.campaign + l.war, l.reinforcement, treasury_account(s, tag)) : l.balance() < 0;  // E4.4.1
        if (!war && !revolt && cuts && !mine.empty()) {
            std::uint64_t smallest = mine.front();
            for (const std::uint64_t id : mine)
                if (s.armies.at(id).men() < s.armies.at(smallest).men()) smallest = id;
            CampaignDiagnostics::Disband record;
            if (diagnostics) {
                const Army& x = s.armies.at(smallest);
                const CountryEconomy& ce = s.countries.at(tag);
                record.day = s.today;
                record.tag = tag;
                record.army = smallest;
                record.men = x.men();
                record.regiments = static_cast<int>(x.regiments.size());
                record.province = x.province;
                record.reason = l.balance() + l.campaign + l.reinforcement < 0 ? "structural" : !campaign_active(m, g) && l.balance() + l.campaign < 0 ? "reinforcement" : "cannot_carry";
                record.treasury = treasury_account(s, tag);
                record.debt = ce.debt();
                record.loans = static_cast<int>(ce.loans.size());
                record.income = l.income();
                record.military = l.military;
                record.reinforcement = l.reinforcement;
                record.campaign = l.campaign;
                record.balance = l.balance();
                record.regiments_left = regiments_of(s, tag) - record.regiments;
                if (const auto w = diagnostics->last_war_day.find(tag); w != diagnostics->last_war_day.end()) record.days_since_war = s.today - w->second;
                if (const auto w = diagnostics->last_recruit_day.find(tag); w != diagnostics->last_recruit_day.end()) record.days_since_recruit = s.today - w->second;
                if (const auto pg = s.province_goods.find(x.province); pg != s.province_goods.end()) {
                    if (const auto f = pg->second.goods.find("wood"); f != pg->second.goods.end()) record.wood_stock = f->second.stock;
                    if (const auto f = pg->second.goods.find("cloth"); f != pg->second.goods.end()) record.cloth_stock = f->second.stock;
                }
            }
            if (disband(s, smallest, false).ok) {
                mine.erase(std::find(mine.begin(), mine.end(), smallest));
                if (diagnostics) diagnostics->disbands.push_back(record);
            }
        }

        // 2. Recruit one regiment of infantry a month up to the target, if the accounts allow it.
        const int limit = regiment_limit(s, r, tag);
        const int peace_target = static_cast<int>(limit * p.peace_share / 1000);
        const int target = war ? limit : m.war.enabled ? establishment_target(s, tag, peace_target) : peace_target;  // E4.5: the army of peace it weighed
        const auto* infantry = r.unit("infantry");
        const std::string ground = home_province(s, tag);  // where it raises its regiments (sim/military.hpp)
        if (infantry && !ground.empty() && regiments_of(s, tag) + regiments_in_training(s, tag) < target) {
            // Upkeep of the regiments already in training counts as if they were ready.
            Money pending = 0;
            for (const auto& [id, t] : s.recruitments)
                if (t.owner == tag)
                    if (const auto* u = r.unit(t.type)) pending += u->upkeep_monthly;
            const Money after = l.balance() - pending - infantry->upkeep_monthly;
            const bool affordable = after * 1000 >= l.income() * p.balance_margin && treasury_account(s, tag) * 1000 >= infantry->recruit * p.treasury_factor;
            if (affordable && recruit(s, r, m, tag, ground, "infantry", nullptr, false).ok && diagnostics) diagnostics->last_recruit_day[tag] = s.today;
        }

        // 3. Armies standing together become one; then commanders, at war.
        for (std::size_t i = 0; i < mine.size(); ++i)
            for (std::size_t j = i + 1; j < mine.size(); ++j) {
                if (!s.armies.count(mine[i]) || !s.armies.count(mine[j])) continue;
                const Army& a = s.armies.at(mine[i]);
                const Army& b = s.armies.at(mine[j]);
                if (a.province == b.province && !a.moving() && !b.moving()) (void)merge_armies(s, mine[i], mine[j], false);
            }
        mine.erase(std::remove_if(mine.begin(), mine.end(), [&](std::uint64_t id) { return !s.armies.count(id); }), mine.end());
        if (war) {
            for (const std::uint64_t id : mine) {
                if (s.armies.at(id).commander != 0) continue;
                std::uint64_t free = 0;
                for (const auto& [cid, c] : s.commanders)
                    if (c.owner == tag && c.army == 0) {
                        free = cid;
                        break;
                    }
                if (free == 0 && treasury_account(s, tag) * 1000 >= r.commander_hire_cost * p.treasury_factor * 2)
                    (void)hire_commander(s, r, m, tag, &free, false);
                if (free != 0) (void)assign_commander(s, free, id, false);
            }
        }

        // 4. Orders: at war, rested armies march on the nearest enemy province
        //    (an enemy army there first); in peace, armies abroad come home.
        //    P1.2.5: an enemy capital only when it is worth it (assess_capital).
        std::set<std::uint64_t> committed;  // armies given a task this month
        for (const std::uint64_t id : mine) {
            if (committed.count(id)) continue;
            const Army& a = s.armies.at(id);
            // P1.2.9: an army marching on an enemy army in the field weighs the battle again every month.
            if (war && a.moving() && a.battle == 0 && !a.retreating && !a.regiments.empty() && !in_forced_return(s, m, a)) {
                const std::string& dest = a.order.destination;
                const world::ProvinceState* dp = s.campaign.state(dest);
                bool enemy_there = false;
                for (const auto& [oid, o] : s.armies)
                    if (o.province == dest && !o.retreating && at_war(s, o.owner, tag)) enemy_there = true;
                const bool their_capital = dp && dp->owner != tag && fortified(s, m, dest);  // weighed as a capital (P1.2.5)
                if (enemy_there && !their_capital) {
                    const FieldPlan f = assess_field(s, m, g, p, tag, id, dest, committed);
                    const bool own_soil = dp && dp->owner == tag;
                    const world::Nation* n = s.campaign.nation(tag);
                    if (choose_field(f, own_soil, n && n->capital == dest) == FieldChoice::Decline && cancel_order(s, id, false).ok)
                        ++s.ai_diagnostics["field_called_off_on_the_march"];
                }
                // E4.4: a campaign in the wrong season stops at the next month's reckoning.
                if (season_ai && !s.armies.at(id).order.destination.empty() && g.index(dest) >= 0) {
                    const int left = days_to_arrival(s, m, g, s.armies.at(id));
                    const SeasonWeighing w = weigh_season(m.campaign, season_outlook(s, r, m, g, s.armies.at(id), dest, std::max(0, left)));
                    if (w.choice == SeasonChoice::WinterQuarters || w.choice == SeasonChoice::Halt) {
                        if (cancel_order(s, id, false).ok) ++s.ai_diagnostics["season:called_off_on_the_march"];
                        if (w.choice == SeasonChoice::WinterQuarters) (void)enter_quarters(s, m, g, id, false);
                    } else if (w.choice == SeasonChoice::SlowDown) {
                        ++s.ai_diagnostics["season:slow_down_on_the_march"];
                    }
                }
                continue;
            }
            if (a.moving() || a.battle != 0 || a.retreating || a.regiments.empty()) continue;
            // E4.4.1: in peace, the months ahead: from the climate, what it can do about them, what it can afford.
            if (!war && season_ai) {
                const SeasonPlan plan = season_plan(s, m, g, a, l);
                if (a.supply_permille < 1000 && buy_provisions_if_sensible(s, m, g, id, l, "peace").ok) ++s.ai_diagnostics["season:peace_provisions"];
                if (a.campaign.quarters) {
                    if (plan.months_to_danger < 0 || plan.months_to_danger > 1) {
                        (void)leave_quarters(s, id, false);
                        ++s.ai_diagnostics["season:peace_left_quarters"];
                    }
                } else {
                    if (plan.prepare && prepare_campaign(s, m, g, id, plan.against_heat ? CampaignPreparation::Heat : plan.fuel_only ? CampaignPreparation::Fuel : CampaignPreparation::Cold, false).ok) ++s.ai_diagnostics["season:peace_prepared"];
                    else if (plan.months_to_danger >= 0 && plan.refused[0] != 0) ++s.ai_diagnostics[std::string("season:peace_no_preparation_") + plan.refused];
                    if (plan.quarters && plan.look_for_room) {
                        // Somewhere of its own within reach with room for all its men.
                        const auto roomy = [&](int v) {
                            const world::ProvinceState* ps = s.campaign.state(g.id(v));
                            if (!ps || (ps->controller.empty() ? ps->owner : ps->controller) != tag) return false;
                            const auto pe = s.provinces.find(g.id(v));
                            return pe != s.provinces.end() && lodging_permille(m.campaign, a.men(), pe->second.development) >= 1000;
                        };
                        const PathResult site = g.nearest(a.province, a.km_per_day, passable_for(s, m, g, tag), roomy, m.campaign.ai_site_search_days, s.today + 1);
                        if (site.found && site.provinces.back() != a.province && order_move(s, m, g, id, site.provinces.back(), false).ok) {
                            ++s.ai_diagnostics["season:peace_to_a_roomier_province"];
                            continue;
                        }
                    }
                    if (plan.quarters && enter_quarters(s, m, g, id, false).ok) ++s.ai_diagnostics["season:peace_quarters"];
                }
            }
            std::int64_t morale = 0, full = 0;
            for (const Regiment& reg : a.regiments) {
                morale += reg.morale;
                full += reg.max_morale;
            }
            if (war) {
                if (full == 0 || morale * 1000 < full * p.march_morale) {
                    ++s.ai_diagnostics["war_army_months:morale_low"];  // P1.2.8 diagnostics
                    if (withdraw_if_idle_and_hungry(s, m, g, id)) {
                        committed.insert(id);
                        continue;
                    }
                    note_stay(s, m, a, "morale_low");
                    continue;
                }
                if (m.fatigue.enabled && a.fatigue.level >= m.fatigue.ai_new_march_below) {
                    ++s.ai_diagnostics["war_army_months:fatigue_high"];  // E4.2: it recovers first
                    if (withdraw_if_idle_and_hungry(s, m, g, id)) {
                        committed.insert(id);
                        continue;
                    }
                    note_stay(s, m, a, "fatigue_high");
                    continue;
                }
                if (in_forced_return(s, m, a)) {
                    ++s.ai_diagnostics["war_army_months:forced_return"];
                    continue;  // P1.2.3: home first (the march sees to it)
                }
                const auto enemies = enemies_of(s, tag);
                const auto enemy = [&](const std::string& t) { return std::find(enemies.begin(), enemies.end(), t) != enemies.end(); };
                const auto held_by_enemy = [&](const world::ProvinceState& ps) { return enemy(ps.controller.empty() ? ps.owner : ps.controller); };
                // Another state's capital held by an enemy: taken only by an offensive siege, weighed apart
                // (P1.2.5). Its own capital held by an enemy is freed, not besieged (P1.2.4): an open target.
                auto enemy_capital = [&](int v) {
                    const world::ProvinceState* ps = s.campaign.state(g.id(v));
                    return ps && ps->owner != tag && fortified(s, m, g.id(v)) && occupiable(s, m, g.id(v)) && held_by_enemy(*ps);
                };
                auto enemy_holds = [&](int v) {
                    const world::ProvinceState* ps = s.campaign.state(g.id(v));
                    return ps && occupiable(s, m, g.id(v)) && held_by_enemy(*ps) && !enemy_capital(v);
                };
                std::set<std::string> enemy_armies;  // provinces with an enemy army standing in them
                for (const auto& [oid, o] : s.armies)
                    if (!o.retreating && enemy(o.owner)) enemy_armies.insert(o.province);
                // An enemy army in the field (an enemy army inside an enemy capital is its defence: weighed with it).
                auto enemy_army = [&](int v) { return enemy_armies.count(g.id(v)) > 0 && !enemy_capital(v); };
                const auto passable = passable_for(s, m, g, tag);
                // Staying in an enemy province that is not taken yet: hold it (occupation runs); in an enemy
                // capital, while the siege can go on (as many men as the garrison, the rule of the siege).
                const int here = g.index(a.province);
                if (here >= 0 && enemy_holds(here)) {
                    ++s.ai_diagnostics["war_army_months:holding_an_occupation"];
                    note_stay(s, m, a, "holding_an_occupation");
                    continue;
                }
                if (here >= 0 && enemy_capital(here) && m.ai_sieges.enabled) {
                    // P1.3.3: weighed every month: pressed, blockaded, or given up (then another target).
                    std::string why;
                    const Keep keep = keep_siege(s, m, g, tag, a.province, why);
                    if (keep == Keep::Besiege) {
                        ++s.ai_diagnostics["war_army_months:besieging"];
                        note_stay(s, m, a, "besieging");
                        continue;
                    }
                    if (keep == Keep::Blockade) {
                        ++s.ai_diagnostics["war_army_months:blockading"];
                        note_stay(s, m, a, "blockading");
                        continue;
                    }
                    ++s.ai_diagnostics["siege_given_up:" + why];
                }
                if (here >= 0 && enemy_capital(here) && !m.ai_sieges.enabled && a.men() >= garrison_of(s, m, a.province)) {
                    ++s.ai_diagnostics["war_army_months:besieging"];
                    continue;
                }
                // P1.3.2: with the walls of the fortification, a siege also goes on as a blockade (its
                // state's besiegers at least blockade_share of the garrison left): the city wears down.
                if (here >= 0 && enemy_capital(here) && !m.ai_sieges.enabled && fortification_level(s, m, a.province) > 0) {
                    std::int64_t besiegers = 0;
                    for (const auto& [oid, o] : s.armies)
                        if (o.owner == tag && o.province == a.province && !o.retreating) besiegers += o.men();
                    if (besiegers * 1000 >= static_cast<std::int64_t>(garrison_of(s, m, a.province)) * m.sieges.fortification.blockade_share) {
                        ++s.ai_diagnostics["war_army_months:blockading"];
                        continue;
                    }
                }
                // E4.4: before choosing where to go, whether to go at all. The nearest thing it could do is
                // weighed against what the season would cost; what it then chooses is as before.
                if (season_ai) {
                    const PathResult nearest_goal = g.nearest(a.province, a.km_per_day, passable, enemy_holds, p.war_reach_days, s.today + 1);
                    const std::string season_target = nearest_goal.found ? nearest_goal.provinces.back() : a.province;
                    SeasonOutlook o = season_outlook(s, r, m, g, a, season_target, nearest_goal.found ? nearest_goal.days : 0);
                    o.has_target = nearest_goal.found;
                    SeasonWeighing w = weigh_season(m.campaign, o);
                    // Nothing within reach: no campaign to weigh, only where to wait. What follows goes on as before.
                    if (!o.has_target) {
                        w.choice = SeasonChoice::Continue;
                        if (o.in_danger_here && o.can_quarter) w.choice = SeasonChoice::WinterQuarters;
                    }
                    // Stopping where no supply lines reach would only starve it: it falls back to its own lands.
                    const bool stranded = !fed_by_supply_lines(s, m, a);
                    if (w.choice == SeasonChoice::Halt && (o.in_danger_here || stranded)) {
                        // Somewhere friendly and, if it is the climate it flees, milder within a month's march?
                        const int low_here = g.time_model()->forecast_day(g.index(a.province), s.today + 30).low;
                        const auto milder = [&](int v) {
                            const world::ProvinceState* ps = s.campaign.state(g.id(v));
                            if (!ps || (ps->controller.empty() ? ps->owner : ps->controller) != tag) return false;
                            return stranded || g.time_model()->forecast_day(v, s.today + 30).low >= low_here + 50;
                        };
                        const PathResult refuge = g.nearest(a.province, a.km_per_day, passable, milder, 30, s.today + 1);
                        if (refuge.found && order_move(s, m, g, id, refuge.provinces.back(), false).ok) {
                            ++s.ai_diagnostics["season:withdraw"];
                            committed.insert(id);
                            continue;
                        }
                    }
                    if (o.has_target) ++s.ai_diagnostics[std::string("season:") + season_choice_name(w.choice) + (w.affordable ? "" : "_unaffordable")];
                    else ++s.ai_diagnostics["season:no_target"];
                    if (a.campaign.quarters && (w.choice == SeasonChoice::Continue || w.choice == SeasonChoice::SlowDown)) {
                        (void)leave_quarters(s, id, false);
                        ++s.ai_diagnostics["season:resume"];
                    }
                    if (w.choice == SeasonChoice::WinterQuarters) {
                        (void)enter_quarters(s, m, g, id, false);
                        note_stay(s, m, a, "season_quarters");
                        continue;
                    }
                    if (w.choice == SeasonChoice::Prepare) {
                        (void)prepare_campaign(s, m, g, id, o.prepare_against_heat ? CampaignPreparation::Heat : CampaignPreparation::Cold, false);
                        note_stay(s, m, a, "season_prepare");
                        continue;
                    }
                    if (w.choice == SeasonChoice::Halt || w.choice == SeasonChoice::Withdraw) {
                        note_stay(s, m, a, w.choice == SeasonChoice::Halt ? "season_halt" : "season_withdraw");
                        continue;
                    }
                    // E4.4.1: going where the land will not feed it: grain to carry, if it is worth it and affordable.
                    if (o.has_target && in_supply_lines(s, m, a) && buy_provisions_if_sensible(s, m, g, id, l, "war").ok) ++s.ai_diagnostics["season:war_provisions"];
                }
                PathResult goal = g.nearest(a.province, a.km_per_day, passable, enemy_army, p.war_reach_days, s.today + 1);
                bool avoid_armies = false;  // P1.2.9: the battle declined, the provinces where enemies stand too
                if (goal.found) {
                    const std::string field = goal.provinces.back();
                    const FieldPlan f = assess_field(s, m, g, p, tag, id, field, committed);
                    const world::ProvinceState* tp = s.campaign.state(field);
                    const bool own_soil = tp && tp->owner == tag;
                    const world::Nation* n = s.campaign.nation(tag);
                    const FieldChoice choice = choose_field(f, own_soil, n && n->capital == field);
                    ++s.ai_diagnostics[std::string("field_odds_") + odds_name(f.odds)];
                    if (choice == FieldChoice::Gather) {
                        ++s.ai_diagnostics["field_gathered"];
                        const std::string rally = s.armies.at(f.rally).province;
                        committed.insert(f.rally);
                        for (const std::uint64_t other : f.gather)
                            if (order_move(s, m, g, other, rally, false).ok) committed.insert(other);
                        continue;
                    }
                    if (choice == FieldChoice::Decline) {
                        ++s.ai_diagnostics["field_declined"];
                        goal = PathResult{};
                        avoid_armies = true;
                    } else {
                        ++s.ai_diagnostics[own_soil && f.odds != Odds::Favourable ? "field_attack_to_defend" : "field_attack"];
                    }
                }
                auto open_target = [&](int v) { return enemy_holds(v) && !(avoid_armies && enemy_armies.count(g.id(v))); };
                if (!goal.found) {
                    const PathResult open = g.nearest(a.province, a.km_per_day, passable, open_target, p.war_reach_days, s.today + 1);
                    const PathResult capital = g.nearest(a.province, a.km_per_day, passable, enemy_capital, p.war_reach_days, s.today + 1);
                    const int preference = m.ai_sieges.enabled ? m.ai_sieges.capital_preference_days : 0;
                    if (capital.found && (!open.found || capital.days <= open.days + preference)) {
                        const std::string besieged = capital.provinces.back();
                        // P1.3.4 diagnostics: a capital weighed though an open target was nearer.
                        if (open.found && capital.days > open.days) ++s.ai_diagnostics["siege_choice:capital_weighed_on_preference"];
                        CapitalPlan plan = assess_capital(s, m, g, p, tag, id, besieged, committed);
                        if (m.ai_sieges.enabled) plan = plan_siege(s, m, g, tag, besieged, capital.days, plan);
                        // P1.3.4: worth it? The capital against the nearest open target, by value per day of
                        // campaign: development (the war score counts it the same) x capital_value_weight over
                        // the days to march and besiege it, against development over the days to march and
                        // occupy the open one. A fortified capital can be not worth its siege.
                        if (m.ai_sieges.enabled && m.ai_sieges.capital_value_weight > 0 && open.found && plan.verdict != Verdict::Discouraged && plan.siege_days >= 0) {
                            const auto dev = [&](const std::string& p) {
                                const auto pe = s.provinces.find(p);
                                return static_cast<std::int64_t>(pe == s.provinces.end() ? 1 : std::max(1, pe->second.development));
                            };
                            const std::int64_t capital_days = capital.days + plan.siege_days, open_days = open.days + m.occupation_days;
                            if (dev(besieged) * m.ai_sieges.capital_value_weight * open_days < dev(open.provinces.back()) * 1000 * capital_days) {
                                ++s.ai_diagnostics["siege_choice:capital_not_worth_it"];
                                plan.verdict = Verdict::Discouraged;
                                plan.short_of = "value";
                                plan.gather.clear();
                            }
                        }
                        if (plan.verdict == Verdict::Blockade) {
                            ++s.ai_diagnostics["siege_plan_blockade"];
                            if (open.found && capital.days > open.days) ++s.ai_diagnostics["siege_choice:capital_on_preference"];
                            if (order_move(s, m, g, id, besieged, false).ok) committed.insert(id);
                            continue;
                        }
                        if (plan.verdict == Verdict::Advised) {
                            ++s.ai_diagnostics["capital_advised"];
                            if (open.found && capital.days > open.days) ++s.ai_diagnostics["siege_choice:capital_on_preference"];
                            if (order_move(s, m, g, id, besieged, false).ok) committed.insert(id);
                            continue;
                        }
                        if (plan.verdict == Verdict::Deferred) {
                            // Gather first: the others march on the rally army and merge with it there.
                            ++s.ai_diagnostics["capital_deferred"];
                            const std::string rally = s.armies.at(plan.rally).province;
                            committed.insert(plan.rally);
                            ++s.ai_diagnostics["war_army_months:waiting_to_gather"];
                            for (const std::uint64_t other : plan.gather)
                                if (order_move(s, m, g, other, rally, false).ok) {
                                    ++s.ai_diagnostics["capital_gather_orders"];
                                    committed.insert(other);
                                }
                            continue;
                        }
                        ++s.ai_diagnostics["capital_discouraged"];
                        ++s.ai_diagnostics["why:" + plan.short_of + ":" + tag + ">" + besieged];
                    }
                    goal = open;
                }
                if (!goal.found) {
                    ++s.ai_diagnostics["war_army_months:no_target_within_reach"];
                    if (withdraw_if_idle_and_hungry(s, m, g, id)) {
                        committed.insert(id);
                        continue;
                    }
                    note_stay(s, m, a, "no_target_within_reach");
                } else if (!order_move(s, m, g, id, goal.provinces.back(), false).ok) {
                    ++s.ai_diagnostics["war_army_months:order_refused"];
                    note_stay(s, m, a, "order_refused");
                }
                else {
                    ++s.ai_diagnostics["war_army_months:ordered"];
                    ++s.ai_diagnostics[std::string("siege_choice:ordered_to_") + (avoid_armies || !enemy_armies.count(goal.provinces.back()) ? "open" : "field")];
                }
            } else {
                const world::ProvinceState* ps = s.campaign.state(a.province);
                const bool home = ps && ps->owner == tag;
                if (!home && !ground.empty() && !order_move(s, m, g, id, ground, false).ok) note_stay(s, m, a, "peace_no_way_home");
            }
        }
    }
}

}  // namespace

int siege_worth(const GameState& s, const MilitaryRules& m, const std::string& tag, const std::string& province) { return siege_value(s, m, tag, province); }
int siege_loss_accepted(const MilitaryRules& m, int worth) { return acceptable_loss(m, worth); }

// E4.2: the pace of each army of the AI, a local decision from what it sees that day. A tired army
// halts where no enemy stands until it has recovered, keeping its order; only a fresh one forces a
// march, and only towards an enemy army. Its goals are not touched, and it plans nothing by season.
void choose_paces(GameState& s, const MilitaryRules& m, const MovementGraph& g) {
    const FatigueRules& f = m.fatigue;
    std::vector<std::uint64_t> ids;
    for (const auto& [id, a] : s.armies)
        if (a.owner != s.player && a.moving() && a.battle == 0 && !a.retreating && !a.regiments.empty()) ids.push_back(id);
    for (const std::uint64_t id : ids) {
        const Army& a = s.armies.at(id);
        if (in_forced_return(s, m, a)) continue;
        const auto enemy_at = [&](const std::string& province) {
            for (const auto& [oid, o] : s.armies)
                if (o.province == province && !o.retreating && at_war(s, o.owner, a.owner)) return true;
            return false;
        };
        MarchPace pace = MarchPace::Ordinary;
        if (a.order.pace == MarchPace::Rest && a.fatigue.level >= f.ai_resume_below) pace = MarchPace::Rest;
        else if (a.fatigue.level >= f.ai_rest_from && !enemy_at(a.province)) pace = MarchPace::Rest;
        // E4.4: no forced march into a cold or a heat that already bites: it would slow down instead.
        else if (a.fatigue.level < f.ai_forced_below && enemy_at(a.order.destination) &&
                 (!m.campaign.enabled || !m.campaign.season_ai || (cold_severity(m.exposure, g.time_model()->thermal_day(g.index(a.province), -1, s.today).low) == 0 && heat_severity(m.exposure, g.time_model()->thermal_day(g.index(a.province), -1, s.today).high) == 0)))
            pace = MarchPace::Forced;
        if (pace != a.order.pace && set_march_pace(s, m, id, pace, false).ok && pace == MarchPace::Rest) ++s.ai_diagnostics["army_halts_for_fatigue"];
    }
}

void install_military_ai(Simulation& simulation, const EconomyRules& economy, const MilitaryRules& rules, std::shared_ptr<const MovementGraph> graph,
                         AiMilitaryPolicy policy) {
    if (graph && fatigue_active(rules, *graph)) simulation.add_system("ai_march_pace", Phase::Daily, [rules, graph](GameState& s, Rng&) { choose_paces(s, rules, *graph); });
    simulation.add_system("ai_military", Phase::Monthly, [economy, rules, graph, policy](GameState& s, Rng&) {
        if (graph) command(s, economy, rules, *graph, policy);
    });
}

}  // namespace aeternum::sim

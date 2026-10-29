#include "sim/ai.hpp"

#include <algorithm>
#include <set>

#include "sim/currency.hpp"

namespace aeternum::sim {

namespace {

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
        if (c == s.countries.end() || l == ledgers.end()) continue;
        // 1. Debt costs interest: repay whenever the money is there.
        while (can_repay_loan(s, tag).ok) repay_loan(s, tag, false);
        // 2. Very low stability: lower the taxes one step.
        if (c->second.stability < p.lower_taxes_below && c->second.tax_level > 0) set_tax_level(s, r, tag, c->second.tax_level - 1, false);
        // 3. With no debt left, money above the reserve goes into the least developed
        //    province, if that point pays itself back within the policy's horizon.
        if (!c->second.loans.empty()) continue;
        const Money reserve = l->second.first.income() * p.reserve_months / 1000;
        std::sort(provinces.begin(), provinces.end());
        int done = 0;
        for (const auto& [dev, id] : provinces) {
            if (done >= p.investments_per_month) break;
            const Money cost = investment_cost(s, r, id);
            if (treasury_account(s, tag) - cost < reserve) break;  // all in ducati di conto
            const Money gain = development_gain(s, r, id);
            if (gain <= 0 || cost > gain * p.max_payback_months) break;  // the least developed is the best return
            if (invest_in_province(s, r, tag, id, false).ok) ++done;
        }
    }
}

}  // namespace

void install_economic_ai(Simulation& simulation, const EconomyRules& rules, AiEconomyPolicy policy) {
    simulation.add_system("ai_economy", Phase::Monthly, [rules, policy](GameState& s, Rng&) { decide(s, rules, policy); });
}

namespace {

// The province where a state raises its regiments: its capital when it holds and
// controls it, otherwise its most developed controlled province (then the id).
std::string recruiting_ground(const GameState& s, const std::string& tag) {
    const world::Nation* n = s.campaign.nation(tag);
    if (n && !n->capital.empty())
        if (const world::ProvinceState* p = s.campaign.state(n->capital); p && p->owner == tag && (p->controller.empty() || p->controller == tag))
            return n->capital;
    std::string best;
    int dev = -1;
    for (const auto& [id, p] : s.campaign.provinces) {
        if (p.owner != tag || (!p.controller.empty() && p.controller != tag)) continue;
        const auto pe = s.provinces.find(id);
        const int d = pe == s.provinces.end() ? 0 : pe->second.development;
        if (d > dev) {
            dev = d;
            best = id;
        }
    }
    return best;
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
        std::vector<std::uint64_t> mine;
        for (const auto& [id, a] : s.armies)
            if (a.owner == tag) mine.push_back(id);

        // 1. Peace and a deficit: disband the smallest army (its upkeep is the cause).
        if (!war && l.balance() < 0 && !mine.empty()) {
            std::uint64_t smallest = mine.front();
            for (const std::uint64_t id : mine)
                if (s.armies.at(id).men() < s.armies.at(smallest).men()) smallest = id;
            if (disband(s, smallest, false).ok) mine.erase(std::find(mine.begin(), mine.end(), smallest));
        }

        // 2. Recruit one regiment of infantry a month up to the target, if the accounts allow it.
        const int limit = regiment_limit(s, r, tag);
        const int target = war ? limit : static_cast<int>(limit * p.peace_share / 1000);
        const auto* infantry = r.unit("infantry");
        const std::string ground = recruiting_ground(s, tag);
        if (infantry && !ground.empty() && regiments_of(s, tag) + regiments_in_training(s, tag) < target) {
            // Upkeep of the regiments already in training counts as if they were ready.
            Money pending = 0;
            for (const auto& [id, t] : s.recruitments)
                if (t.owner == tag)
                    if (const auto* u = r.unit(t.type)) pending += u->upkeep_monthly;
            const Money after = l.balance() - pending - infantry->upkeep_monthly;
            const bool affordable = after * 1000 >= l.income() * p.balance_margin && treasury_account(s, tag) * 1000 >= infantry->recruit * p.treasury_factor;
            if (affordable) (void)recruit(s, r, m, tag, ground, "infantry", nullptr, false);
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
        for (const std::uint64_t id : mine) {
            const Army& a = s.armies.at(id);
            if (a.moving() || a.battle != 0 || a.retreating || a.regiments.empty()) continue;
            std::int64_t morale = 0, full = 0;
            for (const Regiment& reg : a.regiments) {
                morale += reg.morale;
                full += reg.max_morale;
            }
            if (war) {
                if (full == 0 || morale * 1000 < full * p.march_morale) continue;
                const auto enemies = enemies_of(s, tag);
                auto enemy_holds = [&](int v) {  // and the army could take it: a capital needs a siege
                    const world::ProvinceState* ps = s.campaign.state(g.id(v));
                    if (!ps || !occupiable(s, m, g.id(v))) return false;
                    const std::string& holder = ps->controller.empty() ? ps->owner : ps->controller;
                    return std::find(enemies.begin(), enemies.end(), holder) != enemies.end();
                };
                std::set<std::string> enemy_armies;  // provinces with an enemy army standing in them
                for (const auto& [oid, o] : s.armies)
                    if (!o.retreating && std::find(enemies.begin(), enemies.end(), o.owner) != enemies.end()) enemy_armies.insert(o.province);
                auto enemy_army = [&](int v) { return enemy_armies.count(g.id(v)) > 0; };
                const auto passable = passable_for(s, m, g, tag);
                // Staying in an enemy province that is not taken yet: hold it (occupation runs).
                const int here = g.index(a.province);
                if (here >= 0 && enemy_holds(here)) continue;
                PathResult goal = g.nearest(a.province, a.km_per_day, passable, enemy_army, p.war_reach_days);
                if (!goal.found) goal = g.nearest(a.province, a.km_per_day, passable, enemy_holds, p.war_reach_days);
                if (goal.found) (void)order_move(s, m, g, id, goal.provinces.back(), false);
            } else {
                const world::ProvinceState* ps = s.campaign.state(a.province);
                const bool home = ps && ps->owner == tag;
                if (!home && !ground.empty()) (void)order_move(s, m, g, id, ground, false);
            }
        }
    }
}

}  // namespace

void install_military_ai(Simulation& simulation, const EconomyRules& economy, const MilitaryRules& rules, std::shared_ptr<const MovementGraph> graph,
                         AiMilitaryPolicy policy) {
    simulation.add_system("ai_military", Phase::Monthly, [economy, rules, graph, policy](GameState& s, Rng&) {
        if (graph) command(s, economy, rules, *graph, policy);
    });
}

}  // namespace aeternum::sim

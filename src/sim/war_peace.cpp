#include "sim/war_peace.hpp"

#include "sim/strategy.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

#include "sim/date.hpp"
#include "sim/economy.hpp"
#include "sim/war_city.hpp"
#include "sim/war_crown.hpp"
#include "sim/succession.hpp"
#include "sim/territory.hpp"
#include "sim/treaties.hpp"

namespace aeternum::sim {

namespace {

const std::string& holder_of(const world::ProvinceState& p) { return p.controller.empty() ? p.owner : p.controller; }

std::string name_of(const GameState& s, const std::string& tag) {
    const world::Nation* n = s.campaign.nation(tag);
    return n ? n->name : tag;
}

bool between(const WarRecord& w, const std::string& a, const std::string& b) { return (w.a == a && w.b == b) || (w.a == b && w.b == a); }

int development_of(const GameState& s, const std::string& province) {
    const auto pe = s.provinces.find(province);
    return pe == s.provinces.end() ? 0 : pe->second.development;
}

int provinces_owned(const GameState& s, const std::string& tag) {
    int n = 0;
    for (const auto& [id, p] : s.campaign.provinces) n += p.owner == tag ? 1 : 0;
    return n;
}

bool has_relation(const GameState& s, const char* type, const std::string& a, const std::string& b) {
    for (const world::Relation& r : s.campaign.relations)
        if (r.type == type && ((r.a == a && r.b == b) || (r.a == b && r.b == a))) return true;
    return false;
}

// The state's war with this enemy: months since it began.
int months_of(const GameState& s, const std::string& a, const std::string& b) {
    if (const WarRecord* w = war_record(s, a, b)) return std::max(0, (s.today - w->start) * 12 / 365);
    return war_months(s, a, b);
}

int men_under_arms(const GameState& s, const std::string& tag) {
    int men = 0;
    for (const auto& [id, a] : s.armies) men += a.owner == tag ? a.men() : 0;
    return men;
}

// Men it could keep under arms: what the war began with, or the most it has shown, and never less than what it lost and still has.
std::int64_t capacity_of(const GameState& s, const WarRecord& w, const std::string& tag) {
    const bool first = w.a == tag;
    return std::max<std::int64_t>({first ? w.capacity_a : w.capacity_b, static_cast<std::int64_t>(men_under_arms(s, tag)) + (first ? w.losses_a : w.losses_b), 1000});
}

int occupied_share(const GameState& s, const std::string& tag) {
    std::int64_t land = 0, lost = 0;
    for (const auto& [id, p] : s.campaign.provinces) {
        if (p.owner != tag) continue;
        const int d = std::max(1, development_of(s, id));
        land += d;
        if (!p.controller.empty() && p.controller != tag) lost += d;
    }
    return land == 0 ? 0 : static_cast<int>(lost * 1000 / land);
}

bool capital_in_enemy_hands(const GameState& s, const std::string& tag) {
    const world::Nation* n = s.campaign.nation(tag);
    if (!n || n->capital.empty()) return false;
    const world::ProvinceState* p = s.campaign.state(n->capital);
    return p && p->owner == tag && holder_of(*p) != tag;
}

}  // namespace

const WarRecord* war_record(const GameState& s, const std::string& a, const std::string& b) {
    for (const WarRecord& w : s.war_records)
        if (between(w, a, b)) return &w;
    return nullptr;
}

const char* war_goal_name(const std::string& goal) {
    static const std::map<std::string, const char*> names = {{"territory", "conquista territoriale"}, {"claim", "rivendicazione di province"}, {"reconquest", "recupero di territori perduti"},
                                                             {"dynastic", "rivendicazione dinastica"}, {"defend_ally", "difesa di un alleato"}, {"vassalize", "vassallaggio"},
                                                             {"liberate", "liberazione di uno Stato"}, {"independence", "indipendenza"}, {"unstated", "motivo non documentato"}};
    const auto it = names.find(goal);
    return it == names.end() ? "motivo non documentato" : it->second;
}

void open_war_record(GameState& s, const MilitaryRules& r, const std::string& a, const std::string& b, const std::string& goal, const std::string& for_state) {
    if (!r.war.enabled || war_record(s, a, b)) return;
    WarRecord w;
    w.a = a;
    w.b = b;
    w.start = s.today;
    w.for_state = for_state;
    w.goal = goal;
    if (w.goal.empty()) {
        // From the world as it stands today: what a claims, what a lost, what binds them; then a plain war of conquest.
        for (const auto& [id, p] : s.campaign.provinces) {
            if (p.owner != b) continue;
            if (const auto lost = s.ceded_from.find(id); lost != s.ceded_from.end() && lost->second == a) {
                if (w.goal != "reconquest") w.provinces.clear();
                w.goal = "reconquest";
                w.provinces.push_back(id);
            } else if (w.goal != "reconquest" && std::find(p.claims.begin(), p.claims.end(), a) != p.claims.end()) {
                w.goal = "claim";
                w.provinces.push_back(id);
            }
        }
        if (w.goal.empty() && r.war.active()) {
            // Land of an ally of its own in the enemy's hands: it goes to war to give it back.
            for (const std::string& ally : allies_of(s, a)) {
                if (ally == b) continue;
                for (const auto& [id, p] : s.campaign.provinces) {
                    if (p.owner != b) continue;
                    const auto was = s.ceded_from.find(id);
                    if (std::find(p.claims.begin(), p.claims.end(), ally) != p.claims.end() || (was != s.ceded_from.end() && was->second == ally)) {
                        w.goal = "liberate";
                        w.for_state = ally;
                        break;
                    }
                }
                if (!w.goal.empty()) break;
            }
        }
        if (w.goal.empty()) {
            // A marriage between the houses and no heir on the other side: the throne can be claimed.
            const auto court = s.courts.find(b);
            const bool married = treaty_between(s, "royal_marriage", a, b) != nullptr;
            if (married && court != s.courts.end() && court->second.ruler != 0 && court->second.heir == 0 && court->second.law != "elective") w.goal = "dynastic";
            else if (realm_development(s, a) >= 4 * std::max(1, realm_development(s, b))) w.goal = "vassalize";
            else w.goal = "territory";
        }
    }
    // Phase 1.6: what the war is for, and the realms the vassalize test compared (4 times the development).
    if (s.telemetry)
        s.telemetry->event(s, a, "war", "goal", "selected", w.goal, b,
                           {{"development", realm_development(s, a)}, {"target_development", realm_development(s, b)}, {"named_provinces", static_cast<std::int64_t>(w.provinces.size())}, {"given", goal.empty() ? 0 : 1}});
    s.war_records.push_back(std::move(w));
}

void note_battle(GameState& s, const std::string& winner, const std::string& loser, int winner_losses, int loser_losses) {
    for (WarRecord& w : s.war_records) {
        if (!between(w, winner, loser)) continue;
        const bool a_won = w.a == winner;
        (a_won ? w.battles_a : w.battles_b) += 1;
        w.losses_a += a_won ? winner_losses : loser_losses;
        w.losses_b += a_won ? loser_losses : winner_losses;
        w.last_action = s.today;
        return;
    }
}

int war_weariness(const GameState& s, const std::string& tag, const std::string& enemy) {
    const WarRecord* w = war_record(s, tag, enemy);
    if (!w) return 0;
    return w->a == tag ? w->weariness_a : w->weariness_b;
}

int goal_progress(const GameState& s, const WarRecord& w) {
    const auto enemy_share = [&](const std::string& tag) { return occupied_share(s, tag); };
    if (w.goal == "claim" || w.goal == "reconquest") {
        if (w.provinces.empty()) return 0;
        int held = 0;
        for (const std::string& id : w.provinces)
            if (const world::ProvinceState* p = s.campaign.state(id); p && holder_of(*p) == w.a) ++held;
        return held * 1000 / static_cast<int>(w.provinces.size());
    }
    if (w.goal == "liberate") {
        int all = 0, held = 0;
        for (const auto& [id, p] : s.campaign.provinces) {
            if (p.owner != w.b) continue;
            const auto was = s.ceded_from.find(id);
            if (std::find(p.claims.begin(), p.claims.end(), w.for_state) == p.claims.end() && (was == s.ceded_from.end() || was->second != w.for_state)) continue;
            ++all;
            held += holder_of(p) == w.a ? 1 : 0;
        }
        return all == 0 ? 0 : held * 1000 / all;
    }
    if (w.goal == "territory" || w.goal == "reparations") return std::min(1000, enemy_share(w.b) * 5);
    if (w.goal == "vassalize" || w.goal == "dynastic" || w.goal == "independence") {
        if (capital_in_enemy_hands(s, w.b)) return 1000;
        return std::min(800, enemy_share(w.b) * 3);
    }
    if (w.goal == "ransom") {
        for (const auto& [id, p] : s.prisoners)
            if (p.holder == w.b && (p.nation == w.a || p.nation == w.for_state)) return std::min(1000, enemy_share(w.b) * 5);
        return 1000;
    }
    return 0;
}

bool clause_on_goal(const WarRecord& w, const PeaceClause& c) {
    if (c.kind == "status_quo") return w.goal == "status_quo" || w.goal == "defend_ally" || w.goal == "unstated";
    if (w.goal == "unstated") return true;  // the game does not know what it was for: it cannot say a clause is beside the point
    if (c.kind == "ransom" || c.kind == "release_prisoner") return true;  // a prisoner is on the table in any war
    if (w.goal == "claim" || w.goal == "reconquest") return (c.kind == "cede_province" || c.kind == "return_province") && std::find(w.provinces.begin(), w.provinces.end(), c.province) != w.provinces.end();
    if (w.goal == "territory") return c.kind == "cede_province";
    if (w.goal == "vassalize") return c.kind == "vassalize";
    if (w.goal == "dynastic") return c.kind == "personal_union" || c.kind == "common_ruler" || c.kind == "abdication";
    if (w.goal == "liberate") return c.kind == "liberate_state" && c.tag == w.for_state;
    if (w.goal == "independence") return c.kind == "independence" && c.tag == w.for_state;
    if (w.goal == "reparations") return c.kind == "reparations";
    return false;
}

WarResolve war_resolve(const GameState& s, const MilitaryRules& r, const std::string& tag, const std::string& enemy) {
    const WarRules& q = r.war;
    WarResolve v;
    v.land = 1000 - occupied_share(s, tag);
    // Its men and half its allies' against the enemy's, and what the war has left of what it could raise.
    const auto with_friends = [&](const std::string& who, const std::string& against) {
        std::int64_t men = men_under_arms(s, who);
        for (const std::string& e : enemies_of(s, against))
            if (e != who) men += static_cast<std::int64_t>(men_under_arms(s, e)) * q.resolve_ally_men / 1000;
        return men;
    };
    const std::int64_t mine = with_friends(tag, enemy), theirs = with_friends(enemy, tag);
    const std::int64_t against = std::min<std::int64_t>(1000, mine * 1000 / std::max<std::int64_t>(1, theirs));
    const WarRecord* w = war_record(s, tag, enemy);
    const std::int64_t left = w ? std::min<std::int64_t>(1000, static_cast<std::int64_t>(men_under_arms(s, tag)) * 1000 / capacity_of(s, *w, tag)) : 1000;
    v.army = static_cast<int>((against + left) / 2);
    if (const auto c = s.countries.find(tag); c != s.countries.end()) {
        const std::int64_t balance = c->second.last_month.balance(), treasury = c->second.treasury;
        if (treasury <= 0) v.money = 0;
        else if (balance >= 0) v.money = 1000;
        else v.money = static_cast<int>(std::min<std::int64_t>(1000, treasury * 1000 / (-balance * q.weariness_money_months)));
    }
    const std::int64_t dev = std::max(1, realm_development(s, tag)), other = std::max(1, realm_development(s, enemy));
    v.size = static_cast<int>(std::min<std::int64_t>(1000, dev * 2000 / (dev + other)));
    std::int64_t total = (static_cast<std::int64_t>(v.land) * q.resolve_land + static_cast<std::int64_t>(v.army) * q.resolve_army + static_cast<std::int64_t>(v.money) * q.resolve_money + static_cast<std::int64_t>(v.size) * q.resolve_size) / 1000;
    if (capital_in_enemy_hands(s, tag)) total = total * 600 / 1000;
    total = total * (1000 - std::clamp(war_weariness(s, tag, enemy), 0, 1000)) / 1000;
    v.total = static_cast<int>(total);
    return v;
}

bool winner_presses(const GameState& s, const MilitaryRules& r, const std::string& winner, const std::string& loser) {
    const WarRules& q = r.war;
    const WarRecord* w = war_record(s, winner, loser);
    if (!w || war_weariness(s, winner, loser) >= q.press_max_weariness) return false;
    if (const auto c = s.countries.find(winner); c != s.countries.end() && c->second.treasury <= 0) return false;
    // Its arms must still be at work: nothing has happened for a year means nothing more will.
    const int quiet_since = w->last_action != 0 ? w->last_action : w->start;
    if (s.today - quiet_since >= q.idle_peace_months * 30) return false;
    // It has what it went to war for, or there is nothing left to take: more fighting would buy nothing. A war of plain
    // conquest or for money has no such point: it goes on while it pays.
    if (w->a == winner && w->goal != "territory" && w->goal != "reparations" && goal_progress(s, *w) >= 1000) return false;
    if (occupied_share(s, loser) >= 1000) return false;
    // The enemy's capital about to fall is worth more than anything it could sign for now.
    if (const world::Nation* n = s.campaign.nation(loser); n && !n->capital.empty()) {
        const auto o = s.occupations.find(n->capital);
        if (o != s.occupations.end() && o->second.fortified && o->second.tag == winner) {
            const auto view = siege_view(s, r, n->capital);
            if (view && view->days_left >= 0 && view->days_left <= q.ai_siege_wait_days) return true;
        }
    }
    const int now = negotiating_score(s, r, winner, loser).total;
    const int then = (w->a == winner ? 1 : -1) * w->score_then;
    if (now - then >= q.press_momentum) return true;
    // What it declared the war for, not yet in hand, and the men to go and take it.
    const bool began = w->a == winner;
    if (began && goal_progress(s, *w) < 1000 && w->goal != "status_quo" && w->goal != "unstated" && w->goal != "defend_ally") {
        const std::int64_t mine = men_under_arms(s, winner), theirs = men_under_arms(s, loser);
        if (mine * 1000 >= theirs * q.press_superiority && mine > 0) return true;
    }
    return false;
}

int war_days_left(const GameState& s, const MilitaryRules& r, const std::string& tag, const std::string& enemy) {
    return std::max(0, (1000 - war_weariness(s, tag, enemy))) * r.war.weariness_months * 30 / 1000;
}

void wear_wars(GameState& s, const EconomyRules& economy, const MilitaryRules& r) {
    const WarRules& q = r.war;
    const auto* unit = economy.unit("infantry");
    const UnitType* infantry = r.unit("infantry");
    (void)unit;
    const int men_per_regiment = infantry ? infantry->men : 1000;
    for (WarRecord& w : s.war_records) {
        const auto wear = [&](const std::string& tag, int& weariness, int& capacity, std::int64_t& counted, std::int64_t losses, const std::string& enemy) {
            capacity = std::max({capacity, regiment_limit(s, economy, tag) * men_per_regiment, men_under_arms(s, tag)});
            std::int64_t rate = 1000 / q.weariness_months;
            const auto c = s.countries.find(tag);
            std::int64_t money_left = 0;
            if (c != s.countries.end()) {
                const std::int64_t balance = c->second.last_month.balance(), treasury = c->second.treasury;
                if (treasury <= 0) money_left = 0;
                else if (balance >= 0) money_left = 1000;
                else money_left = std::min<std::int64_t>(1000, treasury * 1000 / (-balance * q.weariness_money_months));
                if (balance >= 0 && treasury > 0) rate = rate * q.weariness_rich / 1000;
                if (c->second.stability < 0) rate += q.weariness_unstable;
            }
            rate += q.weariness_money * (1000 - money_left) / 1000;
            rate += static_cast<std::int64_t>(q.weariness_occupied) * occupied_share(s, tag) / 1000;
            rate += (losses - counted) * q.weariness_losses / std::max(1, capacity);
            counted = losses;
            weariness = static_cast<int>(std::min<std::int64_t>(1000, weariness + rate));
            (void)enemy;
        };
        wear(w.a, w.weariness_a, w.capacity_a, w.counted_a, w.losses_a, w.b);
        wear(w.b, w.weariness_b, w.capacity_b, w.counted_b, w.losses_b, w.a);
        // Is anyone fighting? Armies in the other's land, sieges, occupations.
        bool fighting = false;
        for (const auto& [id, a] : s.armies) {
            if (a.owner != w.a && a.owner != w.b) continue;
            const std::string& other = a.owner == w.a ? w.b : w.a;
            const world::ProvinceState* p = s.campaign.state(a.province);
            if (p && (p->owner == other || holder_of(*p) == other)) fighting = true;
            // E4.5.2: on the march against the other's land: a war being fought, even with no battle yet.
            if (q.refined && a.moving())
                if (const world::ProvinceState* dest = s.campaign.state(a.order.destination); dest && holder_of(*dest) == other) fighting = true;
        }
        // Raising a new army after losing the old one is not sitting still.
        if (q.refined)
            for (const std::string* tag : {&w.a, &w.b}) {
                const int capacity = *tag == w.a ? w.capacity_a : w.capacity_b;
                if (regiments_in_training(s, *tag) > 0 && static_cast<std::int64_t>(men_under_arms(s, *tag)) * 1000 < static_cast<std::int64_t>(capacity) * q.idle_rebuild_share) fighting = true;
            }
        if (!fighting)
            for (const auto& [id, o] : s.occupations) {
                const world::ProvinceState* p = s.campaign.state(id);
                if (p && ((o.tag == w.a && p->owner == w.b) || (o.tag == w.b && p->owner == w.a))) fighting = true;
            }
        if (fighting) w.last_action = s.today;
        // Half a year's memory of how it was going.
        if ((s.today - w.start) % 180 < 31 && s.today != w.start) {
            w.score_then = w.score_sample;
            w.score_sample = negotiating_score(s, r, w.a, w.b).total;
        }
    }
}

NegotiatingScore negotiating_score(const GameState& s, const MilitaryRules& r, const std::string& a, const std::string& b) {
    const WarRules& q = r.war;
    NegotiatingScore n;
    n.occupation = war_score(s, a, b) * q.occupation_weight / 1000;
    const world::Nation* na = s.campaign.nation(a);
    const world::Nation* nb = s.campaign.nation(b);
    const auto holds = [&](const world::Nation* of, const std::string& who) {
        if (!of || of->capital.empty()) return false;
        const world::ProvinceState* p = s.campaign.state(of->capital);
        return p && holder_of(*p) == who;
    };
    n.capital = (holds(nb, a) ? q.capital_points : 0) - (holds(na, b) ? q.capital_points : 0);
    const WarRecord* w = war_record(s, a, b);
    if (w) {
        if (!w->provinces.empty()) {
            int held = 0;
            for (const std::string& id : w->provinces)
                if (const world::ProvinceState* p = s.campaign.state(id); p && holder_of(*p) == w->a) ++held;
            const int points = q.goal_points * held / static_cast<int>(w->provinces.size());
            n.goal = w->a == a ? points : -points;
        }
        const int wins_a = w->a == a ? w->battles_a : w->battles_b, wins_b = w->a == a ? w->battles_b : w->battles_a;
        if (wins_a + wins_b > 0) n.battles = q.battle_points * (wins_a - wins_b) / (wins_a + wins_b);
        const std::int64_t lost_a = w->a == a ? w->losses_a : w->losses_b, lost_b = w->a == a ? w->losses_b : w->losses_a;
        if (lost_a + lost_b > 0) n.losses = static_cast<int>(q.loss_points * (lost_b - lost_a) / (lost_a + lost_b));
        if (q.active()) {
            // A battle weighs what it cost the two against what they can raise: the same defeat ends a small state and scratches a great one.
            const std::int64_t share_a = lost_a * 1000 / capacity_of(s, *w, a), share_b = lost_b * 1000 / capacity_of(s, *w, b);
            n.losses = static_cast<int>(std::clamp<std::int64_t>((share_b - share_a) * q.loss_points / q.capacity_loss_full, -q.loss_points, q.loss_points));
            n.battles = static_cast<int>(n.battles * std::min<std::int64_t>(1000, (share_a + share_b) * 1000 / q.capacity_battle_full) / 1000);
            const int progress = goal_progress(s, *w);
            n.goal = (w->a == a ? 1 : -1) * q.goal_points * progress / 1000;
        }
    }
    std::int64_t men_a = 0, men_b = 0;
    for (const auto& [id, army] : s.armies) {
        if (army.owner == a) men_a += army.men();
        else if (army.owner == b) men_b += army.men();
    }
    if (men_a + men_b > 0) n.strength = static_cast<int>(q.strength_points * (men_a - men_b) / (men_a + men_b));
    const auto friends = [&](const std::string& tag, const std::string& enemy) {
        int count = 0;
        for (const std::string& e : enemies_of(s, enemy)) count += e != tag ? 1 : 0;
        return count;
    };
    n.allies = std::clamp((friends(a, b) - friends(b, a)) * 2, -q.ally_points, q.ally_points);
    const auto broke = [&](const std::string& tag) {
        const auto c = s.countries.find(tag);
        return c != s.countries.end() && c->second.treasury < 0;
    };
    n.economy = (broke(b) ? q.economy_points : 0) - (broke(a) ? q.economy_points : 0);
    // A ruler in the enemy's hands, while it still reigns: once another is proclaimed the leverage is gone.
    for (const auto& [id, p] : s.prisoners) {
        const auto court = s.courts.find(p.nation);
        if (court == s.courts.end() || court->second.ruler != id) continue;
        if (p.holder == a && p.nation == b) n.captive += q.captive_points;
        else if (p.holder == b && p.nation == a) n.captive -= q.captive_points;
    }
    n.total = std::clamp(n.occupation + n.capital + n.goal + n.battles + n.losses + n.strength + n.allies + n.economy + n.captive, -100, 100);
    return n;
}

// --- treaties -----------------------------------------------------------------------------------------

ActionResult validate_terms(const GameState& s, const MilitaryRules& r, const std::string& from, const std::string& to, const std::vector<PeaceClause>& clauses) {
    if (!at_war(s, from, to)) return {false, "i due Stati non sono in guerra"};
    const WarRecord* war = war_record(s, from, to);
    std::set<std::string> ceded;
    std::map<std::string, int> left;  // provinces each would keep
    const auto keeps = [&](const std::string& tag) -> int& {
        const auto it = left.find(tag);
        if (it != left.end()) return it->second;
        return left[tag] = provinces_owned(s, tag);
    };
    const auto of_the_two = [&](const std::string& t) { return t == from || t == to; };
    for (const PeaceClause& c : clauses) {
        if (c.kind == "status_quo") continue;
        if (c.kind == "cede_province" || c.kind == "return_province") {
            const world::ProvinceState* p = s.campaign.state(c.province);
            if (!p || p->owner.empty()) return {false, "provincia inesistente o di nessuno: " + c.province};
            if (!of_the_two(p->owner) || !of_the_two(c.tag) || p->owner == c.tag) return {false, c.province + ": va da uno dei due Stati all'altro"};
            if (!ceded.insert(c.province).second) return {false, c.province + " compare due volte nel trattato"};
            if (!p->controller.empty() && !of_the_two(p->controller)) return {false, c.province + " è occupata da uno Stato estraneo al trattato"};
            if (c.kind == "return_province") {
                const auto was = s.ceded_from.find(c.province);
                if (was == s.ceded_from.end() || was->second != c.tag) return {false, c.province + " non è stata tolta a " + name_of(s, c.tag)};
            }
            if (--keeps(p->owner) < 1 && std::none_of(clauses.begin(), clauses.end(), [&](const PeaceClause& x) { return x.kind == "annex" && x.tag == p->owner; })) return {false, name_of(s, p->owner) + " non può cedere la sua ultima provincia"};
        } else if (c.kind == "reparations") {
            if (!of_the_two(c.tag) || c.money <= 0 || c.months <= 0) return {false, "riparazioni: importo e durata devono essere positivi, a carico di uno dei due"};
        } else if (c.kind == "liberate_state") {
            if (of_the_two(c.tag) || !s.campaign.nation(c.tag)) return {false, "Stato da liberare inesistente: " + c.tag};
            if (!s.countries.count(c.tag)) return {false, c.tag + " non ha istituzioni in partita"};
            const world::ProvinceState* p = s.campaign.state(c.province);
            if (!p || !of_the_two(p->owner)) return {false, "la liberazione deve riguardare una provincia di uno dei due Stati"};
            const auto was = s.ceded_from.find(c.province);
            const bool claim = std::find(p->claims.begin(), p->claims.end(), c.tag) != p->claims.end();
            if (!claim && (was == s.ceded_from.end() || was->second != c.tag)) return {false, c.province + " non ha legami documentati con " + name_of(s, c.tag)};
            if (!ceded.insert(c.province).second) return {false, c.province + " compare due volte nel trattato"};
            if (--keeps(p->owner) < 1) return {false, name_of(s, p->owner) + " non può cedere la sua ultima provincia"};
        } else if (c.kind == "independence") {
            bool bound = false;
            for (const world::Relation& x : s.campaign.relations)
                if ((x.type == "vassal" || x.type == "tributary") && x.a == c.tag && of_the_two(x.b)) bound = true;
            if (war && !war->bond.empty() && war->for_state == c.tag) bound = true;  // the bond its own rebellion has suspended
            if (!bound) return {false, name_of(s, c.tag) + " non è suddito di nessuno dei due"};
        } else if (c.kind == "abdication") {
            if (!of_the_two(c.tag)) return {false, "l'abdicazione riguarda uno dei due Stati"};
            if (auto can = can_force_abdication(s, c.tag); !can.ok) return can;
        } else if (c.kind == "annex") {
            if (!of_the_two(c.tag)) return {false, "l'annessione riguarda uno dei due Stati"};
            if (c.tag == s.player) return {false, "lo Stato del giocatore non si annette per trattato"};
            const std::string& over = c.tag == from ? to : from;
            for (const auto& [id, p] : s.campaign.provinces)
                if (p.owner == c.tag && p.controller != over) return {false, name_of(s, c.tag) + " resiste ancora a " + id + ": l'annessione vuole tutto il suo territorio occupato"};
        } else if (c.kind == "common_ruler") {
            if (!of_the_two(c.tag)) return {false, "il legame riguarda i due Stati"};
            const std::string& over = c.tag == from ? to : from;
            if (auto can = can_unite_crowns(s, c.tag, over); !can.ok) return can;
        } else if (c.kind == "vassalize" || c.kind == "personal_union") {
            if (!of_the_two(c.tag)) return {false, "il legame riguarda i due Stati"};
            if (r.war.active() && c.kind == "personal_union") {
                const std::string& senior = c.tag == from ? to : from;
                if (auto can = can_unite_crowns(s, c.tag, senior); !can.ok) return can;
                if (!(war && war->goal == "dynastic") && !treaty_between(s, "royal_marriage", from, to)) return {false, "nessun titolo dinastico su quel trono: né matrimonio né guerra dichiarata per esso"};
            }
            const std::string& over = c.tag == from ? to : from;
            if (has_relation(s, "vassal", from, to) || has_relation(s, "personal_union", from, to)) return {false, "un legame esiste già"};
            for (const world::Relation& x : s.campaign.relations)
                if ((x.type == "vassal" || x.type == "tributary") && x.a == over) return {false, name_of(s, over) + " è a sua volta suddito: il legame non vale"};
            if (c.kind == "personal_union") {
                const auto court = s.courts.find(c.tag);
                if (court == s.courts.end() || court->second.ruler == 0) return {false, name_of(s, c.tag) + " non ha un trono da unire"};
            }
        } else if (c.kind == "renounce_claim") {  // ED-3.6: one of the two gives up an active claim on the other's province
            const world::ProvinceState* p = s.campaign.state(c.province);
            if (!of_the_two(c.tag) || !p || !of_the_two(p->owner) || p->owner == c.tag) return {false, "la rinuncia riguarda una provincia dell'altro Stato"};
            if (std::find(p->claims.begin(), p->claims.end(), c.tag) == p->claims.end()) return {false, name_of(s, c.tag) + " non rivendica " + c.province};
            if (!ceded.insert("renounce:" + c.province).second) return {false, c.province + " compare due volte nel trattato"};
        } else if (c.kind == "release_prisoner" || c.kind == "ransom") {
            const auto p = s.prisoners.find(c.character);
            if (p == s.prisoners.end()) return {false, "nessun prigioniero con questo nome"};
            if (!of_the_two(p->second.holder) || !of_the_two(p->second.nation)) return {false, "il prigioniero non è tra i due Stati"};
            if (c.kind == "ransom" && c.money <= 0) return {false, "un riscatto ha un prezzo"};
        } else {
            return {false, "clausola sconosciuta: " + c.kind};
        }
    }
    return {true, {}};
}

int terms_cost(const GameState& s, const MilitaryRules& r, const std::string& who, const std::vector<PeaceClause>& clauses) {
    const WarRules& q = r.war;
    std::int64_t cost = 0;
    const int realm = std::max(1, realm_development(s, who));
    const std::int64_t income = std::max<std::int64_t>(1, [&] {
        const auto c = s.countries.find(who);
        return c == s.countries.end() ? std::int64_t{1} : c->second.last_month.income();
    }());
    for (const PeaceClause& c : clauses) {
        const world::ProvinceState* p = c.province.empty() ? nullptr : s.campaign.state(c.province);
        if (c.kind == "cede_province" || c.kind == "return_province" || c.kind == "liberate_state") {
            if (p && p->owner == who) {
                std::int64_t points = static_cast<std::int64_t>(development_of(s, c.province)) * 100 * q.cost_cede_factor / 1000 / realm;
                if (q.active()) {
                    // What it is, not only how large: the seat of the realm, a town, what no one went to war for.
                    const UrbanClass kind = urban_class(s, q, c.province);
                    if (const world::Nation* n = s.campaign.nation(who); n && n->capital == c.province) points = points * q.cost_capital_factor / 1000;
                    else if (kind != UrbanClass::None) points = points * q.cost_town_factor / 1000;
                    if (const WarRecord* w = war_record(s, who, c.tag); w && !clause_on_goal(*w, c)) points += points * q.cost_off_goal / 1000;
                    points = std::max<std::int64_t>(points, q.cost_province_min);
                }
                // ED-3.6: territorial continuity: dearer next to its capital, cheaper (never free) in an exclave.
                if (s.diplomacy_rules && !c.tag.empty()) points = std::max<std::int64_t>(1, points * cession_weight(s, s.diplomacy_rules->treaties, c.province, who, c.tag) / 1000);
                cost += points;
            }
        } else if (c.kind == "renounce_claim") {  // ED-3.6: a quarter of what the province would cost, at least a point
            if (c.tag == who && p) cost += std::max<std::int64_t>(1, static_cast<std::int64_t>(development_of(s, c.province)) * 100 * q.cost_cede_factor / 1000 / realm / 4);
        } else if (c.kind == "reparations") {
            if (c.tag == who) cost += c.money * c.months * q.cost_reparations_month / 1000 / income;
        } else if (c.kind == "vassalize") {
            if (c.tag == who) cost += q.cost_vassal;
        } else if (c.kind == "personal_union") {
            if (c.tag == who) cost += q.cost_union;
        } else if (c.kind == "common_ruler") {
            if (c.tag == who) cost += q.cost_common_ruler;
        } else if (c.kind == "abdication") {
            if (c.tag == who) cost += q.cost_abdication;
        } else if (c.kind == "annex") {
            if (c.tag == who) cost += q.cost_annex;
        } else if (c.kind == "independence") {
            for (const world::Relation& x : s.campaign.relations)
                if ((x.type == "vassal" || x.type == "tributary") && x.a == c.tag && x.b == who) cost += q.cost_independence;
            for (const WarRecord& w : s.war_records)
                if (!w.bond.empty() && w.for_state == c.tag && (w.a == who || w.b == who) && c.tag != who) cost += q.cost_independence;
        } else if (c.kind == "release_prisoner") {
            const auto pr = s.prisoners.find(c.character);
            if (pr != s.prisoners.end() && pr->second.holder == who) cost += q.cost_release;
        } else if (c.kind == "ransom") {
            const auto pr = s.prisoners.find(c.character);
            if (pr != s.prisoners.end() && pr->second.nation == who) cost += c.money * q.cost_reparations_month / 1000 / income;
        }
    }
    return static_cast<int>(std::clamp<std::int64_t>(cost, 0, 1000));
}

std::vector<PeaceClause> build_demands(const GameState& s, const MilitaryRules& r, const std::string& winner, const std::string& loser, int budget) {
    const WarRules& q = r.war;
    std::vector<PeaceClause> out;
    const WarRecord* w = war_record(s, winner, loser);
    const std::string goal = w ? w->goal : "unstated";
    const bool winner_began = w && w->a == winner;
    // Phase 1.6: every clause tried, and why it stays out; the lambda decides exactly as before.
    const auto told = [&](const std::string& kind, const char* outcome, const char* reason, const std::string& subject, std::int64_t cost) {
        if (s.telemetry) s.telemetry->note(s, winner, "peace", kind, outcome, reason, subject, {{"cost", cost}, {"budget", budget}, {"winner_began", winner_began ? 1 : 0}});
    };
    const auto spend = [&](PeaceClause c) {
        std::vector<PeaceClause> one{c};
        const int cost = terms_cost(s, r, loser, one);
        if (cost > budget) {
            told(c.kind, "rejected", "over_budget", loser, cost);
            return false;
        }
        std::vector<PeaceClause> tried = out;
        tried.push_back(c);
        if (!validate_terms(s, r, winner, loser, tried).ok) {
            told(c.kind, "rejected", "invalid_terms", loser, cost);
            return false;
        }
        budget -= cost;
        told(c.kind, "selected", "within_budget", loser, cost);
        out.push_back(std::move(c));
        return true;
    };
    if (s.telemetry) {
        // What no rule of this function ever asks: annexation; and land, unless the goal is one of conquest.
        s.telemetry->note(s, winner, "peace", "annex", "not_considered", "no_rule_proposes_annex", loser);
        const bool land_goal = goal == "territory" || goal == "claim" || goal == "reconquest" || goal == "unstated";
        if (!land_goal) s.telemetry->note(s, winner, "peace", "cede_province", "not_considered", ("goal_" + goal).c_str(), loser);
        else if (!winner_began && goal != "unstated") s.telemetry->note(s, winner, "peace", "cede_province", "not_considered", "winner_was_the_defender", loser);
        else {
            int held = 0;
            for (const auto& [id, p] : s.campaign.provinces)
                if (p.owner == loser && p.controller == winner) ++held;
            if (held == 0 && goal != "claim" && goal != "reconquest") s.telemetry->note(s, winner, "peace", "cede_province", "unavailable", "no_province_held", loser);
        }
        s.telemetry->note(s, winner, "peace", "demands", "selected", ("goal_" + goal).c_str(), loser, {{"budget", budget}, {"winner_began", winner_began ? 1 : 0}});
    }
    // First what the war was for.
    for (const auto& [id, p] : s.prisoners)
        if (p.holder == winner && p.nation == loser) (void)spend({"ransom", {}, {}, p.ransom, 0, id});
    if (winner_began && goal == "vassalize") (void)spend({"vassalize", {}, loser});
    if (winner_began && goal == "dynastic") (void)spend({"personal_union", {}, loser});
    if (w && (goal == "claim" || goal == "reconquest") && winner_began)
        for (const std::string& id : w->provinces)
            if (const world::ProvinceState* p = s.campaign.state(id); p && p->owner == loser) (void)spend({"cede_province", id, winner});
    if (goal == "liberate" && w && !w->for_state.empty())
        for (const auto& [id, p] : s.campaign.provinces) {
            if (p.owner != loser) continue;
            const auto was = s.ceded_from.find(id);
            if (std::find(p.claims.begin(), p.claims.end(), w->for_state) != p.claims.end() || (was != s.ceded_from.end() && was->second == w->for_state)) (void)spend({"liberate_state", id, w->for_state});
        }
    if (q.active() && goal == "independence" && w && winner_began && !w->for_state.empty()) (void)spend({"independence", {}, w->for_state});
    if (q.active() && goal == "status_quo" && winner_began) return {{"status_quo"}};
    // What it took and holds, the most developed first; only a war of conquest asks for what no goal names.
    if (goal == "territory" || goal == "claim" || goal == "reconquest" || goal == "unstated") {
        std::vector<std::pair<int, std::string>> held;
        // ED-3.6: what touches its own lands, and the loser's enclaves inside them, first (territorial continuity).
        const auto worth = [&](const std::string& id) {
            const int dev = development_of(s, id);
            return s.diplomacy_rules ? dev * demand_weight(s, s.diplomacy_rules->treaties, id, winner, loser) : dev * 1000;
        };
        for (const auto& [id, p] : s.campaign.provinces)
            if (p.owner == loser && p.controller == winner) held.emplace_back(worth(id), id);
        std::sort(held.begin(), held.end(), [](const auto& x, const auto& y) { return x.first != y.first ? x.first > y.first : x.second < y.second; });
        if (winner_began || goal == "unstated")
            for (const auto& [dev, id] : held) (void)spend({"cede_province", id, winner});
    }
    // ED-3.6: a winner whose provinces the loser claims asks it to give the claims up (only with the rules of treaties).
    if (s.diplomacy_rules)
        for (const auto& [id, p] : s.campaign.provinces)
            if (p.owner == winner && std::find(p.claims.begin(), p.claims.end(), loser) != p.claims.end()) (void)spend({"renounce_claim", id, loser});
    // Who defended, or has nothing more to take, is paid.
    if (budget > 0) {
        const auto c = s.countries.find(loser);
        const std::int64_t income = c == s.countries.end() ? 0 : c->second.last_month.income();
        const std::int64_t monthly = income * q.reparation_income_share / 1000;
        if (monthly > 0 && q.reparation_months > 0) {
            const std::int64_t months_affordable = std::min<std::int64_t>(q.reparation_months, budget * 1000 / std::max(1, q.cost_reparations_month) * 1000 / std::max<std::int64_t>(1, q.reparation_income_share));
            if (months_affordable > 0) (void)spend({"reparations", {}, loser, monthly, static_cast<int>(months_affordable)});
        }
    }
    if (out.empty()) out.push_back({"status_quo"});
    return out;
}

int peace_tolerance(const GameState& s, const MilitaryRules& r, const DiplomacyRules& d, const std::string& loser, const std::string& winner) {
    const WarRules& q = r.war;
    int bearable = std::max(0, -negotiating_score(s, r, loser, winner).total);
    if (q.active()) {
        // While it has the means it will not sign what it can still fight off; a war turning its way is a reason to wait.
        bearable += q.tolerance_weariness * war_weariness(s, loser, winner) / 1000;
        bearable -= q.resolve_points * war_resolve(s, r, loser, winner).total / 1000;
        if (const WarRecord* w = war_record(s, loser, winner)) {
            const int now = negotiating_score(s, r, w->a, w->b).total;
            const int gained = (w->a == loser ? 1 : -1) * (now - w->score_then);
            if (gained > 0) bearable -= gained;
        }
    } else {
        bearable += q.tolerance_exhaustion * std::min(months_of(s, loser, winner), q.exhaustion_months) / std::max(1, q.exhaustion_months);
    }
    if (const world::Nation* n = s.campaign.nation(loser); n && !n->capital.empty())
        if (const world::ProvinceState* p = s.campaign.state(n->capital); p && holder_of(*p) != loser) bearable += q.tolerance_capital;
    if (const auto c = s.countries.find(loser); c != s.countries.end() && c->second.treasury < 0) bearable += q.tolerance_broke;
    if (d.dynasty) bearable -= ruler_effects(s, *d.dynasty, loser).peace_score;
    bearable += goal_peace_tolerance(s, loser);  // ED-3.8: a state that must consolidate, survive or rebuild settles sooner
    return std::max(0, bearable);
}

namespace {

// ED-3.5: through the one transfer of sovereignty (sim/territory): the cession is recorded, the new owner holds what it
// receives, a capital given up moves to the most developed province left (by id if tied, as before), recorded.
void transfer_province(GameState& s, const std::vector<std::string>& provinces, const std::string& to, const std::string& kind, const std::string& treaty) {
    TransferRequest q;
    q.provinces = provinces;
    q.to = to;
    q.kind = kind;
    q.category = "diplomatic";
    q.cause = treaty;
    q.treaty = treaty;
    q.source = "treaty";
    q.cession = CessionMark::Record;
    (void)transfer_provinces(s, q);
}

}  // namespace

// How a treaty will read in the report, from what stands the day before it takes effect.
WarEndNote describe_treaty(const GameState& s, const MilitaryRules& r, const std::string& a, const std::string& b, const std::vector<PeaceClause>& clauses) {
    WarEndNote note;
    const int score = negotiating_score(s, r, a, b).total;
    const std::string winner = score >= 0 ? a : b, loser = score >= 0 ? b : a;
    note.winner = winner;
    note.score = std::abs(score);
    bool anything = false, goal_met = false;
    const WarRecord* w = war_record(s, a, b);
    for (const PeaceClause& c : clauses) {
        note.clauses += (note.clauses.empty() ? "" : " ") + c.kind + ":" + c.province + ":" + c.tag;  // phase 1.4: for the reports
        if (c.kind == "status_quo") continue;
        anything = true;
        note.ceded += c.kind == "cede_province" || c.kind == "return_province" || c.kind == "liberate_state" ? 1 : 0;
        if (!w) continue;
        const bool named = std::find(w->provinces.begin(), w->provinces.end(), c.province) != w->provinces.end();
        if ((w->goal == "claim" || w->goal == "reconquest") && c.kind == "cede_province" && named) goal_met = true;
        if (w->goal == "vassalize" && c.kind == "vassalize") goal_met = true;
        if (w->goal == "dynastic" && c.kind == "personal_union") goal_met = true;
        if (w->goal == "liberate" && c.kind == "liberate_state") goal_met = true;
        if (w->goal == "independence" && c.kind == "independence") goal_met = true;
        if (w->goal == "reparations" && c.kind == "reparations") goal_met = true;
        if (w->goal == "territory" && c.kind == "cede_province") goal_met = true;
    }
    std::int64_t land = 0, lost = 0;
    for (const auto& [id, p] : s.campaign.provinces) {
        if (p.owner != loser) continue;
        land += development_of(s, id);
        if (p.controller == winner) lost += development_of(s, id);
    }
    bool capital_lost = false;
    if (const world::Nation* n = s.campaign.nation(loser); n && !n->capital.empty())
        if (const world::ProvinceState* p = s.campaign.state(n->capital); p && holder_of(*p) == winner) capital_lost = true;
    note.goal_met = goal_met;
    if (!anything) note.reason = "status_quo";
    else if (capital_lost || lost * 2 >= std::max<std::int64_t>(1, land)) note.reason = "capitulation";
    else if (goal_met) note.reason = "decisive";
    else note.reason = "negotiated";
    return note;
}

ActionResult apply_treaty(GameState& s, const MilitaryRules& r, const std::string& from, const std::string& to, const std::vector<PeaceClause>& clauses, bool record, const char* reason, const char* detail) {
    if (auto check = validate_terms(s, r, from, to, clauses); !check.ok) return check;
    if (s.war_stats) {
        WarEndNote note = describe_treaty(s, r, from, to, clauses);
        if (reason) note.reason = reason;
        if (detail) note.detail = detail;
        s.war_stats->note_end(from, to, note);
    }
    // The bond the war suspended stands again, unless the treaty ends it.
    std::string bond, bond_subject, bond_overlord;
    if (const WarRecord* w = war_record(s, from, to); w && !w->bond.empty()) {
        bond = w->bond;
        bond_subject = w->for_state;
        bond_overlord = w->a == bond_subject ? w->b : w->a;
    }
    if (auto peace = make_peace(s, from, to, record); !peace.ok) return peace;
    const WarRules& q = r.war;
    std::string words;
    const std::string treaty = "pace tra " + name_of(s, from) + " e " + name_of(s, to) + " (" + format_iso(s.date()) + ")";  // ED-3.5
    for (const PeaceClause& c : clauses) {
        if (c.kind == "cede_province" || c.kind == "return_province") {
            const world::ProvinceState* before = s.campaign.state(c.province);
            const std::string old_owner = before ? before->owner : std::string();
            transfer_province(s, {c.province}, c.tag, c.kind == "return_province" ? "return" : "cession", treaty);
            words += "; " + c.province + " passa a " + name_of(s, c.tag);
            // ED-3.6: a province ceded leaves its old owner a claim, with its provenance and an expiry (not a returned one).
            if (c.kind == "cede_province" && s.diplomacy_rules && !old_owner.empty() && old_owner != c.tag && s.diplomacy_rules->treaties.claim_cession_years > 0)
                (void)add_claim(s, old_owner, c.province, "treaty", "ceduta con la " + treaty, s.today + s.diplomacy_rules->treaties.claim_cession_years * 365);
        } else if (c.kind == "renounce_claim") {
            (void)end_claim(s, c.tag, c.province, "void", "rinunciata con la " + treaty);
            words += "; " + name_of(s, c.tag) + " rinuncia a rivendicare " + c.province;
        } else if (c.kind == "liberate_state") {
            transfer_province(s, {c.province}, c.tag, "liberate_state", treaty);
            words += "; " + c.province + " torna a " + name_of(s, c.tag);
        } else if (c.kind == "reparations") {
            const std::string& payee = c.tag == from ? to : from;
            s.reparations.push_back({c.tag, payee, c.money, c.months});
            words += "; " + name_of(s, c.tag) + " paga riparazioni per " + std::to_string(c.months) + " mesi";
        } else if (c.kind == "annex") {
            const std::string& over = c.tag == from ? to : from;
            std::vector<std::string> land;
            for (const auto& [id, p] : s.campaign.provinces)
                if (p.owner == c.tag) land.push_back(id);
            if (!land.empty()) transfer_province(s, land, over, "annexation", treaty);
            std::vector<std::uint64_t> armies;
            for (const auto& [id, a] : s.armies)
                if (a.owner == c.tag) armies.push_back(id);
            for (const std::uint64_t id : armies) (void)disband(s, id, false);
            words += "; " + name_of(s, c.tag) + " è annessa da " + name_of(s, over);
        } else if (c.kind == "abdication") {
            (void)force_abdication(s, c.tag, "imposta dal trattato di pace");
            words += "; il sovrano di " + name_of(s, c.tag) + " abdica";
        } else if (c.kind == "common_ruler") {
            const std::string& over = c.tag == from ? to : from;
            (void)unite_crowns(s, c.tag, over, "common_ruler", "per trattato di pace");
            words += "; " + name_of(s, c.tag) + " accetta come sovrano quello di " + name_of(s, over) + ", restando uno Stato a sé";
        } else if (c.kind == "personal_union" && q.active()) {
            const std::string& over = c.tag == from ? to : from;
            (void)unite_crowns(s, c.tag, over, "personal", "per trattato di pace");
            words += "; " + name_of(s, c.tag) + " passa in unione personale con " + name_of(s, over);
        } else if (c.kind == "independence") {
            if (c.tag == bond_subject) bond.clear();
            auto& rel = s.campaign.relations;
            rel.erase(std::remove_if(rel.begin(), rel.end(), [&](const world::Relation& x) { return (x.type == "vassal" || x.type == "tributary") && x.a == c.tag && (x.b == from || x.b == to); }), rel.end());
            s.changes.owners = true;
            words += "; " + name_of(s, c.tag) + " è indipendente";
        } else if (c.kind == "vassalize" || c.kind == "personal_union") {
            const std::string& over = c.tag == from ? to : from;
            s.campaign.relations.push_back({c.kind == "vassalize" ? "vassal" : "personal_union", c.tag, over, format_iso(s.date()), "game", "", "per trattato di pace"});
            s.changes.owners = true;
            words += "; " + name_of(s, c.tag) + (c.kind == "vassalize" ? " diventa vassallo di " : " riconosce il trono di ") + name_of(s, over);
        } else if (c.kind == "release_prisoner" || c.kind == "ransom") {
            const auto p = s.prisoners.find(c.character);
            if (p == s.prisoners.end()) continue;
            if (c.kind == "ransom") {
                const std::string payer = p->second.nation, payee = p->second.holder;
                pay_between_states(s, payer, payee, c.money, "ransom");
                words += "; riscatto di " + format_money(c.money) + " ducati";
            }
            words += "; " + (s.characters.count(c.character) ? s.characters.at(c.character).name : std::string("il sovrano")) + " è liberato";
            release_prisoner(s, c.character);
        }
    }
    if (!bond.empty()) s.campaign.relations.push_back({bond, bond_subject, bond_overlord, format_iso(s.date()), "game", "", "legame ristabilito dalla pace"});
    s.war_records.erase(std::remove_if(s.war_records.begin(), s.war_records.end(), [&](const WarRecord& w) { return between(w, from, to); }), s.war_records.end());
    (void)make_truce(s, from, to, s.today + q.truce_months * 365 / 12, clauses, treaty);  // ED-3.6: the truce and its treaty of peace
    s.log.push_back({s.today, "treaty", from, "trattato tra " + name_of(s, from) + " e " + name_of(s, to) + words + "; tregua di " + std::to_string(q.truce_months) + " mesi"});
    s.diplomatic_history.push_back({s.today, "peace", from, to, "trattato di pace" + words});
    (void)record;
    if (q.active()) (void)end_wars_of_allies(s, r);
    return {true, {}};
}

int end_wars_of_allies(GameState& s, const MilitaryRules& r) {
    int ended = 0;
    // Repeated: ending one can leave another without a reason.
    for (bool again = true; again;) {
        again = false;
        for (const WarRecord& w : s.war_records) {
            if (w.goal != "defend_ally" || w.for_state.empty() || !at_war(s, w.a, w.b)) continue;
            const std::string ally = w.a, enemy = w.b;
            if (at_war(s, w.for_state, enemy)) continue;
            s.log.push_back({s.today, "ally_peace", ally, name_of(s, ally) + " depone le armi: " + name_of(s, w.for_state) + " ha fatto la sua pace con " + name_of(s, enemy)});
            if (apply_treaty(s, r, ally, enemy, {{"status_quo"}}, false, "coalition").ok) {
                ++ended;
                ++s.ai_diagnostics["war:ended_with_the_ally"];
                again = true;
                break;
            }
        }
    }
    return ended;
}

namespace {

// What a state behind in the war answers: not the same terms for less, but its own. It keeps its capital and what
// it cannot bear, gives first what the war was declared for and what costs it least, shortens what it pays, and offers
// money for the land it refuses, if it has any left to bear.
std::vector<PeaceClause> counter_terms(const GameState& s, const MilitaryRules& r, const std::string& who, const std::string& other, const std::vector<PeaceClause>& clauses, int bearable, std::string& note) {
    const WarRules& q = r.war;
    const WarRecord* w = war_record(s, who, other);
    const world::Nation* n = s.campaign.nation(who);
    struct Item {
        PeaceClause clause;
        int cost = 0;
        bool vital = false, on_goal = false;
    };
    std::vector<Item> items;
    for (const PeaceClause& c : clauses) {
        Item it;
        it.clause = c;
        it.cost = terms_cost(s, r, who, {c});
        it.vital = (n && !c.province.empty() && n->capital == c.province && !capital_in_enemy_hands(s, who)) || ((c.kind == "annex" || c.kind == "abdication") && c.tag == who && it.cost > bearable);
        it.on_goal = w && clause_on_goal(*w, c);
        items.push_back(std::move(it));
    }
    std::stable_sort(items.begin(), items.end(), [](const Item& x, const Item& y) {
        if (x.vital != y.vital) return y.vital;
        if (x.on_goal != y.on_goal) return x.on_goal;
        return x.cost < y.cost;
    });
    std::vector<PeaceClause> kept;
    std::string refused;
    int left = bearable, refused_points = 0;
    for (const Item& it : items) {
        if (!it.vital && it.cost <= left) {
            kept.push_back(it.clause);
            left -= it.cost;
            continue;
        }
        if (it.clause.kind == "reparations" && it.clause.tag == who && !it.vital && it.cost > 0 && left > 0) {
            PeaceClause less = it.clause;
            less.months = less.months * left / it.cost;
            if (less.months > 0) {
                left -= terms_cost(s, r, who, {less});
                note += (note.empty() ? "" : "; ") + std::string("riparazioni ridotte a ") + std::to_string(less.months) + " mesi su " + std::to_string(it.clause.months);
                kept.push_back(std::move(less));
                continue;
            }
        }
        refused += (refused.empty() ? "" : ", ") + (it.clause.province.empty() ? it.clause.kind : it.clause.province);
        refused_points += it.cost;
    }
    if (!refused.empty()) note += (note.empty() ? "" : "; ") + std::string("rifiuta: ") + refused;
    // Money for what it will not give, while it has something left to bear and no payment is on the table already.
    const bool paying = std::any_of(kept.begin(), kept.end(), [&](const PeaceClause& c) { return c.kind == "reparations" && c.tag == who; });
    if (refused_points > 0 && left > 0 && !paying) {
        const auto c = s.countries.find(who);
        const std::int64_t income = c == s.countries.end() ? 0 : c->second.last_month.income();
        const std::int64_t monthly = income * q.reparation_income_share / 1000;
        const int months = static_cast<int>(std::min<std::int64_t>({static_cast<std::int64_t>(q.reparation_months), static_cast<std::int64_t>(std::min(left, refused_points)) * 1000 / std::max(1, q.cost_reparations_month) * 1000 / std::max(1, q.reparation_income_share)}));
        if (monthly > 0 && months > 0) {
            kept.push_back({"reparations", {}, who, monthly, months});
            note += "; offre riparazioni per " + std::to_string(months) + " mesi in cambio";
        }
    }
    if (kept.empty()) {
        kept.push_back({"status_quo"});
        note += (note.empty() ? "" : "; ") + std::string("non può concedere altro che il ritorno allo stato di prima");
    }
    return kept;
}

}  // namespace

PeaceAnswer weigh_offer(const GameState& s, const MilitaryRules& r, const DiplomacyRules& d, const std::string& who, const std::string& other, const std::vector<PeaceClause>& clauses) {
    PeaceAnswer out;
    if (auto check = validate_terms(s, r, who, other, clauses); !check.ok) {
        out.reason = check.reason;
        return out;
    }
    const WarRules& q = r.war;
    const int cost = terms_cost(s, r, who, clauses), gain = terms_cost(s, r, other, clauses);
    const int mine = negotiating_score(s, r, who, other).total;
    const int months = months_of(s, who, other);
    const int bearable = peace_tolerance(s, r, d, who, other);
    // Ahead in the war, it wants something for stopping; behind, it bears what it must.
    const bool worn_out = q.active() ? war_weariness(s, who, other) >= 1000 : months >= q.exhaustion_months;
    int advantage = worn_out ? 0 : std::max(0, mine) * q.demand_share / 1000;
    if (q.active() && !worn_out && mine < q.ai_min_score) advantage = 0;  // no real lead: nothing to be paid for
    // Why would it stop while it is winning more every season?
    if (q.active() && !worn_out && mine >= q.ai_min_score && winner_presses(s, r, who, other)) advantage = std::max(0, mine);
    if (cost <= bearable && gain >= advantage) {
        out.accepted = true;
        return out;
    }
    out.reason = name_of(s, who) + " rifiuta: costo " + std::to_string(cost) + " su " + std::to_string(bearable) + " sopportabili, compenso " + std::to_string(gain) + " su " + std::to_string(advantage) + " attesi";
    // What it would sign itself.
    if (mine >= q.ai_min_score) {
        out.counter = build_demands(s, r, who, other, mine * q.demand_share / 1000);
        if (q.active()) out.note = name_of(s, who) + " è in vantaggio e propone le proprie condizioni";
    } else if (q.active()) {
        out.counter = counter_terms(s, r, who, other, clauses, bearable, out.note);
    } else {
        // It keeps what it can bear of what was asked, in the order asked.
        std::vector<PeaceClause> kept;
        for (const PeaceClause& c : clauses) {
            kept.push_back(c);
            if (terms_cost(s, r, who, kept) > bearable) kept.pop_back();
        }
        if (kept.empty()) kept.push_back({"status_quo"});
        if (kept.size() != clauses.size()) out.counter = std::move(kept);
    }
    return out;
}

const PeaceOffer* find_peace_offer(const GameState& s, std::uint64_t id) {
    for (const PeaceOffer& o : s.peace_offers)
        if (o.id == id) return &o;
    return nullptr;
}

ActionResult offer_peace(GameState& s, const MilitaryRules& r, const DiplomacyRules& d, const std::string& from, const std::string& to, const std::vector<PeaceClause>& clauses, std::uint64_t counter_of, bool record) {
    if (auto check = validate_terms(s, r, from, to, clauses); !check.ok) return check;
    const auto store = [&](const std::string& a, const std::string& b, const std::vector<PeaceClause>& terms, std::uint64_t answers, const std::string& note = {}) {
        s.peace_offers.erase(std::remove_if(s.peace_offers.begin(), s.peace_offers.end(), [&](const PeaceOffer& o) { return o.from == a && o.to == b; }), s.peace_offers.end());
        s.peace_offers.push_back({s.next_peace_offer_id++, a, b, terms, s.today, s.today + r.war.offer_days, answers, note});
        s.log.push_back({s.today, "peace_offer", b, name_of(s, a) + " propone condizioni di pace: rispondi entro " + std::to_string(r.war.offer_days) + " giorni"});
        s.diplomatic_history.push_back({s.today, "proposal", a, b, "condizioni di pace proposte"});
    };
    if (!s.player.empty() && to == s.player) {
        store(from, to, clauses, counter_of);
        return {true, {}};
    }
    PeaceAnswer answer = weigh_offer(s, r, d, to, from, clauses);
    if (answer.accepted) return apply_treaty(s, r, from, to, clauses, record);
    s.diplomatic_history.push_back({s.today, "peace_refused", to, from, answer.reason});
    if (!answer.counter.empty() && !s.player.empty() && from == s.player) store(to, from, answer.counter, counter_of, answer.note);
    return {false, answer.reason};
}

ActionResult answer_peace_offer(GameState& s, const MilitaryRules& r, std::uint64_t id, bool accept, bool record) {
    const PeaceOffer* found = find_peace_offer(s, id);
    if (!found) return {false, "proposta scaduta o inesistente"};
    const PeaceOffer offer = *found;
    s.peace_offers.erase(std::remove_if(s.peace_offers.begin(), s.peace_offers.end(), [&](const PeaceOffer& o) { return o.id == id; }), s.peace_offers.end());
    if (!accept) {
        s.diplomatic_history.push_back({s.today, "peace_refused", offer.to, offer.from, "condizioni rifiutate"});
        return {true, {}};
    }
    return apply_treaty(s, r, offer.from, offer.to, offer.clauses, record);
}

// --- the army of peace --------------------------------------------------------------------------------

Establishment weigh_establishment(const GameState& s, const EconomyRules& economy, const MilitaryRules& r, const DiplomacyRules& d, const MovementGraph& g, const std::string& tag) {
    const WarRules& q = r.war;
    Establishment e;
    if (const auto was = s.establishments.find(tag); was != s.establishments.end()) e = was->second;
    const int limit = regiment_limit(s, economy, tag);
    const int floor = std::max(1, provinces_held(s, tag) / q.demob_provinces_per_regiment);
    // The strongest neighbour it has reason to fear, more if at war with someone else already under arms.
    int threat_regiments = 0;
    for (const std::string& n : neighbours_of(s, g, tag)) {
        if (allied(s, tag, n) || has_relation(s, "vassal", tag, n) || has_relation(s, "personal_union", tag, n)) continue;
        const int theirs = regiments_of(s, n);
        const int view = opinion(s, d, nullptr, tag, n).total;
        const int weight = view >= d.alliance_accept_opinion ? 300 : view >= 0 ? 700 : 1000;
        threat_regiments = std::max(threat_regiments, theirs * weight / 1000);
    }
    const int from_threat = threat_regiments * q.demob_threat_share / 1000;
    e.threat = limit > 0 ? from_threat * 1000 / limit : 0;
    const int wanted = std::max(limit * q.demob_peace_share / 1000, from_threat);
    // What it can pay for, by its income and its debts.
    std::int64_t income = 0;
    if (const auto c = s.countries.find(tag); c != s.countries.end()) {
        income = c->second.last_month.income();
        if (!c->second.loans.empty()) income = income * q.demob_loans_factor / 1000;
    }
    const auto* infantry = economy.unit("infantry");
    const std::int64_t upkeep = infantry ? std::max<std::int64_t>(1, infantry->upkeep_monthly) : 1;
    // A state under threat spends more of its income on its army, up to twice as much.
    const std::int64_t share = static_cast<std::int64_t>(q.demob_income_share) * (1000 + std::min(1000, e.threat)) / 1000;
    const int affordable = static_cast<int>(income * share / 1000 / upkeep);
    e.target = std::clamp(std::min(wanted, affordable), floor, std::max(floor, limit));
    return e;
}

int establishment_target(const GameState& s, const std::string& tag, int fallback) {
    const auto e = s.establishments.find(tag);
    return e == s.establishments.end() || e->second.target < 0 ? fallback : e->second.target;
}

namespace {

// A few regiments a month, the weakest first, from armies standing in lands of their own. Never all at once.
void stand_down(GameState& s, const MilitaryRules& r, const std::string& tag, int target) {
    const int excess = regiments_of(s, tag) - target;
    if (excess <= 0) return;
    int to_go = std::max(1, excess * r.war.demob_rate / 1000);
    while (to_go-- > 0) {
        std::uint64_t army = 0, regiment = 0;
        int weakest = 0;
        std::int64_t lowest = 0;
        for (const auto& [id, a] : s.armies) {
            if (a.owner != tag || a.moving() || a.battle != 0 || a.retreating || a.campaign.quarters) continue;
            const world::ProvinceState* p = s.campaign.state(a.province);
            if (!p || holder_of(*p) != tag) continue;
            for (const Regiment& reg : a.regiments) {
                const std::int64_t share = reg.max_men > 0 ? static_cast<std::int64_t>(reg.men) * 1000 / reg.max_men : 0;
                if (army == 0 || share < lowest) {
                    army = id;
                    regiment = reg.id;
                    lowest = share;
                    weakest = reg.men;
                }
            }
        }
        if (army == 0) return;
        const Army& a = s.armies.at(army);
        if (CampaignDiagnostics* d = s.campaign_diagnostics.get()) {
            CampaignDiagnostics::Disband rec;
            rec.day = s.today;
            rec.tag = tag;
            rec.army = army;
            rec.men = weakest;
            rec.regiments = 1;
            rec.reason = "demobilization";
            rec.province = a.province;
            rec.regiments_left = regiments_of(s, tag) - 1;
            d->disbands.push_back(rec);
        }
        ++s.ai_diagnostics["war:regiments_demobilized"];
        if (a.regiments.size() < 2) {
            (void)disband(s, army, false);
        } else {
            std::uint64_t part = 0;
            if (!detach_regiment(s, army, regiment, &part, false).ok) return;
            (void)disband(s, part, false);
        }
    }
}

void pay_reparations(GameState& s) {
    for (auto it = s.reparations.begin(); it != s.reparations.end();) {
        const bool alive = provinces_held(s, it->payer) > 0 && provinces_held(s, it->payee) > 0;
        if (!alive) {
            it = s.reparations.erase(it);
            continue;
        }
        pay_between_states(s, it->payer, it->payee, it->monthly, "reparations");
        it = --it->months_left <= 0 ? s.reparations.erase(it) : std::next(it);
    }
}

// The AI at the table, for each war on its own month. A loser that bears the terms signs; one that does not
// answers with what it would accept, and the winner takes that if it is enough.
void negotiate(GameState& s, const MilitaryRules& r, const DiplomacyRules& d) {
    const WarRules& q = r.war;
    std::vector<std::pair<std::string, std::string>> wars;
    for (const world::Relation& x : s.campaign.relations)
        if (x.type == "war") wars.emplace_back(x.a, x.b);
    for (const auto& [a, b] : wars) {
        if (!at_war(s, a, b)) continue;  // ended earlier this month
        if (!war_record(s, a, b)) {
            // A war of the scenario's data, or from before these rules: its motive stays unknown.
            MilitaryRules unstated = r;
            open_war_record(s, unstated, a, b, "unstated");
        }
        if ((static_cast<int>(s.months_run % static_cast<std::uint64_t>(q.ai_peace_every_months)) + diplomacy_turn(a + b, q.ai_peace_every_months)) % q.ai_peace_every_months != 0) continue;
        const int months = months_of(s, a, b);
        if (months < q.ai_peace_min_months) continue;
        const int score = negotiating_score(s, r, a, b).total;
        const std::string winner = score >= 0 ? a : b, loser = score >= 0 ? b : a;
        const int lead = std::abs(score);
        const bool worn_out = months >= q.exhaustion_months;
        ++s.ai_diagnostics["war:negotiations_weighed"];
        if (lead < q.ai_min_score && !worn_out) continue;
        // A capital about to fall is worth more than anything it could sign for now.
        if (!worn_out) {
            const world::Nation* losing = s.campaign.nation(loser);
            if (losing && !losing->capital.empty()) {
                const auto o = s.occupations.find(losing->capital);
                if (o != s.occupations.end() && o->second.fortified && o->second.tag == winner) {
                    const auto view = siege_view(s, r, losing->capital);
                    if (view && view->days_left >= 0 && view->days_left <= q.ai_siege_wait_days) {
                        ++s.ai_diagnostics["war:waits_for_the_siege"];
                        continue;
                    }
                }
            }
        }
        const std::vector<PeaceClause> asked = lead >= q.ai_min_score ? build_demands(s, r, winner, loser, lead * q.demand_share / 1000) : std::vector<PeaceClause>{{"status_quo"}};
        const bool player_involved = !s.player.empty() && (winner == s.player || loser == s.player);
        if (player_involved) {
            if (winner == s.player) {
                // It offers what it would bear, and the player decides.
                const std::vector<PeaceClause> offered = build_demands(s, r, winner, loser, peace_tolerance(s, r, d, loser, winner));
                const bool pending = std::any_of(s.peace_offers.begin(), s.peace_offers.end(), [&](const PeaceOffer& o) { return o.from == loser && o.to == winner; });
                if (!pending) (void)offer_peace(s, r, d, loser, winner, offered);
            } else {
                const bool pending = std::any_of(s.peace_offers.begin(), s.peace_offers.end(), [&](const PeaceOffer& o) { return o.from == winner && o.to == loser; });
                if (!pending) (void)offer_peace(s, r, d, winner, loser, asked);
            }
            continue;
        }
        const PeaceAnswer answer = weigh_offer(s, r, d, loser, winner, asked);
        if (answer.accepted) {
            if (apply_treaty(s, r, winner, loser, asked, false).ok) ++s.ai_diagnostics["war:treaties_on_demand"];
            continue;
        }
        ++s.ai_diagnostics["war:demands_refused"];
        if (answer.counter.empty()) continue;
        const int asked_gain = terms_cost(s, r, loser, asked), offered_gain = terms_cost(s, r, loser, answer.counter);
        if (worn_out || offered_gain * 1000 >= asked_gain * q.counter_min_share) {
            if (apply_treaty(s, r, winner, loser, answer.counter, false).ok) ++s.ai_diagnostics["war:treaties_on_counter"];
        } else {
            ++s.ai_diagnostics["war:counters_refused"];
        }
    }
}

// E4.5.2: what has kept a war quiet, as far as anyone can tell from outside. Read for the report, decides nothing here.
const char* quiet_kind(const GameState& s, const MilitaryRules& r, const MovementGraph& g, const std::string& a, const std::string& b) {
    constexpr int kFarDays = 120;
    if (men_under_arms(s, a) + men_under_arms(s, b) == 0) return regiments_in_training(s, a) + regiments_in_training(s, b) > 0 ? "rebuilding" : "unarmed";
    bool can_reach = false, open_target = false, walls_only = false;
    for (const auto& [id, army] : s.armies) {
        if ((army.owner != a && army.owner != b) || army.regiments.empty()) continue;
        const std::string& enemy = army.owner == a ? b : a;
        const auto held_by_enemy = [&](int v) {
            const world::ProvinceState* p = s.campaign.state(g.id(v));
            return p && holder_of(*p) == enemy;
        };
        const PathResult way = g.nearest(army.province, army.km_per_day, passable_for(s, r, g, army.owner), held_by_enemy, kFarDays);
        if (!way.found) continue;
        can_reach = true;
        const auto open = [&](int v) { return held_by_enemy(v) && occupiable(s, r, g.id(v)) && !fortified(s, r, g.id(v)); };
        if (g.nearest(army.province, army.km_per_day, passable_for(s, r, g, army.owner), open, kFarDays).found) open_target = true;
        else walls_only = true;
    }
    if (!can_reach) return "out_of_reach";
    if (open_target) return "declined";
    return walls_only ? "walls_only" : "declined";
}

// E4.5.1: the same table, with no clock on it. Anyone may sign at any time; what decides is whether the one ahead still
// gains by fighting and whether the one behind can still fight. A war nobody is fighting ends by itself.
void negotiate_by_conditions(GameState& s, const MilitaryRules& r, const DiplomacyRules& d, const MovementGraph& g) {
    const WarRules& q = r.war;
    std::vector<std::pair<std::string, std::string>> wars;
    for (const world::Relation& x : s.campaign.relations)
        if (x.type == "war") wars.emplace_back(x.a, x.b);
    for (const auto& [a, b] : wars) {
        if (!at_war(s, a, b)) continue;  // ended earlier this month
        if (!war_record(s, a, b)) open_war_record(s, r, a, b, "unstated");
        if ((static_cast<int>(s.months_run % static_cast<std::uint64_t>(q.ai_peace_every_months)) + diplomacy_turn(a + b, q.ai_peace_every_months)) % q.ai_peace_every_months != 0) continue;
        const WarRecord& w = *war_record(s, a, b);
        const NegotiatingScore n = negotiating_score(s, r, a, b);
        const std::string winner = n.total >= 0 ? a : b, loser = n.total >= 0 ? b : a;
        const int lead = std::abs(n.total);
        const bool worn_winner = war_weariness(s, winner, loser) >= 1000, worn_loser = war_weariness(s, loser, winner) >= 1000;
        const bool player_involved = !s.player.empty() && (winner == s.player || loser == s.player);
        ++s.ai_diagnostics["war:negotiations_weighed"];
        // Nobody has fought for a year and nobody holds anything of the other's.
        const int quiet_since = w.last_action != 0 ? w.last_action : w.start;
        const bool unarmed = men_under_arms(s, a) + men_under_arms(s, b) == 0 && regiments_in_training(s, a) + regiments_in_training(s, b) == 0;
        if (!player_involved && n.occupation == 0 && n.capital == 0 && s.today - quiet_since >= (unarmed ? q.idle_unarmed_months : q.idle_peace_months) * 30) {
            const char* kind = quiet_kind(s, r, g, a, b);
            if (apply_treaty(s, r, a, b, {{"status_quo"}}, false, "idle", kind).ok) {
                ++s.ai_diagnostics["war:ended_idle"];
                ++s.ai_diagnostics[std::string("war:idle_") + kind];
            }
            continue;
        }
        if (lead < q.ai_min_score && !worn_winner && !worn_loser) continue;
        if (lead >= q.ai_min_score && !worn_winner && winner_presses(s, r, winner, loser)) {
            ++s.ai_diagnostics["war:winner_presses"];
            continue;
        }
        const std::vector<PeaceClause> asked = lead >= q.ai_min_score ? build_demands(s, r, winner, loser, lead * q.demand_share / 1000) : std::vector<PeaceClause>{{"status_quo"}};
        const char* why = (worn_winner || worn_loser) && lead < q.ai_min_score ? "exhaustion" : nullptr;
        if (player_involved) {
            if (winner == s.player) {
                const std::vector<PeaceClause> offered = build_demands(s, r, winner, loser, std::max(0, peace_tolerance(s, r, d, loser, winner)));
                const bool pending = std::any_of(s.peace_offers.begin(), s.peace_offers.end(), [&](const PeaceOffer& o) { return o.from == loser && o.to == winner; });
                if (!pending) (void)offer_peace(s, r, d, loser, winner, offered);
            } else {
                const bool pending = std::any_of(s.peace_offers.begin(), s.peace_offers.end(), [&](const PeaceOffer& o) { return o.from == winner && o.to == loser; });
                if (!pending) (void)offer_peace(s, r, d, winner, loser, asked);
            }
            continue;
        }
        const PeaceAnswer answer = weigh_offer(s, r, d, loser, winner, asked);
        if (answer.accepted) {
            if (apply_treaty(s, r, winner, loser, asked, false, why).ok) ++s.ai_diagnostics["war:treaties_on_demand"];
            continue;
        }
        ++s.ai_diagnostics["war:demands_refused"];
        if (answer.counter.empty()) continue;
        // What the winner makes of the answer: what the war was for, enough of what it asked, or it has had enough.
        const int asked_gain = terms_cost(s, r, loser, asked), offered_gain = terms_cost(s, r, loser, answer.counter);
        const bool goal_in_it = std::any_of(answer.counter.begin(), answer.counter.end(), [&](const PeaceClause& c) { return clause_on_goal(w, c); });
        const bool tired = war_weariness(s, winner, loser) >= q.press_max_weariness;
        if (worn_winner || tired || goal_in_it || offered_gain * 1000 >= asked_gain * q.counter_min_share) {
            if (apply_treaty(s, r, winner, loser, answer.counter, false, worn_winner ? "exhaustion" : why).ok) ++s.ai_diagnostics["war:treaties_on_counter"];
        } else {
            ++s.ai_diagnostics["war:counters_refused"];
        }
    }
}

void demobilize(GameState& s, const EconomyRules& economy, const MilitaryRules& r, const DiplomacyRules& d, const MovementGraph& g) {
    const WarRules& q = r.war;
    const std::vector<std::string> tags = [&] {
        std::vector<std::string> out;
        for (const auto& [tag, c] : s.countries)
            if (tag != s.player && provinces_held(s, tag) > 0) out.push_back(tag);
        return out;
    }();
    for (const std::string& tag : tags) {
        if (!enemies_of(s, tag).empty()) {
            // At war its limit is what counts; it will weigh its peace when it comes.
            Establishment& at_war_now = s.establishments[tag];
            at_war_now.target = -1;
            at_war_now.at_war = true;
            continue;
        }
        Establishment& e = s.establishments[tag];
        if (e.at_war) {
            e.at_war = false;
            e.peace_since = s.today;
            e.target = -1;
        }
        if (e.peace_since == 0) continue;  // no war yet: the armies it started with are its own business
        const bool turn = (static_cast<int>(s.months_run % static_cast<std::uint64_t>(q.demob_every_months)) + diplomacy_turn(tag, q.demob_every_months)) % q.demob_every_months == 0;
        if (e.target < 0 || turn) {
            const int peace_since = e.peace_since;
            e = weigh_establishment(s, economy, r, d, g, tag);
            e.peace_since = peace_since;
            e.at_war = false;
        }
        if (s.today - e.peace_since < q.demob_delay_months * 30) continue;  // it does not stand down at once
        stand_down(s, r, tag, e.target);
    }
}

}  // namespace

void install_war_peace(Simulation& simulation, const EconomyRules& economy, const MilitaryRules& rules, const DiplomacyRules& diplomacy, std::shared_ptr<const MovementGraph> graph) {
    if (!rules.war.enabled) return;
    simulation.add_system("war_peace", Phase::Monthly, [economy, rules, diplomacy, graph](GameState& s, Rng&) {
        if (!graph) return;
        s.peace_offers.erase(std::remove_if(s.peace_offers.begin(), s.peace_offers.end(), [&](const PeaceOffer& o) { return o.expires <= s.today || !at_war(s, o.from, o.to); }), s.peace_offers.end());
        pay_reparations(s);
        // A peace made some other way (the player's white peace, an event) leaves no record behind, and a suspended bond stands again.
        for (const WarRecord& w : s.war_records)
            if (!at_war(s, w.a, w.b) && !w.bond.empty()) s.campaign.relations.push_back({w.bond, w.for_state, w.a == w.for_state ? w.b : w.a, format_iso(s.date()), "game", "", "legame ristabilito dalla pace"});
        s.war_records.erase(std::remove_if(s.war_records.begin(), s.war_records.end(), [&](const WarRecord& w) { return !at_war(s, w.a, w.b); }), s.war_records.end());
        if (rules.war.active()) {
            (void)end_wars_of_allies(s, rules);
            wear_wars(s, economy, rules);
            negotiate_by_conditions(s, rules, diplomacy, *graph);
        } else {
            negotiate(s, rules, diplomacy);
        }
        demobilize(s, economy, rules, diplomacy, *graph);
    });
}

}  // namespace aeternum::sim

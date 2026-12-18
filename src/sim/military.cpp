#include "sim/military.hpp"
#include "sim/chronicle.hpp"
#include "sim/war_city.hpp"
#include "sim/succession.hpp"
#include "sim/war_peace.hpp"
#include "sim/rebels.hpp"

#include <algorithm>
#include <cmath>
#include <tuple>
#include <fstream>
#include <limits>
#include <map>
#include <set>

#include <nlohmann/json.hpp>

#include "sim/numbers.hpp"
#include "sim/currency.hpp"
#include "sim/territory.hpp"
#include "sim/treaties.hpp"

namespace aeternum::sim {

namespace {

using nlohmann::json;
__extension__ typedef __int128 Wide;  // products of quantities before a division (as in goods.cpp)

std::int64_t milli(double v) { return scaled_rule_value(v, 1000.0); }

const std::string& holder_of(const world::ProvinceState& p) { return p.controller.empty() ? p.owner : p.controller; }

bool access_relation(const GameState& s, const MilitaryRules& r, const std::string& a, const std::string& b) {
    for (const world::Relation& rel : s.campaign.relations) {
        if (std::find(r.access_relations.begin(), r.access_relations.end(), rel.type) == r.access_relations.end()) continue;
        if ((rel.a == a && rel.b == b) || (rel.a == b && rel.b == a)) return true;
    }
    return false;
}

// The states whose lands `tag` may enter: itself, those bound by an access relation, its enemies.
std::set<std::string> enterable_of(const GameState& s, const MilitaryRules& r, const std::string& tag) {
    std::set<std::string> out{tag};
    // ED-3.2: a movement in arms enters the provinces of the state it rose in and those it holds; the state enters
    // those its movements hold.
    if (const RebelMovement* m = movement_of_side(s, tag)) {
        if (m->armed()) out.insert(m->state);
        return out;
    }
    for (const auto& [id, m] : s.movements)
        if (m.state == tag && m.armed()) out.insert(m.side());
    for (const std::string& grantor : access_granted_to(s, tag)) out.insert(grantor);  // ED-3.6: passage by treaty
    for (const world::Relation& rel : s.campaign.relations) {
        const bool access = std::find(r.access_relations.begin(), r.access_relations.end(), rel.type) != r.access_relations.end();
        if (!access && rel.type != "war") continue;
        if (rel.a == tag) out.insert(rel.b);
        if (rel.b == tag) out.insert(rel.a);
    }
    return out;
}

std::string nation_name(const GameState& s, const std::string& tag) {
    const world::Nation* n = s.campaign.nation(tag);
    if (!n && is_rebel_side(tag)) return rebel_side_name(s, tag);  // ED-3.2
    return n ? n->name : tag;
}

std::string army_name(const Army& a) {
    const std::size_t n = a.regiments.size();
    return "esercito " + std::to_string(a.id) + " (" + std::to_string(n) + (n == 1 ? " reggimento, " : " reggimenti, ") + std::to_string(a.men()) + " uomini)";
}

void log_as(GameState& s, const std::string& subject, const std::string& kind, const std::string& text, bool record = true) {
    if (record) s.log.push_back({s.today, kind, subject, text});
}

void refresh_speed(Army& a) {
    if (a.regiments.empty()) return;
    double speed = a.regiments.front().km_per_day;
    for (const Regiment& r : a.regiments) speed = std::min(speed, r.km_per_day);
    a.km_per_day = speed;
}

bool is_capital(const GameState& s, const std::string& province) {
    for (const world::Nation& n : s.campaign.nations)
        if (n.capital == province) return true;
    return false;
}

// Sets the route of an order from a search result; keeps the days marched when
// the army goes on into the same province.
void apply_route(Army& a, const PathResult& route) {
    a.order.path.assign(route.provinces.begin() + 1, route.provinces.end());
    const std::string next = a.order.path.empty() ? std::string{} : a.order.path.front();
    if (next != a.order.next) {
        a.order.days_marched = 0;
        a.order.leg_progress = 0;
    }
    a.order.next = next;
}

// An army leaves the campaign: its commander is free again.
void remove_army(GameState& s, std::uint64_t id) {
    for (auto& [cid, c] : s.commanders)
        if (c.army == id) c.army = 0;
    if (s.campaign_diagnostics)
        if (const auto a = s.armies.find(id); a != s.armies.end()) s.campaign_diagnostics->provisions_lost += a->second.campaign.provisions;
    s.armies.erase(id);
}

Army make_army(GameState& s, const std::string& owner, const std::string& province) {
    Army a;
    a.id = s.next_army_id++;
    a.owner = owner;
    a.province = province;
    a.arrived = s.today;
    return a;
}

// --- daily: training -------------------------------------------------------------------
void train(GameState& s, const MilitaryRules& r) {
    std::vector<std::uint64_t> done;
    for (auto& [id, t] : s.recruitments)
        if (--t.days_left <= 0) done.push_back(id);
    for (const std::uint64_t id : done) {
        const Recruitment t = s.recruitments.at(id);
        s.recruitments.erase(id);
        const UnitType* type = r.unit(t.type);
        if (!type) continue;
        Regiment reg;
        reg.id = s.next_regiment_id++;
        reg.type = t.type;
        reg.men = reg.max_men = type->men;
        reg.morale = reg.max_morale = type->morale;
        reg.km_per_day = type->km_per_day;
        // It joins an army of its state standing in the province, else forms a new one.
        Army* home = nullptr;
        for (auto& [aid, a] : s.armies)
            if (a.owner == t.owner && a.province == t.province && !a.moving() && a.battle == 0 && !a.retreating) {
                home = &a;
                break;
            }
        if (!home) {
            Army a = make_army(s, t.owner, t.province);
            const std::uint64_t aid = a.id;
            s.armies.emplace(aid, std::move(a));
            home = &s.armies.at(aid);
        }
        home->fatigue.level = blended_fatigue(home->fatigue.level, home->men(), 0, reg.men);  // E4.2: fresh men
        home->regiments.push_back(reg);
        refresh_speed(*home);
        log_as(s, t.owner, "recruit_done", type->name + " pronta a " + t.province + ": si unisce all'esercito " + std::to_string(home->id));
    }
}

// --- forced return (P1.2.3) ---------------------------------------------------------------------
// The states whose lands an army in forced return may cross: its own, those bound to it by an
// access relation, and (the right of return) those it has a truce with after a peace. With
// `enemies` (P1.2.8, the last resort when there is no other way home) also those it is at war with,
// whose lands any army of its state may enter: no right is made, none is lent by a neutral.
std::set<std::string> return_lands_of(const GameState& s, const MilitaryRules& r, const std::string& tag, bool enemies = false) {
    std::set<std::string> out{tag};
    for (const world::Relation& rel : s.campaign.relations) {
        const bool access = std::find(r.access_relations.begin(), r.access_relations.end(), rel.type) != r.access_relations.end();
        if (!access && !(enemies && rel.type == "war")) continue;
        if (rel.a == tag) out.insert(rel.b);
        if (rel.b == tag) out.insert(rel.a);
    }
    for (const std::string& grantor : access_granted_to(s, tag)) out.insert(grantor);  // ED-3.6: passage by treaty
    for (const Truce& t : s.truces)
        if (t.until > s.today) {
            if (t.a == tag) out.insert(t.b);
            if (t.b == tag) out.insert(t.a);
        }
    return out;
}

MovementGraph::Passable return_passable(const GameState& s, const MilitaryRules& r, const MovementGraph& g, const std::string& tag, bool enemies = false) {
    return [&s, &r, &g, lands = return_lands_of(s, r, tag, enemies)](int v) {
        const world::ProvinceState* p = s.campaign.state(g.id(v));
        if (!p) return r.enter_unowned;
        const std::string& holder = holder_of(*p);
        return holder.empty() ? r.enter_unowned : lands.count(holder) > 0;
    };
}

// Where an army in forced return may go: its own lands, or those of a state granting it access.
bool return_home(const GameState& s, const MilitaryRules& r, const std::string& tag, const std::string& province) {
    const world::ProvinceState* p = s.campaign.state(province);
    if (!p) return false;
    const std::string& holder = holder_of(*p);
    return !holder.empty() && (holder == tag || access_relation(s, r, holder, tag));
}

// The lands an army may cross: in forced return, the way home only; else those of its state.
// (P1.2.8: a way home through an enemy's lands, taken when there was no other, stays valid.)
MovementGraph::Passable passable_for_army(const GameState& s, const MilitaryRules& r, const MovementGraph& g, const Army& a) {
    return in_forced_return(s, r, a) ? return_passable(s, r, g, a.owner, true) : passable_for(s, r, g, a.owner);
}

// P1.2.8: when an army in forced return with no way home looks for one again: on the 2nd of every
// month (the day after the monthly peaces, alliances and wars of the 1st), or when the province it
// stands in changed hands today or yesterday. Derived from the date and the saved province history:
// the same after a load. Not every day: the way does not open by itself.
bool time_to_look_for_a_way(const GameState& s, const std::string& province) {
    if (s.date().day == 2) return true;
    if (const auto h = s.province_history.find(province); h != s.province_history.end())
        for (const ProvinceChange& c : h->second.changes)
            if ((c.kind == "controller" || c.kind == "owner") && c.day >= s.today - 1) return true;  // ED-3.5: a cession too
    return false;
}

// --- daily: march ----------------------------------------------------------------------------
// E4.4: the room a province has for an army, thousandths of its men.
int lodged_of(const GameState& s, const MilitaryRules& r, const Army& a) {
    const auto pe = s.provinces.find(a.province);
    int men = a.men();
    // E4.4.1: the room is the province's: dividing an army does not make more of it.
    if (a.campaign.quarters) {
        men = 0;
        for (const auto& [oid, o] : s.armies)
            if (o.province == a.province && o.campaign.quarters) men += o.men();
    }
    return lodging_permille(r.campaign, men, pe == s.provinces.end() ? 0 : pe->second.development);
}

void march(GameState& s, const MilitaryRules& r, const MovementGraph& g) {
    const bool tiring = fatigue_active(r, g);  // E4.2
    std::set<std::uint64_t> marched;
    // P1.2.3: armies where their state may no longer stand take the way home (or keep waiting);
    // an order elsewhere is not theirs to follow any more.
    std::vector<std::uint64_t> returning;
    for (const auto& [id, a] : s.armies)
        if (a.battle == 0 && !a.retreating && !a.regiments.empty() && in_forced_return(s, r, a) &&
            (!a.moving() || !return_home(s, r, a.owner, a.order.destination)))
            returning.push_back(id);
    for (const std::uint64_t id : returning) {
        Army& a = s.armies.at(id);
        const bool had_an_order = a.moving();  // towards somewhere it may not go now: it looks at once
        a.order = ArmyOrder{};
        if (!had_an_order && !time_to_look_for_a_way(s, a.province)) continue;
        ++s.ai_diagnostics["return_searches"];  // diagnostics only (P1.2.8)
        (void)order_return(s, r, g, id, a.owner == s.player);
    }
    for (auto& [id, a] : s.armies) {
        if (!a.moving() || a.battle != 0) continue;  // an army in battle does not march
        // E4.2: a halt keeps the order and the share of the leg. A retreat or a forced return does not halt.
        const bool free_pace = !a.retreating && !in_forced_return(s, r, a);
        if (tiring && free_pace && a.order.pace == MarchPace::Rest) continue;
        if (a.campaign.quarters) continue;  // E4.4: the order waits, and the share of the leg with it
        // The route is kept as taken (saved since format 35, ED-3.7B) and found again when it is missing (a save before 35)
        // or when a province on it can no longer be entered (owners, controllers, relations, wars changed).
        bool valid = !a.order.path.empty();
        if (valid) {
            const auto passable = passable_for_army(s, r, g, a);
            for (const std::string& p : a.order.path) {
                const int v = g.index(p);
                if (v < 0 || !passable(v)) {
                    valid = false;
                    break;
                }
            }
        }
        if (!valid) {
            const PathResult route = g.find_path(a.province, a.order.destination, tiring ? marching_km_per_day(r, g, a) : a.km_per_day, passable_for_army(s, r, g, a), PathAlgorithm::AStar, s.today);
            if (!route.found && in_forced_return(s, r, a) && order_return(s, r, g, id, a.owner == s.player).ok) {
                // P1.2.3: the way home closed; another one found (the order was replaced)
            } else if (!route.found) {
                const std::string dest = a.order.destination;
                a.order = ArmyOrder{};
                a.retreating = false;
                log_as(s, a.owner, "order_cancelled", army_name(a) + ": ordine verso " + dest + " annullato, " + route.reason);
                continue;
            } else {
                apply_route(a, route);
            }
        }
        if (a.order.path.empty()) {
            a.order = ArmyOrder{};
            a.retreating = false;
            continue;
        }
        ++a.order.days_marched;
        const int from = g.index(a.province), to = g.index(a.order.next);
        if (g.time_model()) {
            // E4.1: each day counts by its own conditions, so a march under way follows the season
            // with no new order. A march saved before E4.1 keeps the days it has done.
            const MarchPace pace = free_pace ? a.order.pace : MarchPace::Ordinary;
            const double speed = tiring ? a.km_per_day * fatigue_speed_permille(r.fatigue, a.fatigue.level, pace) / 1000.0 : a.km_per_day;
            const std::int64_t step = g.leg_step(from, to, speed, s.today);
            if (a.order.leg_progress == 0 && a.order.days_marched > 1) a.order.leg_progress = (a.order.days_marched - 1) * step;
            a.order.leg_progress += step;
            if (tiring) {
                // E4.2: the day's distance is what the march really covered of the leg.
                const double share = static_cast<double>(std::min(step, kLegWhole)) / static_cast<double>(kLegWhole);
                const int distance = static_cast<int>(std::lround(share * g.link_km(from, to) / a.km_per_day * 1000.0));
                add_march_day(r.fatigue, a.fatigue, pace, g.time_model()->difficulty_permille(from, to, s.today), distance);
                marched.insert(id);
            }
            if (a.order.leg_progress < kLegWhole) continue;
        } else {
            const int leg = g.leg_days(from, to, a.km_per_day);
            if (leg > 0 && a.order.days_marched < leg) continue;
        }
        a.province = a.order.next;
        a.arrived = s.today;
        a.order.path.erase(a.order.path.begin());
        a.order.days_marched = 0;
        a.order.leg_progress = 0;
        a.order.next = a.order.path.empty() ? std::string{} : a.order.path.front();
        if (a.order.path.empty()) {
            if (!a.retreating) log_as(s, a.owner, "army_arrived", army_name(a) + " è arrivato a " + a.province);
            a.order = ArmyOrder{};
            a.retreating = false;
        }
    }
    if (!tiring) return;
    // E4.2: whoever did not march today rests; an army in battle does neither.
    for (auto& [id, a] : s.armies) {
        if (marched.count(id) || a.battle != 0) continue;
        if (a.fatigue.level == 0 && a.fatigue.march_days == 0 && a.fatigue.rest_days == 0) continue;
        const auto occupation = s.occupations.find(a.province);
        const bool besieging = occupation != s.occupations.end() && occupation->second.fortified && occupation->second.tag == a.owner;
        // E4.4: quarters recover better, as far as there is room for its men.
        int recovery = a.campaign.quarters ? 1000 + (r.campaign.quarters_recovery - 1000) * lodged_of(s, r, a) / 1000 : 1000;
        recovery = std::max(recovery, 1000 + (r.war.city_recovery - 1000) * city_shelter(s, r.war, a) / 1000);  // E4.5: the better of the two, not both
        add_rest_day(r.fatigue, a.fatigue, a.supply_permille, g.time_model()->harshness_permille(g.index(a.province), s.today), besieging, recovery);
    }
}

// --- daily: battles ------------------------------------------------------------------------
struct Side {
    std::int64_t men = 0, power = 0, defense_weighted = 0, morale = 0, max_morale = 0;
};

std::int64_t regiment_power(const MilitaryRules& r, const Regiment& reg) {
    const UnitType* t = r.unit(reg.type);
    const std::int64_t attack = t ? t->attack : 1000;
    const std::int64_t share = reg.max_morale > 0 ? reg.morale * 1000 / reg.max_morale : 0;
    return static_cast<std::int64_t>(reg.men) * attack / 1000 * (500 + share / 2) / 1000;
}

int best_skill(const GameState& s, const std::vector<std::uint64_t>& armies) {
    int best = 0;
    for (const std::uint64_t id : armies) {
        const auto a = s.armies.find(id);
        if (a == s.armies.end() || a->second.commander == 0) continue;
        const auto c = s.commanders.find(a->second.commander);
        if (c != s.commanders.end()) best = std::max(best, c->second.skill);
    }
    return best;
}

Side side_of(const GameState& s, const MilitaryRules& r, const std::vector<std::uint64_t>& armies, bool defending) {
    Side out;
    for (const std::uint64_t id : armies) {
        const auto it = s.armies.find(id);
        if (it == s.armies.end()) continue;
        for (const Regiment& reg : it->second.regiments) {
            const UnitType* t = r.unit(reg.type);
            out.men += reg.men;
            out.power += regiment_power(r, reg);
            out.defense_weighted += static_cast<std::int64_t>(reg.men) * (t ? t->defense : 1000);
            out.morale += reg.morale;
            out.max_morale += reg.max_morale;
        }
    }
    out.power = out.power * (1000 + r.combat.commander_bonus * best_skill(s, armies)) / 1000;
    if (defending) out.power = out.power * (1000 + r.combat.defender_bonus) / 1000;
    return out;
}

// Spreads `losses` over the regiments of a side by their men, then the morale blow.
void take_losses(GameState& s, const MilitaryRules& r, const std::vector<std::uint64_t>& armies, std::int64_t losses, std::int64_t side_men) {
    if (side_men <= 0) return;
    const std::int64_t shock = losses * 1000 / side_men * r.combat.morale_shock / 1000;  // thousandths of full morale
    std::int64_t left = losses;
    std::vector<Regiment*> regs;
    for (const std::uint64_t id : armies) {
        const auto it = s.armies.find(id);
        if (it == s.armies.end()) continue;
        for (Regiment& reg : it->second.regiments) regs.push_back(&reg);
    }
    for (Regiment* reg : regs) {
        const std::int64_t share = std::min<std::int64_t>(reg->men, losses * reg->men / side_men);
        reg->men -= static_cast<int>(share);
        left -= share;
        const std::int64_t blow = reg->max_morale * (shock + r.combat.daily_fatigue) / 1000;
        reg->morale = std::max<std::int64_t>(0, reg->morale - blow);
    }
    for (Regiment* reg : regs) {  // rounding remainder, largest first
        if (left <= 0) break;
        const std::int64_t take = std::min<std::int64_t>(left, reg->men);
        reg->men -= static_cast<int>(take);
        left -= take;
    }
}

// Where a beaten army goes: a neighbouring province it may enter, with no enemy
// army, its own lands first, then the shortest march, then the id.
std::string retreat_target(const GameState& s, const MilitaryRules& r, const MovementGraph& g, const Army& a) {
    const int from = g.index(a.province);
    if (from < 0) return {};
    const auto passable = passable_for(s, r, g, a.owner);
    std::string best;
    std::tuple<int, int, std::string> best_key{2, 0, ""};
    for (const int v : g.neighbours(from)) {
        if (!passable(v)) continue;
        const std::string& p = g.id(v);
        bool enemy = false;
        for (const auto& [id, other] : s.armies)
            if (other.province == p && !other.retreating && at_war(s, a.owner, other.owner)) enemy = true;
        if (enemy) continue;
        const world::ProvinceState* ps = s.campaign.state(p);
        const int own = ps && holder_of(*ps) == a.owner ? 0 : 1;
        const std::tuple<int, int, std::string> key{own, g.leg_days(from, v, a.km_per_day), p};
        if (best.empty() || key < best_key) {
            best = p;
            best_key = key;
        }
    }
    return best;
}

void end_battle(GameState& s, const MilitaryRules& r, const MovementGraph& g, Battle& b, bool attacker_won) {
    const std::vector<std::uint64_t>& losers = attacker_won ? b.defenders : b.attackers;
    const std::vector<std::uint64_t>& winners = attacker_won ? b.attackers : b.defenders;
    const std::string winner = attacker_won ? b.attacker : b.defender, loser = attacker_won ? b.defender : b.attacker;
    note_rebel_battle(s, b, attacker_won);  // ED-3.2: the events of a movement in arms and the losses of its civil war
    if (!movement_of_side(s, b.attacker) && !movement_of_side(s, b.defender))  // ED-3.7: a battle of a revolt is its political event
        chronicle_battle(s, b, attacker_won, b.attacker_engaged, b.defender_engaged);
    note_battle(s, winner, loser, attacker_won ? b.attacker_losses : b.defender_losses, attacker_won ? b.defender_losses : b.attacker_losses);  // E4.5
    for (const std::uint64_t id : winners) {
        const auto it = s.armies.find(id);
        if (it == s.armies.end()) continue;
        it->second.battle = 0;
        for (Regiment& reg : it->second.regiments) ++reg.experience;
        if (const auto c = s.commanders.find(it->second.commander); c != s.commanders.end()) ++c->second.battles;
    }
    int destroyed = 0, retreated = 0;
    for (const std::uint64_t id : losers) {
        const auto it = s.armies.find(id);
        if (it == s.armies.end()) continue;
        Army& a = it->second;
        a.battle = 0;
        for (Regiment& reg : a.regiments) ++reg.experience;
        if (const auto c = s.commanders.find(a.commander); c != s.commanders.end()) ++c->second.battles;
        std::int64_t full = 0;
        for (const Regiment& reg : a.regiments) full += reg.max_men;
        const std::string to = retreat_target(s, r, g, a);
        if (a.men() * 1000 < full * r.combat.annihilation_share || to.empty()) {
            log_as(s, a.owner, "army_destroyed",
                   army_name(a) + " distrutto a " + b.province + (to.empty() ? ": nessuna via di ritirata" : ": troppo pochi superstiti"));
            ++destroyed;
            remove_army(s, id);
            continue;
        }
        a.order = ArmyOrder{};
        a.order.destination = to;
        a.order.path = {to};
        a.order.next = to;
        a.retreating = true;
        ++retreated;
    }
    // Regiments with no men left are gone; so are armies with no regiment.
    std::vector<std::uint64_t> empty;
    for (auto& [id, a] : s.armies) {
        a.regiments.erase(std::remove_if(a.regiments.begin(), a.regiments.end(), [](const Regiment& reg) { return reg.men <= 0; }), a.regiments.end());
        if (a.regiments.empty()) empty.push_back(id);
        else refresh_speed(a);
    }
    for (const std::uint64_t id : empty) remove_army(s, id);
    const std::string summary = "battaglia di " + b.province + " (" + std::to_string(b.days) + (b.days == 1 ? " giorno" : " giorni") + "): " +
                                nation_name(s, winner) + " vince contro " + nation_name(s, loser) + "; perdite " +
                                std::to_string(attacker_won ? b.attacker_losses : b.defender_losses) + " contro " +
                                std::to_string(attacker_won ? b.defender_losses : b.attacker_losses) +
                                (destroyed > 0 ? "; " + std::to_string(destroyed) + " eserciti distrutti" : "") +
                                (retreated > 0 ? "; " + std::to_string(retreated) + " in ritirata" : "");
    log_as(s, winner, "battle_won", summary);
    log_as(s, loser, "battle_lost", summary);
    // P1.2.9 diagnostics (not saved, not in the checksum): who wins, the side that came (attacker) or
    // the side that held the field (defender), and what each lost.
    ++s.ai_diagnostics[attacker_won ? "battles_attacker_won" : "battles_defender_won"];
    s.ai_diagnostics["battles_attacker_losses"] += b.attacker_losses;
    s.ai_diagnostics["battles_defender_losses"] += b.defender_losses;
}

void fight(GameState& s, const MilitaryRules& r, const MovementGraph& g, Rng& rng) {
    // 1. Contacts: armies of states at war in the same province, not fighting, not retreating.
    std::map<std::string, std::vector<std::uint64_t>> by_province;
    for (const auto& [id, a] : s.armies)
        if (a.battle == 0 && !a.retreating) by_province[a.province].push_back(id);
    for (auto& [province, ids] : by_province) {
        // Join a battle already raging here.
        Battle* current = nullptr;
        for (auto& [bid, b] : s.battles)
            if (b.province == province) current = &b;
        for (const std::uint64_t id : ids) {
            Army& a = s.armies.at(id);
            if (current && a.owner == current->attacker) {
                current->attackers.push_back(id);
                current->attacker_engaged += a.men();
                a.battle = current->id;
            } else if (current && a.owner == current->defender) {
                current->defenders.push_back(id);
                current->defender_engaged += a.men();
                a.battle = current->id;
            }
        }
        if (current) continue;
        // A new battle between the first pair of enemies, in a fixed order.
        std::vector<std::uint64_t> free;
        for (const std::uint64_t id : ids)
            if (s.armies.at(id).battle == 0) free.push_back(id);
        std::string x, y;
        for (std::size_t i = 0; i < free.size() && x.empty(); ++i)
            for (std::size_t j = i + 1; j < free.size(); ++j) {
                const std::string& oi = s.armies.at(free[i]).owner;
                const std::string& oj = s.armies.at(free[j]).owner;
                if (oi != oj && at_war(s, oi, oj)) {
                    x = std::min(oi, oj);
                    y = std::max(oi, oj);
                    break;
                }
            }
        if (x.empty()) continue;
        // The defender is the side that held the field first; on the same day, the holder of the province.
        int first_x = s.today + 1, first_y = s.today + 1;
        for (const std::uint64_t id : free) {
            const Army& a = s.armies.at(id);
            if (a.owner == x) first_x = std::min(first_x, a.arrived);
            if (a.owner == y) first_y = std::min(first_y, a.arrived);
        }
        const world::ProvinceState* ps = s.campaign.state(province);
        const std::string holder = ps ? holder_of(*ps) : std::string{};
        const bool x_defends = first_x != first_y ? first_x < first_y : (holder == x || (holder != y && x < y));
        Battle b;
        b.id = s.next_battle_id++;
        b.province = province;
        b.defender = x_defends ? x : y;
        b.attacker = x_defends ? y : x;
        b.start_day = s.today;
        for (const std::uint64_t id : free) {
            Army& a = s.armies.at(id);
            if (a.owner == b.attacker) b.attackers.push_back(id), b.attacker_engaged += a.men();
            else if (a.owner == b.defender) b.defenders.push_back(id), b.defender_engaged += a.men();
            else continue;
            a.battle = b.id;
        }
        log_as(s, b.attacker, "battle_started", "battaglia a " + province + " contro " + nation_name(s, b.defender));
        log_as(s, b.defender, "battle_started", "battaglia a " + province + " contro " + nation_name(s, b.attacker));
        s.battles.emplace(b.id, std::move(b));
    }

    // 2. One round for every battle, in the order of the ids.
    std::vector<std::uint64_t> finished;
    for (auto& [id, b] : s.battles) {
        const Side att = side_of(s, r, b.attackers, false), def = side_of(s, r, b.defenders, true);
        const std::int64_t roll_a = rng.range(r.combat.roll_min, r.combat.roll_max), roll_d = rng.range(r.combat.roll_min, r.combat.roll_max);
        const std::int64_t def_avg = def.men > 0 ? def.defense_weighted / def.men : 1000, att_avg = att.men > 0 ? att.defense_weighted / att.men : 1000;
        const std::int64_t to_def = std::min(def.men, att.power * roll_a / 1000 * r.combat.casualty_rate / 1000 * 1000 / std::max<std::int64_t>(1, def_avg));
        const std::int64_t to_att = std::min(att.men, def.power * roll_d / 1000 * r.combat.casualty_rate / 1000 * 1000 / std::max<std::int64_t>(1, att_avg));
        take_losses(s, r, b.defenders, to_def, def.men);
        take_losses(s, r, b.attackers, to_att, att.men);
        s.losses_by_cause[b.defender].battle += to_def;  // E4.3: a record, read by no rule
        s.losses_by_cause[b.attacker].battle += to_att;
        b.defender_losses += static_cast<int>(to_def);
        b.attacker_losses += static_cast<int>(to_att);
        ++b.days;
        const Side a2 = side_of(s, r, b.attackers, false), d2 = side_of(s, r, b.defenders, true);
        const bool a_broken = a2.men <= 0 || a2.morale <= 0, d_broken = d2.men <= 0 || d2.morale <= 0;
        if (a_broken || d_broken || b.days >= r.combat.max_days) finished.push_back(id);
    }
    for (const std::uint64_t id : finished) {
        Battle& b = s.battles.at(id);
        const Side a2 = side_of(s, r, b.attackers, false), d2 = side_of(s, r, b.defenders, true);
        const bool a_broken = a2.men <= 0 || a2.morale <= 0, d_broken = d2.men <= 0 || d2.morale <= 0;
        bool attacker_won = false;
        if (d_broken && !a_broken) attacker_won = true;
        else if (d_broken && a_broken)  // both broken: the side with more morale left per full morale holds
            attacker_won = a2.max_morale > 0 && d2.max_morale > 0 && a2.morale * d2.max_morale > d2.morale * a2.max_morale;
        // Otherwise (attacker broken, or the days ran out) the defender holds the field.
        end_battle(s, r, g, b, attacker_won);
        s.battles.erase(id);
    }
}

// --- daily: occupation -----------------------------------------------------------------------
// Occupations and sieges (P1.1). States of an entry of `occupations` (by province):
//   none -> under way: an army stands, not moving and not retreating, in a province held by an enemy
//           at war (or in its own, held by an enemy: liberation);
//   under way -> paused (the entry stays, no progress): it fights there, an enemy army stands
//           there, or (a siege) its besiegers are fewer than the garrison;
//   under way -> taken: an open province after occupation.days unopposed days, a fortified one
//           (a capital) when its siege reaches 1000 thousandths; the controller changes, never the owner;
//   any -> lifted (the entry goes): no army of the besieging state is left there, the war is over,
//           or the province is no longer the enemy's. Liberation of one's own province is never a siege.
// Whether `tag` frees its own province from an enemy holding it (P1.2.4: never a siege).
bool liberates(const GameState& s, const world::ProvinceState& p, const std::string& tag) {
    return p.owner == tag && !p.controller.empty() && p.controller != tag && at_war(s, tag, p.controller);
}

// The besiegers of `province` for `tag`: every army of the state standing there, not fighting, not
// retreating; their supply weighted on their men (1000 with none).
struct Besiegers {
    int men = 0, armies = 0, supply = 1000;
};
Besiegers besiegers_of(const GameState& s, const std::string& tag, const std::string& province) {
    Besiegers b;
    std::int64_t supply_weighted = 0;
    for (const auto& [oid, other] : s.armies)
        if (other.owner == tag && other.province == province && !other.retreating && other.battle == 0) {
            b.men += other.men();
            ++b.armies;
            supply_weighted += static_cast<std::int64_t>(other.supply_permille) * other.men();
        }
    if (b.men > 0) b.supply = static_cast<int>(supply_weighted / b.men);
    return b;
}

// E4.5: a roof of a city it holds: the better of that and its quarters, within the same ceiling.
void under_a_city_roof(const MilitaryRules& r, int roof, bool sheltered, CampaignOffsets& offsets) {
    if (roof <= 0) return;
    offsets.cold = std::min(std::max(offsets.cold, r.war.city_shelter_cold * roof / 1000), std::max(0, r.campaign.max_offset - (sheltered ? r.exposure.shelter_cold : 0)));
    offsets.heat = std::min(std::max(offsets.heat, r.war.city_shelter_heat * roof / 1000), std::max(0, r.campaign.max_offset - (sheltered ? r.exposure.shelter_heat : 0)));
}

void occupy(GameState& s, const MilitaryRules& r, const MovementGraph* g) {
    std::set<std::string> touched;
    // P1.2.4: an owner freeing its own province goes first: its liberation takes the place of
    // another state's siege there (that army is not its liberator, docs/military.md).
    std::vector<std::uint64_t> order, after;
    for (const auto& [id, a] : s.armies) {
        const world::ProvinceState* p = s.campaign.state(a.province);
        (p && liberates(s, *p, a.owner) ? order : after).push_back(id);
    }
    order.insert(order.end(), after.begin(), after.end());
    for (const std::uint64_t id : order) {
        const Army& a = s.armies.at(id);
        if (a.retreating || a.moving()) continue;
        world::ProvinceState* p = nullptr;
        if (auto it = s.campaign.provinces.find(a.province); it != s.campaign.provinces.end()) p = &it->second;
        if (!p || p->owner.empty()) continue;
        const std::string& holder = holder_of(*p);
        // Free one's own province from an enemy, or occupy an enemy's (P1.2.4: an owner taking back
        // its province frees it, it does not besiege it).
        const bool liberation = liberates(s, *p, a.owner);
        const bool occupation = !liberation && holder != a.owner && at_war(s, a.owner, holder);
        if (!occupation && !liberation) continue;
        if (!occupiable(s, r, a.province) || touched.count(a.province)) continue;
        const auto current = s.occupations.find(a.province);
        if (!liberation && current != s.occupations.end() && current->second.tag != a.owner && touched.count(a.province) == 0 &&
            std::any_of(s.armies.begin(), s.armies.end(), [&](const auto& kv) {
                return kv.second.owner == current->second.tag && kv.second.province == a.province && !kv.second.retreating;
            }))
            continue;  // another state's siege goes on here
        bool opposed = false;
        for (const auto& [oid, other] : s.armies)
            if (other.province == a.province && !other.retreating && other.owner != a.owner && at_war(s, a.owner, other.owner)) opposed = true;
        const bool siege = occupation && fortified(s, r, a.province);
        // Fighting or facing an enemy: the occupation pauses (it was lost before P1.1).
        if (a.battle != 0 || opposed) {
            if (current != s.occupations.end() && current->second.tag == a.owner) touched.insert(a.province);
            continue;
        }
        touched.insert(a.province);
        Occupation& o = s.occupations[a.province];
        if (o.tag != a.owner || o.fortified != siege) {  // a new occupation; or a siege that is a liberation now
            o = {a.owner, 0, siege, 0};
            if (siege) {
                log_as(s, a.owner, "siege_started", "assedio di " + a.province + " (" + nation_name(s, p->owner) + "): guarnigione di " +
                                                        std::to_string(garrison_of(s, r, a.province)) + " uomini");
                log_as(s, p->owner, "siege_against", a.province + " assediata da " + nation_name(s, a.owner));
            }
        }
        ++o.days;
        bool surrendered = false;
        if (o.fortified) {
            const Besiegers b = besiegers_of(s, a.owner, a.province);
            if (g) o.pace = siege_pace_today(s, r, *g, a.province, a.owner);  // E4.5
            if (const int level = fortification_level(s, r, a.province); level > 0) {
                // P1.3.2: a closed city (besiegers at least blockade_share of its garrison) wears down
                // every thirty days, faster once its provisions are over; the siege advances in
                // millionths against the garrison left; at surrender_share of the full garrison the
                // city gives itself up.
                const auto& f = r.sieges.fortification;
                const int full = full_garrison_of(s, r, a.province);
                if (static_cast<std::int64_t>(b.men) * 1000 >= static_cast<std::int64_t>(garrison_of(s, r, a.province)) * f.blockade_share) {
                    ++o.blockade_days;
                    if (o.blockade_days % 30 == 0) {
                        const int left = garrison_of(s, r, a.province);
                        // E4.5: what is really in its stores decides the famine, where the goods are simulated; and it wears faster with no fuel.
                        const bool hungry = r.war.enabled && s.province_goods.count(a.province) ? o.famine : o.blockade_days / 30 > f.provisions_months;
                        const std::int64_t rate = (hungry ? f.famine_monthly : f.attrition_monthly) * o.wear / 1000;
                        const int loss = std::min(left - 1, static_cast<int>(std::max<std::int64_t>(1, left * rate / 1000)));
                        o.garrison_losses += std::max(0, loss);
                        s.ai_diagnostics["siege_garrison_losses"] += std::max(0, loss);  // diagnostics: not saved, not in the checksum
                    }
                }
                const int garrison = garrison_of(s, r, a.province);
                const std::int64_t step = siege_daily_millionths(r, b.men, garrison, b.supply, siege_days_at_parity(r, level)) * o.pace / 1000;
                const std::int64_t total = static_cast<std::int64_t>(o.progress) * 1000 + o.progress_rest + step;
                o.progress = static_cast<int>(std::min<std::int64_t>(1000, total / 1000));
                o.progress_rest = o.progress >= 1000 ? 0 : static_cast<int>(total % 1000);
                if (static_cast<std::int64_t>(garrison) * 1000 <= static_cast<std::int64_t>(full) * f.surrender_share) {
                    o.progress = 1000;
                    surrendered = true;
                    ++s.ai_diagnostics["siege_surrenders"];
                }
            } else {
                o.progress = std::min(1000, o.progress + siege_daily_progress(r, b.men, garrison_of(s, r, a.province), b.supply) * o.pace / 1000);
            }
            if (o.progress < 1000) continue;
        } else if (o.days < r.occupation_days) {
            continue;
        }
        const std::string previous = holder;
        const std::string before = p->controller;
        // E4.5: for the fate of the ruler, the same day; and a city taken by storm is not left as it was.
        if (r.war.enabled && siege) {
            s.capital_falls.push_back({a.province, p->owner, a.owner, surrendered, o.blockade_days});
            if (!surrendered) {
                CityState& hurt = s.cities[a.province];
                hurt.integrity = std::max(0, hurt.integrity - r.war.siege_storm_damage);
            }
        }
        p->controller = p->owner == a.owner ? std::string{} : a.owner;
        if (p->controller.empty()) s.taken_from.erase(a.province);
        else s.taken_from[a.province] = previous;  // P1.2.1: whom it was taken from
        record_province_change(s, a.province, {s.today, "controller", 0, 0, before, p->controller});
        note_rebel_control(s, a.province, previous, holder_of(*p));  // ED-3.2
        s.changes.owners = true;
        s.occupations.erase(a.province);
        if (liberation) {
            log_as(s, a.owner, "liberated", a.province + " liberata dall'occupazione di " + nation_name(s, previous));
        } else if (siege) {
            // A capital: controlled, not annexed; its owner keeps it and every other province.
            log_as(s, a.owner, "siege_won", "capitale " + a.province + (surrendered ? " arresa per fame" : " presa dopo l'assedio") + " (resta di " + nation_name(s, p->owner) + ")");
            log_as(s, p->owner, "capital_occupied", "la capitale " + a.province + " è occupata da " + nation_name(s, a.owner));
        } else {
            log_as(s, a.owner, "occupied", a.province + " occupata (resta di " + nation_name(s, p->owner) + ")");
            log_as(s, p->owner, "province_occupied", a.province + " occupata da " + nation_name(s, a.owner));
        }
    }
    for (auto it = s.occupations.begin(); it != s.occupations.end();) {
        if (touched.count(it->first)) {
            ++it;
            continue;
        }
        if (it->second.fortified)
            log_as(s, it->second.tag, "siege_lifted", "assedio di " + it->first + " tolto al " + std::to_string(it->second.progress / 10) + "%");
        it = s.occupations.erase(it);
    }
}

// --- monthly: supply and attrition (P1.1) ----------------------------------------------------
// After the markets of the month (they requisition for the armies): each army's supply, then its
// losses where it is short. The loss is attrition_monthly x the share it lacked, of each regiment's
// men, rounded down; nothing is lost with full supply. Once a month, whatever the steps of the
// calendar. Regiments left without men go; an army left without regiments goes (its commander is free).
// P1.2.7: the provinces within `max_days` of march from `from` over the lands the army may cross,
// nearest first (ties by id); the start excluded.
std::vector<std::pair<int, std::string>> within_reach(const MovementGraph& g, const std::string& from, double km_per_day,
                                                      const MovementGraph::Passable& passable, int max_days) {
    std::vector<std::pair<int, std::string>> out;
    const int start = g.index(from);
    if (start < 0) return out;
    std::map<int, int> best{{start, 0}};
    std::set<std::tuple<int, std::string, int>> frontier{{0, g.id(start), start}};
    while (!frontier.empty()) {
        const auto [days, id, v] = *frontier.begin();
        frontier.erase(frontier.begin());
        if (days > best[v]) continue;
        if (v != start) out.emplace_back(days, id);
        for (const int w : g.neighbours(v)) {
            if (!passable(w)) continue;
            const int leg = std::max(1, g.leg_days(v, w, km_per_day));
            const int d = days + leg;
            if (d > max_days) continue;
            if (const auto b = best.find(w); b != best.end() && b->second <= d) continue;
            best[w] = d;
            frontier.emplace(d, g.id(w), w);
        }
    }
    return out;
}

// P1.2.7, the supply of every army at the close of the month (docs/audit/MILITARY_REGIONAL_SUPPLY.md).
// Its share of what the armies of its province requisitioned there (supply_of); then, in enemy lands
// or lands of no state, what its market gives it: from the provinces of the same market within
// reach_days of march, held by its state or by its enemies (never allies or neutrals), nearest first,
// each giving at most source_share of its stock beyond civil_reserve_months of its people's needs (the
// people first). The armies take in the order of their ids, each province's share once: what one
// takes the next does not find. Taken out of the stock of the province it comes from (GoodFlow::foraged, an
// outflow beside sold and exported): no grain made, no money paid. With several goods the supply is the least of their shares.
void requisition_and_supply(GameState& s, const MilitaryRules& r, const MovementGraph* g) {
    s.supply_diagnostics.clear();
    auto& diag = s.supply_diagnostics;
    const auto& q = r.supply.regional;
    std::map<std::string, std::int64_t> men_in;  // the armies' men by province, as the markets counted them today
    for (const auto& [id, a] : s.armies) men_in[a.province] += a.men();
    std::map<std::pair<std::string, std::string>, Quantity> left;  // (province, good) -> what armies elsewhere may still take
    if (CampaignDiagnostics* cd = s.campaign_diagnostics.get())
        for (const auto& [pid, pgoods] : s.province_goods)
            for (const std::string& good : r.supply.goods)
                if (const auto f = pgoods.goods.find(good); f != pgoods.goods.end() && f->second.troops > 0) {
                    cd->goods[good].all_asked += f->second.troops;
                    cd->goods[good].all_given += f->second.requisitioned;
                }
    for (auto& [id, a] : s.armies) {
        a.supply_permille = supply_of(s, r, a);
        if (a.supply_permille >= 1000) {
            if (LogisticsStats* ls = s.logistics_stats.get()) {  // E4.5.2: what it asked and what was really there, supply lines or not
                Quantity need = 0, local = 0;
                if (const auto pg = s.province_goods.find(a.province); pg != s.province_goods.end() && men_in[a.province] > 0)
                    for (const std::string& good : r.supply.goods)
                        if (const auto f = pg->second.goods.find(good); f != pg->second.goods.end() && f->second.troops > 0) {
                            need += static_cast<Quantity>(static_cast<Wide>(f->second.troops) * a.men() / men_in[a.province]);
                            local += static_cast<Quantity>(static_cast<Wide>(f->second.requisitioned) * a.men() / men_in[a.province]);
                        }
                ls->note_supply(s, r, a, need, local, 0, 0, a.supply_permille);
            }
            continue;
        }
        const world::ProvinceState* p = s.campaign.state(a.province);
        const auto pg = s.province_goods.find(a.province);
        if (!p || pg == s.province_goods.end() || men_in[a.province] <= 0) {  // where no goods are simulated: the rule's share
            // E4.4: what it carries covers what is missing, by the ration of the rules.
            const Quantity need = static_cast<Quantity>(r.campaign.ration_per_1000) * a.men() / 1000;
            const Quantity short_of = need * (1000 - a.supply_permille) / 1000;
            const Quantity carried = std::min<Quantity>(a.campaign.provisions, short_of);
            if (carried > 0 && need > 0) {
                a.campaign.provisions -= carried;
                if (s.campaign_diagnostics) s.campaign_diagnostics->provisions_eaten += carried;
                a.supply_permille = std::min(1000, a.supply_permille + static_cast<int>(static_cast<Wide>(carried) * 1000 / need));
            }
            if (LogisticsStats* ls = s.logistics_stats.get()) ls->note_supply(s, r, a, need, 0, 0, carried, a.supply_permille);
            continue;
        }
        const std::string& holder = holder_of(*p);
        const bool foraging = g && q.enabled && (holder.empty() || at_war(s, holder, a.owner) || (r.war.enabled && holder == a.owner && p->owner != a.owner));
        std::vector<std::pair<int, std::string>> sources;
        if (foraging)
            for (const auto& [days, id2] : within_reach(*g, a.province, a.km_per_day, passable_for(s, r, *g, a.owner), q.reach_days)) {
                const auto spg = s.province_goods.find(id2);
                const world::ProvinceState* sp = s.campaign.state(id2);
                if (spg == s.province_goods.end() || !sp || spg->second.market != pg->second.market) continue;
                const std::string& sh = holder_of(*sp);
                if (sh.empty() || !(sh == a.owner || at_war(s, sh, a.owner))) continue;
                sources.emplace_back(days, id2);
            }
        int supply = 1000;
        bool regional = false;
        Quantity noted_need = 0, noted_local = 0, noted_got = 0, noted_carried = 0;
        for (const std::string& good : r.supply.goods) {
            const auto f = pg->second.goods.find(good);
            if (f == pg->second.goods.end() || f->second.troops <= 0) continue;
            const Quantity need = static_cast<Quantity>(static_cast<Wide>(f->second.troops) * a.men() / men_in[a.province]);
            if (need <= 0) continue;
            const Quantity local = static_cast<Quantity>(static_cast<Wide>(need) * f->second.requisitioned / f->second.troops);
            Quantity got = 0;
            for (const auto& [days, from] : sources) {
                if (local + got >= need) break;
                GoodFlow& sf = s.province_goods.at(from).goods[good];
                const auto key = std::pair{from, good};
                if (!left.count(key)) {
                    const Quantity people = std::max<Quantity>(0, sf.demand - sf.troops);
                    const Quantity reserve = static_cast<Quantity>(static_cast<Wide>(people) * q.civil_reserve_months / 1000);
                    left[key] = static_cast<Quantity>(static_cast<Wide>(std::max<Quantity>(0, sf.stock - reserve)) * q.source_share / 1000);
                }
                const Quantity take = std::min({left[key], need - local - got, sf.stock});
                if (take <= 0) continue;
                left[key] -= take;
                sf.stock -= take;
                sf.foraged += take;  // an outflow of its own: not its people's consumption
                got += take;
                diag["market:" + s.province_goods.at(from).market + ":" + good] += take;
            }
            regional = regional || got > 0;
            // E4.4: what it carries, bought in advance, covers what is left. It is not the land's.
            const Quantity carried = std::min<Quantity>(a.campaign.provisions, std::max<Quantity>(0, need - local - got));
            a.campaign.provisions -= carried;
            if (carried > 0) diag["carried:" + good] += carried;
            if (CampaignDiagnostics* cd = s.campaign_diagnostics.get()) {
                cd->provisions_eaten += carried;
                CampaignDiagnostics::GoodTally& t = cd->goods[good];
                t.asked += need;
                t.bought += local + got;
                ++t.army_months;
                if (const Quantity missing = need - local - got - carried; missing > 0) {
                    t.unmet_no_stock += missing;
                    ++t.army_months_short;
                    cd->short_states[good].insert(a.owner);
                    cd->short_armies[good].insert(a.id);
                    ++cd->short_provinces[good][a.province];
                }
            }
            noted_need += need;
            noted_local += local;
            noted_got += got;
            noted_carried += carried;
            diag["asked:" + good] += need;
            diag["local:" + good] += local;
            diag["regional:" + good] += got;
            diag["unmet:" + good] += need - local - got;
            supply = std::min(supply, static_cast<int>(std::clamp<Wide>(static_cast<Wide>(local + got + carried) * 1000 / need, 0, 1000)));
        }
        a.supply_permille = supply;
        if (LogisticsStats* ls = s.logistics_stats.get()) ls->note_supply(s, r, a, noted_need, noted_local, noted_got, noted_carried, supply);
        diag["army:" + std::to_string(id)] = supply;  // the supply its attrition uses (a peace later that day may change it)
        ++diag["armies_short_where_they_stand"];
        if (foraging) ++diag["armies_foraging"];
        if (regional) ++diag["armies_supplied_by_the_market"];
    }
    // Every ton taken from a province went to an army: what the provinces gave = what the armies got.
    for (const std::string& good : r.supply.goods) {
        Quantity given = 0;
        for (const auto& [id, pg] : s.province_goods)
            if (const auto f = pg.goods.find(good); f != pg.goods.end()) given += f->second.foraged;
        diag["given_minus_got:" + good] = given - diag["regional:" + good];
    }
}

void supply_and_attrition(GameState& s, const MilitaryRules& r, const MovementGraph* g) {
    std::vector<std::uint64_t> empty;
    std::map<std::string, int> lost;  // by owner, for the journal of the player
    requisition_and_supply(s, r, g);
    for (auto& [id, a] : s.armies) {
        // Fighting: its losses are the battle's; an army is never taken away from under a battle.
        if (a.supply_permille >= 1000 || r.supply.attrition_monthly <= 0 || a.battle != 0) continue;
        const std::int64_t share = r.supply.attrition_monthly * (1000 - a.supply_permille) / 1000;  // thousandths of the men
        int army_loss = 0;
        for (Regiment& reg : a.regiments) {
            const int loss = static_cast<int>(static_cast<std::int64_t>(reg.men) * share / 1000);
            reg.men = std::max(0, reg.men - loss);
            lost[a.owner] += loss;
            army_loss += loss;
            s.losses_by_cause[a.owner].supply += loss;  // E4.3: a record, read by no rule
        }
        if (LogisticsStats* ls = s.logistics_stats.get()) ls->note_hunger(s, r, a, army_loss);
        a.regiments.erase(std::remove_if(a.regiments.begin(), a.regiments.end(), [](const Regiment& reg) { return reg.men <= 0; }), a.regiments.end());
        if (a.regiments.empty()) empty.push_back(id);
        else refresh_speed(a);
    }
    for (const std::uint64_t id : empty) {
        const std::string owner = s.armies.at(id).owner;
        log_as(s, owner, "army_destroyed", "esercito " + std::to_string(id) + " consumato dal logoramento");
        remove_army(s, id);
    }
    if (const auto p = lost.find(s.player); p != lost.end() && p->second > 0)
        log_as(s, s.player, "attrition", "logoramento: " + std::to_string(p->second) + " uomini persi per mancanza di rifornimenti");
}

// --- daily: exposure to cold and heat (E4.3) --------------------------------------------------
// Where the losses of exposure are taken: only here. A halt in lands with supply lines shelters; an
// army on the march, or in other lands, has only what the base condition assumes. The fatigue and
// the supply are read, never changed. No man goes on the close of the month: the journal of hunger
// stays exact, and what is owed waits for the next day.
void expose(GameState& s, const MilitaryRules& r, const MovementGraph& g) {
    std::vector<std::uint64_t> empty;
    const Date today = s.date();
    if (today.day == 1) {
        int men = 0;
        for (auto& [id, a] : s.armies) {
            if (a.owner == s.player) men += a.exposure.month_men;
            a.exposure.month_men = 0;
            a.exposure.month_ppm = 0;
        }
        if (men > 0) log_as(s, s.player, "exposure", "esposizione: " + std::to_string(men) + " uomini persi per freddo e caldo nel mese");
    }
    for (auto& [id, a] : s.armies) {
        if (a.regiments.empty()) continue;
        const int here = g.index(a.province);
        if (here < 0) continue;
        const bool marching = a.moving() && a.order.pace != MarchPace::Rest && a.battle == 0 && !a.campaign.quarters;
        const ThermalDay thermal = g.time_model()->thermal_day(here, marching && !a.order.next.empty() ? g.index(a.order.next) : -1, s.today);
        const world::ProvinceState* p = s.campaign.state(a.province);
        const std::string holder = p ? holder_of(*p) : std::string{};
        const bool sheltered = !marching && !a.retreating && !holder.empty() && (holder == a.owner || access_relation(s, r, holder, a.owner));
        const int men = a.men();
        CampaignOffsets offsets = r.campaign.enabled ? campaign_offsets(r.campaign, a.campaign, sheltered, lodged_of(s, r, a), r.exposure) : CampaignOffsets{};
        under_a_city_roof(r, city_shelter(s, r.war, a), sheltered, offsets);
        const ExposureLoss lost = exposure_day(r.exposure, a.exposure, thermal, sheltered, a.fatigue.level, a.supply_permille, men, a.battle == 0 && today.day != 1, offsets.cold, offsets.heat, offsets.vulnerability);
        const int total = lost.cold_men + lost.heat_men;
        if (total <= 0) continue;
        s.losses_by_cause[a.owner].cold += lost.cold_men;
        s.losses_by_cause[a.owner].heat += lost.heat_men;
        a.exposure.last_loss_day = s.today;
        // By their men; what rounding leaves goes from the first regiments that still have men.
        int left = total;
        for (Regiment& reg : a.regiments) {
            const int share = static_cast<int>(static_cast<std::int64_t>(total) * reg.men / men);
            reg.men -= share;
            left -= share;
        }
        for (Regiment& reg : a.regiments) {
            const int take = std::min(left, reg.men);
            reg.men -= take;
            left -= take;
        }
        a.regiments.erase(std::remove_if(a.regiments.begin(), a.regiments.end(), [](const Regiment& reg) { return reg.men <= 0; }), a.regiments.end());
        if (a.regiments.empty()) empty.push_back(id);
        else refresh_speed(a);
    }
    for (const std::uint64_t id : empty) {
        const std::string owner = s.armies.at(id).owner;
        log_as(s, owner, "army_destroyed", "esercito " + std::to_string(id) + " consumato dal freddo o dal caldo");
        remove_army(s, id);
    }
}

// --- the costs of a campaign (E4.4) --------------------------------------------------------------
CampaignPrices prices_at(const GameState& s, const MilitaryRules& r, const std::string& province) {
    CampaignPrices p{r.campaign.price_grain, r.campaign.price_wood, r.campaign.price_cloth};
    const auto pg = s.province_goods.find(province);
    if (pg == s.province_goods.end()) return p;
    const auto m = s.markets.find(pg->second.market);
    if (m == s.markets.end()) return p;
    const auto read = [&](const char* good, std::int64_t& out) {
        if (const auto g = m->second.goods.find(good); g != m->second.goods.end() && g->second.price_micro > 0) out = g->second.price_micro;
    };
    read("grain", p.grain);
    read("wood", p.wood);
    read("cloth", p.cloth);
    return p;
}

std::int64_t fodder_of(const MilitaryRules& r, const Army& a) {
    std::int64_t out = 0;
    for (const Regiment& reg : a.regiments)
        if (const auto f = r.campaign.fodder_per_1000.find(reg.type); f != r.campaign.fodder_per_1000.end()) out += f->second * reg.men / 1000;
    return out;
}

CampaignNeeds needs_of(const GameState& s, const MilitaryRules& r, const MovementGraph& g, const Army& a, int day) {
    const int here = g.index(a.province);
    const bool marching = a.moving() && a.order.pace != MarchPace::Rest && !a.campaign.quarters && !a.order.next.empty();
    const ThermalDay t = g.time_model()->thermal_day(here, marching ? g.index(a.order.next) : -1, day);
    return campaign_needs(r.campaign, r.exposure, t, g.time_model()->harshness_permille(here, day), a.men(), fodder_of(r, a), a.campaign.quarters, lodged_of(s, r, a));
}

// Every day: what each army asks for, a thirtieth of the month's needs. Quarters that no longer hold end.
void accrue_campaign(GameState& s, const MilitaryRules& r, const MovementGraph& g) {
    for (auto& [id, a] : s.armies) {
        if (a.regiments.empty()) continue;
        if (a.campaign.quarters && (a.battle != 0 || a.retreating || !in_supply_lines(s, r, a))) {
            a.campaign.quarters = false;
            if (s.campaign_diagnostics) ++s.campaign_diagnostics->counters["quarters_ended_by_events"];
            log_as(s, a.owner, "quarters_ended", army_name(a) + " lascia i quartieri: non può restarvi", a.owner == s.player);
        }
        if (g.index(a.province) < 0) continue;
        const CampaignNeeds n = needs_of(s, r, g, a, s.today);
        if (CampaignDiagnostics* d = s.campaign_diagnostics.get())
            if (const auto open = d->open_preparations.find(id); open != d->open_preparations.end()) {
                const ThermalDay t = g.time_model()->thermal_day(g.index(a.province), -1, s.today);
                for (auto& p : open->second)
                    if (p.kind == "cold" ? cold_severity(r.exposure, t.low) > 0 : heat_severity(r.exposure, t.high) > 0) ++p.days_needed;
            }
        a.campaign.wood += n.wood / 30;
        a.campaign.cloth += n.cloth / 30;
        a.campaign.fodder += n.fodder / 30;
        a.campaign.ration_moved += n.ration_moved / 30;
        a.campaign.water += n.water / 30;
        a.campaign.lodging += n.lodging / 30;
    }
}

// At the close of the month, after the markets: what was asked for is bought where the army stands.
// Wood and cloth come out of that province's stock: no stock, none to burn or wear. A state with an empty
// treasury buys nothing. Bought or not, nothing is created: the bill goes to the next accounts.
// E4.4.1: what an army can buy of a good: the stock where it stands, then in lands with supply lines of the
// same market, each beyond its people's reserve and within its share (as for foraging: supply.regional). No
// goods simulated there: the rule's price, nothing to run out of. With `apply` it takes them, as an outflow.
struct Bought {
    std::int64_t total = 0, from_market = 0;
};
Bought buy_goods(GameState& s, const MilitaryRules& r, const Army& a, const char* good, std::int64_t need, bool apply) {
    Bought out;
    if (need <= 0) return out;
    const auto pg = s.province_goods.find(a.province);
    if (pg == s.province_goods.end()) {
        out.total = need;
        return out;
    }
    const auto f = pg->second.goods.find(good);
    if (f == pg->second.goods.end()) {
        out.total = need;
        return out;
    }
    const std::int64_t here = std::min(need, f->second.stock);
    out.total = here;
    if (apply) {
        f->second.stock -= here;
        f->second.foraged += here;
    }
    const auto& q = r.supply.regional;
    if (out.total >= need || !q.enabled) return out;
    const std::string& market = pg->second.market;
    for (auto& [pid, other] : s.province_goods) {
        if (out.total >= need) break;
        if (pid == a.province || other.market != market) continue;
        const world::ProvinceState* ps = s.campaign.state(pid);
        if (!ps) continue;
        const std::string& holder = holder_of(*ps);
        if (holder.empty() || !(holder == a.owner || access_relation(s, r, holder, a.owner))) continue;
        const auto g = other.goods.find(good);
        if (g == other.goods.end()) continue;
        const std::int64_t people = std::max<std::int64_t>(0, g->second.demand - g->second.troops);
        const std::int64_t reserve = people * q.civil_reserve_months / 1000;
        const std::int64_t spare = std::max<std::int64_t>(0, g->second.stock - reserve) * q.source_share / 1000;
        const std::int64_t take = std::min(spare, need - out.total);
        if (take <= 0) continue;
        out.total += take;
        out.from_market += take;
        if (apply) {
            g->second.stock -= take;
            g->second.foraged += take;
        }
    }
    return out;
}

void note_preparation_end(CampaignDiagnostics& d, std::uint64_t army, const char* kind) {
    const auto open = d.open_preparations.find(army);
    if (open == d.open_preparations.end()) return;
    auto& list = open->second;
    for (auto it = list.begin(); it != list.end();) {
        if (it->kind == kind) {
            ++d.counters[std::string(it->days_needed > 0 ? "preparation_used:" : "preparation_unused:") + kind];
            it = list.erase(it);
        } else {
            ++it;
        }
    }
    if (list.empty()) d.open_preparations.erase(open);
}

void picture_of_the_month(GameState& s) {
    CampaignDiagnostics& d = *s.campaign_diagnostics;
    if (d.months.empty())
        for (const auto& [pid, pg] : s.province_goods)
            for (const auto& [good, f] : pg.goods) d.world_stock_start[good] += f.stock;
    CampaignDiagnostics::Month m;
    m.day = s.today;
    for (const auto& [id, a] : s.armies) {
        ++m.armies;
        m.men += a.men();
        m.in_quarters += a.campaign.quarters ? 1 : 0;
    }
    for (const auto& [tag, c] : s.countries) {
        m.pay += c.last_month.military;
        m.campaign += c.last_month.campaign;
        m.reinforcement += c.last_month.reinforcement;
        m.income += c.last_month.income();
        m.balance += c.last_month.balance();
        m.with_loans += c.loans.empty() ? 0 : 1;
        m.bankrupt += c.bankruptcies > 0 ? 1 : 0;
    }
    for (const auto& [tag, war] : d.was_at_war) m.at_war += war ? 1 : 0;
    d.months.push_back(m);
}

void settle_campaign(GameState& s, const MilitaryRules& r) {
    CampaignDiagnostics* d = s.campaign_diagnostics.get();
    std::map<std::string, std::set<std::string>> short_here;  // good -> provinces short this month
    const auto note_good = [&](const std::string& good, const Army& a, std::int64_t asked, std::int64_t before, std::int64_t got_of_it, bool has_money) {
        if (!d || asked <= 0) return;
        CampaignDiagnostics::GoodTally& t = d->goods[good];
        t.asked += asked;
        t.stock_before += before;
        t.bought += got_of_it;
        t.stock_after += before - got_of_it;
        ++t.army_months;
        if (got_of_it >= asked) return;
        (has_money ? t.unmet_no_stock : t.unmet_no_money) += asked - got_of_it;
        ++t.army_months_short;
        if (!has_money) return;  // an empty treasury says nothing of the province's stock
        short_here[good].insert(a.province);
        d->short_states[good].insert(a.owner);
        d->short_armies[good].insert(a.id);
    };
    for (auto& [id, a] : s.armies) {
        ArmyCampaign& c = a.campaign;
        const CampaignPrices prices = prices_at(s, r, a.province);
        const std::int64_t wanted = c.wood + c.cloth;
        CampaignNeeds bought;
        bought.fodder = c.fodder;
        bought.ration_moved = c.ration_moved;
        bought.water = c.water;
        bought.lodging = c.lodging;
        std::int64_t got = 0;
        // E4.4.1: a state with no province has no accounts to pay from: the bill would wait for ever.
        const bool has_accounts = s.countries.count(a.owner) == 0 || provinces_held(s, a.owner) > 0;
        const bool can_pay = has_accounts && (s.countries.count(a.owner) == 0 || treasury_account(s, a.owner) > 0);
        if (can_pay) {
            const auto take = [&](const char* good, std::int64_t need) {
                std::int64_t before = 0;
                if (const auto pg = s.province_goods.find(a.province); pg != s.province_goods.end())
                    if (const auto f = pg->second.goods.find(good); f != pg->second.goods.end()) before = f->second.stock;
                const Bought b = buy_goods(s, r, a, good, need, true);
                note_good(good, a, need, before, b.total, true);
                if (d) d->goods[good].bought_in_market += b.from_market;
                return b.total;
            };
            bought.wood = take("wood", c.wood);
            bought.cloth = take("cloth", c.cloth);
            got = bought.wood + bought.cloth;
        } else {
            bought = CampaignNeeds{};
            note_good("wood", a, c.wood, 0, 0, false);
            note_good("cloth", a, c.cloth, 0, 0, false);
            // E4.4.1: lodging unpaid is no lodging.
            if (c.quarters) {
                c.quarters = false;
                if (d) ++d->counters["quarters_ended_unpaid"];
                log_as(s, a.owner, "quarters_ended", army_name(a) + " lascia i quartieri: non può pagarli", a.owner == s.player);
            }
        }
        // By value, so a few pieces of cloth are not outweighed by tonnes of wood.
        const std::int64_t wanted_value = c.wood * prices.wood / 1000000 + c.cloth * prices.cloth / 1000000;
        const std::int64_t got_value = bought.wood * prices.wood / 1000000 + bought.cloth * prices.cloth / 1000000;
        c.provided = wanted <= 0 ? (can_pay ? 1000 : c.provided) : (wanted_value > 0 ? static_cast<int>(std::clamp<std::int64_t>(got_value * 1000 / wanted_value, 0, 1000)) : (got >= wanted ? 1000 : 0));
        const CampaignCosts month_costs = campaign_costs(r.campaign, bought, prices);
        if (r.campaign.charge_accounts) s.campaign_due[a.owner].add(month_costs);
        if (d) {
            d->spent["fodder"] += month_costs.fodder;
            d->spent["fuel"] += month_costs.fuel;
            d->spent["clothing"] += month_costs.clothing;
            d->spent["water"] += month_costs.water;
            d->spent["logistics"] += month_costs.logistics;
            d->spent["lodging"] += month_costs.lodging;
        }
        c.wood = c.cloth = c.fodder = c.ration_moved = c.water = c.lodging = 0;
        c.prepared_cold = std::max(0, c.prepared_cold - r.campaign.prepare_fade_monthly);
        c.prepared_heat = std::max(0, c.prepared_heat - r.campaign.prepare_fade_monthly);
        if (d) {
            if (c.prepared_cold == 0) note_preparation_end(*d, id, "cold");
            if (c.prepared_heat == 0) note_preparation_end(*d, id, "heat");
        }
    }
    if (d) {
        for (const auto& [good, tally] : d->goods) {
            auto& running = d->running[good];
            const auto& now = short_here[good];
            for (auto it = running.begin(); it != running.end();) {
                if (now.count(it->first)) {
                    ++it;
                    continue;
                }
                ++d->shortage_lengths[good][it->second];
                it = running.erase(it);
            }
            for (const std::string& province : now) {
                ++running[province];
                ++d->short_provinces[good][province];
            }
        }
    }
    for (auto it = s.campaign_due.begin(); it != s.campaign_due.end();) it = it->second.total() == 0 ? s.campaign_due.erase(it) : std::next(it);
}

// --- monthly: morale ------------------------------------------------------------------------
void recover(GameState& s, const MilitaryRules& r) {
    for (auto& [id, a] : s.armies) {
        if (a.battle != 0) continue;
        // E4.2: a tired army recovers more slowly; at no fatigue the factor is exactly 1.
        std::int64_t rest = r.fatigue.enabled ? fatigue_morale_permille(r.fatigue, a.fatigue.level) : 1000;
        rest = rest * war_morale_permille(s, r.war, a) / 1000;  // E4.5
        for (Regiment& reg : a.regiments) reg.morale = std::min(reg.max_morale, reg.morale + reg.max_morale * r.morale_recovery / 1000 * rest / 1000);
    }
}

}  // namespace

// E4.1: movement.environment. Every number must say what it rests on in "classification": a value
// with no class is refused, so no parameter passes for a calibrated one by default.
std::string read_movement_environment(const json& movement, MovementEnvironmentRules& e) {
    if (!movement.contains("environment")) return {};
    const json& j = movement.at("environment");
    const json& classes = j.at("classification");
    for (const auto& [name, value] : classes.items()) {
        const std::string c = value.get<std::string>();
        if (c != "derived_from_data" && c != "literature" && c != "gameplay" && c != "provisional") return "classification of " + name + ": unknown class " + c;
    }
    for (const char* group : {"geography", "altitude", "climate", "crossing", "limits"})
        for (const auto& [name, value] : j.at(group).items()) {
            if (name.rfind('$', 0) == 0) continue;
            if (!classes.contains(std::string(group) + "." + name)) return std::string("no classification for ") + group + "." + name;
        }
    const auto terrain = [](const json& v) {
        return std::array<double, 4>{v.at("plain").get<double>(), v.at("hill").get<double>(), v.at("plateau").get<double>(), v.at("mountain").get<double>()};
    };
    e.enabled = j.at("enabled").get<bool>();
    e.use_history = j.at("use_history").get<bool>();
    const json& g = j.at("geography");
    e.terrain_factor = terrain(g.at("terrain_factor"));
    e.route_preference = terrain(g.at("route_preference"));
    e.wetland_factor = g.at("wetland_factor").get<double>();
    const json& a = j.at("altitude");
    e.climb_km_per_1000m = a.at("climb_km_per_1000m").get<double>();
    e.high_from_m = a.at("high_from_m").get<double>();
    e.high_per_1000m = a.at("high_per_1000m").get<double>();
    e.range_factor = a.at("range_factor").get<double>();
    e.passage_from_m = a.at("passage_from_m").get<double>();
    e.passage_km = a.at("passage_km").get<double>();
    e.max_passage_share = a.at("max_passage_share").get<double>();
    const json& c = j.at("climate");
    e.snow_cover = terrain(c.at("snow_cover"));
    e.snow_depth = terrain(c.at("snow_depth"));
    e.deep_snow_mm = c.at("deep_snow_mm").get<double>();
    e.freeze = c.at("freeze").get<double>();
    e.mud = c.at("mud").get<double>();
    e.wetland_mud = c.at("wetland_mud").get<double>();
    e.bare_drainage = c.at("bare_drainage").get<double>();
    e.passage_snow_cover = c.at("passage_snow_cover").get<double>();
    e.passage_snow_depth = c.at("passage_snow_depth").get<double>();
    const json& x = j.at("crossing");
    e.river_classes.clear();
    for (const json& k : x.at("river_classes")) e.river_classes.push_back({k.at("from_m").get<double>(), k.at("days").get<double>()});
    e.major_river_rank = x.at("major_river_rank").get<int>();
    e.major_river_days = x.at("major_river_days").get<double>();
    e.minor_river_days = x.at("minor_river_days").get<double>();
    e.along_share_from = x.at("along_share_from").get<int>();
    e.extra_river_days = x.at("extra_river_days").get<double>();
    e.high_water = x.at("high_water").get<double>();
    e.ice_from_cm = x.at("ice_from_cm").get<double>();
    e.ice_full_cm = x.at("ice_full_cm").get<double>();
    e.ice_relief = x.at("ice_relief").get<double>();
    const json& l = j.at("limits");
    e.max_altitude_factor = l.at("max_altitude_factor").get<double>();
    e.max_climate_factor = l.at("max_climate_factor").get<double>();
    e.max_total_factor = l.at("max_total_factor").get<double>();
    return check_movement_environment(e);
}

// E4.2: the fatigue section. As for the environment, a value with no class is refused.
std::string read_fatigue(const json& j, FatigueRules& f) {
    const json& classes = j.at("classification");
    for (const auto& [name, value] : classes.items()) {
        const std::string c = value.get<std::string>();
        if (c != "historical_or_scientific" && c != "derived" && c != "gameplay" && c != "provisional") return "classification of " + name + ": unknown class " + c;
    }
    for (const auto& [name, value] : j.items()) {
        if (name.rfind('$', 0) == 0 || name == "enabled" || name == "classification") continue;
        if (!classes.contains(name)) return "no classification for fatigue." + name;
    }
    const auto points = [&](const char* name) { return static_cast<int>(milli(j.at(name).get<double>())); };
    f.enabled = j.at("enabled").get<bool>();
    f.day_points = points("day_points");
    f.time_weight = points("time_weight");
    f.distance_weight = points("distance_weight");
    f.streak_step = points("streak_step");
    f.streak_cap_days = j.at("streak_cap_days").get<int>();
    f.ordinary_ceiling = points("ordinary_ceiling");
    f.forced_ceiling = points("forced_ceiling");
    f.difficulty_ceiling = points("difficulty_ceiling");
    f.forced_effort = points("forced_effort");
    f.forced_speed = points("forced_speed");
    f.forced_fades_at = points("forced_fades_at");
    f.forced_worst = points("forced_worst");
    f.slow_from = points("slow_from");
    f.slow_max = points("slow_max");
    f.morale_from = points("morale_from");
    f.morale_max = points("morale_max");
    f.rest_short = points("rest_short");
    f.rest_long = points("rest_long");
    f.rest_ramp_days = j.at("rest_ramp_days").get<int>();
    f.rest_no_supply = points("rest_no_supply");
    f.rest_besieging = points("rest_besieging");
    f.rest_least = points("rest_least");
    f.ai_rest_from = points("ai_rest_from");
    f.ai_resume_below = points("ai_resume_below");
    f.ai_forced_below = points("ai_forced_below");
    f.ai_new_march_below = points("ai_new_march_below");
    const auto in_scale = [](int v) { return v >= 0 && v <= kFatigueMax; };
    if (f.day_points <= 0 || f.time_weight < 0 || f.distance_weight < 0 || f.streak_step < 0 || f.streak_cap_days < 0 || f.forced_effort < 1000 || f.forced_speed < 1000 || f.difficulty_ceiling < 0)
        return "fatigue: gains out of range (forced_effort and forced_speed at least 1)";
    if (!in_scale(f.ordinary_ceiling) || !in_scale(f.forced_ceiling) || f.ordinary_ceiling <= 0 || f.forced_ceiling <= 0 || !in_scale(f.forced_fades_at) || !in_scale(f.slow_from) || !in_scale(f.morale_from))
        return "fatigue: limits must be on the scale 0-100";
    if (f.forced_worst <= 0 || f.forced_worst > 1000 || f.slow_max < 0 || f.slow_max >= 1000 || f.morale_max < 0 || f.morale_max > 1000) return "fatigue: consequences must stay shares below 1: no army stops for good";
    if (f.rest_short <= 0 || f.rest_long < f.rest_short || f.rest_ramp_days < 1 || f.rest_no_supply < 0 || f.rest_no_supply > 1000 || f.rest_besieging < 0 || f.rest_besieging > 1000 || f.rest_least <= 0)
        return "fatigue: the recovery must stay above 0 and grow with the days";
    if (!in_scale(f.ai_rest_from) || !in_scale(f.ai_resume_below) || f.ai_resume_below >= f.ai_rest_from || !in_scale(f.ai_forced_below) || !in_scale(f.ai_new_march_below)) return "fatigue: AI limits out of order";
    return {};
}

// E4.3: the climate_exposure section. As for the others, a value with no class is refused.
std::string read_climate_exposure(const json& j, ClimateExposureRules& x) {
    const json& classes = j.at("classification");
    for (const auto& [name, value] : classes.items()) {
        const std::string c = value.get<std::string>();
        if (c != "historical_or_scientific" && c != "derived" && c != "gameplay" && c != "provisional") return "classification of " + name + ": unknown class " + c;
    }
    for (const auto& [name, value] : j.items()) {
        if (name.rfind('$', 0) == 0 || name == "enabled" || name == "classification") continue;
        if (!classes.contains(name)) return "no classification for climate_exposure." + name;
    }
    const auto tenths = [&](const char* name) { return static_cast<int>(std::lround(j.at(name).get<double>() * 10.0)); };
    const auto points = [&](const char* name) { return static_cast<int>(milli(j.at(name).get<double>())); };
    const auto rate = [&](const char* name) { return static_cast<int>(std::lround(j.at(name).get<double>() * 10000.0)); };  // percent a day
    x.enabled = j.at("enabled").get<bool>();
    x.cold_from = tenths("cold_from_c");
    x.cold_moderate = tenths("cold_moderate_c");
    x.cold_intense = tenths("cold_intense_c");
    x.cold_extreme = tenths("cold_extreme_c");
    x.heat_from = tenths("heat_from_c");
    x.heat_high = tenths("heat_high_c");
    x.heat_extreme = tenths("heat_extreme_c");
    x.cold_gain = points("cold_gain");
    x.cold_recovery = points("cold_recovery");
    x.heat_gain = points("heat_gain");
    x.heat_recovery = points("heat_recovery");
    x.cold_ramp_from = points("cold_ramp_from");
    x.cold_ramp_to = points("cold_ramp_to");
    x.heat_ramp_from = points("heat_ramp_from");
    x.heat_ramp_to = points("heat_ramp_to");
    x.cold_rate_moderate = rate("cold_rate_moderate_pct");
    x.cold_rate_intense = rate("cold_rate_intense_pct");
    x.cold_rate_extreme = rate("cold_rate_extreme_pct");
    x.heat_rate_high = rate("heat_rate_high_pct");
    x.heat_rate_extreme = rate("heat_rate_extreme_pct");
    x.shelter_cold = points("shelter_cold");
    x.shelter_heat = points("shelter_heat");
    x.fatigue_vulnerability = points("fatigue_vulnerability");
    x.supply_vulnerability = points("supply_vulnerability");
    x.monthly_cap_ppm = rate("monthly_cap_pct");
    if (const char* bad = check_climate_exposure(x)) return std::string("climate_exposure: ") + bad;
    return {};
}

// E4.4: the campaign section. As for the others, a value with no class is refused.
std::string read_campaign(const json& j, CampaignRules& c) {
    const json& classes = j.at("classification");
    for (const auto& [name, value] : classes.items()) {
        const std::string k = value.get<std::string>();
        if (k != "derived_from_data" && k != "literature" && k != "gameplay" && k != "provisional") return "classification of " + name + ": unknown class " + k;
    }
    for (const auto& [name, value] : j.items()) {
        if (name.rfind('$', 0) == 0 || name == "enabled" || name == "classification") continue;
        if (!classes.contains(name)) return "no classification for campaign." + name;
    }
    const auto m = [&](const char* name) { return milli(j.at(name).get<double>()); };
    const auto i = [&](const char* name) { return static_cast<int>(milli(j.at(name).get<double>())); };
    const auto micro = [&](const char* name) { return static_cast<std::int64_t>(std::llround(j.at(name).get<double>() * 1000000.0)); };
    c.enabled = j.at("enabled").get<bool>();
    c.fuel_per_1000 = m("fuel_t_per_1000");
    c.cloth_per_1000 = m("cloth_per_1000");
    c.fodder_per_1000.clear();
    for (const auto& [unit, value] : j.at("fodder_t_per_1000").items()) c.fodder_per_1000[unit] = milli(value.get<double>());
    c.pasture_from_c = static_cast<int>(std::lround(j.at("pasture_from_c").get<double>() * 10));
    c.pasture_full_c = static_cast<int>(std::lround(j.at("pasture_full_c").get<double>() * 10));
    c.water_per_1000 = m("water_per_1000");
    c.ration_per_1000 = m("ration_t_per_1000");
    c.transport_share = i("transport_share");
    c.lodging_per_1000 = m("lodging_per_1000");
    c.men_per_development = j.at("men_per_development").get<int>();
    c.overcrowding_cost = i("overcrowding_cost");
    c.quarters_fuel = i("quarters_fuel");
    c.quarters_fodder = i("quarters_fodder");
    c.quarters_transport = i("quarters_transport");
    c.quarters_recovery = i("quarters_recovery");
    c.quarters_shelter_cold = i("quarters_shelter_cold");
    c.quarters_shelter_heat = i("quarters_shelter_heat");
    c.prepare_cold_cloth = m("prepare_cold_cloth");
    c.prepare_cold_wood = m("prepare_cold_wood");
    c.prepare_heat_money = m("prepare_heat_money");
    c.prepare_provisions_months = m("prepare_provisions_months");
    c.prepare_cold_offset = i("prepare_cold_offset");
    c.prepare_heat_offset = i("prepare_heat_offset");
    c.prepare_fade_monthly = i("prepare_fade_monthly");
    c.max_offset = i("max_offset");
    c.unprovided_vulnerability = i("unprovided_vulnerability");
    c.price_grain = micro("price_grain");
    c.price_wood = micro("price_wood");
    c.price_cloth = micro("price_cloth");
    c.ai_man_value = m("ai_man_value");
    c.ai_value_per_development = m("ai_value_per_development");
    c.ai_defence_factor = i("ai_defence_factor");
    c.ai_wealth_bonus = i("ai_wealth_bonus");
    c.ai_plan_months = j.at("ai_plan_months").get<int>();
    c.prepare_cold_wood_share = i("prepare_cold_wood_share");
    c.ai_plan_lead_months = j.at("ai_plan_lead_months").get<int>();
    c.ai_prepare_budget_share = i("ai_prepare_budget_share");
    c.ai_prepare_reserve_months = i("ai_prepare_reserve_months");
    c.ai_prepare_cooldown_days = j.at("ai_prepare_cooldown_days").get<int>();
    c.ai_prepare_again_below = i("ai_prepare_again_below");
    c.ai_late_stock_factor = i("ai_late_stock_factor");
    c.ai_provision_below_months = i("ai_provision_below_months");
    c.ai_site_search_days = j.at("ai_site_search_days").get<int>();
    c.ai_stay_days = j.at("ai_stay_days").get<int>();
    c.ai_horizon_days = j.at("ai_horizon_days").get<int>();
    c.ai_reserve_months = i("ai_reserve_months");
    c.ai_slow_share = i("ai_slow_share");
    if (const char* bad = check_campaign(c)) return std::string("campaign: ") + bad;
    return {};
}

std::optional<MilitaryRules> load_military_rules(const std::filesystem::path& path, geo::IssueLog& log, const EconomyRules* economy) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        log.error("military.missing", path.generic_string() + ": not found");
        return std::nullopt;
    }
    const json j = json::parse(in, nullptr, false);
    if (j.is_discarded() || !j.is_object()) {
        log.error("military.json", path.generic_string() + ": not a JSON object");
        return std::nullopt;
    }
    MilitaryRules r;
    try {
        r.km_per_day = j.at("movement").at("km_per_day").get<double>();
        if (const std::string bad = read_movement_environment(j.at("movement"), r.movement_environment); !bad.empty()) {
            log.error("military.movement_environment", path.generic_string() + ": " + bad);
            return std::nullopt;
        }
        if (j.contains("fatigue"))
            if (const std::string bad = read_fatigue(j.at("fatigue"), r.fatigue); !bad.empty()) {
                log.error("military.fatigue", path.generic_string() + ": " + bad);
                return std::nullopt;
            }
        if (j.contains("war"))
            if (const std::string bad = read_war_rules(j.at("war").dump(), r.war); !bad.empty()) {
                log.error("military.war", path.generic_string() + ": " + bad);
                return std::nullopt;
            }
        if (j.contains("campaign"))
            if (const std::string bad = read_campaign(j.at("campaign"), r.campaign); !bad.empty()) {
                log.error("military.campaign", path.generic_string() + ": " + bad);
                return std::nullopt;
            }
        if (j.contains("climate_exposure"))
            if (const std::string bad = read_climate_exposure(j.at("climate_exposure"), r.exposure); !bad.empty()) {
                log.error("military.climate_exposure", path.generic_string() + ": " + bad);
                return std::nullopt;
            }
        r.enter_unowned = j.at("access").at("unowned").get<bool>();
        r.access_relations = j.at("access").at("relations").get<std::vector<std::string>>();
        for (const json& u : j.at("units")) {
            UnitType t;
            t.id = u.at("id").get<std::string>();
            t.name = u.at("name").get<std::string>();
            t.men = u.at("men").get<int>();
            t.training_days = u.at("training_days").get<int>();
            t.attack = milli(u.at("attack").get<double>());
            t.defense = milli(u.at("defense").get<double>());
            t.morale = milli(u.at("morale").get<double>());
            t.km_per_day = u.at("km_per_day").get<double>();
            t.available = u.at("available").get<bool>();
            t.unavailable_reason = u.value("unavailable_reason", "");
            r.units.push_back(std::move(t));
        }
        r.morale_recovery = milli(j.at("morale").at("monthly_recovery").get<double>());
        const json& c = j.at("combat");
        r.combat.casualty_rate = milli(c.at("casualty_rate").get<double>());
        r.combat.morale_shock = milli(c.at("morale_shock").get<double>());
        r.combat.daily_fatigue = milli(c.at("daily_fatigue").get<double>());
        r.combat.roll_min = static_cast<int>(milli(c.at("roll_min").get<double>()));
        r.combat.roll_max = static_cast<int>(milli(c.at("roll_max").get<double>()));
        r.combat.commander_bonus = milli(c.at("commander_bonus").get<double>());
        r.combat.defender_bonus = milli(c.at("defender_bonus").get<double>());
        r.combat.max_days = c.at("max_days").get<int>();
        r.combat.annihilation_share = milli(c.at("annihilation_share").get<double>());
        r.occupation_days = j.at("occupation").at("days").get<int>();
        r.capitals_need_siege = j.at("occupation").at("capitals_need_siege").get<bool>();
        r.commander_skill_min = j.at("commanders").at("skill_min").get<int>();
        r.commander_skill_max = j.at("commanders").at("skill_max").get<int>();
        // P1.1, with the defaults of MilitaryRules when a rule file does not give them.
        const json start = j.value("starting_armies", json::object()), siege = j.value("sieges", json::object()), supply = j.value("supply", json::object());
        r.starting.share_of_limit = milli(start.value("share_of_regiment_limit", 0.25));
        r.starting.max_share_of_balance = milli(start.value("max_share_of_balance", 0.5));
        r.starting.cavalry_share = milli(start.value("cavalry_share", 0.25));
        r.sieges.garrison_men_per_development = siege.value("garrison_men_per_development", 300);
        r.sieges.days_at_parity = siege.value("days_at_parity", 120);
        r.sieges.max_strength_ratio = milli(siege.value("max_strength_ratio", 2.0));
        const json phases = siege.value("phases", json::object());  // how the stretches of a siege are named
        r.sieges.phases.encirclement_days = phases.value("encirclement_days", 10);
        r.sieges.phases.preparation = milli(phases.value("preparation", 0.15));
        r.sieges.phases.attrition = milli(phases.value("attrition", 0.5));
        r.sieges.phases.pressure = milli(phases.value("pressure", 0.85));
        // P1.3.2, with the defaults of MilitaryRules when a rule file does not give them.
        if (siege.contains("fortification")) {
            const json& f = siege.at("fortification");
            auto& x = r.sieges.fortification;
            x.enabled = f.value("enabled", x.enabled);
            if (f.contains("realm_development")) x.realm_development = f.at("realm_development").get<std::vector<int>>();
            if (f.contains("days_at_parity")) x.days_at_parity = f.at("days_at_parity").get<std::vector<int>>();
            if (f.contains("extra_garrison")) x.extra_garrison = f.at("extra_garrison").get<std::vector<int>>();
            x.blockade_share = milli(f.value("blockade_share", 0.5));
            x.attrition_monthly = milli(f.value("attrition_monthly", 0.02));
            x.provisions_months = f.value("provisions_months", 6);
            x.famine_monthly = milli(f.value("famine_monthly", 0.08));
            x.surrender_share = milli(f.value("surrender_share", 0.25));
        }
        r.supply.without_markets_permille = static_cast<int>(milli(supply.value("without_markets", 0.5)));
        r.supply.attrition_monthly = milli(supply.value("attrition_monthly_at_no_supply", 0.05));
        if (supply.contains("goods")) r.supply.goods = supply.at("goods").get<std::vector<std::string>>();
        // P1.2.7, with the defaults of MilitaryRules when a rule file does not give them.
        const json regional = supply.value("regional", json::object());
        r.supply.regional.enabled = regional.value("enabled", true);
        r.supply.regional.reach_days = regional.value("reach_days", 7);
        r.supply.regional.source_share = milli(regional.value("source_share", 0.5));
        r.supply.regional.civil_reserve_months = milli(regional.value("civil_reserve_months", 1.0));
        // P1.2.5, with the defaults of MilitaryRules when a rule file does not give them.
        const json capitals = j.value("ai_capital_attacks", json::object());
        r.ai_capitals.siege_margin = milli(capitals.value("siege_margin", 1.2));
        r.ai_capitals.battle_margin = milli(capitals.value("battle_margin", 1.3));
        r.ai_capitals.gather_days = capitals.value("gather_days", 45);
        r.ai_capitals.intervene_days = capitals.value("intervene_days", 30);
        // P1.2.9, with the defaults of MilitaryRules when a rule file does not give them.
        const json field = j.value("ai_field_battles", json::object());
        r.ai_field.favourable = milli(field.value("favourable", 1.3));
        r.ai_field.balanced = milli(field.value("balanced", 0.9));
        r.ai_field.hopeless = milli(field.value("hopeless", 0.5));
        r.ai_field.gather_days = field.value("gather_days", 45);
        r.ai_field.intervene_days = field.value("intervene_days", 30);
        // P1.3.3, with the defaults of MilitaryRules when a rule file does not give them.
        const json sieges_ai = j.value("ai_sieges", json::object());
        r.ai_sieges.enabled = sieges_ai.value("enabled", true);
        r.ai_sieges.planning_supply = milli(sieges_ai.value("planning_supply", 0.5));
        r.ai_sieges.war_horizon_months = sieges_ai.value("war_horizon_months", 48);
        r.ai_sieges.min_horizon_days = sieges_ai.value("min_horizon_days", 120);
        r.ai_sieges.blockade_margin = milli(sieges_ai.value("blockade_margin", 1.2));
        r.ai_sieges.capital_preference_days = sieges_ai.value("capital_preference_days", 0);
        r.ai_sieges.relief_days = sieges_ai.value("relief_days", 60);
        r.ai_sieges.capital_value_weight = milli(sieges_ai.value("capital_value_weight", 0.0));
    } catch (const std::exception& ex) {
        log.error("military.field", path.generic_string() + ": " + ex.what());
        return std::nullopt;
    }
    if (r.km_per_day <= 0 || r.units.empty()) {
        log.error("military.values", path.generic_string() + ": a positive speed and at least one unit type are needed");
        return std::nullopt;
    }
    if (r.starting.share_of_limit < 0 || r.starting.share_of_limit > 1000 || r.starting.max_share_of_balance < 0 || r.starting.cavalry_share < 0 ||
        r.starting.cavalry_share > 1000 || r.sieges.garrison_men_per_development <= 0 || r.sieges.days_at_parity <= 0 || r.sieges.max_strength_ratio < 1000 ||
        r.supply.without_markets_permille < 0 || r.supply.without_markets_permille > 1000 || r.supply.attrition_monthly < 0 || r.supply.attrition_monthly > 1000) {
        log.error("military.p11", path.generic_string() + ": starting_armies, sieges or supply out of range");
        return std::nullopt;
    }
    if (r.supply.regional.reach_days < 0 || r.supply.regional.source_share < 0 || r.supply.regional.source_share > 1000 ||
        r.supply.regional.civil_reserve_months < 0) {
        log.error("military.p127", path.generic_string() + ": supply.regional out of range (reach_days and civil_reserve_months not negative, source_share 0-1)");
        return std::nullopt;
    }
    if (r.ai_field.hopeless < 0 || r.ai_field.balanced < r.ai_field.hopeless || r.ai_field.favourable < r.ai_field.balanced || r.ai_field.gather_days < 0 ||
        r.ai_field.intervene_days < 0) {
        log.error("military.p129", path.generic_string() + ": ai_field_battles out of range (0 <= hopeless <= balanced <= favourable, days not negative)");
        return std::nullopt;
    }
    if (const auto& x = r.sieges.fortification;
        !std::is_sorted(x.realm_development.begin(), x.realm_development.end()) || x.days_at_parity.size() != x.realm_development.size() + 1 ||
        x.extra_garrison.size() != x.realm_development.size() + 1 ||
        std::any_of(x.days_at_parity.begin(), x.days_at_parity.end(), [](int d) { return d <= 0; }) ||
        std::any_of(x.extra_garrison.begin(), x.extra_garrison.end(), [](int m) { return m < 0; }) || x.blockade_share < 0 || x.attrition_monthly < 0 ||
        x.attrition_monthly > 1000 || x.famine_monthly < 0 || x.famine_monthly > 1000 || x.provisions_months < 0 || x.surrender_share < 0 || x.surrender_share >= 1000) {
        log.error("military.p132", path.generic_string() +
                                       ": sieges.fortification out of range (thresholds ascending; one days_at_parity and one extra_garrison per level, i.e. thresholds + 1; "
                                       "days positive, men and shares not negative, monthly shares at most 1, surrender_share below 1)");
        return std::nullopt;
    }
    if (const auto& ph = r.sieges.phases;
        ph.encirclement_days < 0 || ph.preparation < 0 || ph.attrition < ph.preparation || ph.pressure < ph.attrition || ph.pressure > 1000) {
        log.error("military.siege_phases", path.generic_string() + ": sieges.phases out of range (days not negative, 0 <= preparation <= attrition <= pressure <= 1)");
        return std::nullopt;
    }
    if (const auto& q = r.ai_sieges; q.planning_supply < 0 || q.planning_supply > 1000 || q.war_horizon_months < 0 || q.min_horizon_days < 0 ||
                                       q.blockade_margin < 1000 || q.capital_preference_days < 0 || q.relief_days < 0 || q.capital_value_weight < 0) {
        log.error("military.p133", path.generic_string() + ": ai_sieges out of range (planning_supply 0-1, blockade_margin at least 1, the rest not negative)");
        return std::nullopt;
    }
    if (r.ai_capitals.siege_margin < 1000 || r.ai_capitals.battle_margin < 0 || r.ai_capitals.gather_days < 0 || r.ai_capitals.intervene_days < 0) {
        log.error("military.p125", path.generic_string() + ": ai_capital_attacks out of range (siege_margin at least 1, the rest not negative)");
        return std::nullopt;
    }
    for (const UnitType& u : r.units) {
        if (u.men <= 0 || u.morale <= 0 || u.km_per_day <= 0 || u.training_days < 0) {
            log.error("military.unit", path.generic_string() + ": unit " + u.id + " has non-positive values");
            return std::nullopt;
        }
        if (economy && !economy->unit(u.id)) {
            log.error("military.unit_cost", "economy.json has no cost for the unit type " + u.id);
            return std::nullopt;
        }
    }
    return r;
}

// --- war ---------------------------------------------------------------------------------------

bool at_war(const GameState& s, const std::string& a, const std::string& b) {
    if (a.empty() || b.empty() || a == b) return false;
    if (rebel_war(s, a, b)) return true;  // ED-3.2: a movement in arms and the state it rose in
    for (const world::Relation& rel : s.campaign.relations)
        if (rel.type == "war" && ((rel.a == a && rel.b == b) || (rel.a == b && rel.b == a))) return true;
    return false;
}

std::vector<std::string> enemies_of(const GameState& s, const std::string& tag) {
    std::set<std::string> out;
    for (const world::Relation& rel : s.campaign.relations) {
        if (rel.type != "war") continue;
        if (rel.a == tag && rel.b != tag) out.insert(rel.b);
        if (rel.b == tag && rel.a != tag) out.insert(rel.a);
    }
    return {out.begin(), out.end()};
}

bool occupiable(const GameState& s, const MilitaryRules&, const std::string& province) {
    const world::ProvinceState* p = s.campaign.state(province);
    return p && !p->owner.empty();  // P1.1: a capital too, by a siege
}

bool fortified(const GameState& s, const MilitaryRules& r, const std::string& province) { return r.capitals_need_siege && is_capital(s, province); }

int realm_development(const GameState& s, const std::string& tag) {
    int total = 0;
    for (const auto& [id, p] : s.campaign.provinces)
        if (p.owner == tag)
            if (const auto pe = s.provinces.find(id); pe != s.provinces.end()) total += pe->second.development;
    return total;
}

int fortification_level(const GameState& s, const MilitaryRules& r, const std::string& province) {
    if (!r.sieges.fortification.enabled || !fortified(s, r, province)) return 0;
    const world::ProvinceState* p = s.campaign.state(province);
    if (!p || p->owner.empty()) return 0;
    const int realm = realm_development(s, p->owner);
    int level = 1;
    for (const int threshold : r.sieges.fortification.realm_development) level += realm >= threshold ? 1 : 0;
    return level;
}

int siege_days_at_parity(const MilitaryRules& r, int level) {
    const auto& days = r.sieges.fortification.days_at_parity;
    if (level <= 0 || days.empty()) return r.sieges.days_at_parity;
    return days[static_cast<std::size_t>(std::min<int>(level, static_cast<int>(days.size())) - 1)];
}

int full_garrison_of(const GameState& s, const MilitaryRules& r, const std::string& province) {
    const auto pe = s.provinces.find(province);
    const int development = pe == s.provinces.end() ? 0 : pe->second.development;
    int men = development * r.sieges.garrison_men_per_development;
    const auto& extra = r.sieges.fortification.extra_garrison;
    if (const int level = fortification_level(s, r, province); level > 0 && !extra.empty())
        men += extra[static_cast<std::size_t>(std::min<int>(level, static_cast<int>(extra.size())) - 1)];
    return std::max(1, men);
}

int garrison_of(const GameState& s, const MilitaryRules& r, const std::string& province) {
    const int full = full_garrison_of(s, r, province);
    const auto o = s.occupations.find(province);
    if (o == s.occupations.end() || !o->second.fortified) return full;
    return std::max(1, full - o->second.garrison_losses);  // P1.3.2: what the siege going on has worn down
}

int siege_daily_progress(const MilitaryRules& r, int men, int garrison, int supply_permille) {
    if (men < garrison || garrison <= 0) return 0;
    const std::int64_t ratio = std::min<std::int64_t>(r.sieges.max_strength_ratio, static_cast<std::int64_t>(men) * 1000 / garrison);  // thousandths
    const std::int64_t supply = 500 + std::clamp(supply_permille, 0, 1000) / 2;                                                       // thousandths
    return static_cast<int>(std::max<std::int64_t>(1, ratio * supply / 1000 / r.sieges.days_at_parity));  // thousandths of the siege
}

const char* siege_phase_name(SiegePhase phase) {
    switch (phase) {
        case SiegePhase::Encirclement: return "accerchiamento";
        case SiegePhase::Preparation: return "preparazione";
        case SiegePhase::Attrition: return "logoramento della guarnigione";
        case SiegePhase::Pressure: return "pressione sulle mura";
        case SiegePhase::Breach: return "breccia";
        case SiegePhase::Stalled: return "fermo: assedianti meno della guarnigione";
        case SiegePhase::Suspended: return "sospeso: combattimento o nemici presenti";
    }
    return "";
}

std::optional<SiegeView> siege_view(const GameState& s, const MilitaryRules& r, const std::string& province) {
    const auto it = s.occupations.find(province);
    if (it == s.occupations.end() || !it->second.fortified) return std::nullopt;
    const Occupation& o = it->second;
    SiegeView v;
    v.province = province;
    v.besieger = o.tag;
    if (const world::ProvinceState* p = s.campaign.state(province)) v.holder = holder_of(*p);
    v.days = o.days;
    v.progress = o.progress;
    v.garrison = garrison_of(s, r, province);
    v.garrison_full = full_garrison_of(s, r, province);
    v.garrison_losses = o.garrison_losses;
    v.blockade_days = o.blockade_days;
    v.pace = o.pace;
    v.famine = o.famine;
    v.wear = o.wear;
    v.level = fortification_level(s, r, province);
    v.days_at_parity = siege_days_at_parity(r, v.level);
    const Besiegers b = besiegers_of(s, o.tag, province);
    v.besiegers = b.men;
    v.armies = b.armies;
    v.supply_permille = b.supply;
    // As the daily occupation sees it: no progress while its armies fight there or face an enemy.
    bool opposed = false, fighting = false;
    for (const auto& [id, a] : s.armies) {
        if (a.province != province || a.retreating) continue;
        if (a.owner == o.tag && a.battle != 0) fighting = true;
        if (a.owner != o.tag && at_war(s, o.tag, a.owner)) opposed = true;
    }
    if (v.level > 0) {
        v.blockade = !fighting && !opposed && static_cast<std::int64_t>(v.besiegers) * 1000 >= static_cast<std::int64_t>(v.garrison) * r.sieges.fortification.blockade_share;
        v.daily_millionths = fighting || opposed ? 0 : siege_daily_millionths(r, v.besiegers, v.garrison, v.supply_permille, v.days_at_parity) * o.pace / 1000;
        v.daily = static_cast<int>(v.daily_millionths / 1000);
        if (v.daily_millionths > 0)
            v.days_left = static_cast<int>((1'000'000 - static_cast<std::int64_t>(v.progress) * 1000 - o.progress_rest + v.daily_millionths - 1) / v.daily_millionths);
    } else {
        v.daily = fighting || opposed ? 0 : siege_daily_progress(r, v.besiegers, v.garrison, v.supply_permille) * o.pace / 1000;
        v.daily_millionths = static_cast<std::int64_t>(v.daily) * 1000;
        if (v.daily > 0) v.days_left = (1000 - v.progress + v.daily - 1) / v.daily;
    }
    const auto& ph = r.sieges.phases;
    if (fighting || opposed) v.phase = SiegePhase::Suspended;
    else if (v.daily_millionths == 0) v.phase = SiegePhase::Stalled;
    else if (v.days <= ph.encirclement_days && v.progress < ph.preparation) v.phase = SiegePhase::Encirclement;
    else if (v.progress < ph.preparation) v.phase = SiegePhase::Preparation;
    else if (v.progress < ph.attrition) v.phase = SiegePhase::Attrition;
    else if (v.progress < ph.pressure) v.phase = SiegePhase::Pressure;
    else v.phase = SiegePhase::Breach;
    return v;
}

std::int64_t siege_daily_millionths(const MilitaryRules& r, int men, int garrison, int supply_permille, int days_at_parity) {
    if (men < garrison || garrison <= 0 || days_at_parity <= 0) return 0;
    const std::int64_t ratio = std::min<std::int64_t>(r.sieges.max_strength_ratio, static_cast<std::int64_t>(men) * 1000 / garrison);  // thousandths
    const std::int64_t supply = 500 + std::clamp(supply_permille, 0, 1000) / 2;                                                       // thousandths
    return std::max<std::int64_t>(1, ratio * supply / days_at_parity);  // millionths of the siege
}

SiegeForecast forecast_siege(const GameState& s, const MilitaryRules& r, const std::string& province, const std::string& tag, std::int64_t men,
                             int supply_permille, int max_days) {
    SiegeForecast f;
    if (!fortified(s, r, province) || men <= 0) return f;
    const int level = fortification_level(s, r, province);
    const auto& x = r.sieges.fortification;
    const int full = full_garrison_of(s, r, province);
    int losses = 0, blockade = 0;
    std::int64_t done = 0;  // millionths (thousandths with the fortification off)
    if (const auto o = s.occupations.find(province); o != s.occupations.end() && o->second.fortified && o->second.tag == tag) {
        losses = o->second.garrison_losses;
        blockade = o->second.blockade_days;
        done = level > 0 ? static_cast<std::int64_t>(o->second.progress) * 1000 + o->second.progress_rest : o->second.progress;
    }
    const int supply = std::clamp(supply_permille, 0, 1000);
    for (int day = 1; day <= max_days; ++day) {
        const int garrison = std::max(1, full - losses);
        if (level > 0) {
            if (men * 1000 >= static_cast<std::int64_t>(garrison) * x.blockade_share) {
                ++blockade;
                if (blockade % 30 == 0) {
                    const std::int64_t rate = blockade / 30 > x.provisions_months ? x.famine_monthly : x.attrition_monthly;
                    losses += std::min(garrison - 1, static_cast<int>(std::max<std::int64_t>(1, garrison * rate / 1000)));
                }
            }
            const int left = std::max(1, full - losses);
            done += siege_daily_millionths(r, static_cast<int>(std::min<std::int64_t>(men, std::numeric_limits<int>::max())), left, supply,
                                           siege_days_at_parity(r, level));
            const bool surrendered = static_cast<std::int64_t>(left) * 1000 <= static_cast<std::int64_t>(full) * x.surrender_share;
            if (done >= 1'000'000 || surrendered) {
                f.days = day;
                f.surrender = surrendered && done < 1'000'000;
                f.men_left = men;
                f.garrison_left = left;
                return f;
            }
        } else {
            done += siege_daily_progress(r, static_cast<int>(std::min<std::int64_t>(men, std::numeric_limits<int>::max())), garrison, supply);
            if (done >= 1000) {
                f.days = day;
                f.men_left = men;
                f.garrison_left = garrison;
                return f;
            }
        }
        // The besiegers' month: what they lack of their supply costs them men (supply.attrition_monthly).
        if (day % 30 == 0 && supply < 1000) men -= men * (r.supply.attrition_monthly * (1000 - supply) / 1000) / 1000;
    }
    f.men_left = men;
    f.garrison_left = std::max(1, full - losses);
    return f;
}

SiegeOutlook siege_outlook(const GameState& s, const MilitaryRules& r, const MovementGraph& g, const std::string& province, const std::string& tag, std::int64_t men, int fatigue, std::int64_t provisions, int start_in_days, int max_days) {
    SiegeOutlook f;
    f.men_left = static_cast<int>(std::min<std::int64_t>(men, std::numeric_limits<int>::max()));
    if (!fortified(s, r, province) || men <= 0) return f;
    const int level = fortification_level(s, r, province);
    const auto& x = r.sieges.fortification;
    const WarRules& q = r.war;
    const int full = full_garrison_of(s, r, province);
    int losses = 0, blockade = 0;
    std::int64_t done = 0;
    if (const auto o = s.occupations.find(province); o != s.occupations.end() && o->second.fortified && o->second.tag == tag) {
        losses = o->second.garrison_losses;
        blockade = o->second.blockade_days;
        done = level > 0 ? static_cast<std::int64_t>(o->second.progress) * 1000 + o->second.progress_rest : static_cast<std::int64_t>(o->second.progress) * 1000;
    }
    // What the place has to eat, shared by the two sides; what it grows, month by month.
    std::int64_t grain = 0, grown = 0;
    bool goods_known = false;
    if (const auto pg = s.province_goods.find(province); pg != s.province_goods.end())
        if (const auto good = pg->second.goods.find("grain"); good != pg->second.goods.end()) {
            grain = good->second.stock;
            grown = good->second.produced;
            goods_known = true;
        }
    std::int64_t carried = provisions;
    const LegTimeModel* model = g.time_model();
    const int here = model ? g.index(province) : -1;
    ArmyExposure exposure;
    CampaignOffsets offsets;
    std::int64_t paces = 0;
    int supply = 1000, looked = 0;
    for (int day = 1; day <= max_days; ++day) {
        const int when = s.today + start_in_days + day;
        const int garrison = std::max(1, full - losses);
        int pace = 1000;
        if (here >= 0) {
            const ThermalDay t = model->forecast_day(here, when);
            pace = siege_pace_permille(q, model->harshness_permille(here, when), cold_severity(r.exposure, t.low), heat_severity(r.exposure, t.high), fatigue);
            if (from_serial(when).day == 1) exposure.month_ppm = 0;
            const ExposureLoss l = exposure_day(r.exposure, exposure, t, false, fatigue, supply, static_cast<int>(std::min<std::int64_t>(men, std::numeric_limits<int>::max())), true, offsets.cold, offsets.heat, offsets.vulnerability);
            men -= l.cold_men + l.heat_men;
            f.lost_climate += l.cold_men + l.heat_men;
        }
        paces += pace;
        ++looked;
        const bool closed = men * 1000 >= static_cast<std::int64_t>(garrison) * x.blockade_share;
        if (day % 30 == 0) {
            // The month's grain: the land's, then the stock, for both; what the besiegers carry is theirs alone.
            if (goods_known) {
                grain += grown;
                const std::int64_t theirs = q.garrison_ration_per_1000 * garrison / 1000, ours = q.garrison_ration_per_1000 * men / 1000;
                const std::int64_t eaten_by_them = std::min(grain, theirs);
                grain -= eaten_by_them;
                if (eaten_by_them < theirs && f.famine_day < 0) f.famine_day = day;
                const std::int64_t from_land = std::min(grain, ours);
                grain -= from_land;
                std::int64_t missing = ours - from_land;
                const std::int64_t from_wagons = std::min(carried, missing);
                carried -= from_wagons;
                missing -= from_wagons;
                supply = ours > 0 ? static_cast<int>((ours - missing) * 1000 / ours) : 1000;
                if (missing > 0 && f.hunger_day < 0) f.hunger_day = day;
                if (supply < 1000) {
                    const std::int64_t gone = men * (r.supply.attrition_monthly * (1000 - supply) / 1000) / 1000;
                    men -= gone;
                    f.lost_hunger += gone;
                }
            }
            if (closed) {
                blockade += 30;
                const bool starving = (f.famine_day >= 0 && f.famine_day <= day) || blockade / 30 > x.provisions_months;
                const std::int64_t rate = starving ? x.famine_monthly : x.attrition_monthly;
                losses += std::min(garrison - 1, static_cast<int>(std::max<std::int64_t>(1, garrison * rate / 1000)));
            }
        }
        const int left = std::max(1, full - losses);
        if (men * 1000 < static_cast<std::int64_t>(left) * x.blockade_share) {
            f.collapse_day = day;
            break;
        }
        if (level > 0) {
            done += siege_daily_millionths(r, static_cast<int>(std::min<std::int64_t>(men, std::numeric_limits<int>::max())), left, supply, siege_days_at_parity(r, level)) * pace / 1000;
            const bool surrendered = static_cast<std::int64_t>(left) * 1000 <= static_cast<std::int64_t>(full) * x.surrender_share;
            if (done >= 1'000'000 || surrendered) {
                f.days = day;
                break;
            }
        } else {
            done += static_cast<std::int64_t>(siege_daily_progress(r, static_cast<int>(std::min<std::int64_t>(men, std::numeric_limits<int>::max())), left, supply)) * 1000 * pace / 1000;
            if (done >= 1'000'000) {
                f.days = day;
                break;
            }
        }
    }
    f.pace = looked > 0 ? static_cast<int>(paces / looked) : 1000;
    f.men_left = static_cast<int>(std::clamp<std::int64_t>(men, 0, std::numeric_limits<int>::max()));
    return f;
}

std::string home_province(const GameState& s, const std::string& tag) {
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

int raise_starting_armies(GameState& s, const EconomyRules& economy, const MilitaryRules& r) {
    if (s.starting_armies_raised) return 0;
    s.starting_armies_raised = true;
    const UnitType* infantry = r.unit("infantry");
    const UnitType* cavalry = r.unit("cavalry");
    const EconomyRules::UnitCosts* inf_cost = economy.unit("infantry");
    const EconomyRules::UnitCosts* cav_cost = economy.unit("cavalry");
    if (!infantry || !infantry->available || !inf_cost || inf_cost->upkeep_monthly <= 0) return 0;
    const bool with_cavalry = cavalry && cavalry->available && cav_cost && cav_cost->upkeep_monthly > 0;
    const auto ledgers = forecast_all(s, economy);  // one pass: the balance of the first month
    int raised = 0;
    for (const auto& [tag, c] : s.countries) {
        const auto l = ledgers.find(tag);
        const std::string home = home_province(s, tag);
        if (l == ledgers.end() || home.empty()) continue;  // no land: no army without a place
        const int limit = regiment_limit(s, economy, tag);
        int wanted = static_cast<int>((static_cast<std::int64_t>(limit) * r.starting.share_of_limit + 500) / 1000);
        const Money budget = std::max<Money>(0, l->second.first.balance()) * r.starting.max_share_of_balance / 1000;  // d.c. a month
        int horse = with_cavalry ? static_cast<int>(static_cast<std::int64_t>(wanted) * r.starting.cavalry_share / 1000) : 0;
        // What the budget allows: cavalry is dearer, so it gives way first.
        while (wanted > 0 && static_cast<Money>(wanted - horse) * inf_cost->upkeep_monthly + (horse > 0 ? horse * cav_cost->upkeep_monthly : 0) > budget) {
            if (horse > 0) --horse;
            else --wanted;
        }
        if (wanted <= 0) continue;
        Army a = make_army(s, tag, home);
        for (int i = 0; i < wanted; ++i) {
            const UnitType& t = i < wanted - horse ? *infantry : *cavalry;
            Regiment reg;
            reg.id = s.next_regiment_id++;
            reg.type = t.id;
            reg.men = reg.max_men = t.men;
            reg.morale = reg.max_morale = t.morale;
            reg.km_per_day = t.km_per_day;
            a.regiments.push_back(reg);
        }
        refresh_speed(a);
        raised += wanted;
        const std::uint64_t id = a.id;
        s.armies.emplace(id, std::move(a));
    }
    return raised;
}

int supply_of(const GameState& s, const MilitaryRules& r, const Army& a) {
    const world::ProvinceState* p = s.campaign.state(a.province);
    if (p) {
        const std::string& holder = holder_of(*p);
        // E4.5: land it has only just taken gives what it has: no line of supply reaches there by the taking of it.
        const bool conquered = r.war.enabled && holder == a.owner && !p->owner.empty() && p->owner != a.owner && !access_relation(s, r, p->owner, a.owner);
        if (!conquered && !holder.empty() && (holder == a.owner || access_relation(s, r, holder, a.owner))) return 1000;  // supply lines
    }
    const auto pg = s.province_goods.find(a.province);
    if (pg == s.province_goods.end()) return r.supply.without_markets_permille;
    // P1.2.6: only the goods of the supply (grain), each in its own unit: never tonnes plus crates.
    Quantity wanted = 0, got = 0;
    for (const std::string& good : r.supply.goods)
        if (const auto f = pg->second.goods.find(good); f != pg->second.goods.end()) {
            wanted += f->second.troops;
            got += f->second.requisitioned;
        }
    if (wanted <= 0) return 1000;  // nothing asked of it this month (an army that arrived after the markets)
    return static_cast<int>(std::clamp<Quantity>(got * 1000 / wanted, 0, 1000));
}

ActionResult can_declare_war(const GameState& s, const MilitaryRules& r, const std::string& tag, const std::string& target, bool ignore_pacts) {
    if (tag.empty() || target.empty() || tag == target) return {false, "serve un altro Stato"};
    if (!s.campaign.nation(target)) return {false, "Stato sconosciuto"};
    if (provinces_held(s, tag) == 0 || provinces_held(s, target) == 0) return {false, "entrambi gli Stati devono avere province"};
    if (at_war(s, tag, target)) return {false, "già in guerra"};
    for (const Treaty& t : s.treaties)  // a non-aggression pact in force (docs/diplomacy.md)
        if (!ignore_pacts && t.type == "non_aggression" && (t.until == 0 || t.until > s.today) && ((t.a == tag && t.b == target) || (t.a == target && t.b == tag)))
            return {false, "patto di non aggressione in vigore fino al " + format_it(from_serial(t.until)) + ": prima va rotto"};
    for (const Truce& t : s.truces)  // after a peace (docs/diplomacy.md)
        if (t.until > s.today && ((t.a == tag && t.b == target) || (t.a == target && t.b == tag)))
            return {false, "tregua fino al " + format_it(from_serial(t.until))};
    if (access_relation(s, r, tag, target)) return {false, "c'è un legame (alleanza, vassallaggio o unione personale) tra i due Stati"};
    if (same_ruler(s, tag, target)) return {false, "i due Stati hanno lo stesso sovrano"};  // E4.5.1
    return {true, {}};
}

ActionResult declare_war(GameState& s, const MilitaryRules& r, const std::string& tag, const std::string& target, bool record) {
    if (auto check = can_declare_war(s, r, tag, target); !check.ok) return check;
    open_war_record(s, r, tag, target);  // E4.5: first, from the world as it stands before the war
    s.campaign.relations.push_back({"war", tag, target, format_iso(s.date()), "game", "", "dichiarata durante la partita"});
    s.changes.owners = true;
    log_as(s, tag, "war_declared", nation_name(s, tag) + " dichiara guerra a " + nation_name(s, target), record);
    return {true, {}};
}

ActionResult can_make_peace(const GameState& s, const std::string& tag, const std::string& other) {
    if (!at_war(s, tag, other)) return {false, "i due Stati non sono in guerra"};
    return {true, {}};
}

ActionResult make_peace(GameState& s, const std::string& tag, const std::string& other, bool record) {
    if (auto check = can_make_peace(s, tag, other); !check.ok) return check;
    auto& rel = s.campaign.relations;
    rel.erase(std::remove_if(rel.begin(), rel.end(),
                             [&](const world::Relation& x) { return x.type == "war" && ((x.a == tag && x.b == other) || (x.a == other && x.b == tag)); }),
              rel.end());
    // A white peace (docs/military.md, "Pace e occupazioni"). A province one of the two controls goes
    // back to its owner when the other is its owner, or when it was taken from the other and no war
    // of the controller with the owner justifies it (P1.2.1: a third state's province taken from the
    // enemy). Ownership never changes; controls of the scenario's data and of other wars stay.
    const auto pair = [&](const std::string& x, const std::string& y) { return (x == tag && y == other) || (x == other && y == tag); };
    TerritorialEvent header;  // ED-3.5: one event for the controls the peace gives back
    header.kind = "control_returned";
    header.category = "diplomatic";
    header.cause = "pace: il controllo torna ai proprietari";
    TerritoryScope territorial(s, header);
    for (auto& [id, p] : s.campaign.provinces) {
        if (p.controller.empty() || p.controller == p.owner) continue;
        const auto from = s.taken_from.find(id);
        const bool with_owner = pair(p.owner, p.controller);
        const bool from_enemy = from != s.taken_from.end() && pair(from->second, p.controller) && !at_war(s, p.controller, p.owner);
        if (!with_owner && !from_enemy) continue;
        record_province_change(s, id, {s.today, "controller", 0, 0, p.controller, {}});
        p.controller.clear();
        s.taken_from.erase(id);
    }
    for (auto it = s.battles.begin(); it != s.battles.end();) {
        const Battle& b = it->second;
        if ((b.attacker == tag && b.defender == other) || (b.attacker == other && b.defender == tag)) {
            for (const std::uint64_t a : b.attackers)
                if (s.armies.count(a)) s.armies.at(a).battle = 0;
            for (const std::uint64_t a : b.defenders)
                if (s.armies.count(a)) s.armies.at(a).battle = 0;
            it = s.battles.erase(it);
        } else {
            ++it;
        }
    }
    // Occupations, sieges and liberations going on that no war justifies any more end with the
    // peace, silently (P1.2.1: also a liberation of a province given back, which the next day would
    // have ended as a lifted siege); those of other wars go on.
    for (auto it = s.occupations.begin(); it != s.occupations.end();)
        it = occupation_sustained(s, it->first, it->second.tag) ? std::next(it) : s.occupations.erase(it);
    // P1.2.6: an army standing where the peace gives its state the province back is home now: full
    // supply at once (it was measured, at the close of the month, as abroad). Access relations do not
    // change at a peace: armies in allied lands had full supply already.
    for (auto& [id, a] : s.armies)
        if (a.supply_permille < 1000)
            if (const world::ProvinceState* p = s.campaign.state(a.province); p && holder_of(*p) == a.owner) a.supply_permille = 1000;
    s.changes.owners = true;
    log_as(s, tag, "peace", nation_name(s, tag) + " e " + nation_name(s, other) + " fanno pace bianca: le province occupate tornano ai proprietari", record);
    return {true, {}};
}

bool occupation_sustained(const GameState& s, const std::string& province, const std::string& tag) {
    const world::ProvinceState* p = s.campaign.state(province);
    if (!p || p->owner.empty()) return false;
    const std::string& holder = holder_of(*p);
    const bool occupation = holder != tag && at_war(s, tag, holder);
    const bool liberation = p->owner == tag && !p->controller.empty() && p->controller != tag && at_war(s, tag, p->controller);
    return occupation || liberation;
}

bool can_enter(const GameState& s, const MilitaryRules& r, const std::string& tag, const std::string& province) {
    const world::ProvinceState* p = s.campaign.state(province);
    if (!p) return r.enter_unowned;
    const std::string& holder = holder_of(*p);
    if (holder.empty()) return r.enter_unowned;
    return enterable_of(s, r, tag).count(holder) > 0;
}

MovementGraph::Passable passable_for(const GameState& s, const MilitaryRules& r, const MovementGraph& g, const std::string& tag) {
    return [&s, &r, &g, friends = enterable_of(s, r, tag)](int v) {
        const world::ProvinceState* p = s.campaign.state(g.id(v));
        if (!p) return r.enter_unowned;  // a land province outside the campaign has no holder
        const std::string& holder = holder_of(*p);
        return holder.empty() ? r.enter_unowned : friends.count(holder) > 0;
    };
}

// --- forces --------------------------------------------------------------------------------------

int regiments_of(const GameState& s, const std::string& tag) {
    int n = 0;
    for (const auto& [id, a] : s.armies) n += a.owner == tag ? static_cast<int>(a.regiments.size()) : 0;
    return n;
}

int regiments_in_training(const GameState& s, const std::string& tag) {
    int n = 0;
    for (const auto& [id, t] : s.recruitments) n += t.owner == tag ? 1 : 0;
    return n;
}

int regiment_limit(const GameState& s, const EconomyRules& r, const std::string& tag) {
    return std::max<int>(1, static_cast<int>(total_development(s, tag) * r.regiments_per_development_permille / 1000));
}

Money military_upkeep(const GameState& s, const EconomyRules& r, const std::string& tag) {
    Money m = 0;
    for (const auto& [id, a] : s.armies)
        if (a.owner == tag)
            for (const Regiment& reg : a.regiments)
                if (const auto* u = r.unit(reg.type)) m += u->upkeep_monthly;
    for (const auto& [id, c] : s.commanders) m += c.owner == tag ? r.commander_upkeep_monthly : 0;
    return m;
}

ActionResult can_recruit(const GameState& s, const EconomyRules& economy, const MilitaryRules& rules, const std::string& tag, const std::string& province,
                         const std::string& type) {
    const auto c = s.countries.find(tag);
    if (c == s.countries.end()) return {false, "Stato sconosciuto"};
    const UnitType* t = rules.unit(type);
    const EconomyRules::UnitCosts* cost = economy.unit(type);
    if (!t || !cost) return {false, "tipo di unità sconosciuto: " + type};
    if (!t->available) return {false, t->name + " non disponibile: " + t->unavailable_reason};
    const world::ProvinceState* p = s.campaign.state(province);
    if (!p || p->owner != tag) return {false, "si recluta solo in una provincia propria"};
    if (!p->controller.empty() && p->controller != tag) return {false, "la provincia è occupata"};
    for (const auto& [id, b] : s.battles)
        if (b.province == province) return {false, "si combatte nella provincia"};
    // A state in a civil war cannot raise men: its recruiters answer to two sides (docs/politics/README.md).
    if (const auto pol = s.polities.find(tag); pol != s.polities.end() && pol->second.revolution.active && pol->second.revolution.civil_war)
        return {false, "guerra civile in corso: nessun reclutamento"};
    const int limit = regiment_limit(s, economy, tag);
    if (regiments_of(s, tag) + regiments_in_training(s, tag) >= limit)
        return {false, "limite di " + std::to_string(limit) + (limit == 1 ? " reggimento" : " reggimenti") +
                           " (uno ogni 10 punti di sviluppo), compresi quelli in addestramento"};
    if (const Money price = to_national(s, tag, cost->recruit); c->second.treasury < price)
        return {false, "servono " + format_national(s, tag, price) + ", il tesoro ne ha " + format_national(s, tag, c->second.treasury)};
    return {true, {}};
}

ActionResult recruit(GameState& s, const EconomyRules& economy, const MilitaryRules& rules, const std::string& tag, const std::string& province,
                     const std::string& type, std::uint64_t* recruitment_id, bool record) {
    if (auto check = can_recruit(s, economy, rules, tag, province, type); !check.ok) return check;
    const UnitType* t = rules.unit(type);
    const Money cost = to_national(s, tag, economy.unit(type)->recruit);  // paid in the state's currency
    spend_on_people(s, s.countries[tag], "recruitment", cost);  // pay and equipment of the recruits
    Recruitment rec;
    rec.id = s.next_recruitment_id++;
    rec.owner = tag;
    rec.province = province;
    rec.type = type;
    rec.days_left = std::max(1, t->training_days);
    rec.paid = cost;
    if (recruitment_id) *recruitment_id = rec.id;
    log_as(s, tag, "recruit",
           "addestramento di " + t->name + " a " + province + ": " + format_national(s, tag, cost) + ", pronta tra " + std::to_string(rec.days_left) + " giorni",
           record);
    s.recruitments.emplace(rec.id, std::move(rec));
    return {true, {}};
}

ActionResult cancel_recruitment(GameState& s, const EconomyRules& economy, std::uint64_t id, bool record) {
    const auto it = s.recruitments.find(id);
    if (it == s.recruitments.end()) return {false, "addestramento inesistente"};
    Money refund = it->second.paid * economy.recruitment_refund_permille / 1000;
    CountryEconomy& owner = s.countries[it->second.owner];
    if (s.private_economy) {
        // The recruitment was paid to the state's people: they give back their share, as far as
        // they still have it (P0.3.2); no money comes from nowhere.
        refund = std::min(refund, std::max<Money>(0, owner.private_money));
        owner.private_money -= refund;
        trace_private(s, owner, "recruitment_refund", -refund);
    }
    owner.treasury += refund;
    trace_treasury(s, owner, "recruitment_refund", refund);
    log_as(s, it->second.owner, "recruit_cancelled",
           "addestramento a " + it->second.province + " annullato: restituiti " + format_national(s, it->second.owner, refund) + " su " +
               format_national(s, it->second.owner, it->second.paid),
           record);
    s.recruitments.erase(it);
    return {true, {}};
}

std::uint64_t place_army_for_tests(GameState& s, const MilitaryRules& rules, const std::string& tag, const std::string& province,
                                   const std::vector<std::string>& types) {
    Army a = make_army(s, tag, province);
    for (const std::string& type : types) {
        const UnitType* t = rules.unit(type);
        if (!t) continue;
        Regiment reg;
        reg.id = s.next_regiment_id++;
        reg.type = type;
        reg.men = reg.max_men = t->men;
        reg.morale = reg.max_morale = t->morale;
        reg.km_per_day = t->km_per_day;
        a.regiments.push_back(reg);
    }
    refresh_speed(a);
    const std::uint64_t id = a.id;
    s.armies.emplace(id, std::move(a));
    return id;
}

namespace {
ActionResult usable(const GameState& s, std::uint64_t id, const Army*& out) {
    const auto it = s.armies.find(id);
    if (it == s.armies.end()) return {false, "esercito inesistente"};
    if (it->second.battle != 0) return {false, "l'esercito sta combattendo"};
    if (it->second.retreating) return {false, "l'esercito è in ritirata"};
    out = &it->second;
    return {true, {}};
}
}  // namespace

namespace {
// E4.4.1: a body of men leaves an army, its regiments already moved. Provisions go by the men, and the rest of
// the division stays with the first: nothing is made or lost. A preparation is of each man, so both keep its level.
// What was asked for this month stays with the first, who will settle it: the bill is the same state's.
void part_takes_its_share(Army& from, Army& part) {
    const std::int64_t left = from.men(), going = part.men();
    const std::int64_t total = left + going;
    const std::int64_t share = total > 0 ? from.campaign.provisions * going / total : 0;
    part.campaign.provisions = share;
    from.campaign.provisions -= share;
    part.campaign.prepared_cold = from.campaign.prepared_cold;
    part.campaign.prepared_heat = from.campaign.prepared_heat;
    part.campaign.prepared_on = from.campaign.prepared_on;
    part.campaign.provided = from.campaign.provided;
    part.campaign.quarters = from.campaign.quarters;
    part.campaign.quarters_since = from.campaign.quarters_since;
}
}  // namespace

ActionResult split_army(GameState& s, std::uint64_t army, std::uint64_t* new_army, bool record) {
    const Army* a = nullptr;
    if (auto check = usable(s, army, a); !check.ok) return check;
    if (a->regiments.size() < 2) return {false, "serve almeno due reggimenti per dividere"};
    Army& from = s.armies.at(army);
    Army part = make_army(s, from.owner, from.province);
    part.arrived = from.arrived;
    const std::size_t half = from.regiments.size() / 2;
    part.regiments.assign(from.regiments.begin() + static_cast<std::ptrdiff_t>(from.regiments.size() - half), from.regiments.end());
    part.fatigue = from.fatigue;  // E4.2: both halves walked the same road
    part.exposure.cold = from.exposure.cold;  // E4.3: and stood in the same cold; what is owed stays with the first
    part.exposure.heat = from.exposure.heat;
    part.exposure.month_ppm = from.exposure.month_ppm;
    from.regiments.resize(from.regiments.size() - half);
    part_takes_its_share(from, part);
    from.order = ArmyOrder{};
    refresh_speed(from);
    refresh_speed(part);
    if (new_army) *new_army = part.id;
    log_as(s, from.owner, "army_split", army_name(from) + " diviso: nasce l'" + army_name(part), record);
    s.armies.emplace(part.id, std::move(part));
    return {true, {}};
}

ActionResult merge_armies(GameState& s, std::uint64_t into, std::uint64_t from, bool record) {
    const Army* a = nullptr;
    const Army* b = nullptr;
    if (auto check = usable(s, into, a); !check.ok) return check;
    if (auto check = usable(s, from, b); !check.ok) return check;
    if (into == from) return {false, "serve un altro esercito"};
    if (a->owner != b->owner) return {false, "gli eserciti appartengono a Stati diversi"};
    if (a->province != b->province) return {false, "gli eserciti devono trovarsi nella stessa provincia"};
    Army& keep = s.armies.at(into);
    Army& gone = s.armies.at(from);
    keep.fatigue.level = blended_fatigue(keep.fatigue.level, keep.men(), gone.fatigue.level, gone.men());  // E4.2
    keep.fatigue.march_days = std::max(keep.fatigue.march_days, gone.fatigue.march_days);
    keep.fatigue.rest_days = std::min(keep.fatigue.rest_days, gone.fatigue.rest_days);
    {  // E4.4: what is prepared thins out among more men; what was carried and asked for is added
        const std::int64_t mk = keep.men(), mg = gone.men(), total = std::max<std::int64_t>(1, mk + mg);
        keep.campaign.prepared_cold = static_cast<int>((keep.campaign.prepared_cold * mk + gone.campaign.prepared_cold * mg) / total);
        keep.campaign.prepared_heat = static_cast<int>((keep.campaign.prepared_heat * mk + gone.campaign.prepared_heat * mg) / total);
        keep.campaign.provisions += gone.campaign.provisions;
        gone.campaign.provisions = 0;
        keep.campaign.wood += gone.campaign.wood;
        keep.campaign.cloth += gone.campaign.cloth;
        keep.campaign.fodder += gone.campaign.fodder;
        keep.campaign.ration_moved += gone.campaign.ration_moved;
        keep.campaign.water += gone.campaign.water;
        keep.campaign.lodging += gone.campaign.lodging;
        // E4.4.1: under the same roof they stay under it; if only one was, the whole has yet to go in.
        keep.campaign.quarters = keep.campaign.quarters && gone.campaign.quarters;
        keep.campaign.quarters_since = std::min(keep.campaign.quarters_since, gone.campaign.quarters_since);
        keep.campaign.prepared_on = std::max(keep.campaign.prepared_on, gone.campaign.prepared_on);
        keep.campaign.provided = static_cast<int>((keep.campaign.provided * mk + gone.campaign.provided * mg) / total);
    }
    blend_exposure(keep.exposure, keep.men(), gone.exposure, gone.men());  // E4.3
    keep.regiments.insert(keep.regiments.end(), gone.regiments.begin(), gone.regiments.end());
    keep.order = ArmyOrder{};
    if (keep.commander == 0 && gone.commander != 0) {
        keep.commander = gone.commander;
        s.commanders.at(gone.commander).army = into;
        gone.commander = 0;
    }
    refresh_speed(keep);
    log_as(s, keep.owner, "army_merged", "l'esercito " + std::to_string(from) + " si unisce all'" + army_name(keep), record);
    remove_army(s, from);
    return {true, {}};
}

ActionResult detach_regiment(GameState& s, std::uint64_t army, std::uint64_t regiment, std::uint64_t* new_army, bool record) {
    const Army* a = nullptr;
    if (auto check = usable(s, army, a); !check.ok) return check;
    if (a->regiments.size() < 2) return {false, "l'esercito ha un solo reggimento"};
    Army& from = s.armies.at(army);
    const auto it = std::find_if(from.regiments.begin(), from.regiments.end(), [&](const Regiment& r) { return r.id == regiment; });
    if (it == from.regiments.end()) return {false, "il reggimento non è in questo esercito"};
    Army part = make_army(s, from.owner, from.province);
    part.arrived = from.arrived;
    part.fatigue = from.fatigue;  // E4.2
    part.exposure.cold = from.exposure.cold;  // E4.3
    part.exposure.heat = from.exposure.heat;
    part.exposure.month_ppm = from.exposure.month_ppm;
    part.regiments.push_back(*it);
    from.regiments.erase(it);
    part_takes_its_share(from, part);
    refresh_speed(from);
    refresh_speed(part);
    if (new_army) *new_army = part.id;
    log_as(s, from.owner, "army_split", "un reggimento lascia l'esercito " + std::to_string(army) + ": nasce l'" + army_name(part), record);
    s.armies.emplace(part.id, std::move(part));
    return {true, {}};
}

ActionResult disband(GameState& s, std::uint64_t army, bool record) {
    const Army* a = nullptr;
    if (auto check = usable(s, army, a); !check.ok) return check;
    if (s.campaign_diagnostics && record) {
        CampaignDiagnostics::Disband d;
        d.day = s.today;
        d.tag = a->owner;
        d.army = army;
        d.men = a->men();
        d.regiments = static_cast<int>(a->regiments.size());
        d.reason = "player_order";
        d.province = a->province;
        s.campaign_diagnostics->disbands.push_back(d);
    }
    log_as(s, a->owner, "disband", army_name(*a) + " sciolto a " + a->province, record);
    // E4.4.1: what it carried goes back into the stock where it stands: the opposite of an outflow.
    if (Army& gone = s.armies.at(army); gone.campaign.provisions > 0)
        if (const auto pg = s.province_goods.find(gone.province); pg != s.province_goods.end())
            if (const auto f = pg->second.goods.find("grain"); f != pg->second.goods.end()) {
                f->second.stock += gone.campaign.provisions;
                f->second.foraged -= gone.campaign.provisions;
                if (s.campaign_diagnostics) s.campaign_diagnostics->provisions_returned += gone.campaign.provisions;
                gone.campaign.provisions = 0;
            }
    remove_army(s, army);
    return {true, {}};
}

ActionResult can_hire_commander(const GameState& s, const EconomyRules& economy, const std::string& tag) {
    const auto c = s.countries.find(tag);
    if (c == s.countries.end() || provinces_held(s, tag) == 0) return {false, "lo Stato non ha province"};
    if (const Money price = to_national(s, tag, economy.commander_hire_cost); c->second.treasury < price)
        return {false, "servono " + format_national(s, tag, price) + ", il tesoro ne ha " + format_national(s, tag, c->second.treasury)};
    return {true, {}};
}

ActionResult hire_commander(GameState& s, const EconomyRules& economy, const MilitaryRules& rules, const std::string& tag, std::uint64_t* commander_id,
                            bool record) {
    if (auto check = can_hire_commander(s, economy, tag); !check.ok) return check;
    const Money price = to_national(s, tag, economy.commander_hire_cost);
    spend_on_people(s, s.countries[tag], "commander_hire", price);
    Commander c;
    c.id = s.next_commander_id++;
    c.owner = tag;
    // Generated by rule, never presented as a documented person.
    Rng rng = Rng::stream(s.seed, "commander", static_cast<std::int64_t>(c.id));
    c.skill = rng.range(rules.commander_skill_min, rules.commander_skill_max);
    c.name = "Capitano n. " + std::to_string(c.id) + " (" + nation_name(s, tag) + ", generato)";
    if (commander_id) *commander_id = c.id;
    log_as(s, tag, "commander_hired", c.name + " al servizio per " + format_national(s, tag, price) + ": abilità " + std::to_string(c.skill),
           record);
    s.commanders.emplace(c.id, std::move(c));
    return {true, {}};
}

ActionResult assign_commander(GameState& s, std::uint64_t commander, std::uint64_t army, bool record) {
    const auto c = s.commanders.find(commander);
    const auto a = s.armies.find(army);
    if (c == s.commanders.end()) return {false, "comandante inesistente"};
    if (a == s.armies.end()) return {false, "esercito inesistente"};
    if (c->second.owner != a->second.owner) return {false, "il comandante serve un altro Stato"};
    if (c->second.army != 0) return {false, "il comandante guida già l'esercito " + std::to_string(c->second.army)};
    if (a->second.commander != 0) return {false, "l'esercito ha già un comandante"};
    c->second.army = army;
    a->second.commander = commander;
    log_as(s, a->second.owner, "commander_assigned", c->second.name + " al comando dell'esercito " + std::to_string(army), record);
    return {true, {}};
}

ActionResult remove_commander(GameState& s, std::uint64_t army, bool record) {
    const auto a = s.armies.find(army);
    if (a == s.armies.end()) return {false, "esercito inesistente"};
    if (a->second.commander == 0) return {false, "l'esercito non ha un comandante"};
    if (a->second.battle != 0) return {false, "l'esercito sta combattendo"};
    const auto c = s.commanders.find(a->second.commander);
    if (c != s.commanders.end()) {
        c->second.army = 0;
        log_as(s, a->second.owner, "commander_removed", c->second.name + " lascia il comando dell'esercito " + std::to_string(army), record);
    }
    a->second.commander = 0;
    return {true, {}};
}

// --- movement ----------------------------------------------------------------------------------------

PathResult plan_route(const GameState& s, const MilitaryRules& r, const MovementGraph& g, std::uint64_t army, const std::string& destination) {
    const auto it = s.armies.find(army);
    if (it == s.armies.end()) {
        PathResult none;
        none.reason = "esercito inesistente";
        return none;
    }
    // P1.2.3: an army in forced return goes home only, by the lands it may cross.
    if (in_forced_return(s, r, it->second) && !return_home(s, r, it->second.owner, destination)) {
        PathResult none;
        none.reason = "l'esercito deve rientrare: solo verso terre proprie o di uno Stato che concede l'accesso";
        return none;
    }
    // E4.2: at today's fatigue and pace; days_to_arrival follows them day by day.
    return g.find_path(it->second.province, destination, fatigue_active(r, g) ? marching_km_per_day(r, g, it->second) : it->second.km_per_day, passable_for_army(s, r, g, it->second), PathAlgorithm::AStar, s.today + 1);
}

bool in_forced_return(const GameState& s, const MilitaryRules& r, const Army& a) { return !can_enter(s, r, a.owner, a.province); }

ActionResult order_return(GameState& s, const MilitaryRules& r, const MovementGraph& g, std::uint64_t army, bool record) {
    const auto it = s.armies.find(army);
    if (it == s.armies.end()) return {false, "esercito inesistente"};
    Army& a = it->second;
    if (!in_forced_return(s, r, a)) return {false, "l'esercito può restare dove si trova"};
    constexpr int kReachDays = 100000;  // the whole map
    const auto own = [&](int v) {
        const world::ProvinceState* p = s.campaign.state(g.id(v));
        return p && holder_of(*p) == a.owner;
    };
    const auto bound = [&](int v) { return return_home(s, r, a.owner, g.id(v)); };
    // Its own lands and those bound to it, by the lands of peace first (own, bound, truce); P1.2.8:
    // when there is no such way, through the lands of its enemies too, which it may enter at war.
    PathResult route;
    for (const bool enemies : {false, true}) {
        const auto passable = return_passable(s, r, g, a.owner, enemies);
        route = g.nearest(a.province, a.km_per_day, passable, own, kReachDays, s.today + 1);
        if (!route.found) route = g.nearest(a.province, a.km_per_day, passable, bound, kReachDays, s.today + 1);
        if (route.found) break;
    }
    if (!route.found) return {false, "nessuna via di rientro per ora"};
    a.order = ArmyOrder{};
    a.order.destination = route.provinces.back();
    apply_route(a, route);
    log_as(s, a.owner, "army_return",
           army_name(a) + " rientra verso " + a.order.destination + ": " + std::to_string(route.provinces.size() - 1) + " province, " + std::to_string(route.days) + " giorni",
           record);
    return {true, {}};
}

ActionResult order_move(GameState& s, const MilitaryRules& r, const MovementGraph& g, std::uint64_t army, const std::string& destination, bool record) {
    const Army* a0 = nullptr;
    if (auto check = usable(s, army, a0); !check.ok) return check;
    Army& a = s.armies.at(army);
    if (a.regiments.empty()) return {false, "l'esercito non ha reggimenti"};
    if (destination == a.province) return {false, "l'esercito è già a " + destination};
    const PathResult route = plan_route(s, r, g, army, destination);
    if (!route.found) return {false, route.reason};
    a.order.destination = destination;
    if (a.order.pace == MarchPace::Rest) a.order.pace = MarchPace::Ordinary;  // E4.2: a new order is an order to march
    a.campaign.quarters = false;  // E4.4: likewise out of the quarters
    apply_route(a, route);
    log_as(s, a.owner, "order",
           army_name(a) + " in marcia verso " + destination + ": " + std::to_string(route.provinces.size() - 1) + " province, " + std::to_string(route.days) +
               " giorni",
           record);
    return {true, {}};
}

ActionResult cancel_order(GameState& s, std::uint64_t army, bool record) {
    const Army* a0 = nullptr;
    if (auto check = usable(s, army, a0); !check.ok) return check;
    Army& a = s.armies.at(army);
    if (!a.moving()) return {false, "l'esercito non ha ordini"};
    const std::string dest = a.order.destination;
    a.order = ArmyOrder{};
    log_as(s, a.owner, "order_stopped", army_name(a) + " si ferma a " + a.province + " (ordine verso " + dest + " revocato)", record);
    return {true, {}};
}

ActionResult set_march_pace(GameState& s, const MilitaryRules& r, std::uint64_t army, MarchPace pace, bool record) {
    const Army* a0 = nullptr;
    if (auto check = usable(s, army, a0); !check.ok) return check;
    Army& a = s.armies.at(army);
    if (!a.moving()) return {false, "l'esercito non ha ordini: fermo, riposa già"};
    if (in_forced_return(s, r, a)) return {false, "l'esercito sta rientrando: non sceglie il ritmo"};
    if (a.order.pace == pace) return {true, {}};
    a.order.pace = pace;
    log_as(s, a.owner, "order_pace", army_name(a) + ": " + (pace == MarchPace::Rest ? std::string("sosta, l'ordine resta") : "marcia " + std::string(march_pace_name(pace))), record);
    return {true, {}};
}

bool fatigue_active(const MilitaryRules& r, const MovementGraph& g) { return r.fatigue.enabled && g.time_model() != nullptr; }
bool exposure_active(const MilitaryRules& r, const MovementGraph& g) { return r.exposure.enabled && g.time_model() != nullptr; }
bool campaign_active(const MilitaryRules& r, const MovementGraph& g) { return r.campaign.enabled && g.time_model() != nullptr; }

void finish_campaign_diagnostics(GameState& s) {
    CampaignDiagnostics* d = s.campaign_diagnostics.get();
    if (!d) return;
    for (const auto& [army, list] : d->open_preparations)
        for (const auto& p : list) ++d->counters[(p.days_needed > 0 ? "preparation_used:" : "preparation_unused:") + p.kind];
    d->open_preparations.clear();
    d->close_shortages();
    for (const auto& [pid, pg] : s.province_goods)
        for (const auto& [good, f] : pg.goods) d->world_stock_end[good] += f.stock;
    std::int64_t carried = 0;
    for (const auto& [id, a] : s.armies) carried += a.campaign.provisions;
    d->counters["provisions_still_carried"] = carried;
}

GoodsBought buy_goods_for_army(GameState& s, const MilitaryRules& r, const Army& a, const char* good, std::int64_t need, bool apply) {
    const Bought b = buy_goods(s, r, a, good, need, apply);
    return {b.total, b.from_market};
}

bool access_relation_of(const GameState& s, const MilitaryRules& r, const std::string& a, const std::string& b) { return access_relation(s, r, a, b); }

bool in_supply_lines(const GameState& s, const MilitaryRules& r, const Army& a) {
    const world::ProvinceState* p = s.campaign.state(a.province);
    if (!p) return false;
    const std::string& holder = holder_of(*p);
    return !holder.empty() && (holder == a.owner || access_relation(s, r, holder, a.owner));
}

bool fed_by_supply_lines(const GameState& s, const MilitaryRules& r, const Army& a) {
    if (!in_supply_lines(s, r, a)) return false;
    if (!r.war.refining()) return true;
    const world::ProvinceState* p = s.campaign.state(a.province);
    return !(p && holder_of(*p) == a.owner && !p->owner.empty() && p->owner != a.owner && !access_relation(s, r, p->owner, a.owner));
}

ActionResult can_enter_quarters(const GameState& s, const MilitaryRules& r, const MovementGraph& g, std::uint64_t army) {
    if (!campaign_active(r, g)) return {false, "le campagne stagionali non sono attive"};
    const Army* a = nullptr;
    if (auto check = usable(s, army, a); !check.ok) return check;
    if (a->campaign.quarters) return {false, "l'esercito è già nei quartieri"};
    if (in_forced_return(s, r, *a)) return {false, "l'esercito sta rientrando"};
    if (!in_supply_lines(s, r, *a)) return {false, "servono terre con linee di rifornimento: proprie o di uno Stato legato"};
    for (const auto& [oid, o] : s.armies)
        if (o.province == a->province && !o.retreating && at_war(s, o.owner, a->owner)) return {false, "un esercito nemico è nella provincia"};
    return {true, {}};
}

ActionResult enter_quarters(GameState& s, const MilitaryRules& r, const MovementGraph& g, std::uint64_t army, bool record) {
    if (auto check = can_enter_quarters(s, r, g, army); !check.ok) return check;
    Army& a = s.armies.at(army);
    a.campaign.quarters = true;
    a.campaign.quarters_since = s.today;
    if (s.campaign_diagnostics) ++s.campaign_diagnostics->counters["quarters_entered"];
    log_as(s, a.owner, "quarters", army_name(a) + " entra nei quartieri a " + a.province + (a.moving() ? ": l'ordine attende" : ""), record);
    return {true, {}};
}

ActionResult leave_quarters(GameState& s, std::uint64_t army, bool record) {
    const Army* a0 = nullptr;
    if (auto check = usable(s, army, a0); !check.ok) return check;
    Army& a = s.armies.at(army);
    if (!a.campaign.quarters) return {false, "l'esercito non è nei quartieri"};
    a.campaign.quarters = false;
    if (s.campaign_diagnostics) ++s.campaign_diagnostics->counters["quarters_left"];
    log_as(s, a.owner, "quarters_left", army_name(a) + " lascia i quartieri di " + a.province, record);
    return {true, {}};
}

namespace {
struct PreparationBill {
    std::int64_t wood = 0, cloth = 0, grain = 0, money = 0;
};
PreparationBill bill_of(const MilitaryRules& r, const Army& a, CampaignPreparation kind) {
    PreparationBill b;
    const std::int64_t men = a.men();
    switch (kind) {
        case CampaignPreparation::Cold:
            b.cloth = r.campaign.prepare_cold_cloth * men / 1000;
            b.wood = r.campaign.prepare_cold_wood * men / 1000;
            break;
        case CampaignPreparation::Fuel: b.wood = r.campaign.prepare_cold_wood * men / 1000; break;
        case CampaignPreparation::Heat: b.money = r.campaign.prepare_heat_money * men / 1000; break;
        case CampaignPreparation::Provisions: b.grain = r.campaign.ration_per_1000 * men / 1000 * r.campaign.prepare_provisions_months / 1000; break;
    }
    return b;
}
std::int64_t money_of_bill(const PreparationBill& b, const CampaignPrices& p) { return b.money + b.wood * p.wood / 1000000 + b.cloth * p.cloth / 1000000 + b.grain * p.grain / 1000000; }
}  // namespace

// E4.4.1: of a bill, what can be found.
PreparationBill within_reach(const GameState& s, const MilitaryRules& r, const Army& a, const PreparationBill& wanted) {
    GameState& w = const_cast<GameState&>(s);  // without `apply` buy_goods writes nothing
    PreparationBill b = wanted;
    b.wood = buy_goods(w, r, a, "wood", wanted.wood, false).total;
    b.cloth = buy_goods(w, r, a, "cloth", wanted.cloth, false).total;
    b.grain = buy_goods(w, r, a, "grain", wanted.grain, false).total;
    return b;
}
// What level it would reach against the cold, or the heat, with what it can find.
int preparation_level(const MilitaryRules& r, const PreparationBill& wanted, const PreparationBill& found, CampaignPreparation kind) {
    if (kind == CampaignPreparation::Heat) return 1000;
    if (kind == CampaignPreparation::Provisions) return 0;
    const std::int64_t wood = wanted.wood > 0 ? found.wood * 1000 / wanted.wood : 0;
    const std::int64_t cloth = wanted.cloth > 0 ? found.cloth * 1000 / wanted.cloth : 0;
    const std::int64_t share = r.campaign.prepare_cold_wood_share;
    return static_cast<int>((wood * share + cloth * (1000 - share)) / 1000);
}

std::int64_t preparation_cost(const GameState& s, const MilitaryRules& r, const Army& a, CampaignPreparation kind) { return money_of_bill(within_reach(s, r, a, bill_of(r, a, kind)), prices_at(s, r, a.province)); }

ActionResult can_prepare(const GameState& s, const MilitaryRules& r, const MovementGraph& g, std::uint64_t army, CampaignPreparation kind) {
    if (!campaign_active(r, g)) return {false, "le campagne stagionali non sono attive"};
    const Army* a = nullptr;
    if (auto check = usable(s, army, a); !check.ok) return check;
    if (a->moving() && !a->campaign.quarters) return {false, "ci si prepara da fermi"};
    if (!in_supply_lines(s, r, *a)) return {false, "servono terre con linee di rifornimento: proprie o di uno Stato legato"};
    const PreparationBill wanted = bill_of(r, *a, kind);
    const PreparationBill found = within_reach(s, r, *a, wanted);
    if (kind == CampaignPreparation::Provisions ? found.grain < wanted.grain : (kind != CampaignPreparation::Heat && preparation_level(r, wanted, found, kind) <= 0)) return {false, "la provincia e il suo mercato non hanno scorte sufficienti"};
    const std::int64_t cost = money_of_bill(found, prices_at(s, r, a->province));
    if (treasury_account(s, a->owner) < cost) return {false, "il tesoro non basta: servono " + format_money(cost) + " ducati di conto"};
    return {true, {}};
}

ActionResult prepare_campaign(GameState& s, const MilitaryRules& r, const MovementGraph& g, std::uint64_t army, CampaignPreparation kind, bool record) {
    if (auto check = can_prepare(s, r, g, army, kind); !check.ok) return check;
    Army& a = s.armies.at(army);
    const PreparationBill wanted = bill_of(r, a, kind);
    const PreparationBill bill = within_reach(s, r, a, wanted);
    const int level = preparation_level(r, wanted, bill, kind);
    (void)buy_goods(s, r, a, "wood", bill.wood, true);
    (void)buy_goods(s, r, a, "cloth", bill.cloth, true);
    (void)buy_goods(s, r, a, "grain", bill.grain, true);
    if (kind != CampaignPreparation::Provisions) a.campaign.prepared_on = s.today;
    if (r.campaign.charge_accounts) s.campaign_due[a.owner].preparation += money_of_bill(bill, prices_at(s, r, a.province));
    if (CampaignDiagnostics* d = s.campaign_diagnostics.get()) {
        d->goods["wood"].prepared += bill.wood;
        d->goods["cloth"].prepared += bill.cloth;
        d->goods["grain"].prepared += bill.grain;
        d->provisions_bought += bill.grain;
        d->spent["preparation"] += money_of_bill(bill, prices_at(s, r, a.province));
        const char* kind_name = kind == CampaignPreparation::Cold ? "cold" : kind == CampaignPreparation::Fuel ? "fuel" : kind == CampaignPreparation::Heat ? "heat" : "provisions";
        ++d->counters[std::string("prepared:") + kind_name + (d->was_at_war[a.owner] ? ":war" : ":peace")];
        if (kind != CampaignPreparation::Provisions) d->open_preparations[a.id].push_back({kind == CampaignPreparation::Heat ? "heat" : "cold", 0});
    }
    const char* what = "";
    switch (kind) {
        case CampaignPreparation::Cold: a.campaign.prepared_cold = std::max(a.campaign.prepared_cold, level); what = "per il freddo"; break;
        case CampaignPreparation::Fuel: a.campaign.prepared_cold = std::max(a.campaign.prepared_cold, level); what = "con una scorta di legna"; break;
        case CampaignPreparation::Heat: a.campaign.prepared_heat = 1000; what = "per il caldo"; break;
        case CampaignPreparation::Provisions: a.campaign.provisions += bill.grain; what = "con provviste al seguito"; break;
    }
    log_as(s, a.owner, "prepared", army_name(a) + " si prepara " + what, record);
    return {true, {}};
}

ArmyCampaignView army_campaign_view(const GameState& s, const EconomyRules* economy, const MilitaryRules& r, const MovementGraph& g, const Army& a) {
    ArmyCampaignView v;
    if (economy)
        for (const Regiment& reg : a.regiments)
            if (const auto* u = economy->unit(reg.type)) v.pay += u->upkeep_monthly;
    if (!campaign_active(r, g)) return v;
    const int here = g.index(a.province);
    const bool marching = a.moving() && a.order.pace != MarchPace::Rest && !a.campaign.quarters && !a.order.next.empty();
    v.thermal = g.time_model()->thermal_day(here, marching ? g.index(a.order.next) : -1, s.today);
    v.cold_severity = cold_severity(r.exposure, v.thermal.low);
    v.heat_severity = heat_severity(r.exposure, v.thermal.high);
    v.pasture = pasture_permille(r.campaign, v.thermal);
    v.harshness = g.time_model()->harshness_permille(here, s.today);
    v.lodged = lodged_of(s, r, a);
    v.monthly = campaign_costs(r.campaign, needs_of(s, r, g, a, s.today), prices_at(s, r, a.province));
    return v;
}

SeasonOutlook season_outlook(const GameState& s, const EconomyRules& economy, const MilitaryRules& r, const MovementGraph& g, const Army& a, const std::string& target, int days) {
    SeasonOutlook o;
    o.men = a.men();
    o.days_to_target = days;
    const int here = g.index(a.province), there = g.index(target);
    const LegTimeModel& model = *g.time_model();
    const auto supply = a.supply_permille;
    const bool lines = in_supply_lines(s, r, a);
    // The climate's months, day by day, as if the army stayed out: half the march in its present climate, then at
    // the target. E4.4.1: from what can be expected, not from the year that will be; and standing in lands with
    // supply lines it has the shelter that E4.3 gives it there.
    const auto project = [&](int prepared_cold, int prepared_heat, int place_after, int march_days, bool sheltered = false) {
        ArmyExposure x = a.exposure;
        x.month_ppm = 0;
        ArmyCampaign c = a.campaign;
        c.quarters = false;
        c.prepared_cold = prepared_cold;
        c.prepared_heat = prepared_heat;
        CampaignOffsets offsets = campaign_offsets(r.campaign, c, sheltered, 1000, r.exposure);
        if (sheltered) under_a_city_roof(r, city_shelter(s, r.war, a), sheltered, offsets);  // E4.5
        const int total = std::min(r.campaign.ai_horizon_days, march_days + r.campaign.ai_stay_days);
        std::int64_t men = 100000, lost = 0;
        for (int d = 0; d < total; ++d) {
            const int day = s.today + 1 + d;
            if (from_serial(day).day == 1) x.month_ppm = 0;
            const ThermalDay t = model.forecast_day(d < march_days / 2 ? here : place_after, day);
            const ExposureLoss l = exposure_day(r.exposure, x, t, sheltered, a.fatigue.level, supply, static_cast<int>(men), true, offsets.cold, offsets.heat, offsets.vulnerability);
            men -= l.cold_men + l.heat_men;
            lost += l.cold_men + l.heat_men;
        }
        return lost * 10;  // of 100000: millionths
    };
    const int place = there >= 0 ? there : here;
    o.expected_loss_ppm = project(a.campaign.prepared_cold, a.campaign.prepared_heat, place, days);
    const int arrival = s.today + 1 + days;
    const ThermalDay t = model.forecast_day(place, arrival + r.campaign.ai_stay_days / 2);
    // What it would prepare against is what it would meet there.
    o.prepare_against_heat = heat_severity(r.exposure, t.high) > cold_severity(r.exposure, t.low);
    const CampaignPreparation meets = o.prepare_against_heat ? CampaignPreparation::Heat : CampaignPreparation::Cold;
    const PreparationBill meets_bill = bill_of(r, a, meets);
    const int reachable = std::max(o.prepare_against_heat ? a.campaign.prepared_heat : a.campaign.prepared_cold, preparation_level(r, meets_bill, within_reach(s, r, a, meets_bill), meets));
    o.expected_loss_prepared_ppm = o.prepare_against_heat ? project(a.campaign.prepared_cold, reachable, place, days) : project(reachable, a.campaign.prepared_heat, place, days);
    const CampaignNeeds n = campaign_needs(r.campaign, r.exposure, t, model.harshness_permille(place, arrival), o.men, fodder_of(r, a), false, 1000);
    o.extra_costs_monthly = campaign_costs(r.campaign, n, prices_at(s, r, a.province)).total();
    o.treasury = treasury_account(s, a.owner);
    o.income_monthly = forecast(s, economy, a.owner).income();
    if (const auto pe = s.provinces.find(target); pe != s.provinces.end()) o.target_development = pe->second.development;
    const world::ProvinceState* tp = s.campaign.state(target);
    const auto siege = s.occupations.find(a.province);
    o.defending = (tp && tp->owner == a.owner) || (siege != s.occupations.end() && siege->second.tag == a.owner);
    for (const auto& [oid, x] : s.armies)
        if (x.province == a.province && !x.retreating && at_war(s, x.owner, a.owner)) o.defending = true;
    o.can_quarter = lines && fed_by_supply_lines(s, r, a) && !a.campaign.quarters;
    const int already = o.prepare_against_heat ? a.campaign.prepared_heat : a.campaign.prepared_cold;
    o.prepare_cost = lines && !a.moving() && already < 500 ? preparation_cost(s, r, a, o.prepare_against_heat ? CampaignPreparation::Heat : CampaignPreparation::Cold) : 0;
    // Staying here, as things are: does it cost men?
    o.in_danger_here = project(a.campaign.prepared_cold, a.campaign.prepared_heat, here, 0, lines && !a.moving()) > 0;
    return o;
}

SeasonPlan season_plan(const GameState& s, const MilitaryRules& r, const MovementGraph& g, const Army& a, const Ledger& accounts) {
    const CampaignRules& c = r.campaign;
    const int here = g.index(a.province);
    if (here < 0 || !g.time_model() || a.regiments.empty()) return {};
    const LegTimeModel& model = *g.time_model();
    const bool lines = in_supply_lines(s, r, a);
    const bool sheltered = lines && !a.moving();
    const int horizon = std::max(1, c.ai_plan_months) * 30;
    // The room it would have, with those already lodged here.
    int lodged_men = a.men();
    for (const auto& [oid, o] : s.armies)
        if (oid != a.id && o.province == a.province && o.campaign.quarters) lodged_men += o.men();
    const auto pe = s.provinces.find(a.province);
    const int room = lodging_permille(c, lodged_men, pe == s.provinces.end() ? 0 : pe->second.development);
    struct Losses {
        std::int64_t cold = 0, heat = 0;
    };
    const auto project = [&](int prepare_cold, int prepare_heat, bool quarters) {
        ArmyExposure x = a.exposure;
        x.month_ppm = 0;
        ArmyCampaign plan = a.campaign;
        plan.quarters = quarters;
        plan.prepared_cold = prepare_cold;
        plan.prepared_heat = prepare_heat;
        CampaignOffsets offsets = campaign_offsets(c, plan, sheltered, room, r.exposure);
        const int roof = city_shelter(s, r.war, a);  // E4.5: what it has already, without paying for quarters
        under_a_city_roof(r, roof, sheltered, offsets);
        Losses out;
        std::int64_t men = 100000;
        for (int d = 0; d < horizon; ++d) {
            const int day = s.today + 1 + d;
            if (from_serial(day).day == 1) {
                x.month_ppm = 0;
                plan.prepared_cold = std::max(0, plan.prepared_cold - c.prepare_fade_monthly);
                plan.prepared_heat = std::max(0, plan.prepared_heat - c.prepare_fade_monthly);
                offsets = campaign_offsets(c, plan, sheltered, room, r.exposure);
                under_a_city_roof(r, roof, sheltered, offsets);
            }
            const ExposureLoss l = exposure_day(r.exposure, x, model.forecast_day(here, day), sheltered, a.fatigue.level, a.supply_permille, static_cast<int>(men), true, offsets.cold, offsets.heat, offsets.vulnerability);
            men -= l.cold_men + l.heat_men;
            out.cold += l.cold_men * 10;  // of 100000: millionths
            out.heat += l.heat_men * 10;
        }
        return out;
    };
    SeasonPlanInput in;
    in.men = a.men();
    in.room = room;
    const Losses none = project(a.campaign.prepared_cold, a.campaign.prepared_heat, false);
    in.against_heat = none.heat > none.cold;
    in.loss_none = none.cold + none.heat;
    // When it begins: the first month whose severity bites through the shelter, on the monthly means.
    for (int m = 0; m <= c.ai_plan_months && in.months_to_danger < 0; ++m) {
        const ThermalDay t = model.forecast_day(here, s.today + 1 + m * 30);
        const int bite = in.against_heat ? heat_severity(r.exposure, t.high) - (sheltered ? r.exposure.shelter_heat : 0) : cold_severity(r.exposure, t.low) - (sheltered ? r.exposure.shelter_cold : 0);
        if (bite > 0) in.months_to_danger = m;
    }
    in.treasury = treasury_account(s, a.owner);
    in.expenses_monthly = accounts.expenses();
    in.balance = accounts.balance();
    if (const auto ce = s.countries.find(a.owner); ce != s.countries.end()) in.loans = static_cast<int>(ce->second.loans.size());
    if (in.loss_none <= 0 || in.months_to_danger < 0) return decide_season_plan(c, in);

    const auto total_of = [](const Losses& l) { return l.cold + l.heat; };
    const auto worth = [&](std::int64_t loss) { return static_cast<std::int64_t>(in.men) * loss / 1000000 * c.ai_man_value; };
    CampaignPreparation kind = in.against_heat ? CampaignPreparation::Heat : CampaignPreparation::Cold;
    const auto level_with = [&](CampaignPreparation k) {
        const PreparationBill wanted = bill_of(r, a, k);
        const int own = in.against_heat ? a.campaign.prepared_heat : a.campaign.prepared_cold;
        return std::max(own, preparation_level(r, wanted, within_reach(s, r, a, wanted), k));
    };
    int reach = level_with(kind);
    in.cost_prepare = preparation_cost(s, r, a, kind);
    in.loss_prepared = in.against_heat ? total_of(project(a.campaign.prepared_cold, reach, false)) : total_of(project(reach, a.campaign.prepared_heat, false));
    if (!in.against_heat) {
        // The cloth is most of the bill. Is the wood alone the better deal?
        const int reach_fuel = level_with(CampaignPreparation::Fuel);
        const std::int64_t cost_fuel = preparation_cost(s, r, a, CampaignPreparation::Fuel);
        const std::int64_t loss_fuel = total_of(project(reach_fuel, a.campaign.prepared_heat, false));
        if (worth(loss_fuel) + cost_fuel < worth(in.loss_prepared) + in.cost_prepare) {
            kind = CampaignPreparation::Fuel;
            reach = reach_fuel;
            in.cost_prepare = cost_fuel;
            in.loss_prepared = loss_fuel;
        }
    }
    const int ready_cold = in.against_heat ? a.campaign.prepared_cold : reach, ready_heat = in.against_heat ? reach : a.campaign.prepared_heat;
    in.loss_quarters = total_of(project(a.campaign.prepared_cold, a.campaign.prepared_heat, true));
    in.loss_both = total_of(project(ready_cold, ready_heat, true));
    const int level = in.against_heat ? a.campaign.prepared_heat : a.campaign.prepared_cold;
    const bool paused = a.campaign.prepared_on != kNotPrepared && s.today - a.campaign.prepared_on < c.ai_prepare_cooldown_days;
    in.can_prepare = !paused && level < c.ai_prepare_again_below && can_prepare(s, r, g, a.id, kind).ok;
    if (in.can_prepare) {
        // Late in the season, only from a stock that can spare it.
        const std::int64_t men = a.men();
        const std::int64_t wood = kind != CampaignPreparation::Heat ? c.prepare_cold_wood * men / 1000 * c.ai_late_stock_factor / 1000 : 0;
        const std::int64_t cloth = kind == CampaignPreparation::Cold ? c.prepare_cold_cloth * men / 1000 * c.ai_late_stock_factor / 1000 : 0;
        GameState& w = const_cast<GameState&>(s);  // buy_goods writes nothing without `apply`
        in.plenty_of_stock = buy_goods(w, r, a, "wood", wood, false).total >= wood && buy_goods(w, r, a, "cloth", cloth, false).total >= cloth;
    }
    in.can_quarter = lines && fed_by_supply_lines(s, r, a) && !a.campaign.quarters && can_enter_quarters(s, r, g, a.id).ok;
    // Over the months looked at: what quarters cost, less what they save.
    const CampaignPrices prices = prices_at(s, r, a.province);
    const std::int64_t fodder = fodder_of(r, a);
    for (int m = 0; m < c.ai_plan_months; ++m) {
        const int day = s.today + 1 + m * 30;
        const ThermalDay t = model.forecast_day(here, day);
        const int bite = in.against_heat ? heat_severity(r.exposure, t.high) - (sheltered ? r.exposure.shelter_heat : 0) : cold_severity(r.exposure, t.low) - (sheltered ? r.exposure.shelter_cold : 0);
        if (bite <= 0) continue;  // it would leave them by then
        const int harsh = model.harshness_permille(here, day);
        in.cost_quarters += campaign_costs(c, campaign_needs(c, r.exposure, t, harsh, in.men, fodder, true, room), prices).total() - campaign_costs(c, campaign_needs(c, r.exposure, t, harsh, in.men, fodder, false, room), prices).total();
    }
    SeasonPlan plan = decide_season_plan(c, in);
    plan.fuel_only = plan.prepare && kind == CampaignPreparation::Fuel;
    if (CampaignDiagnostics* d = s.campaign_diagnostics.get()) {
        if (in.can_prepare) ++d->counters["plan_could_prepare"];
        const auto value = [&](std::int64_t loss) { return static_cast<std::int64_t>(in.men) * loss / 1000000 * c.ai_man_value; };
        auto& n = d->counters;
        const std::string side = in.against_heat ? "heat" : "cold";
        ++n["plan_weighed:" + side];
        n["plan_men:" + side] += in.men;
        n["plan_value_at_risk:" + side] += value(in.loss_none);
        n["plan_value_saved_by_preparing:" + side] += value(in.loss_none) - value(in.loss_prepared);
        n["plan_value_saved_by_quarters:" + side] += value(in.loss_none) - value(in.loss_quarters);
        n["plan_cost_prepare:" + side] += in.cost_prepare;
        n["plan_cost_quarters:" + side] += in.cost_quarters;
        ++n[std::string("plan_choice:") + (plan.prepare && plan.quarters ? "both" : plan.prepare ? "prepare" : plan.quarters ? "quarters" : "nothing")];
        if (!plan.prepare && plan.refused[0] != 0) ++n[std::string("plan_refused:") + plan.refused];
    }
    return plan;
}

ActionResult buy_provisions_if_sensible(GameState& s, const MilitaryRules& r, const MovementGraph& g, std::uint64_t army, const Ledger& accounts, const char* why) {
    const auto found = s.armies.find(army);
    if (found == s.armies.end()) return {false, "nessun esercito"};
    const Army& a = found->second;
    const CampaignRules& c = r.campaign;
    const std::int64_t month = c.ration_per_1000 * a.men() / 1000;
    if (a.campaign.provisions * 1000 >= month * c.ai_provision_below_months) return {false, "ne ha già"};
    if (auto check = can_prepare(s, r, g, army, CampaignPreparation::Provisions); !check.ok) return check;
    const std::int64_t cost = preparation_cost(s, r, a, CampaignPreparation::Provisions);
    if (!provisions_worth_it(c, a.men(), static_cast<int>(r.supply.attrition_monthly), cost)) return {false, "costano più di quanto risparmiano"};
    const auto ce = s.countries.find(a.owner);
    if (!can_spend_on_preparation(c, cost, treasury_account(s, a.owner), accounts.expenses(), accounts.balance(), ce == s.countries.end() ? 0 : static_cast<int>(ce->second.loans.size()))) return {false, "fuori bilancio"};
    (void)why;
    return prepare_campaign(s, r, g, army, CampaignPreparation::Provisions, false);
}

double marching_km_per_day(const MilitaryRules& r, const MovementGraph& g, const Army& a) {
    if (!fatigue_active(r, g)) return a.km_per_day;
    return a.km_per_day * fatigue_speed_permille(r.fatigue, a.fatigue.level, a.order.pace == MarchPace::Forced ? MarchPace::Forced : MarchPace::Ordinary) / 1000.0;
}

int days_to_arrival(const GameState& s, const MilitaryRules& r, const MovementGraph& g, const Army& a) {
    if (!a.moving()) return -1;
    if (fatigue_active(r, g) && a.order.pace == MarchPace::Rest && !a.retreating && !in_forced_return(s, r, a)) return -1;  // E4.2: halted, it does not know when it will go on
    if (a.campaign.quarters) return -1;  // E4.4: likewise
    std::vector<std::string> path = a.order.path;
    if (path.empty()) {
        const PathResult route = g.find_path(a.province, a.order.destination, marching_km_per_day(r, g, a), passable_for_army(s, r, g, a), PathAlgorithm::AStar, s.today + 1);
        if (!route.found) return -1;
        path.assign(route.provinces.begin() + 1, route.provinces.end());
    }
    const bool under_way = !path.empty() && path.front() == a.order.next;
    if (g.time_model()) {
        // E4.1: day by day under the conditions each leg would meet, from what is done of the first.
        int days = 0;
        std::string from = a.province;
        if (fatigue_active(r, g)) {
            // E4.2: and with the fatigue the march itself would pile up, by the same steps as the march.
            ArmyFatigue fatigue = a.fatigue;
            const MarchPace pace = a.retreating || in_forced_return(s, r, a) ? MarchPace::Ordinary : a.order.pace;
            for (std::size_t i = 0; i < path.size(); ++i) {
                const int v = g.index(from), w = g.index(path[i]);
                if (g.link_km(v, w) < 0) return -1;
                std::int64_t progress = i == 0 && under_way ? a.order.leg_progress : 0;
                while (progress < kLegWhole) {
                    const int day = s.today + 1 + days;
                    const std::int64_t step = g.leg_step(v, w, a.km_per_day * fatigue_speed_permille(r.fatigue, fatigue.level, pace) / 1000.0, day);
                    progress += step;
                    const double share = static_cast<double>(std::min(step, kLegWhole)) / static_cast<double>(kLegWhole);
                    add_march_day(r.fatigue, fatigue, pace, g.time_model()->difficulty_permille(v, w, day), static_cast<int>(std::lround(share * g.link_km(v, w) / a.km_per_day * 1000.0)));
                    ++days;
                }
                from = path[i];
            }
            return days;
        }
        for (std::size_t i = 0; i < path.size(); ++i) {
            days += std::max(0, g.leg_days_from(g.index(from), g.index(path[i]), a.km_per_day, s.today + 1 + days, i == 0 && under_way ? a.order.leg_progress : 0));
            from = path[i];
        }
        return days;
    }
    int days = 0;
    std::string from = a.province;
    for (const std::string& p : path) {
        days += std::max(0, g.leg_days(g.index(from), g.index(p), a.km_per_day));
        from = p;
    }
    return std::max(0, days - (under_way ? a.order.days_marched : 0));
}

std::int64_t army_power(const GameState& s, const MilitaryRules& r, const Army& a, bool defending) {
    return side_of(s, r, {a.id}, defending).power;
}

void install_military(Simulation& simulation, const MilitaryRules& rules, std::shared_ptr<const MovementGraph> graph) {
    // Regiments of a save of format 3: full strength and morale of their type.
    for (auto& [id, a] : simulation.state().armies) {
        for (Regiment& reg : a.regiments) {
            const UnitType* t = rules.unit(reg.type);
            if (!t || reg.max_men > 0) continue;
            reg.men = reg.max_men = t->men;
            reg.morale = reg.max_morale = t->morale;
            reg.km_per_day = t->km_per_day;
        }
        refresh_speed(a);
    }
    simulation.add_system("military_training", Phase::Daily, [rules](GameState& s, Rng&) { train(s, rules); });
    simulation.add_system("military_movement", Phase::Daily, [rules, graph](GameState& s, Rng&) {
        if (graph) march(s, rules, *graph);
    });
    simulation.add_system("military_battles", Phase::Daily, [rules, graph](GameState& s, Rng& rng) {
        if (graph) fight(s, rules, *graph, rng);
    });
    // E4.3: after the battles of the day; its losses are its own, and never the battle's.
    simulation.add_system("military_exposure", Phase::Daily, [rules, graph](GameState& s, Rng&) {
        if (graph && exposure_active(rules, *graph)) expose(s, rules, *graph);
    });
    simulation.add_system("military_campaign", Phase::Daily, [rules, graph](GameState& s, Rng&) {  // E4.4
        if (graph && campaign_active(rules, *graph)) accrue_campaign(s, rules, *graph);
    });
    simulation.add_system("military_occupation", Phase::Daily, [rules, graph](GameState& s, Rng&) { occupy(s, rules, graph.get()); });
    simulation.add_system("military_morale", Phase::Monthly, [rules](GameState& s, Rng&) { recover(s, rules); });
    // P1.1: after the markets of the month when there are any (installed before the armies).
    simulation.add_system("military_supply", Phase::Monthly, [rules, graph](GameState& s, Rng&) { supply_and_attrition(s, rules, graph.get()); });
    simulation.add_system("military_campaign_close", Phase::Monthly, [rules, graph](GameState& s, Rng&) {  // E4.4
        if (s.campaign_diagnostics) picture_of_the_month(s);
        if (graph && campaign_active(rules, *graph)) settle_campaign(s, rules);
    });
}

}  // namespace aeternum::sim

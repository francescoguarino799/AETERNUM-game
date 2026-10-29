#include "sim/military.hpp"

#include <algorithm>
#include <cmath>
#include <tuple>
#include <fstream>
#include <map>
#include <set>

#include <nlohmann/json.hpp>

#include "sim/currency.hpp"

namespace aeternum::sim {

namespace {

using nlohmann::json;

std::int64_t milli(double v) { return static_cast<std::int64_t>(std::llround(v * 1000.0)); }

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
    if (next != a.order.next) a.order.days_marched = 0;
    a.order.next = next;
}

// An army leaves the campaign: its commander is free again.
void remove_army(GameState& s, std::uint64_t id) {
    for (auto& [cid, c] : s.commanders)
        if (c.army == id) c.army = 0;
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
        home->regiments.push_back(reg);
        refresh_speed(*home);
        log_as(s, t.owner, "recruit_done", type->name + " pronta a " + t.province + ": si unisce all'esercito " + std::to_string(home->id));
    }
}

// --- daily: march ----------------------------------------------------------------------------
void march(GameState& s, const MilitaryRules& r, const MovementGraph& g) {
    for (auto& [id, a] : s.armies) {
        if (!a.moving() || a.battle != 0) continue;  // an army in battle does not march
        // The route is derived: rebuilt after a load, and again whenever a province
        // on it can no longer be entered (owners, controllers, relations, wars changed).
        bool valid = !a.order.path.empty();
        if (valid) {
            const auto passable = passable_for(s, r, g, a.owner);
            for (const std::string& p : a.order.path) {
                const int v = g.index(p);
                if (v < 0 || !passable(v)) {
                    valid = false;
                    break;
                }
            }
        }
        if (!valid) {
            const PathResult route = g.find_path(a.province, a.order.destination, a.km_per_day, passable_for(s, r, g, a.owner));
            if (!route.found) {
                const std::string dest = a.order.destination;
                a.order = ArmyOrder{};
                a.retreating = false;
                log_as(s, a.owner, "order_cancelled", army_name(a) + ": ordine verso " + dest + " annullato, " + route.reason);
                continue;
            }
            apply_route(a, route);
        }
        if (a.order.path.empty()) {
            a.order = ArmyOrder{};
            a.retreating = false;
            continue;
        }
        ++a.order.days_marched;
        const int leg = g.leg_days(g.index(a.province), g.index(a.order.next), a.km_per_day);
        if (leg > 0 && a.order.days_marched < leg) continue;
        a.province = a.order.next;
        a.arrived = s.today;
        a.order.path.erase(a.order.path.begin());
        a.order.days_marched = 0;
        a.order.next = a.order.path.empty() ? std::string{} : a.order.path.front();
        if (a.order.path.empty()) {
            if (!a.retreating) log_as(s, a.owner, "army_arrived", army_name(a) + " è arrivato a " + a.province);
            a.order = ArmyOrder{};
            a.retreating = false;
        }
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
                a.battle = current->id;
            } else if (current && a.owner == current->defender) {
                current->defenders.push_back(id);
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
            if (a.owner == b.attacker) b.attackers.push_back(id);
            else if (a.owner == b.defender) b.defenders.push_back(id);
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
void occupy(GameState& s, const MilitaryRules& r) {
    std::set<std::string> touched;
    for (const auto& [id, a] : s.armies) {
        if (a.battle != 0 || a.retreating || a.moving()) continue;
        world::ProvinceState* p = nullptr;
        if (auto it = s.campaign.provinces.find(a.province); it != s.campaign.provinces.end()) p = &it->second;
        if (!p || p->owner.empty()) continue;
        const std::string& holder = holder_of(*p);
        // Occupy an enemy's province, or free one's own from an enemy.
        const bool occupation = holder != a.owner && at_war(s, a.owner, holder);
        const bool liberation = p->owner == a.owner && !p->controller.empty() && p->controller != a.owner && at_war(s, a.owner, p->controller);
        if (!occupation && !liberation) continue;
        if (!occupiable(s, r, a.province)) continue;  // fortified: needs a siege
        bool opposed = false;
        for (const auto& [oid, other] : s.armies)
            if (other.province == a.province && !other.retreating && other.owner != a.owner && at_war(s, a.owner, other.owner)) opposed = true;
        if (opposed || touched.count(a.province)) continue;
        touched.insert(a.province);
        Occupation& o = s.occupations[a.province];
        if (o.tag != a.owner) o = {a.owner, 0};
        if (++o.days < r.occupation_days) continue;
        const std::string previous = holder;
        const std::string before = p->controller;
        p->controller = p->owner == a.owner ? std::string{} : a.owner;
        record_province_change(s, a.province, {s.today, "controller", 0, 0, before, p->controller});
        s.changes.owners = true;
        s.occupations.erase(a.province);
        if (liberation) {
            log_as(s, a.owner, "liberated", a.province + " liberata dall'occupazione di " + nation_name(s, previous));
        } else {
            log_as(s, a.owner, "occupied", a.province + " occupata (resta di " + nation_name(s, p->owner) + ")");
            log_as(s, p->owner, "province_occupied", a.province + " occupata da " + nation_name(s, a.owner));
        }
    }
    for (auto it = s.occupations.begin(); it != s.occupations.end();)
        it = touched.count(it->first) ? std::next(it) : s.occupations.erase(it);
}

// --- monthly: morale ------------------------------------------------------------------------
void recover(GameState& s, const MilitaryRules& r) {
    for (auto& [id, a] : s.armies) {
        if (a.battle != 0) continue;
        for (Regiment& reg : a.regiments) reg.morale = std::min(reg.max_morale, reg.morale + reg.max_morale * r.morale_recovery / 1000);
    }
}

}  // namespace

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
    } catch (const std::exception& ex) {
        log.error("military.field", path.generic_string() + ": " + ex.what());
        return std::nullopt;
    }
    if (r.km_per_day <= 0 || r.units.empty()) {
        log.error("military.values", path.generic_string() + ": a positive speed and at least one unit type are needed");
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

bool occupiable(const GameState& s, const MilitaryRules& r, const std::string& province) { return !(r.capitals_need_siege && is_capital(s, province)); }

ActionResult can_declare_war(const GameState& s, const MilitaryRules& r, const std::string& tag, const std::string& target) {
    if (tag.empty() || target.empty() || tag == target) return {false, "serve un altro Stato"};
    if (!s.campaign.nation(target)) return {false, "Stato sconosciuto"};
    if (provinces_held(s, tag) == 0 || provinces_held(s, target) == 0) return {false, "entrambi gli Stati devono avere province"};
    if (at_war(s, tag, target)) return {false, "già in guerra"};
    for (const Treaty& t : s.treaties)  // a non-aggression pact in force (docs/diplomacy.md)
        if (t.type == "non_aggression" && (t.until == 0 || t.until > s.today) && ((t.a == tag && t.b == target) || (t.a == target && t.b == tag)))
            return {false, "patto di non aggressione in vigore fino al " + format_it(from_serial(t.until)) + ": prima va rotto"};
    for (const Truce& t : s.truces)  // after a peace (docs/diplomacy.md)
        if (t.until > s.today && ((t.a == tag && t.b == target) || (t.a == target && t.b == tag)))
            return {false, "tregua fino al " + format_it(from_serial(t.until))};
    if (access_relation(s, r, tag, target)) return {false, "c'è un legame (alleanza, vassallaggio o unione personale) tra i due Stati"};
    return {true, {}};
}

ActionResult declare_war(GameState& s, const MilitaryRules& r, const std::string& tag, const std::string& target, bool record) {
    if (auto check = can_declare_war(s, r, tag, target); !check.ok) return check;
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
    // A white peace: occupied provinces go back to their owners, battles between them end.
    for (auto& [id, p] : s.campaign.provinces)
        if ((p.owner == tag && p.controller == other) || (p.owner == other && p.controller == tag)) {
            record_province_change(s, id, {s.today, "controller", 0, 0, p.controller, {}});
            p.controller.clear();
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
    for (auto it = s.occupations.begin(); it != s.occupations.end();) {
        const world::ProvinceState* p = s.campaign.state(it->first);
        const bool between = p && ((it->second.tag == tag && p->owner == other) || (it->second.tag == other && p->owner == tag));
        it = between ? s.occupations.erase(it) : std::next(it);
    }
    s.changes.owners = true;
    log_as(s, tag, "peace", nation_name(s, tag) + " e " + nation_name(s, other) + " fanno pace bianca: le province occupate tornano ai proprietari", record);
    return {true, {}};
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
    s.countries[tag].treasury -= cost;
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
    const Money refund = it->second.paid * economy.recruitment_refund_permille / 1000;
    s.countries[it->second.owner].treasury += refund;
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

ActionResult split_army(GameState& s, std::uint64_t army, std::uint64_t* new_army, bool record) {
    const Army* a = nullptr;
    if (auto check = usable(s, army, a); !check.ok) return check;
    if (a->regiments.size() < 2) return {false, "serve almeno due reggimenti per dividere"};
    Army& from = s.armies.at(army);
    Army part = make_army(s, from.owner, from.province);
    part.arrived = from.arrived;
    const std::size_t half = from.regiments.size() / 2;
    part.regiments.assign(from.regiments.begin() + static_cast<std::ptrdiff_t>(from.regiments.size() - half), from.regiments.end());
    from.regiments.resize(from.regiments.size() - half);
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
    part.regiments.push_back(*it);
    from.regiments.erase(it);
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
    log_as(s, a->owner, "disband", army_name(*a) + " sciolto a " + a->province, record);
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
    s.countries[tag].treasury -= price;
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
    return g.find_path(it->second.province, destination, it->second.km_per_day, passable_for(s, r, g, it->second.owner));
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

int days_to_arrival(const GameState& s, const MilitaryRules& r, const MovementGraph& g, const Army& a) {
    if (!a.moving()) return -1;
    std::vector<std::string> path = a.order.path;
    if (path.empty()) {
        const PathResult route = g.find_path(a.province, a.order.destination, a.km_per_day, passable_for(s, r, g, a.owner));
        if (!route.found) return -1;
        path.assign(route.provinces.begin() + 1, route.provinces.end());
    }
    int days = 0;
    std::string from = a.province;
    for (const std::string& p : path) {
        days += std::max(0, g.leg_days(g.index(from), g.index(p), a.km_per_day));
        from = p;
    }
    return std::max(0, days - (!path.empty() && path.front() == a.order.next ? a.order.days_marched : 0));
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
    simulation.add_system("military_occupation", Phase::Daily, [rules](GameState& s, Rng&) { occupy(s, rules); });
    simulation.add_system("military_morale", Phase::Monthly, [rules](GameState& s, Rng&) { recover(s, rules); });
}

}  // namespace aeternum::sim

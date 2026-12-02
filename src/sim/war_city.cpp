#include "sim/war_city.hpp"

#include <algorithm>
#include <vector>

#include "sim/currency.hpp"
#include "sim/economy.hpp"
#include "sim/war_crown.hpp"
#include "sim/war_peace.hpp"

namespace aeternum::sim {

namespace {

const std::string& holder_of(const world::ProvinceState& p) { return p.controller.empty() ? p.owner : p.controller; }

std::string name_of(const GameState& s, const std::string& tag) {
    const world::Nation* n = s.campaign.nation(tag);
    return n ? n->name : tag;
}

int development_of(const GameState& s, const std::string& province) {
    const auto pe = s.provinces.find(province);
    return pe == s.provinces.end() ? 0 : pe->second.development;
}

bool is_capital_of_someone(const GameState& s, const std::string& province) {
    for (const world::Nation& n : s.campaign.nations)
        if (n.capital == province) return true;
    return false;
}

// The development before the devastation: what a place is, whatever has been done to it.
int whole_development(const GameState& s, const std::string& province) {
    int d = development_of(s, province);
    if (const auto c = s.cities.find(province); c != s.cities.end()) d += c->second.development_lost;
    return d;
}

std::int64_t total_stock(const GameState& s, const std::string& province) {
    std::int64_t all = 0;
    if (const auto pg = s.province_goods.find(province); pg != s.province_goods.end())
        for (const auto& [good, f] : pg->second.goods) all += f.stock;
    return all;
}

}  // namespace

UrbanClass urban_class(const GameState& s, const WarRules& r, const std::string& province) {
    if (is_capital_of_someone(s, province)) return UrbanClass::Capital;
    if (whole_development(s, province) >= r.town_development) return UrbanClass::Town;
    return UrbanClass::None;
}

CityTier city_tier(const WarRules& r, int integrity) {
    if (integrity >= r.tier_intact) return CityTier::Intact;
    if (integrity >= r.tier_damaged) return CityTier::Damaged;
    if (integrity >= r.tier_devastated) return CityTier::Devastated;
    return CityTier::Ruined;
}

const char* city_tier_name(CityTier tier) {
    switch (tier) {
        case CityTier::Intact: return "intatta";
        case CityTier::Damaged: return "danneggiata";
        case CityTier::Devastated: return "devastata";
        case CityTier::Ruined: return "inagibile";
    }
    return "?";
}

int city_integrity(const GameState& s, const std::string& province) {
    const auto c = s.cities.find(province);
    return c == s.cities.end() ? 1000 : c->second.integrity;
}

int city_capacity(const GameState& s, const WarRules& r, const std::string& province) {
    const UrbanClass kind = urban_class(s, r, province);
    if (kind == UrbanClass::None) return 0;
    std::int64_t men = static_cast<std::int64_t>(development_of(s, province)) * r.city_men_per_development;
    if (kind == UrbanClass::Capital) men = men * r.capital_capacity / 1000;
    return static_cast<int>(men * city_integrity(s, province) / 1000);
}

int city_shelter(const GameState& s, const WarRules& r, const Army& a) {
    if (!r.enabled || a.battle != 0 || a.retreating) return 0;
    if (a.moving() && a.order.pace != MarchPace::Rest && !a.campaign.quarters) return 0;
    const world::ProvinceState* p = s.campaign.state(a.province);
    if (!p || holder_of(*p) != a.owner) return 0;
    const int capacity = city_capacity(s, r, a.province);
    if (capacity <= 0) return 0;
    int men = 0;
    for (const auto& [oid, o] : s.armies)
        if (o.province == a.province && o.owner == a.owner) men += o.men();
    const int room = men <= 0 ? 1000 : static_cast<int>(std::min<std::int64_t>(1000, static_cast<std::int64_t>(capacity) * 1000 / men));
    return room * city_integrity(s, a.province) / 1000;
}

bool city_can_refit(const GameState& s, const Army& a) {
    if (s.war_city_config.town_development <= 0) return false;
    const world::ProvinceState* p = s.campaign.state(a.province);
    if (!p || holder_of(*p) != a.owner) return false;
    if (!is_capital_of_someone(s, a.province) && whole_development(s, a.province) < s.war_city_config.town_development) return false;
    return city_integrity(s, a.province) >= s.war_city_config.refit_integrity;
}

int war_morale_permille(const GameState& s, const WarRules& r, const Army& a) {
    if (!r.enabled) return 1000;
    std::int64_t factor = 1000;
    const int shelter = city_shelter(s, r, a);
    factor += static_cast<std::int64_t>(r.city_morale - 1000) * shelter / 1000;
    const auto crown = s.crowns.find(a.owner);
    if (crown != s.crowns.end()) {
        const CrownState& c = crown->second;
        const world::Nation* n = s.campaign.nation(a.owner);
        const bool in_capital = n && n->capital == a.province;
        if (in_capital && c.decision == "stay" && c.stay_until > s.today) factor = factor * r.crown_stay_morale / 1000;
        // 0: never (serial days before 1970 are negative).
        if ((in_capital && c.decision == "fled") || (c.coordination_until != 0 && c.coordination_until > s.today)) factor = factor * r.crown_flee_morale / 1000;
    }
    return static_cast<int>(factor);
}

int siege_pace_permille(const WarRules& r, int harshness, int cold, int heat, int fatigue_level) {
    std::int64_t pace = 1000000 / std::max(1000, harshness);
    pace -= static_cast<std::int64_t>(std::max(0, cold)) * r.siege_cold_pace / 1000;
    pace -= static_cast<std::int64_t>(std::max(0, heat)) * r.siege_heat_pace / 1000;
    pace = pace * (1000 - static_cast<std::int64_t>(r.siege_tired_pace) * std::clamp(fatigue_level, 0, kFatigueMax) / kFatigueMax) / 1000;
    return static_cast<int>(std::clamp<std::int64_t>(pace, r.siege_min_pace, 1000));
}

int siege_pace_today(const GameState& s, const MilitaryRules& r, const MovementGraph& g, const std::string& province, const std::string& besieger) {
    if (!r.war.enabled || !g.time_model()) return 1000;
    const int here = g.index(province);
    if (here < 0) return 1000;
    const LegTimeModel& model = *g.time_model();
    const ThermalDay t = model.thermal_day(here, -1, s.today);
    std::int64_t tired = 0, men = 0;
    for (const auto& [id, a] : s.armies)
        if (a.owner == besieger && a.province == province && !a.retreating) {
            tired += static_cast<std::int64_t>(a.fatigue.level) * a.men();
            men += a.men();
        }
    const int fatigue = men > 0 ? static_cast<int>(tired / men) : 0;
    std::int64_t pace = siege_pace_permille(r.war, model.harshness_permille(here, s.today), cold_severity(r.exposure, t.low), heat_severity(r.exposure, t.high), fatigue);
    // The ruler among the defenders, or gone from them.
    if (const world::ProvinceState* p = s.campaign.state(province); p && !p->owner.empty()) {
        if (const auto crown = s.crowns.find(p->owner); crown != s.crowns.end()) {
            const world::Nation* n = s.campaign.nation(p->owner);
            if (n && n->capital == province) {
                if (crown->second.decision == "stay" && crown->second.stay_until > s.today) pace = pace * r.war.crown_stay_pace / 1000;
                else if (crown->second.decision == "fled") pace = pace * r.war.crown_flee_pace / 1000;
            }
        }
    }
    return static_cast<int>(pace);
}

// --- scorched earth -------------------------------------------------------------------------------------

int max_scorch_level(const GameState& s, const WarRules& r, const std::string& province) {
    return urban_class(s, r, province) == UrbanClass::None ? std::min(4, r.scorch_rural_max) : 4;
}

std::int64_t scorch_cost(const GameState& s, const WarRules& r, const std::string& province, int level) {
    if (level < 1 || level > 4) return 0;
    return static_cast<std::int64_t>(std::max(1, development_of(s, province))) * r.scorch_cost_per_development[level - 1];
}

ActionResult can_order_scorch(const GameState& s, const MilitaryRules& m, const std::string& tag, const std::string& province, int level) {
    const WarRules& r = m.war;
    if (!r.enabled) return {false, "non previsto da queste regole"};
    const world::ProvinceState* p = s.campaign.state(province);
    if (!p || p->owner != tag) return {false, "solo il proprietario può ordinarla"};
    if (holder_of(*p) != tag) return {false, "la provincia è già in mano nemica"};
    if (level < 1 || level > 4) return {false, "livello sconosciuto"};
    if (level > max_scorch_level(s, r, province)) return {false, "qui non c'è una città da radere al suolo: al massimo il livello " + std::to_string(max_scorch_level(s, r, province))};
    if (enemies_of(s, tag).empty()) return {false, "solo durante una guerra"};
    if (const auto c = s.cities.find(province); c != s.cities.end() && c->second.order_level != 0) return {false, "un ordine è già in corso"};
    if (level == 1 && total_stock(s, province) <= 0) return {false, "non ci sono scorte da mettere in salvo"};
    // Is there still time?
    if (const auto o = s.occupations.find(province); o != s.occupations.end()) {
        if (o->second.fortified) {
            if (o->second.progress >= r.scorch_late_progress) return {false, "troppo tardi: la città sta per cadere"};
        } else if (m.occupation_days - o->second.days < r.scorch_days[level - 1]) {
            return {false, "troppo tardi: il nemico la prenderà prima che l'ordine sia eseguito"};
        }
    }
    const std::int64_t cost = scorch_cost(s, r, province, level);
    if (treasury_account(s, tag) < cost) return {false, "servono " + format_money(cost) + " ducati di conto"};
    return {true, {}};
}

ActionResult order_scorch(GameState& s, const MilitaryRules& m, const std::string& tag, const std::string& province, int level, bool record) {
    if (auto check = can_order_scorch(s, m, tag, province, level); !check.ok) return check;
    CityState& c = s.cities[province];
    c.order_level = level;
    c.order_ready = s.today + m.war.scorch_days[level - 1];
    c.order_by = tag;
    if (record) s.log.push_back({s.today, "scorch_ordered", tag, "ordine di terra bruciata (livello " + std::to_string(level) + ") a " + province});
    return {true, {}};
}

ActionResult cancel_scorch(GameState& s, const std::string& tag, const std::string& province, bool record) {
    const auto c = s.cities.find(province);
    if (c == s.cities.end() || c->second.order_level == 0 || c->second.order_by != tag) return {false, "nessun ordine da revocare"};
    c->second.order_level = 0;
    c->second.order_ready = 0;
    if (record) s.log.push_back({s.today, "scorch_cancelled", tag, "ordine di terra bruciata revocato a " + province});
    return {true, {}};
}

namespace {

// Level 1: the stock goes where the state still holds, in the same market: nothing made, nothing burnt.
std::int64_t evacuate(GameState& s, const WarRules& r, const std::string& province, const std::string& tag) {
    const auto pg = s.province_goods.find(province);
    if (pg == s.province_goods.end()) return 0;
    std::string refuge;
    for (const auto& [id, other] : s.province_goods) {
        if (id == province || other.market != pg->second.market) continue;
        const world::ProvinceState* p = s.campaign.state(id);
        if (!p || p->owner != tag || holder_of(*p) != tag || s.occupations.count(id)) continue;
        refuge = id;
        break;
    }
    if (refuge.empty()) return 0;
    ProvinceGoods& to = s.province_goods.at(refuge);
    std::int64_t moved = 0;
    for (auto& [good, f] : pg->second.goods) {
        const std::int64_t share = f.stock * r.scorch_evacuate / 1000;
        if (share <= 0) continue;
        f.stock -= share;
        f.foraged += share;
        GoodFlow& g = to.goods[good];
        g.stock += share;
        g.foraged -= share;  // the opposite of an outflow, so the goods equation holds on both sides
        moved += share;
    }
    return moved;
}

void carry_out(GameState& s, const WarRules& r, const std::string& province, CityState& c) {
    const int level = c.order_level, i = level - 1;
    const std::string tag = c.order_by;
    c.order_level = 0;
    c.order_ready = 0;
    // A peace came first: nobody burns what is no longer threatened.
    if (enemies_of(s, tag).empty()) {
        s.log.push_back({s.today, "scorch_cancelled", tag, "con la pace decade l'ordine di terra bruciata a " + province});
        return;
    }
    // The order is the owner's, and only while it holds the place.
    const world::ProvinceState* p = s.campaign.state(province);
    if (!p || p->owner != tag || holder_of(*p) != tag) {
        s.log.push_back({s.today, "scorch_too_late", tag, province + " è caduta prima che l'ordine fosse eseguito: il nemico trova tutto"});
        ++s.ai_diagnostics["war:scorch_overtaken"];
        return;
    }
    if (level == 1) c.evacuated_stock += evacuate(s, r, province, tag);
    if (const auto pg = s.province_goods.find(province); pg != s.province_goods.end())
        for (auto& [good, f] : pg->second.goods) {
            const std::int64_t burnt = f.stock * r.scorch_stock[i] / 1000;
            f.stock -= burnt;
            f.spoiled += burnt;
            c.destroyed_stock += burnt;
        }
    c.integrity = std::max(0, c.integrity - r.scorch_integrity[i]);
    c.level = std::max(c.level, level);
    c.devastated_on = s.today;
    c.devastated_by = tag;
    if (const auto pe = s.provinces.find(province); pe != s.provinces.end() && r.scorch_development[i] > 0) {
        const int before = pe->second.development;
        const int lost = std::min(before - 1, std::max(1, before * r.scorch_development[i] / 1000));
        if (lost > 0) {
            pe->second.development = before - lost;
            c.development_lost += lost;
            record_province_change(s, province, {s.today, "development", before, pe->second.development, {}, {}});
        }
    }
    s.war_due[tag] += static_cast<std::int64_t>(std::max(1, whole_development(s, province))) * r.scorch_cost_per_development[i];
    if (const auto ce = s.countries.find(tag); ce != s.countries.end()) ce->second.stability -= r.scorch_stability[i];
    s.changes.owners = true;
    s.log.push_back({s.today, "scorched", tag, province + ": terra bruciata di livello " + std::to_string(level) + " eseguita da " + name_of(s, tag)});
    ++s.ai_diagnostics["war:scorch_level_" + std::to_string(level)];
}

// A garrison eats the grain of its city, burns its wood, and wears down faster when they are gone. Its men are not an
// army on the march: no exposure of E4.3, and its losses stay those of the siege.
void feed_garrisons(GameState& s, const MilitaryRules& m, const MovementGraph& g) {
    const WarRules& r = m.war;
    for (auto& [province, o] : s.occupations) {
        if (!o.fortified) continue;
        const std::int64_t men = garrison_of(s, m, province);
        o.famine = false;
        o.wear = 1000;
        const auto pg = s.province_goods.find(province);
        if (pg == s.province_goods.end()) continue;  // no goods simulated: the blockade's clock of the rules
        const std::int64_t ration = r.garrison_ration_per_1000 * men / 1000;
        if (auto grain = pg->second.goods.find("grain"); grain != pg->second.goods.end()) {
            const std::int64_t eaten = std::min(ration, grain->second.stock);
            grain->second.stock -= eaten;
            grain->second.foraged += eaten;
            o.famine = eaten < ration;
        }
        const int here = g.time_model() ? g.index(province) : -1;
        if (here >= 0) {
            const int cold = cold_severity(m.exposure, g.time_model()->thermal_day(here, -1, s.today).low);
            if (cold > 0) {
                const std::int64_t fuel = r.garrison_fuel_per_1000 * men / 1000 * cold / 1000;
                std::int64_t burnt = 0;
                if (auto wood = pg->second.goods.find("wood"); wood != pg->second.goods.end()) {
                    burnt = std::min(fuel, wood->second.stock);
                    wood->second.stock -= burnt;
                    wood->second.foraged += burnt;
                }
                if (fuel > 0 && burnt < fuel) o.wear = static_cast<int>(1000 + static_cast<std::int64_t>(r.garrison_cold_wear) * cold / 1000 * (fuel - burnt) / fuel);
            }
        }
    }
}

// Slowly by itself, faster with money and wood, only under its owner, not while enemies are at the gates.
void rebuild(GameState& s, const WarRules& r) {
    for (auto it = s.cities.begin(); it != s.cities.end();) {
        CityState& c = it->second;
        const std::string& id = it->first;
        const world::ProvinceState* p = s.campaign.state(id);
        const bool hurt = c.integrity < 1000 || c.development_lost > 0;
        if (hurt && p && !p->owner.empty() && holder_of(*p) == p->owner && !s.occupations.count(id)) {
            int gain = r.rebuild_monthly;
            if (c.invest) {
                const std::int64_t cost = static_cast<std::int64_t>(whole_development(s, id)) * r.rebuild_cost_per_development;
                const std::int64_t wood = static_cast<std::int64_t>(whole_development(s, id)) * r.rebuild_wood_per_development;
                std::int64_t got = 0;
                const auto pg = s.province_goods.find(id);
                bool no_goods = pg == s.province_goods.end();
                if (!no_goods) {
                    if (auto f = pg->second.goods.find("wood"); f != pg->second.goods.end()) {
                        got = std::min(wood, f->second.stock);
                        f->second.stock -= got;
                        f->second.foraged += got;
                    } else {
                        no_goods = true;
                    }
                }
                if (treasury_account(s, p->owner) > cost && (no_goods || got * 2 >= wood)) {
                    s.war_due[p->owner] += cost;
                    c.spent_rebuilding += cost;
                    gain = r.rebuild_invest_monthly;
                }
            }
            const int before = c.integrity;
            c.integrity = std::min(1000, c.integrity + gain);
            // The development comes back with the structures, in step: what is left to give over what is left to rebuild,
            // rounded down: the last of it comes with the last of the walls.
            if (c.development_lost > 0) {
                const int missing = std::max(1, 1000 - before);
                const int back = c.integrity >= 1000 ? c.development_lost : c.development_lost * (c.integrity - before) / missing;
                if (back > 0) {
                    const auto pe = s.provinces.find(id);
                    if (pe != s.provinces.end()) {
                        const int was = pe->second.development;
                        pe->second.development += back;
                        record_province_change(s, id, {s.today, "development", was, pe->second.development, {}, {}});
                    }
                    c.development_lost -= back;
                }
            }
        }
        if (c.integrity >= 1000 && c.development_lost == 0) c.level = 0;
        // Whole again and with nothing ordered: nothing left to remember.
        it = c.integrity >= 1000 && c.development_lost == 0 && c.order_level == 0 && !c.invest ? s.cities.erase(it) : std::next(it);
    }
}

// An army in a city its state holds takes what it can of what is there, and pays for it.
void top_up_in_cities(GameState& s, const MilitaryRules& m) {
    const WarRules& r = m.war;
    for (auto& [id, a] : s.armies) {
        if (a.battle != 0 || a.retreating || a.moving() || a.regiments.empty()) continue;
        if (city_shelter(s, r, a) <= 0) continue;
        const world::ProvinceState* p = s.campaign.state(a.province);
        if (!p || p->owner == a.owner) continue;  // at home it has its supply lines: this is for a conquered place
        const std::int64_t wanted = m.campaign.ration_per_1000 * a.men() / 1000 * r.city_provisions_months / 1000 - a.campaign.provisions;
        if (wanted <= 0 || treasury_account(s, a.owner) <= 0) continue;
        const GoodsBought bought = buy_goods_for_army(s, m, a, "grain", wanted, true);
        if (bought.total <= 0) continue;
        a.campaign.provisions += bought.total;
        const std::int64_t price = m.campaign.price_grain;
        s.war_due[a.owner] += bought.total * price / 1000000;
        ++s.ai_diagnostics["war:armies_supplied_in_cities"];
        if (CampaignDiagnostics* d = s.campaign_diagnostics.get()) d->provisions_bought += bought.total;
    }
}

// How much of its realm a state has already burnt.
int burnt_share(const GameState& s, const std::string& tag) {
    int lost = 0;
    for (const auto& [id, c] : s.cities)
        if (c.devastated_by == tag) lost += c.development_lost;
    return lost;
}

// The AI: only a state losing badly; only where an enemy really stands; one order a month; within a limit it never exceeds.
void ai_scorched_earth(GameState& s, const MilitaryRules& m) {
    const WarRules& r = m.war;
    for (const auto& [tag, c] : s.countries) {
        if (tag == s.player || enemies_of(s, tag).empty()) continue;
        int worst = 0;
        for (const std::string& e : enemies_of(s, tag)) worst = std::min(worst, negotiating_score(s, m, tag, e).total);
        if (worst > r.ai_scorch_score) continue;
        const std::int64_t reserve = c.last_month.expenses() * r.ai_scorch_reserve_months / 1000;
        if (treasury_account(s, tag) < reserve) {
            ++s.ai_diagnostics["war:scorch_refused_treasury"];
            continue;
        }
        const int realm = std::max(1, realm_development(s, tag));
        const int allowance = realm * r.ai_scorch_max_share / 1000 - burnt_share(s, tag);
        std::string where;
        int level = 0;
        std::int64_t most = -1;
        for (const auto& [id, p] : s.campaign.provinces) {
            if (p.owner != tag || holder_of(p) != tag) continue;
            std::int64_t enemy_men = 0, own_men = 0;
            for (const auto& [aid, a] : s.armies) {
                if (a.province != id || a.retreating) continue;
                if (a.owner == tag) own_men += a.men();
                else if (at_war(s, a.owner, tag)) enemy_men += a.men();
            }
            // And those coming: an order takes time, and once they stand there it is often too late.
            for (const auto& [aid, a] : s.armies)
                if (a.province != id && !a.retreating && (a.order.destination == id || a.order.next == id) && at_war(s, a.owner, tag)) enemy_men += a.men();
            // An invader too small, or its own army there to fight it: no reason to burn anything.
            if (enemy_men < r.ai_scorch_enemy_men || own_men * 2 >= enemy_men) continue;
            const std::int64_t stock = total_stock(s, id);
            if (stock <= 0 || stock <= most) continue;
            const bool capital = is_capital_of_someone(s, id);
            int want = worst <= r.ai_scorch_score * 2 ? 3 : 1;
            if (capital) want = 1;  // its own capital is what it is fighting for
            want = std::min(want, max_scorch_level(s, r, id));
            const int dev = development_of(s, id);
            // The most it may, as far as its limit and the time left allow.
            for (; want > 0; --want)
                if (dev * r.scorch_development[want - 1] / 1000 <= allowance && can_order_scorch(s, m, tag, id, want).ok) break;
            if (want == 0) continue;
            most = stock;
            where = id;
            level = want;
        }
        if (!where.empty() && order_scorch(s, m, tag, where, level, false).ok) ++s.ai_diagnostics["war:scorch_orders"];
    }
}

}  // namespace

RebuildView rebuild_view(const GameState& s, const WarRules& r, const std::string& province) {
    RebuildView v;
    v.integrity = city_integrity(s, province);
    const auto c = s.cities.find(province);
    v.invest = c != s.cities.end() && c->second.invest;
    v.monthly_cost = static_cast<std::int64_t>(whole_development(s, province)) * r.rebuild_cost_per_development;
    const world::ProvinceState* p = s.campaign.state(province);
    v.can_rebuild = p && holder_of(*p) == p->owner && !s.occupations.count(province);
    v.per_month = v.can_rebuild ? (v.invest ? r.rebuild_invest_monthly : r.rebuild_monthly) : 0;
    if (v.per_month > 0) v.months_left = (1000 - v.integrity + v.per_month - 1) / v.per_month;
    return v;
}

ActionResult set_rebuild_investment(GameState& s, const std::string& tag, const std::string& province, bool invest) {
    const world::ProvinceState* p = s.campaign.state(province);
    if (!p || p->owner != tag) return {false, "solo il proprietario può ricostruirla"};
    const auto c = s.cities.find(province);
    if (c == s.cities.end() || (c->second.integrity >= 1000 && c->second.development_lost == 0)) return {false, "non c'è nulla da ricostruire"};
    c->second.invest = invest;
    return {true, {}};
}

void install_war_city(Simulation& simulation, const MilitaryRules& rules, std::shared_ptr<const MovementGraph> graph) {
    if (!rules.war.enabled) return;
    simulation.state().war_city_config.town_development = rules.war.town_development;
    simulation.state().war_city_config.refit_integrity = rules.war.city_refit_integrity;
    simulation.add_system("war_city", Phase::Monthly, [rules, graph](GameState& s, Rng&) {
        if (graph) feed_garrisons(s, rules, *graph);
        rebuild(s, rules.war);  // first: what burns today does not start rebuilding today
        for (auto& [id, c] : s.cities)
            if (c.order_level != 0 && c.order_ready <= s.today) carry_out(s, rules.war, id, c);
        top_up_in_cities(s, rules);
        ai_scorched_earth(s, rules);
    });
}

}  // namespace aeternum::sim

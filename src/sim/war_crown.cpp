#include "sim/war_crown.hpp"

#include <algorithm>
#include <vector>

#include "sim/currency.hpp"
#include "sim/date.hpp"
#include "sim/economy.hpp"
#include "sim/succession.hpp"
#include "sim/war_city.hpp"

namespace aeternum::sim {

namespace {

const std::string& holder_of(const world::ProvinceState& p) { return p.controller.empty() ? p.owner : p.controller; }

std::string name_of(const GameState& s, const std::string& tag) {
    const world::Nation* n = s.campaign.nation(tag);
    return n ? n->name : tag;
}

void change_legitimacy(GameState& s, const std::string& tag, int by) {
    if (const auto p = s.polities.find(tag); p != s.polities.end()) p->second.legitimacy = std::clamp(p->second.legitimacy + by, 0, 1000);
}

std::uint64_t current_ruler(const GameState& s, const std::string& tag) {
    const auto court = s.courts.find(tag);
    return court == s.courts.end() ? 0 : court->second.ruler;
}

// The court leaves: it costs what the ruler's going always costs, whatever the reason.
void court_on_the_road(GameState& s, const WarRules& r, const std::string& tag, const std::string& refuge, int days) {
    CrownState& c = s.crowns[tag];
    c.decision = "fled";
    c.decided_on = s.today;
    c.seat = refuge;
    c.seat_arrival = s.today + std::max(1, days);
    c.stay_until = 0;
    c.coordination_until = s.today + std::max(1, days) + r.crown_coordination_days;
    change_legitimacy(s, tag, -r.crown_flee_legitimacy);
    if (const auto ce = s.countries.find(tag); ce != s.countries.end()) ce->second.stability -= r.crown_flee_stability;
}

}  // namespace

std::int64_t pay_between_states(GameState& s, const std::string& payer, const std::string& payee, std::int64_t amount, const char* cause) {
    const auto from = s.countries.find(payer);
    const auto to = s.countries.find(payee);
    if (from == s.countries.end() || to == s.countries.end() || amount <= 0) return 0;
    const std::int64_t asked = to_national(s, payer, amount);
    const std::int64_t paid = std::min(std::max<std::int64_t>(0, from->second.treasury), asked);
    if (paid <= 0 || asked <= 0) return 0;
    const std::int64_t in_account = amount * paid / asked;
    const std::int64_t received = to_national(s, payee, in_account);
    from->second.treasury -= paid;
    to->second.treasury += received;
    trace_treasury(s, from->second, cause, -paid);
    trace_treasury(s, to->second, cause, received);
    return in_account;
}

bool crown_applies(const GameState& s, const std::string& tag) {
    const std::uint64_t ruler = current_ruler(s, tag);
    if (ruler == 0) return false;
    const auto c = s.characters.find(ruler);
    if (c == s.characters.end() || !c->second.alive()) return false;
    if (union_of(s, tag)) return false;  // E4.5.1: its sovereign reigns from elsewhere: the fall of this capital does not reach that person
    const world::Nation* n = s.campaign.nation(tag);
    return n && !n->capital.empty();
}

bool ruler_in_captivity(const GameState& s, const std::string& tag) {
    const std::uint64_t ruler = current_ruler(s, tag);
    return ruler != 0 && s.prisoners.count(ruler) > 0;
}

bool crown_threatened(const GameState& s, const MilitaryRules& r, const std::string& tag) {
    if (!crown_applies(s, tag)) return false;
    const world::Nation* n = s.campaign.nation(tag);
    const auto o = s.occupations.find(n->capital);
    return o != s.occupations.end() && o->second.fortified && o->second.tag != tag && o->second.progress >= r.war.crown_threat_progress;
}

std::string crown_refuge(const GameState& s, const MilitaryRules& r, const MovementGraph& g, const std::string& tag, int* days) {
    const world::Nation* n = s.campaign.nation(tag);
    if (!n || n->capital.empty()) return {};
    const auto friendly = [&](int v) {
        const world::ProvinceState* p = s.campaign.state(g.id(v));
        return p && holder_of(*p) == tag;
    };
    const auto safe = [&](int v) {
        const std::string& id = g.id(v);
        const world::ProvinceState* p = s.campaign.state(id);
        if (!p || p->owner != tag || holder_of(*p) != tag || id == n->capital || s.occupations.count(id)) return false;
        for (const auto& [aid, a] : s.armies)
            if (a.province == id && !a.retreating && at_war(s, a.owner, tag)) return false;
        return true;
    };
    constexpr double kCourtKmPerDay = 20;  // the marching speed of the rules' infantry: no faster than an army
    const PathResult route = g.nearest(n->capital, kCourtKmPerDay, friendly, safe, r.war.crown_max_flight_days, s.today + 1);
    if (!route.found || route.provinces.empty()) return {};
    if (days) *days = route.days;
    return route.provinces.back();
}

ActionResult can_stay_in_capital(const GameState& s, const MilitaryRules& r, const std::string& tag) {
    if (!r.war.enabled) return {false, "non previsto da queste regole"};
    if (!crown_applies(s, tag)) return {false, "questo Stato non ha un sovrano individuale"};
    if (ruler_in_captivity(s, tag)) return {false, "il sovrano è prigioniero"};
    if (!crown_threatened(s, r, tag)) return {false, "la capitale non è minacciata"};
    if (const auto c = s.crowns.find(tag); c != s.crowns.end() && !c->second.decision.empty()) return {false, "il sovrano ha già scelto"};
    return {true, {}};
}

ActionResult stay_in_capital(GameState& s, const MilitaryRules& r, const std::string& tag, bool record) {
    if (auto check = can_stay_in_capital(s, r, tag); !check.ok) return check;
    CrownState& c = s.crowns[tag];
    c.decision = "stay";
    c.decided_on = s.today;
    c.stay_until = s.today + r.war.crown_stay_days;
    change_legitimacy(s, tag, r.war.crown_stay_legitimacy);
    if (record) s.log.push_back({s.today, "crown_stays", tag, s.characters.at(current_ruler(s, tag)).name + " resta nella capitale assediata"});
    return {true, {}};
}

ActionResult can_flee_capital(const GameState& s, const MilitaryRules& r, const MovementGraph& g, const std::string& tag) {
    if (!r.war.enabled) return {false, "non previsto da queste regole"};
    if (!crown_applies(s, tag)) return {false, "questo Stato non ha un sovrano individuale"};
    if (ruler_in_captivity(s, tag)) return {false, "il sovrano è prigioniero"};
    if (!crown_threatened(s, r, tag)) return {false, "la capitale non è minacciata"};
    if (const auto c = s.crowns.find(tag); c != s.crowns.end() && c->second.decision == "fled") return {false, "la corte è già partita"};
    const world::Nation* n = s.campaign.nation(tag);
    if (const auto o = s.occupations.find(n->capital); o != s.occupations.end() && o->second.progress >= r.war.crown_flee_closed_progress) return {false, "la città è ormai chiusa: non si esce"};
    if (crown_refuge(s, r, g, tag).empty()) return {false, "nessun luogo sicuro raggiungibile da terre amiche"};
    return {true, {}};
}

ActionResult flee_capital(GameState& s, const MilitaryRules& r, const MovementGraph& g, const std::string& tag, bool record) {
    if (auto check = can_flee_capital(s, r, g, tag); !check.ok) return check;
    int days = 0;
    const std::string refuge = crown_refuge(s, r, g, tag, &days);
    court_on_the_road(s, r.war, tag, refuge, days);
    if (record) s.log.push_back({s.today, "crown_flees", tag, s.characters.at(current_ruler(s, tag)).name + " lascia la capitale: la corte va a " + refuge});
    return {true, {}};
}

int crown_stay_score(const WarRules& r, const CrownWeighing& w) {
    if (!w.refuge) return r.crown_ai_no_refuge;  // there is nowhere to go
    int score = w.temper;
    score -= r.crown_ai_fall_weight * std::clamp(w.fall, 0, 1000) / 1000;
    score += w.relief ? r.crown_ai_relief_weight : 0;
    score += w.adult_heir ? r.crown_ai_heir_weight : -r.crown_ai_heir_weight;  // with no heir the dynasty goes with the ruler
    score += r.crown_ai_legitimacy_weight * (std::clamp(w.legitimacy, 0, 1000) - 500) / 500;
    return score;
}

CrownWeighing weigh_crown(const GameState& s, const MilitaryRules& r, const MovementGraph& g, const std::string& tag) {
    CrownWeighing w;
    const world::Nation* n = s.campaign.nation(tag);
    w.refuge = !crown_refuge(s, r, g, tag).empty();
    if (const auto p = s.polities.find(tag); p != s.polities.end()) w.legitimacy = p->second.legitimacy;
    int besiegers = 0;
    if (n) {
        if (const auto view = siege_view(s, r, n->capital)) {
            besiegers = view->besiegers;
            if (view->days_left > 0) w.fall = static_cast<int>(std::clamp<std::int64_t>(1000 - static_cast<std::int64_t>(view->days_left) * 1000 / 365, 0, 1000));
        }
    }
    int relief_men = 0;
    for (const auto& [id, a] : s.armies) {
        if (a.retreating || !n || a.province == n->capital) continue;
        if (a.owner == tag || access_relation_of(s, r, a.owner, tag)) relief_men += a.men();
    }
    w.relief = relief_men * 2 >= besiegers && relief_men > 0;
    if (const auto court = s.courts.find(tag); court != s.courts.end() && court->second.heir != 0)
        if (const auto h = s.characters.find(court->second.heir); h != s.characters.end() && h->second.alive()) w.adult_heir = (s.today - h->second.birth) / 365 >= r.war.crown_adult_age;
    // Rulers are not all alike: from the seed, and from what its traits already say of its nerve.
    const std::uint64_t ruler = current_ruler(s, tag);
    Rng temper = Rng::stream(s.seed, "crown_temper:" + std::to_string(ruler), 0);
    w.temper = temper.range(-r.war.crown_ai_temper, r.war.crown_ai_temper);
    return w;
}

const char* crown_fate_name(CrownFate fate) {
    switch (fate) {
        case CrownFate::Escaped: return "fuga";
        case CrownFate::Captured: return "cattura";
        case CrownFate::Died: return "morte";
    }
    return "?";
}

int crown_escape_chance(const WarRules& r, const CrownFall& f) {
    int chance = r.crown_fall_escape_base;
    if (f.blockade_days > 365) chance -= r.crown_fall_escape_blockade;
    if (!f.refuge) chance -= r.crown_fall_escape_no_refuge;
    return std::clamp(chance, 0, 1000);
}

int crown_death_chance(const WarRules& r, const CrownFall& f) { return r.crown_fall_death + (f.surrendered ? 0 : r.crown_fall_death_stormed); }

CrownFate crown_fate_from(const WarRules& r, const CrownFall& f, int escape_roll, int death_roll) {
    if (escape_roll < crown_escape_chance(r, f)) return CrownFate::Escaped;
    return death_roll < crown_death_chance(r, f) ? CrownFate::Died : CrownFate::Captured;
}

void release_prisoner(GameState& s, std::uint64_t character) {
    const auto p = s.prisoners.find(character);
    if (p == s.prisoners.end()) return;
    const std::string nation = p->second.nation;
    s.prisoners.erase(p);
    if (const auto crown = s.crowns.find(nation); crown != s.crowns.end()) {
        const auto court = s.courts.find(nation);
        if (court != s.courts.end() && court->second.ruler == character) {
            crown->second.regency = false;
            crown->second.regent = 0;
        }
    }
    if (const auto c = s.characters.find(character); c != s.characters.end())
        s.log.push_back({s.today, "prisoner_freed", nation, c->second.name + " è libero e torna a corte"});
}

ActionResult can_ransom(const GameState& s, const std::string& payer, std::uint64_t character) {
    const auto p = s.prisoners.find(character);
    if (p == s.prisoners.end()) return {false, "non è prigioniero"};
    if (p->second.nation != payer) return {false, "non è un sovrano di questo Stato"};
    if (at_war(s, p->second.holder, payer)) return {false, "in guerra il riscatto passa dal trattato di pace"};
    if (treasury_account(s, payer) < p->second.ransom) return {false, "servono " + format_money(p->second.ransom) + " ducati di conto"};
    return {true, {}};
}

ActionResult ransom_prisoner(GameState& s, const std::string& payer, std::uint64_t character, bool record) {
    if (auto check = can_ransom(s, payer, character); !check.ok) return check;
    const Prisoner p = s.prisoners.at(character);
    (void)pay_between_states(s, payer, p.holder, p.ransom, "ransom");
    if (record) s.diplomatic_history.push_back({s.today, "ransom", payer, p.holder, "riscatto di " + format_money(p.ransom) + " ducati"});
    release_prisoner(s, character);
    return {true, {}};
}

namespace {

// The capitals that fell today, as sim/military.cpp saw them.
void capitals_that_fell(GameState& s, const MilitaryRules& m, const MovementGraph* g, const DynastyRules* dynasty) {
    const WarRules& r = m.war;
    for (const CapitalFall& fall : s.capital_falls) {
        const std::string& tag = fall.owner;
        if (!crown_applies(s, tag) || ruler_in_captivity(s, tag)) continue;
        CrownState& crown = s.crowns[tag];
        // Gone already, or never there: it has only lost its capital.
        if (crown.decision == "fled") continue;
        const std::uint64_t ruler = current_ruler(s, tag);
        std::string refuge;
        int days = 0;
        if (g) refuge = crown_refuge(s, m, *g, tag, &days);
        const CrownFall f{fall.surrendered, !refuge.empty(), fall.blockade_days};
        Rng rng = Rng::stream(s.seed, "crown_fall:" + tag, s.today);
        const int escape_roll = rng.range(0, 999), death_roll = rng.range(0, 999);
        CrownFate fate = crown_fate_from(r, f, escape_roll, death_roll);
        if (fate == CrownFate::Escaped && refuge.empty()) fate = CrownFate::Captured;
        const std::string name = s.characters.at(ruler).name;
        ++s.ai_diagnostics[std::string("crown:fate_") + crown_fate_name(fate)];
        crown.stay_until = 0;
        if (fate == CrownFate::Escaped) {
            court_on_the_road(s, r, tag, refuge, days);
            s.log.push_back({s.today, "crown_escaped", tag, name + " riesce a fuggire dalla capitale caduta e raggiunge " + refuge});
            continue;
        }
        crown.decision.clear();
        if (fate == CrownFate::Died) {
            s.log.push_back({s.today, "crown_died", tag, name + " muore nella caduta della capitale"});
            s.characters.at(ruler).death = s.today;
            if (dynasty) (void)succeed(s, *dynasty, tag, name + " è morto nella caduta della capitale");
            change_legitimacy(s, tag, -r.crown_captive_legitimacy);
            continue;
        }
        Prisoner p;
        p.character = ruler;
        p.nation = tag;
        p.holder = fall.by;
        p.since = s.today;
        p.ransom = static_cast<std::int64_t>(realm_development(s, tag)) * r.crown_ransom_per_development;
        s.prisoners[ruler] = p;
        change_legitimacy(s, tag, -r.crown_captive_legitimacy);
        // Who governs. An heir of age, if there is one; otherwise the council of a court, not a person invented for it.
        crown.regency = true;
        crown.regent = 0;
        if (const auto court = s.courts.find(tag); court != s.courts.end() && court->second.heir != 0)
            if (const auto h = s.characters.find(court->second.heir); h != s.characters.end() && h->second.alive() && (s.today - h->second.birth) / 365 >= r.crown_adult_age) crown.regent = court->second.heir;
        s.log.push_back({s.today, "crown_captured", tag, name + " è prigioniero di " + name_of(s, fall.by) + (crown.regent != 0 ? ": governa in reggenza " + s.characters.at(crown.regent).name : ": governa un consiglio di reggenza")});
    }
    s.capital_falls.clear();
}

void crown_months(GameState& s, const EconomyRules& economy, const MilitaryRules& m, const MovementGraph* g, const DynastyRules* dynasty) {
    const WarRules& r = m.war;
    // The courts that can go home, and the road's end.
    for (auto& [tag, c] : s.crowns) {
        if (c.seat_arrival != 0 && c.seat_arrival <= s.today) c.seat_arrival = 0;
        const world::Nation* n = s.campaign.nation(tag);
        if (!n || n->capital.empty()) continue;
        const world::ProvinceState* capital = s.campaign.state(n->capital);
        const bool safe_again = capital && holder_of(*capital) == tag && !s.occupations.count(n->capital);
        if (!safe_again) {
            // The refuge lost while the court was there, or on its way: it moves on, if it can.
            if (c.decision == "fled" && !c.seat.empty() && g) {
                const world::ProvinceState* seat = s.campaign.state(c.seat);
                if (!seat || holder_of(*seat) != tag) {
                    int days = 0;
                    const std::string next = crown_refuge(s, m, *g, tag, &days);
                    if (!next.empty()) {
                        c.seat = next;
                        c.seat_arrival = s.today + std::max(1, days);
                    }
                }
            }
            continue;
        }
        if (c.decision == "stay" || c.decision == "fled") {
            if (c.decision == "fled") s.log.push_back({s.today, "crown_returns", tag, "la corte torna nella capitale"});
            c.decision.clear();
            c.seat.clear();
            c.seat_arrival = 0;
            c.stay_until = 0;
        }
    }
    // The AI's choice, once, when the question arises.
    if (g)
        for (const auto& [tag, country] : s.countries) {
            if (tag == s.player || !crown_threatened(s, m, tag)) continue;
            if (const auto c = s.crowns.find(tag); c != s.crowns.end() && !c->second.decision.empty()) continue;
            const CrownWeighing w = weigh_crown(s, m, *g, tag);
            const int score = crown_stay_score(r, w);
            s.ai_diagnostics[score > 0 ? "crown:ai_stays" : "crown:ai_flees"] += 1;
            if (score > 0 || !flee_capital(s, m, *g, tag, false).ok) (void)stay_in_capital(s, m, tag, false);
        }
    // Prisoners: their year, the court's patience, a ransom.
    std::vector<std::uint64_t> ids;
    for (const auto& [id, p] : s.prisoners) ids.push_back(id);
    const bool january = s.date().month == 1;
    for (const std::uint64_t id : ids) {
        const Prisoner p = s.prisoners.at(id);
        const auto ch = s.characters.find(id);
        if (ch == s.characters.end() || !ch->second.alive()) {
            s.prisoners.erase(id);
            if (const auto c = s.crowns.find(p.nation); c != s.crowns.end()) c->second.regency = false;
            continue;
        }
        if (provinces_held(s, p.holder) == 0) {
            release_prisoner(s, id);
            continue;
        }
        const bool still_ruler = current_ruler(s, p.nation) == id;
        if (january) {
            Rng rng = Rng::stream(s.seed, "captivity:" + std::to_string(id), s.date().year);
            if (rng.range(0, 999) < r.crown_prison_death_yearly) {
                const std::string name = ch->second.name;
                ch->second.death = s.today;
                s.prisoners.erase(id);
                ++s.ai_diagnostics["crown:died_in_captivity"];
                s.log.push_back({s.today, "crown_died_captive", p.nation, name + " muore in prigionia"});
                if (still_ruler && dynasty) (void)succeed(s, *dynasty, p.nation, name + " è morto in prigionia");
                if (const auto c = s.crowns.find(p.nation); c != s.crowns.end()) {
                    c->second.regency = false;
                    c->second.regent = 0;
                }
                continue;
            }
        }
        if (p.nation == s.player) continue;  // the player decides its own
        const auto c = s.countries.find(p.nation);
        if (c == s.countries.end()) continue;
        // The AI pays when it can and it is worth it, and otherwise a long captivity with an heir of age ends in a new reign.
        const std::int64_t most = c->second.last_month.income() * r.crown_ai_ransom_months;
        if (still_ruler && p.ransom <= most && can_ransom(s, p.nation, id).ok) {
            (void)ransom_prisoner(s, p.nation, id, false);
            ++s.ai_diagnostics["crown:ransoms_paid"];
            continue;
        }
        if (still_ruler && dynasty && s.today - p.since >= r.crown_proclaim_months * 30) {
            const auto crown = s.crowns.find(p.nation);
            if (crown != s.crowns.end() && crown->second.regent != 0) {
                const bool by_abdication = m.war.active() && dynasty->succession.enabled && force_abdication(s, p.nation, ch->second.name + " resta prigioniero: la corte proclama il successore", "captivity").ok;
                if (!by_abdication) (void)succeed(s, *dynasty, p.nation, ch->second.name + " resta prigioniero: la corte proclama il successore", true);
                crown->second.regency = false;
                crown->second.regent = 0;
                ++s.ai_diagnostics["crown:proclaimed"];
            }
        }
    }
    (void)economy;
}

}  // namespace

void install_war_crown(Simulation& simulation, const EconomyRules& economy, const MilitaryRules& rules, std::shared_ptr<const MovementGraph> graph, std::shared_ptr<const DynastyRules> dynasty) {
    if (!rules.war.enabled) return;
    simulation.add_system("war_crown_fall", Phase::Daily, [rules, graph, dynasty](GameState& s, Rng&) {
        if (!s.capital_falls.empty()) capitals_that_fell(s, rules, graph.get(), dynasty.get());
    });
    simulation.add_system("war_crown", Phase::Monthly, [economy, rules, graph, dynasty](GameState& s, Rng&) { crown_months(s, economy, rules, graph.get(), dynasty.get()); });
}

}  // namespace aeternum::sim

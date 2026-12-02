#include "sim/war_goals.hpp"

#include <algorithm>

#include "sim/date.hpp"
#include "sim/succession.hpp"
#include "sim/war_city.hpp"
#include "sim/war_peace.hpp"

namespace aeternum::sim {

namespace {

std::string name_of(const GameState& s, const std::string& tag) {
    const world::Nation* n = s.campaign.nation(tag);
    return n ? n->name : tag;
}

bool ties_to(const world::ProvinceState& p, const std::string& id, const GameState& s, const std::string& tag) {
    const auto was = s.ceded_from.find(id);
    return std::find(p.claims.begin(), p.claims.end(), tag) != p.claims.end() || (was != s.ceded_from.end() && was->second == tag);
}

// The relation that binds a subject to its overlord, if any.
const world::Relation* bond_between(const GameState& s, const std::string& subject, const std::string& overlord) {
    for (const world::Relation& r : s.campaign.relations)
        if ((r.type == "vassal" || r.type == "tributary" || r.type == "personal_union") && r.a == subject && r.b == overlord) return &r;
    return nullptr;
}

// Everything that would forbid a declaration, except the bond a subject is rising against.
ActionResult free_to_declare(const GameState& s, const MilitaryRules& r, const std::string& from, const std::string& to, bool rising) {
    if (!rising) return can_declare_war(s, r, from, to);
    GameState const* state = &s;
    if (from.empty() || to.empty() || from == to) return {false, "serve un altro Stato"};
    if (provinces_held(*state, from) == 0 || provinces_held(*state, to) == 0) return {false, "entrambi gli Stati devono avere province"};
    if (at_war(*state, from, to)) return {false, "già in guerra"};
    for (const Truce& t : s.truces)
        if (t.until > s.today && ((t.a == from && t.b == to) || (t.a == to && t.b == from))) return {false, "tregua fino al " + format_it(from_serial(t.until))};
    return {true, {}};
}

}  // namespace

ActionResult can_declare_for(const GameState& s, const MilitaryRules& r, const std::string& from, const std::string& to, const std::string& goal, const std::string& for_state) {
    if (!r.war.enabled || !r.war.active()) return {false, "non previsto da queste regole"};
    const bool rising = goal == "independence" && (for_state.empty() || for_state == from) && bond_between(s, from, to);
    if (auto free = free_to_declare(s, r, from, to, rising); !free.ok) return free;
    if (goal == "territory" || goal == "reparations" || goal == "status_quo") return {true, {}};
    if (goal == "claim" || goal == "reconquest") {
        for (const auto& [id, p] : s.campaign.provinces) {
            if (p.owner != to) continue;
            const auto was = s.ceded_from.find(id);
            if (goal == "claim" && std::find(p.claims.begin(), p.claims.end(), from) != p.claims.end()) return {true, {}};
            if (goal == "reconquest" && was != s.ceded_from.end() && was->second == from) return {true, {}};
        }
        return {false, goal == "claim" ? "nessuna rivendicazione su terre di " + name_of(s, to) : name_of(s, to) + " non tiene province cedute da noi"};
    }
    if (goal == "vassalize") {
        for (const world::Relation& x : s.campaign.relations)
            if ((x.type == "vassal" || x.type == "tributary") && x.a == from) return {false, "chi è suddito non prende vassalli"};
        return {true, {}};
    }
    if (goal == "dynastic") {
        const auto court = s.courts.find(to);
        if (court == s.courts.end() || court->second.ruler == 0) return {false, name_of(s, to) + " non ha un trono da rivendicare"};
        if (court->second.law == "elective") return {false, "il trono di " + name_of(s, to) + " è elettivo"};
        if (const auto contest = s.contests.find(to); contest != s.contests.end() && contest->second.backer == from) return {true, {}};
        if (treaty_between(s, "royal_marriage", from, to) && court->second.heir == 0) return {true, {}};
        return {false, "serve un matrimonio tra le case e un trono senza erede, o un pretendente da sostenere"};
    }
    if (goal == "liberate") {
        if (for_state.empty() || for_state == from || for_state == to || !s.campaign.nation(for_state) || !s.countries.count(for_state)) return {false, "serve uno Stato da liberare"};
        for (const auto& [id, p] : s.campaign.provinces)
            if (p.owner == to && ties_to(p, id, s, for_state)) return {true, {}};
        return {false, name_of(s, to) + " non tiene terre di " + name_of(s, for_state)};
    }
    if (goal == "independence") {
        if (rising) return {true, {}};
        const std::string& subject = for_state.empty() ? from : for_state;
        if (subject == to) return {false, "uno Stato non si rende indipendente da se stesso"};
        for (const world::Relation& x : s.campaign.relations)
            if ((x.type == "vassal" || x.type == "tributary") && x.a == subject && x.b == to) return {true, {}};
        return {false, name_of(s, subject) + " non è suddito di " + name_of(s, to)};
    }
    if (goal == "ransom") {
        for (const auto& [id, p] : s.prisoners)
            if (p.holder == to && p.nation == from) return {true, {}};
        return {false, name_of(s, to) + " non tiene prigionieri nostri"};
    }
    return {false, "obiettivo sconosciuto: " + goal};
}

std::vector<WarGoalOption> war_goal_options(const GameState& s, const MilitaryRules& r, const std::string& from, const std::string& to) {
    std::vector<WarGoalOption> out;
    const auto add = [&](const std::string& goal, const std::string& for_state, const std::string& label) {
        WarGoalOption o;
        o.goal = goal;
        o.for_state = for_state;
        o.label = label;
        const ActionResult can = can_declare_for(s, r, from, to, goal, for_state);
        o.available = can.ok;
        o.why_not = can.reason;
        out.push_back(std::move(o));
    };
    add("territory", {}, "Conquista di province");
    add("claim", {}, "Rivendicazione di province");
    add("reconquest", {}, "Restituzione di territori perduti");
    add("reparations", {}, "Riparazioni economiche");
    add("vassalize", {}, "Vassallaggio");
    add("dynastic", {}, "Unione dinastica");
    add("ransom", {}, "Riscatto del sovrano prigioniero");
    add("status_quo", {}, "Nessuna pretesa: ritorno allo stato di prima");
    add("independence", {}, "Indipendenza dal nostro signore");
    for (const world::Relation& x : s.campaign.relations)
        if ((x.type == "vassal" || x.type == "tributary") && x.b == to && x.a != from) add("independence", x.a, "Indipendenza di " + name_of(s, x.a));
    // States to free: those with a tie to its land, each once.
    std::vector<std::string> seen;
    for (const auto& [id, p] : s.campaign.provinces) {
        if (p.owner != to) continue;
        std::vector<std::string> candidates = p.claims;
        if (const auto was = s.ceded_from.find(id); was != s.ceded_from.end()) candidates.push_back(was->second);
        for (const std::string& tag : candidates) {
            if (tag == from || tag == to || std::find(seen.begin(), seen.end(), tag) != seen.end() || !s.countries.count(tag)) continue;
            seen.push_back(tag);
            add("liberate", tag, "Liberazione di " + name_of(s, tag));
        }
    }
    return out;
}

ActionResult declare_war_for(GameState& s, const DiplomacyRules& d, const MilitaryRules& r, const std::string& from, const std::string& to, const std::string& goal, const std::string& for_state, bool record) {
    if (auto check = can_declare_for(s, r, from, to, goal, for_state); !check.ok) return check;
    std::string bond;
    const bool rising = goal == "independence" && (for_state.empty() || for_state == from);
    if (rising) {
        if (const world::Relation* x = bond_between(s, from, to)) {
            bond = x->type;
            const std::string type = x->type;
            auto& rel = s.campaign.relations;
            rel.erase(std::remove_if(rel.begin(), rel.end(), [&](const world::Relation& y) { return y.type == type && y.a == from && y.b == to; }), rel.end());
            if (union_of(s, from)) dissolve_union(s, from, "si solleva per la propria indipendenza");
        }
    }
    open_war_record(s, r, from, to, goal, rising ? from : for_state);
    if (auto res = declare_war_on(s, d, r, from, to, record); !res.ok) {
        if (!bond.empty()) s.campaign.relations.push_back({bond, from, to, format_iso(s.date()), "game", "", "legame ristabilito"});
        s.war_records.erase(std::remove_if(s.war_records.begin(), s.war_records.end(), [&](const WarRecord& w) { return w.a == from && w.b == to; }), s.war_records.end());
        return res;
    }
    for (WarRecord& w : s.war_records)
        if (w.a == from && w.b == to) {
            w.bond = bond;
            // What the goal names, on the day it was declared.
            if (goal == "claim" || goal == "reconquest") {
                w.provinces.clear();
                for (const auto& [id, p] : s.campaign.provinces) {
                    if (p.owner != to) continue;
                    const auto was = s.ceded_from.find(id);
                    if ((goal == "claim" && std::find(p.claims.begin(), p.claims.end(), from) != p.claims.end()) || (goal == "reconquest" && was != s.ceded_from.end() && was->second == from)) w.provinces.push_back(id);
                }
            }
        }
    return {true, {}};
}

bool can_prosecute_war(const GameState& s, const MilitaryRules& r, const MovementGraph& g, const std::string& from, const std::string& to) {
    std::int64_t men = 0;
    std::string start = home_province(s, from);
    int biggest = 0;
    for (const auto& [id, a] : s.armies) {
        if (a.owner != from) continue;
        men += a.men();
        if (a.men() > biggest) {
            biggest = a.men();
            start = a.province;
        }
    }
    if (start.empty()) return false;
    const auto holder = [&](int v) -> std::string {
        const world::ProvinceState* p = s.campaign.state(g.id(v));
        return p ? (p->controller.empty() ? p->owner : p->controller) : std::string{};
    };
    // A march over its own and its target's land, and where a bond or the land of no one lets it pass.
    const MovementGraph::Passable way = [&](int v) {
        const std::string h = holder(v);
        return h.empty() || h == from || h == to || access_relation_of(s, r, h, from);
    };
    constexpr double kKmPerDay = 20;  // the infantry's march of the rules
    constexpr int kReachDays = 90;    // AiMilitaryPolicy::war_reach_days
    const auto open = [&](int v) { return holder(v) == to && !fortified(s, r, g.id(v)); };
    if (men > 0 && g.nearest(start, kKmPerDay, way, open, kReachDays).found) return true;
    const auto walled = [&](int v) { return holder(v) == to; };
    const PathResult place = g.nearest(start, kKmPerDay, way, walled, kReachDays);
    if (!place.found || place.provinces.empty()) return false;
    return men * 1000 >= static_cast<std::int64_t>(garrison_of(s, r, place.provinces.back())) * r.sieges.fortification.blockade_share;
}

std::vector<ClauseOption> clause_options(const GameState& s, const MilitaryRules& r, const std::string& from, const std::string& to) {
    std::vector<ClauseOption> out;
    const WarRecord* w = war_record(s, from, to);
    const auto add = [&](PeaceClause c, const std::string& label) {
        ClauseOption o;
        o.clause = std::move(c);
        o.label = label;
        o.cost = terms_cost(s, r, to, {o.clause});
        o.on_goal = w && clause_on_goal(*w, o.clause);
        const ActionResult can = validate_terms(s, r, from, to, {o.clause});
        o.valid = can.ok;
        o.why_not = can.reason;
        out.push_back(std::move(o));
    };
    const auto dev = [&](const std::string& id) {
        const auto pe = s.provinces.find(id);
        return pe == s.provinces.end() ? 0 : pe->second.development;
    };
    for (const auto& [id, p] : s.campaign.provinces) {
        if (p.owner != to) continue;
        const bool named = w && std::find(w->provinces.begin(), w->provinces.end(), id) != w->provinces.end();
        if (p.controller == from || named) add({"cede_province", id, from}, "Cessione di " + id + " (sviluppo " + std::to_string(dev(id)) + ")");
        if (w && w->goal == "liberate" && !w->for_state.empty() && ties_to(p, id, s, w->for_state)) add({"liberate_state", id, w->for_state}, id + " torna a " + name_of(s, w->for_state));
        for (const std::string& tag : p.claims)
            if (!w || w->goal != "liberate" || w->for_state != tag)
                if (tag != from && tag != to && s.countries.count(tag) && p.controller == from) add({"liberate_state", id, tag}, id + " torna a " + name_of(s, tag));
    }
    if (const auto c = s.countries.find(to); c != s.countries.end()) {
        const std::int64_t income = c->second.last_month.income();
        for (const int share : {50, 100, 200}) {
            const std::int64_t monthly = income * share / 1000;
            if (monthly > 0) add({"reparations", {}, to, monthly, r.war.reparation_months}, "Riparazioni: " + format_money(monthly) + " ducati al mese per " + std::to_string(r.war.reparation_months) + " mesi");
        }
    }
    add({"vassalize", {}, to}, name_of(s, to) + " diventa vassallo");
    add({"personal_union", {}, to}, "Unione personale: " + name_of(s, to) + " riconosce il nostro sovrano e segue la nostra politica estera");
    add({"common_ruler", {}, to}, "Sovrano comune: " + name_of(s, to) + " riconosce il nostro sovrano e resta uno Stato a sé");
    add({"abdication", {}, to}, "Abdicazione del sovrano di " + name_of(s, to));
    add({"annex", {}, to}, "Annessione di " + name_of(s, to));
    for (const world::Relation& x : s.campaign.relations)
        if ((x.type == "vassal" || x.type == "tributary") && x.b == to && x.a != from) add({"independence", {}, x.a}, "Indipendenza di " + name_of(s, x.a));
    if (w && !w->bond.empty() && !w->for_state.empty()) add({"independence", {}, w->for_state}, "Indipendenza di " + name_of(s, w->for_state));
    for (const auto& [id, p] : s.prisoners) {
        if (!((p.holder == from && p.nation == to) || (p.holder == to && p.nation == from))) continue;
        const auto ch = s.characters.find(id);
        const std::string who = ch == s.characters.end() ? std::to_string(id) : ch->second.name;
        add({"release_prisoner", {}, {}, 0, 0, id}, "Liberazione di " + who);
        if (p.holder == from) add({"ransom", {}, {}, p.ransom, 0, id}, "Riscatto di " + who + ": " + format_money(p.ransom) + " ducati");
    }
    add({"status_quo"}, "Nessuna clausola: ritorno allo stato di prima");
    return out;
}

TreatyPreview preview_treaty(const GameState& s, const MilitaryRules& r, const DiplomacyRules& d, const std::string& from, const std::string& to, const std::vector<PeaceClause>& clauses) {
    TreatyPreview v;
    const ActionResult check = validate_terms(s, r, from, to, clauses);
    v.valid = check.ok;
    if (!check.ok) {
        v.reasons.push_back(check.reason);
        return v;
    }
    v.cost = terms_cost(s, r, to, clauses);
    v.gain = terms_cost(s, r, from, clauses);
    v.bearable = peace_tolerance(s, r, d, to, from);
    v.resolve = war_resolve(s, r, to, from).total;
    v.weariness = war_weariness(s, to, from);
    v.score = negotiating_score(s, r, to, from).total;
    const PeaceAnswer answer = weigh_offer(s, r, d, to, from, clauses);
    v.would_accept = answer.accepted;
    v.counter = answer.counter;
    v.counter_note = answer.note;
    const WarRules& q = r.war;
    v.reasons.push_back("Costo per " + name_of(s, to) + ": " + std::to_string(v.cost) + " punti su " + std::to_string(v.bearable) + " sopportabili");
    v.reasons.push_back("Mezzi per continuare: " + std::to_string(v.resolve / 10) + " % (ogni 10 % toglie " + std::to_string(q.resolve_points * 100 / 1000) + " punti); logoramento " + std::to_string(v.weariness / 10) + " %");
    if (v.score > 0) v.reasons.push_back(name_of(s, to) + " è in vantaggio di " + std::to_string(v.score) + " punti: vuole un compenso per fermarsi");
    if (winner_presses(s, r, to, from)) v.reasons.push_back(name_of(s, to) + " sta guadagnando terreno: chiederà di più continuando");
    return v;
}

}  // namespace aeternum::sim
